#include "theme/ThemeManager.h"

#include "core/Fonts.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "theme/VsCodeTheme.h"

#include <algorithm>

#include <QTimer>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QSvgRenderer>
#include <QWidget>

namespace {

QString rgba(const QColor &c)
{
	return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

QString px(int v)
{
	return QString::number(v) + QStringLiteral("px");
}

Theme loadThemeFile(const QString &path, bool builtIn)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	Theme t = Theme::fromJson(doc.object(), Theme::oledDefaults());
	t.builtIn = builtIn;
	if (t.id.isEmpty()) {
		t.id = QFileInfo(path).completeBaseName();
	}
	return t;
}

} // namespace

ThemeManager &ThemeManager::instance()
{
	static ThemeManager manager;
	return manager;
}

ThemeManager::ThemeManager()
	: m_base(Theme::oledDefaults())
	, m_theme(Theme::oledDefaults())
{
	m_base.builtIn = true;
	m_theme.builtIn = true;
	m_styleSheetTimer.setSingleShot(true);
	m_styleSheetTimer.setInterval(400);
	connect(&m_styleSheetTimer, &QTimer::timeout, this, &ThemeManager::applyStyleSheet);
	// Appearance settings are layered on top of the theme; re-apply when one changes.
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		static const QStringList prefixes = { "workbench.colors.", "workbench.radius.", "workbench.borderWidth", "workbench.panelGap",
			"workbench.windowOpacity", "workbench.panelOpacity", "workbench.background", "workbench.iconSize", "workbench.uiFont",
			"workbench.motion.", "editor.font", "editor.hangul", "editor.letterSpacing", "editor.cursorSmoothCaretAnimation", "editor.smoothScrolling",
			"editor.cursorBlinking", "workbench.colorTheme" };
		for (const QString &p : prefixes) {
			if (key.startsWith(p)) {
				if (key == QLatin1String("workbench.colorTheme")) {
					loadInitialTheme();
				} else {
					scheduleReapply();
				}
				return;
			}
		}
	});
}

void ThemeManager::scheduleReapply()
{
	if (m_reapplyPending) {
		return;
	}
	m_reapplyPending = true;
	QTimer::singleShot(30, this, [this] {
		m_reapplyPending = false;
		setTheme(m_base, false);
	});
}

Theme ThemeManager::withOverrides(Theme t) const
{
	for (const ThemeColorKey &k : Theme::colorKeys()) {
		const QString value = Settings::value(QStringLiteral("workbench.colors.") + k.key).toString().trimmed();
		const QColor c = value.isEmpty() ? QColor() : Theme::parseColor(value);
		if (c.isValid()) {
			t.colors[k.key] = c;
		}
	}
	const auto overrideInt = [](const char *key, int &field, int unset) {
		const int v = Settings::intValue(key);
		if (v != unset) {
			field = v;
		}
	};
	overrideInt("workbench.radius.small", t.radiusSmall, -1);
	overrideInt("workbench.radius.medium", t.radiusMedium, -1);
	overrideInt("workbench.radius.large", t.radiusLarge, -1);
	overrideInt("workbench.borderWidth", t.borderWidth, -1);
	overrideInt("workbench.panelGap", t.panelGap, -1);
	overrideInt("workbench.iconSize", t.iconSize, 0);
	overrideInt("workbench.uiFontSize", t.uiFontSize, 0);
	const int window = Settings::intValue("workbench.windowOpacity");
	if (window > 0) {
		t.windowOpacity = qBound(0.2, window / 100.0, 1.0);
	}
	const int panels = Settings::intValue("workbench.panelOpacity");
	if (panels >= 0) {
		t.panelOpacity = panels / 100.0;
	}
	const QString image = Settings::stringValue("workbench.backgroundImage");
	if (!image.isEmpty()) {
		t.backgroundImage = image;
	}
	const int imageOpacity = Settings::intValue("workbench.backgroundOpacity");
	if (imageOpacity >= 0) {
		t.backgroundOpacity = imageOpacity / 100.0;
	}
	const QString uiFont = Settings::stringValue("workbench.uiFontFamily");
	if (!uiFont.isEmpty()) {
		t.uiFontFamily = uiFont;
	}
	const QString motion = Settings::stringValue("workbench.motion.enabled");
	if (motion != QLatin1String("theme")) {
		t.animations = motion == QLatin1String("on");
	}
	const QString caret = Settings::stringValue("editor.cursorSmoothCaretAnimation");
	if (caret != QLatin1String("theme")) {
		t.smoothCaret = caret == QLatin1String("on");
	}
	const QString scroll = Settings::stringValue("editor.smoothScrolling");
	if (scroll != QLatin1String("theme")) {
		t.smoothScroll = scroll == QLatin1String("on");
	}
	t.caretFade = Settings::stringValue("editor.cursorBlinking") == QLatin1String("smooth");
	const int fontSize = Settings::intValue("editor.fontSize");
	if (fontSize > 0) {
		t.editorFontSize = fontSize;
	}
	const QString fontFamily = Settings::stringValue("editor.fontFamily");
	if (!fontFamily.isEmpty()) {
		t.editorFontFamily = fontFamily;
	}
	return t;
}

QString ThemeManager::userThemesDir()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/themes");
	QDir().mkpath(dir);
	return dir;
}

QList<Theme> ThemeManager::availableThemes() const
{
	QList<Theme> themes;
	Theme oled = Theme::oledDefaults();
	oled.builtIn = true;
	themes << oled;

	const QStringList builtIns = QDir(QStringLiteral(":/themes")).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Name);
	for (const QString &file : builtIns) {
		Theme t = loadThemeFile(QStringLiteral(":/themes/") + file, true);
		if (!t.id.isEmpty() && t.id != oled.id) {
			themes << t;
		}
	}
	const QString userDir = userThemesDir();
	for (const QString &file : QDir(userDir).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Name)) {
		Theme t = loadThemeFile(userDir + QLatin1Char('/') + file, false);
		if (!t.id.isEmpty()) {
			themes << t;
		}
	}
	for (const ExtensionTheme &e : m_extensionThemes) {
		QFile f(e.path);
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		QJsonObject o = QJsonDocument::fromJson(Workspace::stripJsonComments(f.readAll())).object();
		const bool vscode = VsCodeTheme::isVsCodeTheme(o);
		if (vscode) {
			o = VsCodeTheme::toRyteTheme(e.path, e.id, e.label, e.uiTheme);
		}
		Theme base = Theme::oledDefaults();
		if (vscode && !o.value(QStringLiteral("dark")).toBool()) {
			for (const Theme &t : std::as_const(themes)) {
				if (t.id == QLatin1String("ryte-daylight")) {
					base = t;
				}
			}
		}
		// Relative paths in a RYTE theme (background image, icons) are relative to the theme file.
		const QDir dir = QFileInfo(e.path).dir();
		Theme t = Theme::fromJson(o, base);
		if (!t.backgroundImage.isEmpty() && QFileInfo(t.backgroundImage).isRelative()) {
			t.backgroundImage = dir.filePath(t.backgroundImage);
		}
		for (auto it = t.iconOverrides.begin(); it != t.iconOverrides.end(); ++it) {
			if (QFileInfo(it.value()).isRelative()) {
				it.value() = dir.filePath(it.value());
			}
		}
		t.id = e.id;
		t.name = e.label.isEmpty() ? t.name : e.label;
		if (t.author.isEmpty()) {
			t.author = e.author;
		}
		t.builtIn = true; // read-only: Theme Studio saves a copy
		themes << t;
	}
	return themes;
}

void ThemeManager::setExtensionThemes(const QList<ExtensionTheme> &themes)
{
	const auto fromExtension = [](const QList<ExtensionTheme> &list, const QString &id) {
		return std::any_of(list.cbegin(), list.cend(), [&id](const ExtensionTheme &e) { return e.id == id; });
	};
	const bool wasExtension = fromExtension(m_extensionThemes, m_base.id);
	m_extensionThemes = themes;
	const QString wanted = Settings::stringValue("workbench.colorTheme");
	if (wasExtension || fromExtension(themes, wanted)) {
		for (const Theme &t : availableThemes()) {
			if (t.id == wanted) {
				setTheme(t, false);
				return;
			}
		}
	}
}

void ThemeManager::setExtensionIcons(const QHash<QString, QString> &icons)
{
	m_extensionIcons = icons;
	m_iconCache.clear();
	emit themeChanged();
}

void ThemeManager::loadInitialTheme()
{
	QSettings s;
	QString id = Settings::stringValue("workbench.colorTheme");
	if (id.isEmpty()) {
		id = s.value(QStringLiteral("theme/id"), QStringLiteral("ryte-oled")).toString();
	}
	if (id == QLatin1String("ryte-oled")) {
		Theme oled = Theme::oledDefaults();
		oled.builtIn = true;
		setTheme(oled, false);
		return;
	}
	const QString builtInPath = QStringLiteral(":/themes/%1.json").arg(id);
	if (QFileInfo::exists(builtInPath)) {
		Theme t = loadThemeFile(builtInPath, true);
		if (!t.id.isEmpty()) {
			setTheme(t, false);
			return;
		}
	}
	const QString userPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/themes/%1.json").arg(id);
	if (QFileInfo::exists(userPath)) {
		Theme t = loadThemeFile(userPath, false);
		if (!t.id.isEmpty()) {
			setTheme(t, false);
			return;
		}
	}
	for (const Theme &t : availableThemes()) {
		if (t.id == id) {
			setTheme(t, false);
			return;
		}
	}
	setTheme(m_base, false);
}

void ThemeManager::applyStyleSheet()
{
	m_styleSheetTimer.stop();
	auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
	if (app && app->styleSheet() != m_pendingStyleSheet) {
		app->setStyleSheet(m_pendingStyleSheet);
	}
}

void ThemeManager::setTheme(const Theme &chosen, bool persist, bool live)
{
	m_base = chosen;
	m_theme = withOverrides(chosen);
	const Theme &theme = m_theme;
	m_iconCache.clear();

	if (persist) {
		QSettings().setValue(QStringLiteral("theme/id"), chosen.id);
	}

	auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
	if (!app) {
		return;
	}

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	app->styleHints()->setColorScheme(theme.dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif

	QPalette pal;
	pal.setColor(QPalette::Window, theme.color("background"));
	pal.setColor(QPalette::WindowText, theme.color("text"));
	pal.setColor(QPalette::Base, theme.color("surfaceAlt"));
	pal.setColor(QPalette::AlternateBase, theme.color("surface"));
	pal.setColor(QPalette::Text, theme.color("text"));
	pal.setColor(QPalette::Button, theme.color("surfaceAlt"));
	pal.setColor(QPalette::ButtonText, theme.color("text"));
	pal.setColor(QPalette::Highlight, theme.color("accent"));
	pal.setColor(QPalette::HighlightedText, theme.color("accentText"));
	pal.setColor(QPalette::ToolTipBase, theme.color("elevated"));
	pal.setColor(QPalette::ToolTipText, theme.color("text"));
	pal.setColor(QPalette::PlaceholderText, theme.color("textMuted"));
	pal.setColor(QPalette::Link, theme.color("accent"));
	pal.setColor(QPalette::Disabled, QPalette::Text, theme.color("textMuted"));
	pal.setColor(QPalette::Disabled, QPalette::ButtonText, theme.color("textMuted"));
	pal.setColor(QPalette::Disabled, QPalette::WindowText, theme.color("textMuted"));
	app->setPalette(pal);

	QFont uiFont = app->font();
	// The theme's font, or the bundled Pretendard; the system font only as a last resort.
	const QString uiFamily = theme.uiFontFamily.isEmpty() ? Fonts::interfaceFamily() : theme.uiFontFamily;
	if (!uiFamily.isEmpty()) {
		uiFont.setFamily(uiFamily);
	}
	uiFont.setPixelSize(qMax(9, theme.uiFontSize));
	app->setFont(uiFont);

	// Re-applying the application style sheet repolishes every widget (the slowest part of a
	// theme change), so skip it when nothing in it changed and, while the Theme Studio is
	// being dragged around, wait until the edits pause.
	m_pendingStyleSheet = styleSheet();
	if (live) {
		m_styleSheetTimer.start();
	} else {
		applyStyleSheet();
	}

	for (QWidget *w : app->topLevelWidgets()) {
		if (w->isWindow() && w->objectName() == QLatin1String("RyteMain")) {
			w->setWindowOpacity(theme.windowOpacity);
		}
	}

	Q_EMIT themeChanged();
}

bool ThemeManager::saveUserTheme(const Theme &theme, QString *errorMessage)
{
	QString id = theme.id;
	if (id.isEmpty()) {
		id = QStringLiteral("custom");
	}
	const QString path = userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json");
	return exportTheme(theme, path, errorMessage);
}

bool ThemeManager::deleteUserTheme(const QString &id)
{
	return QFile::remove(userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"));
}

bool ThemeManager::exportTheme(const Theme &theme, const QString &filePath, QString *errorMessage)
{
	QFile f(filePath);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (errorMessage) {
			*errorMessage = f.errorString();
		}
		return false;
	}
	f.write(QJsonDocument(theme.toJson()).toJson(QJsonDocument::Indented));
	return true;
}

bool ThemeManager::importTheme(const QString &filePath, Theme *out, QString *errorMessage)
{
	QFile f(filePath);
	if (!f.open(QIODevice::ReadOnly)) {
		if (errorMessage) {
			*errorMessage = f.errorString();
		}
		return false;
	}
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
	if (!doc.isObject()) {
		if (errorMessage) {
			*errorMessage = err.errorString();
		}
		return false;
	}
	*out = Theme::fromJson(doc.object(), Theme::oledDefaults());
	if (out->id.isEmpty()) {
		out->id = QFileInfo(filePath).completeBaseName();
	}
	return true;
}

QStringList ThemeManager::iconNames()
{
	return {
		"files", "search", "git", "project", "palette", "settings",
		"play", "build", "terminal", "close", "plus", "folder", "folder-open",
		"file", "file-code", "font", "refresh", "check", "upload", "download",
		"branch", "chevron-right", "chevron-down", "trash", "sidebar", "panel",
		"image", "minus", "undo", "error", "warning", "info", "logo",
		"eye", "layout", "sidebar-left", "sidebar-left-on", "sidebar-right", "sidebar-right-on",
		"panel-bottom", "panel-bottom-on", "split", "list-tree",
		"bug", "continue", "pause", "step-over", "step-into", "step-out", "restart", "stop", "breakpoint", "diamond", "shield",
		"copy", "save", "music", "video", "volume", "volume-off", "repeat", "zoom-in", "zoom-out", "fullscreen", "help", "pipette", "globe", "home", "arrow-left", "arrow-right", "external", "devtools", "live", "code-js", "pdf", "thumbnails", "chevron-up", "fit-width", "fit-page", "more", "sparkle", "cpu", "zap", "agent", "user", "decode", "api", "codemap", "gauge", "translate",
	};
}

QPixmap ThemeManager::pixmap(const QString &name, int size, const QColor &color) const
{
	const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
	QPixmap pm(QSize(size, size) * dpr);
	pm.fill(Qt::transparent);
	pm.setDevicePixelRatio(dpr);

	QString overridePath = m_theme.iconOverrides.value(name);
	if (overridePath.isEmpty()) {
		overridePath = m_extensionIcons.value(name);
	}
	if (overridePath.isEmpty() && (name.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".png"), Qt::CaseInsensitive))
		&& QFileInfo(name).isAbsolute()) {
		overridePath = name; // a file path (extension icons)
	}
	if (!overridePath.isEmpty() && QFileInfo::exists(overridePath)) {
		if (overridePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
			// Single-color SVGs (fill="currentColor") follow the theme like RYTE's own icons.
			QFile svgFile(overridePath);
			QByteArray svg = svgFile.open(QIODevice::ReadOnly) ? svgFile.readAll() : QByteArray();
			const QColor c = color.isValid() ? color : m_theme.color("icon");
			svg.replace("currentColor", c.name(QColor::HexRgb).toLatin1());
			QSvgRenderer renderer(svg);
			QPainter p(&pm);
			renderer.render(&p, QRectF(0, 0, size, size));
		} else {
			QPixmap src(overridePath);
			QPainter p(&pm);
			p.setRenderHint(QPainter::SmoothPixmapTransform);
			p.drawPixmap(QRect(0, 0, size, size), src);
		}
		return pm;
	}

	QFile f(QStringLiteral(":/icons/%1.svg").arg(name));
	if (!f.open(QIODevice::ReadOnly)) {
		return pm;
	}
	QByteArray svg = f.readAll();
	const QColor c = color.isValid() ? color : m_theme.color("icon");
	svg.replace("currentColor", c.name(QColor::HexRgb).toLatin1());
	if (c.alpha() != 255) {
		svg.replace("<svg ", QStringLiteral("<svg opacity=\"%1\" ").arg(c.alphaF()).toLatin1());
	}
	QSvgRenderer renderer(svg);
	QPainter p(&pm);
	renderer.render(&p, QRectF(0, 0, size, size));
	return pm;
}

QIcon ThemeManager::icon(const QString &name, const QColor &color) const
{
	const QString key = name + QLatin1Char('|') + (color.isValid() ? color.name(QColor::HexArgb) : QString());
	auto it = m_iconCache.constFind(key);
	if (it != m_iconCache.constEnd()) {
		return *it;
	}
	QIcon icon;
	for (int size : { 16, 24, 32 }) {
		icon.addPixmap(pixmap(name, size, color));
	}
	m_iconCache.insert(key, icon);
	return icon;
}

QIcon ThemeManager::stateIcon(const QString &name) const
{
	const QString key = name + QStringLiteral("|state");
	auto it = m_iconCache.constFind(key);
	if (it != m_iconCache.constEnd()) {
		return *it;
	}
	QIcon icon;
	for (int size : { 16, 24, 32 }) {
		icon.addPixmap(pixmap(name, size, m_theme.color("icon")), QIcon::Normal, QIcon::Off);
		icon.addPixmap(pixmap(name, size, m_theme.color("iconActive")), QIcon::Normal, QIcon::On);
		icon.addPixmap(pixmap(name, size, m_theme.color("iconActive")), QIcon::Active, QIcon::Off);
		icon.addPixmap(pixmap(name, size, m_theme.color("iconActive")), QIcon::Active, QIcon::On);
	}
	m_iconCache.insert(key, icon);
	return icon;
}

QEasingCurve ThemeManager::easing() const
{
	static const QHash<QString, QEasingCurve::Type> map = {
		{ "Linear", QEasingCurve::Linear },
		{ "OutCubic", QEasingCurve::OutCubic },
		{ "OutQuart", QEasingCurve::OutQuart },
		{ "OutQuint", QEasingCurve::OutQuint },
		{ "OutExpo", QEasingCurve::OutExpo },
		{ "OutBack", QEasingCurve::OutBack },
		{ "InOutCubic", QEasingCurve::InOutCubic },
		{ "InOutSine", QEasingCurve::InOutSine },
		{ "OutElastic", QEasingCurve::OutElastic },
	};
	return QEasingCurve(map.value(m_theme.easing, QEasingCurve::OutCubic));
}

int ThemeManager::duration(int base) const
{
	if (!m_theme.animations) {
		return 0;
	}
	const double speed = qMax(0.05, Settings::doubleValue("workbench.motion.speed"));
	return int((base < 0 ? m_theme.animationMs : base * m_theme.animationMs / 200) * speed);
}

QFont ThemeManager::editorFont() const
{
	QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	QString family = m_theme.editorFontFamily;
	if (family.isEmpty()) {
		static const QString defaultMono = [] {
			for (const char *candidate : { "JetBrains Mono", "Cascadia Code", "SF Mono", "Menlo", "Consolas" }) {
				if (QFontDatabase::hasFamily(QString::fromLatin1(candidate))) {
					return QString::fromLatin1(candidate);
				}
			}
			return QString();
		}();
		family = defaultMono;
	}
	// Hangul comes from a separate font (D2Coding by default) while Latin text keeps the
	// editor font: Qt falls back to the next family only for characters the first one lacks.
	QStringList families;
	if (!family.isEmpty()) {
		families << family;
	}
	QString hangul = Settings::stringValue("editor.hangulFontFamily");
	if (hangul == QLatin1String("D2Coding") && !Fonts::hangulCodeFamily().isEmpty()) {
		hangul = Fonts::hangulCodeFamily();
	}
	if (!hangul.isEmpty() && !families.contains(hangul)) {
		families << hangul;
	}
	if (!families.isEmpty()) {
		f.setFamilies(families);
	}
	f.setStyleHint(QFont::Monospace);
	f.setPixelSize(qMax(8, m_theme.editorFontSize));
	const QString weight = Settings::stringValue("editor.fontWeight");
	f.setWeight(weight == QLatin1String("light") ? QFont::Light : weight == QLatin1String("medium") ? QFont::Medium
			: weight == QLatin1String("bold") ? QFont::Bold : QFont::Normal);
	f.setLetterSpacing(QFont::AbsoluteSpacing, Settings::doubleValue("editor.letterSpacing"));
	if (!Settings::boolValue("editor.fontLigatures")) {
		f.setFeature(QFont::Tag("liga"), 0);
		f.setFeature(QFont::Tag("calt"), 0);
	}
	return f;
}

QString ThemeManager::styleSheet() const
{
	const Theme &t = m_theme;
	const QString bg = rgba(t.panelColor("background"));
	const QString surface = rgba(t.panelColor("surface"));
	const QString surfaceAlt = rgba(t.panelColor("surfaceAlt"));
	// Popups (menus, tooltips, completion, palette) are always painted opaque so they never
	// show the UI underneath, whatever alpha the theme uses.
	QColor elevatedColor = t.color("elevated");
	elevatedColor.setAlpha(255);
	const QString elevated = rgba(elevatedColor);
	const QString border = rgba(t.color("border"));
	const QString hover = rgba(t.color("hover"));
	const QString text = rgba(t.color("text"));
	const QString muted = rgba(t.color("textMuted"));
	const QString accent = rgba(t.color("accent"));
	const QString accentText = rgba(t.color("accentText"));
	const QString selection = rgba(t.color("selection"));
	const QString scrollbar = rgba(t.color("scrollbar"));
	const QString scrollbarHover = rgba(t.color("scrollbarHover"));
	const QString rs = px(t.radiusSmall);
	const QString rm = px(t.radiusMedium);
	const QString rl = px(t.radiusLarge);
	const QString bw = px(t.borderWidth);
	const QString editorBg = rgba(t.panelColor("editorBackground"));

	QString qss;
	qss += QStringLiteral(R"(
* { outline: none; }
QWidget { color: %1; selection-background-color: %2; selection-color: %1; }
QMainWindow#RyteMain, QWidget#Backdrop { background: transparent; }
QWidget#RyteMain > QWidget { background: transparent; }
QToolTip { background: %3; color: %1; border: %4 solid %5; padding: 6px 8px; border-radius: %6; }
)").arg(text, selection, elevated, bw, border, rs);

	// Rounded cards that make up the layout.
	qss += QStringLiteral(R"(
QFrame#Card { background: %1; border: %2 solid %3; border-radius: %4; }
QFrame#EditorCard { background: %5; border: %2 solid %3; border-radius: %4; }
QFrame#ActivityBar { background: %6; border: %2 solid %3; border-radius: %4; }
QFrame#StatusBar { background: %7; border: none; }
QFrame#StatusBar QLabel, QFrame#StatusBar QToolButton { color: %8; background: transparent; border: none; padding: 0 6px; }
QFrame#StatusBar QToolButton:hover { background: %9; border-radius: %10; }
QLabel#PanelTitle { color: %11; font-weight: 600; letter-spacing: 1px; padding: 4px 2px; }
QLabel#Muted { color: %11; }
QLabel#Heading { font-size: 20px; font-weight: 700; }
)").arg(surface, bw, border, rl, editorBg, rgba(t.panelColor("activityBar")), rgba(t.panelColor("statusBar")),
		rgba(t.color("statusBarText")), hover, rs, muted);

	// Buttons.
	qss += QStringLiteral(R"(
QPushButton { background: %1; border: %2 solid %3; border-radius: %4; padding: 6px 14px; }
QPushButton:hover { background: %5; border-color: %6; }
QPushButton:pressed { background: %3; }
QPushButton:disabled { color: %7; }
QPushButton#Primary { background: %6; color: %8; border: none; font-weight: 600; }
QPushButton#Primary:hover { background: %9; }
QToolButton { background: transparent; border: none; border-radius: %4; padding: 4px; }
QToolButton:hover { background: %5; }
QToolButton:checked { background: %5; }
QToolButton::menu-indicator { image: none; }
QToolButton[popupMode="1"] { padding-right: 16px; }
QToolButton::menu-button { border: none; width: 14px; subcontrol-origin: padding; subcontrol-position: right center; }
QToolButton::menu-button:hover { background: %5; border-radius: %4; }
QToolButton::menu-arrow { image: url(:/icons/chevron-muted.svg); width: 10px; height: 10px; }
)").arg(surfaceAlt, bw, border, rs, hover, accent, muted, accentText, rgba(t.color("accent").lighter(115)));

	// Tool pages (agents, databases, containers, profiles…): flat toolbar buttons like current
	// editors, instead of a row of boxed buttons; the primary action keeps its accent fill.
	QString toolPages;
	for (const char *c : { "AgentWorkspace", "AgentChanges", "ApiView", "CodeMapView", "CoverageView", "CronView", "DbView", "DockerView",
			 "LoadTestView", "LogView", "NotebookEditor", "PcapView", "PortsView", "ProfileView", "SbomView", "TranslationEditor", "RecoveryCenter" }) {
		toolPages += (toolPages.isEmpty() ? QString() : QStringLiteral(", ")) + QString::fromLatin1(c) + QStringLiteral(" QPushButton");
	}
	qss += toolPages + QStringLiteral(R"( { background: transparent; border: %1 solid transparent; color: %2; padding: 5px 10px; font-weight: 500; }
)").arg(bw, muted);
	qss += QString(toolPages).replace(QStringLiteral(" QPushButton"), QStringLiteral(" QPushButton:hover")) + QStringLiteral(" { background: %1; color: %2; }\n").arg(hover, text);
	qss += QString(toolPages).replace(QStringLiteral(" QPushButton"), QStringLiteral(" QPushButton:checked")) + QStringLiteral(" { background: %1; color: %2; border-color: %3; }\n").arg(surfaceAlt, text, border);
	qss += QString(toolPages).replace(QStringLiteral(" QPushButton"), QStringLiteral(" QPushButton:disabled")) + QStringLiteral(" { background: transparent; color: %1; }\n").arg(rgba(t.color("textMuted").darker(140)));
	qss += QString(toolPages).replace(QStringLiteral(" QPushButton"), QStringLiteral(" QPushButton#Primary")) + QStringLiteral(" { background: %1; color: %2; border: none; font-weight: 600; padding: 5px 14px; }\n").arg(accent, accentText);

	// Inputs.
	qss += QStringLiteral(R"(
QLineEdit, QPlainTextEdit#Input, QTextEdit#Input, QSpinBox, QDoubleSpinBox, QComboBox, QDateEdit, QTimeEdit, QDateTimeEdit, QKeySequenceEdit {
	background: %1; border: %2 solid %3; border-radius: %4; padding: 5px 8px; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit#Input:focus, QTextEdit#Input:focus,
QDateEdit:focus, QTimeEdit:focus, QDateTimeEdit:focus, QKeySequenceEdit:focus { border-color: %5; }
QProgressBar { background: %1; border: %2 solid %3; border-radius: %4; text-align: center; }
QProgressBar::chunk { background: %5; border-radius: %4; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox QAbstractItemView { background: %6; border: %2 solid %3; border-radius: %4; padding: 4px; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: %2 solid %3; background: %1; }
QCheckBox::indicator:checked { background: %5; border-color: %5; }
QSlider::groove:horizontal { height: 4px; background: %3; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %5; border-radius: 2px; }
QSlider::handle:horizontal { background: %7; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; border: 3px solid %5; }
QFrame#ListEditor { background: %1; border: %2 solid %3; border-radius: %4; }
QFrame#ListEditor QLineEdit { background: transparent; border: %2 solid transparent; padding: 3px 6px; }
QFrame#ListEditor QLineEdit:hover { border-color: %3; }
QFrame#ListEditor QLineEdit:focus { background: %6; border-color: %5; }
)").arg(surfaceAlt, bw, border, rs, accent, elevated, text);

	// Lists and trees.
	qss += QStringLiteral(R"(
QTreeView, QListView, QTreeWidget, QListWidget, QTableView { background: transparent; border: none; }
QTreeView::item, QListView::item { padding: 3px 4px; border-radius: %1; }
QTreeView::item:hover, QListView::item:hover { background: %2; }
QTreeView::item:selected, QListView::item:selected { background: %3; color: %4; }
QTreeView { show-decoration-selected: 0; selection-background-color: transparent; }
QTreeView::branch, QTreeView::branch:selected, QTreeView::branch:hover { background: transparent; }
QTreeView#Table::item { border-radius: 0; margin: 0; }
QTreeView[ryteJoinedRows="true"]::item:selected { background: transparent; }
QHeaderView::section { background: %6; border: none; color: %5; padding: 6px 8px; }
QHeaderView::section:horizontal:first { border-top-left-radius: %1; border-bottom-left-radius: %1; }
QHeaderView::section:horizontal:last { border-top-right-radius: %1; border-bottom-right-radius: %1; }
QHeaderView::section:only-one { border-radius: %1; }
)").arg(rs, hover, selection, text, muted, surfaceAlt);

	// Tabs.
	qss += QStringLiteral(R"(
QTabWidget::pane { border: none; background: transparent; }
QTabBar { background: transparent; qproperty-drawBase: 0; }
QTabBar::tab { background: %1; border: %3 solid transparent; border-radius: %4; padding: 6px 12px; margin: 5px 2px 5px 0; min-width: 60px; }
QTabBar::tab:hover { background: %5; }
QTabBar::tab:selected { background: %7; border-color: %8; }
.QTabBar::tab { color: %2; }
.QTabBar::tab:hover, .QTabBar::tab:selected { color: %6; }
QTabBar::close-button { image: url(:/icons/close-muted.svg); subcontrol-position: right; margin-left: 4px; border-radius: 4px; }
QTabBar::close-button:hover { background: %5; }
QTabWidget#PanelTabs QTabBar::tab { min-width: 40px; padding: 4px 10px; }
QTabBar::tear { background: transparent; border: none; width: 0px; }
QTabBar::scroller { width: 48px; }
QTabBar QToolButton { background: %9; border: none; border-radius: %4; margin: 5px 0; padding: 0; }
QTabBar QToolButton:hover { background: %5; }
QTabBar QToolButton:disabled { background: %9; }
)").arg(rgba(t.panelColor("tabInactive")), muted, bw, rm, hover, text, rgba(t.panelColor("tabActive")), border, editorBg);

	// Scrollbars.
	qss += QStringLiteral(R"(
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: %1; border-radius: 3px; min-height: 30px; min-width: 30px; }
QScrollBar::handle:hover { background: %2; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QAbstractScrollArea::corner { background: transparent; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
)").arg(scrollbar, scrollbarHover);

	// Menus and popups.
	qss += QStringLiteral(R"(
QMenuBar { background: transparent; }
QMenuBar::item { background: transparent; padding: 4px 10px; border-radius: %1; }
QMenuBar::item:selected { background: %2; }
QMenu { background: %3; border: %4 solid %5; border-radius: %6; padding: 6px; }
QMenu::item { padding: 6px 28px 6px 14px; border-radius: %1; }
QMenu::item:selected { background: %7; color: %8; }
QMenu::item:disabled { color: %11; }
QMenu::item:disabled:selected { background: transparent; color: %11; }
QMenu::separator { height: 1px; background: %5; margin: 5px 8px; }
QFrame#Popup { background: %3; border: %4 solid %5; border-radius: %6; }
QFrame#Toast { background: %3; border: %4 solid %5; border-radius: %6; }
QListView#CompletionPopup { background: %3; border: %4 solid %5; border-radius: %1; padding: 4px; }
QSplitter::handle { background: transparent; }
QDialog { background: %9; }
QGroupBox { border: %4 solid %5; border-radius: %10; margin-top: 18px; padding: 10px; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; color: %11; }
QWidget#RyteMain > QMenu, QWidget#RyteMain > QFrame#Popup, QWidget#RyteMain > QFrame#Toast,
QWidget#RyteMain > QListView#CompletionPopup { background: %3; }
QWidget#RyteMain > QDialog { background: %9; }
)").arg(rs, hover, elevated, bw, border, rl, accent, accentText, rgba(t.color("background")), rm, muted);

	// Text views: editable ones look like inputs; read-only ones (listings, logs, output,
	// documents) and graphics views sit directly on the card like the code editor, without the
	// grey box Qt would paint.
	qss += QStringLiteral(R"(
QPlainTextEdit, QTextEdit { background: %1; border: %2 solid %3; border-radius: %4; selection-background-color: %5; }
QPlainTextEdit[readOnly="true"], QTextEdit[readOnly="true"], QTextBrowser { background: transparent; border: none; border-radius: 0; }
QGraphicsView { background: transparent; border: none; }
)").arg(surfaceAlt, bw, border, rs, rgba(t.color("editorSelection")));
	// Code editors: the theme draws their background, the selection uses the editor color.
	qss += QStringLiteral("QPlainTextEdit#CodeEditor { background: transparent; border: none; selection-background-color: transparent; }\n");

	return qss;
}
