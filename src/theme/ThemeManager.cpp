#include "theme/ThemeManager.h"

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
	: m_theme(Theme::oledDefaults())
{
	m_theme.builtIn = true;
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
	return themes;
}

void ThemeManager::loadInitialTheme()
{
	QSettings s;
	const QString id = s.value(QStringLiteral("theme/id"), QStringLiteral("ryte-oled")).toString();
	for (const Theme &t : availableThemes()) {
		if (t.id == id) {
			setTheme(t, false);
			return;
		}
	}
	setTheme(m_theme, false);
}

void ThemeManager::setTheme(const Theme &theme, bool persist)
{
	m_theme = theme;
	m_iconCache.clear();

	if (persist) {
		QSettings().setValue(QStringLiteral("theme/id"), theme.id);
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
	if (!theme.uiFontFamily.isEmpty()) {
		uiFont.setFamily(theme.uiFontFamily);
	}
	uiFont.setPixelSize(qMax(9, theme.uiFontSize));
	app->setFont(uiFont);

	app->setStyleSheet(styleSheet());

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
		"bug", "continue", "pause", "step-over", "step-into", "step-out", "restart", "stop", "breakpoint",
	};
}

QPixmap ThemeManager::pixmap(const QString &name, int size, const QColor &color) const
{
	const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
	QPixmap pm(QSize(size, size) * dpr);
	pm.fill(Qt::transparent);
	pm.setDevicePixelRatio(dpr);

	const QString overridePath = m_theme.iconOverrides.value(name);
	if (!overridePath.isEmpty() && QFileInfo::exists(overridePath)) {
		if (overridePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
			QSvgRenderer renderer(overridePath);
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
	for (int size : { 16, 24, 32, 48 }) {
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
	for (int size : { 16, 24, 32, 48 }) {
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
	return base < 0 ? m_theme.animationMs : base * m_theme.animationMs / 200;
}

QFont ThemeManager::editorFont() const
{
	QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	QString family = m_theme.editorFontFamily;
	if (family.isEmpty()) {
		for (const char *candidate : { "JetBrains Mono", "Cascadia Code", "SF Mono", "Menlo", "Consolas" }) {
			if (QFontDatabase::hasFamily(QString::fromLatin1(candidate))) {
				family = QString::fromLatin1(candidate);
				break;
			}
		}
	}
	if (!family.isEmpty()) {
		f.setFamily(family);
	}
	f.setStyleHint(QFont::Monospace);
	f.setPixelSize(qMax(8, m_theme.editorFontSize));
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
)").arg(surfaceAlt, bw, border, rs, hover, accent, muted, accentText, rgba(t.color("accent").lighter(115)));

	// Inputs.
	qss += QStringLiteral(R"(
QLineEdit, QPlainTextEdit#Input, QTextEdit#Input, QSpinBox, QDoubleSpinBox, QComboBox {
	background: %1; border: %2 solid %3; border-radius: %4; padding: 5px 8px; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit#Input:focus, QTextEdit#Input:focus { border-color: %5; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox QAbstractItemView { background: %6; border: %2 solid %3; border-radius: %4; padding: 4px; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: %2 solid %3; background: %1; }
QCheckBox::indicator:checked { background: %5; border-color: %5; }
QSlider::groove:horizontal { height: 4px; background: %3; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %5; border-radius: 2px; }
QSlider::handle:horizontal { background: %7; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; border: 3px solid %5; }
)").arg(surfaceAlt, bw, border, rs, accent, elevated, text);

	// Lists and trees.
	qss += QStringLiteral(R"(
QTreeView, QListView, QTreeWidget, QListWidget, QTableView { background: transparent; border: none; }
QTreeView::item, QListView::item { padding: 3px 4px; border-radius: %1; }
QTreeView::item:hover, QListView::item:hover { background: %2; }
QTreeView::item:selected, QListView::item:selected { background: %3; color: %4; }
QTreeView { show-decoration-selected: 0; selection-background-color: transparent; }
QTreeView::branch, QTreeView::branch:selected, QTreeView::branch:hover { background: transparent; }
QHeaderView::section { background: transparent; border: none; color: %5; padding: 4px; }
)").arg(rs, hover, selection, text, muted);

	// Tabs.
	qss += QStringLiteral(R"(
QTabWidget::pane { border: none; background: transparent; }
QTabBar { background: transparent; qproperty-drawBase: 0; }
QTabBar::tab { background: %1; color: %2; border: %3 solid transparent; border-radius: %4; padding: 6px 12px; margin: 5px 2px 5px 0; min-width: 60px; }
QTabBar::tab:hover { background: %5; color: %6; }
QTabBar::tab:selected { background: %7; color: %6; border-color: %8; }
QTabBar::close-button { image: url(:/icons/close-muted.svg); subcontrol-position: right; margin-left: 4px; border-radius: 4px; }
QTabBar::close-button:hover { background: %5; }
QTabWidget#PanelTabs QTabBar::tab { min-width: 40px; padding: 4px 10px; }
)").arg(rgba(t.panelColor("tabInactive")), muted, bw, rm, hover, text, rgba(t.panelColor("tabActive")), border);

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
QMenu::separator { height: 1px; background: %5; margin: 5px 8px; }
QFrame#Popup { background: %3; border: %4 solid %5; border-radius: %6; }
QFrame#Toast { background: %3; border: %4 solid %5; border-radius: %6; }
QListView#CompletionPopup { background: %3; border: %4 solid %5; border-radius: %1; padding: 4px; }
QSplitter::handle { background: transparent; }
QDialog { background: %9; }
QGroupBox { border: %4 solid %5; border-radius: %10; margin-top: 18px; padding: 10px; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; color: %11; }
)").arg(rs, hover, elevated, bw, border, rl, accent, accentText, rgba(t.color("background")), rm, muted);

	return qss;
}
