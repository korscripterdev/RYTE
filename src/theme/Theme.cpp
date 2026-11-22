#include "theme/Theme.h"

#include <QCoreApplication>
#include <QJsonArray>

namespace {

// Colors are stored CSS style: #RRGGBB or #RRGGBBAA.
QString colorToString(const QColor &c)
{
	QString s = QStringLiteral("#%1%2%3")
		.arg(c.red(), 2, 16, QLatin1Char('0'))
		.arg(c.green(), 2, 16, QLatin1Char('0'))
		.arg(c.blue(), 2, 16, QLatin1Char('0'));
	if (c.alpha() != 255) {
		s += QStringLiteral("%1").arg(c.alpha(), 2, 16, QLatin1Char('0'));
	}
	return s;
}

QColor colorFromString(const QString &s)
{
	QString v = s.trimmed();
	if (v.startsWith(QLatin1Char('#')) && v.size() == 9) {
		bool ok = false;
		const uint rgba = v.mid(1).toUInt(&ok, 16);
		if (ok) {
			return QColor((rgba >> 24) & 0xff, (rgba >> 16) & 0xff, (rgba >> 8) & 0xff, rgba & 0xff);
		}
	}
	return QColor::fromString(v);
}

} // namespace

const QList<ThemeColorKey> &Theme::colorKeys()
{
	static const QList<ThemeColorKey> keys = {
		{ "background", QT_TRANSLATE_NOOP("ThemeColors", "Window background"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "surface", QT_TRANSLATE_NOOP("ThemeColors", "Panels"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "surfaceAlt", QT_TRANSLATE_NOOP("ThemeColors", "Inputs & wells"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "elevated", QT_TRANSLATE_NOOP("ThemeColors", "Popups & menus"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "border", QT_TRANSLATE_NOOP("ThemeColors", "Borders"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "hover", QT_TRANSLATE_NOOP("ThemeColors", "Hover"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "text", QT_TRANSLATE_NOOP("ThemeColors", "Text"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "textMuted", QT_TRANSLATE_NOOP("ThemeColors", "Muted text"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "accent", QT_TRANSLATE_NOOP("ThemeColors", "Accent"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "accentText", QT_TRANSLATE_NOOP("ThemeColors", "Text on accent"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "selection", QT_TRANSLATE_NOOP("ThemeColors", "Selection"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "activityBar", QT_TRANSLATE_NOOP("ThemeColors", "Activity bar"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "statusBar", QT_TRANSLATE_NOOP("ThemeColors", "Status bar"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "statusBarText", QT_TRANSLATE_NOOP("ThemeColors", "Status bar text"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "tabActive", QT_TRANSLATE_NOOP("ThemeColors", "Active tab"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "tabInactive", QT_TRANSLATE_NOOP("ThemeColors", "Inactive tab"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "scrollbar", QT_TRANSLATE_NOOP("ThemeColors", "Scrollbar"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "scrollbarHover", QT_TRANSLATE_NOOP("ThemeColors", "Scrollbar (hover)"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "icon", QT_TRANSLATE_NOOP("ThemeColors", "Icons"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },
		{ "iconActive", QT_TRANSLATE_NOOP("ThemeColors", "Icons (active)"), QT_TRANSLATE_NOOP("ThemeColors", "Workbench") },

		{ "editorBackground", QT_TRANSLATE_NOOP("ThemeColors", "Editor background"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorText", QT_TRANSLATE_NOOP("ThemeColors", "Editor text"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorLineHighlight", QT_TRANSLATE_NOOP("ThemeColors", "Current line"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorLineNumber", QT_TRANSLATE_NOOP("ThemeColors", "Line numbers"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorLineNumberActive", QT_TRANSLATE_NOOP("ThemeColors", "Active line number"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorCursor", QT_TRANSLATE_NOOP("ThemeColors", "Cursor"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorSelection", QT_TRANSLATE_NOOP("ThemeColors", "Selection"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorBracketMatch", QT_TRANSLATE_NOOP("ThemeColors", "Bracket match"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },
		{ "editorFindMatch", QT_TRANSLATE_NOOP("ThemeColors", "Find match"), QT_TRANSLATE_NOOP("ThemeColors", "Editor") },

		{ "syntaxKeyword", QT_TRANSLATE_NOOP("ThemeColors", "Keywords"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxType", QT_TRANSLATE_NOOP("ThemeColors", "Types"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxFunction", QT_TRANSLATE_NOOP("ThemeColors", "Functions"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxString", QT_TRANSLATE_NOOP("ThemeColors", "Strings"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxNumber", QT_TRANSLATE_NOOP("ThemeColors", "Numbers"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxComment", QT_TRANSLATE_NOOP("ThemeColors", "Comments"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxPreprocessor", QT_TRANSLATE_NOOP("ThemeColors", "Preprocessor"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxOperator", QT_TRANSLATE_NOOP("ThemeColors", "Operators"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxConstant", QT_TRANSLATE_NOOP("ThemeColors", "Constants"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxAnnotation", QT_TRANSLATE_NOOP("ThemeColors", "Annotations"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },
		{ "syntaxTag", QT_TRANSLATE_NOOP("ThemeColors", "Tags / keys"), QT_TRANSLATE_NOOP("ThemeColors", "Syntax") },

		{ "error", QT_TRANSLATE_NOOP("ThemeColors", "Error"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "warning", QT_TRANSLATE_NOOP("ThemeColors", "Warning"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "info", QT_TRANSLATE_NOOP("ThemeColors", "Info"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "success", QT_TRANSLATE_NOOP("ThemeColors", "Success"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "gitAdded", QT_TRANSLATE_NOOP("ThemeColors", "Git added"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "gitModified", QT_TRANSLATE_NOOP("ThemeColors", "Git modified"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "gitDeleted", QT_TRANSLATE_NOOP("ThemeColors", "Git deleted"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "gitUntracked", QT_TRANSLATE_NOOP("ThemeColors", "Git untracked"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "debugBreakpoint", QT_TRANSLATE_NOOP("ThemeColors", "Breakpoint"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
		{ "debugCurrentLine", QT_TRANSLATE_NOOP("ThemeColors", "Debug current line"), QT_TRANSLATE_NOOP("ThemeColors", "Status") },
	};
	return keys;
}

QColor Theme::parseColor(const QString &text)
{
	return colorFromString(text);
}

QStringList Theme::easingNames()
{
	return { "Linear", "OutCubic", "OutQuart", "OutQuint", "OutExpo", "OutBack", "InOutCubic", "InOutSine", "OutElastic" };
}

Theme Theme::oledDefaults()
{
	Theme t;
	t.id = QStringLiteral("ryte-oled");
	t.name = QStringLiteral("RYTE OLED");
	t.author = QStringLiteral("korscripterdev");
	t.dark = true;
	// Neutral black / gray palette; syntax colors are desaturated so nothing shouts.
	t.colors = {
		{ "background", QColor("#000000") },
		{ "surface", QColor("#0a0a0a") },
		{ "surfaceAlt", QColor("#121212") },
		{ "elevated", QColor("#161616") },
		{ "border", QColor("#1f1f1f") },
		{ "hover", QColor("#1b1b1b") },
		{ "text", QColor("#e4e4e4") },
		{ "textMuted", QColor("#7c7c7c") },
		{ "accent", QColor("#d6d6d6") },
		{ "accentText", QColor("#0a0a0a") },
		{ "selection", QColor(255, 255, 255, 30) },
		{ "activityBar", QColor("#000000") },
		{ "statusBar", QColor("#000000") },
		{ "statusBarText", QColor("#8a8a8a") },
		{ "tabActive", QColor("#151515") },
		{ "tabInactive", QColor("#000000") },
		{ "scrollbar", QColor(255, 255, 255, 26) },
		{ "scrollbarHover", QColor(255, 255, 255, 64) },
		{ "icon", QColor("#9a9a9a") },
		{ "iconActive", QColor("#ffffff") },

		{ "editorBackground", QColor("#000000") },
		{ "editorText", QColor("#d4d4d4") },
		{ "editorLineHighlight", QColor("#0d0d0d") },
		{ "editorLineNumber", QColor("#3a3a3a") },
		{ "editorLineNumberActive", QColor("#bdbdbd") },
		{ "editorCursor", QColor("#f2f2f2") },
		{ "editorSelection", QColor(255, 255, 255, 38) },
		{ "editorBracketMatch", QColor(255, 255, 255, 30) },
		{ "editorFindMatch", QColor(214, 196, 150, 70) },

		{ "syntaxKeyword", QColor("#aeb6c1") },
		{ "syntaxType", QColor("#c8c0ae") },
		{ "syntaxFunction", QColor("#e6e6e6") },
		{ "syntaxString", QColor("#a4b29b") },
		{ "syntaxNumber", QColor("#c3a88a") },
		{ "syntaxComment", QColor("#5c5c5c") },
		{ "syntaxPreprocessor", QColor("#999999") },
		{ "syntaxOperator", QColor("#8c8c8c") },
		{ "syntaxConstant", QColor("#c3a88a") },
		{ "syntaxAnnotation", QColor("#999999") },
		{ "syntaxTag", QColor("#aeb6c1") },

		{ "error", QColor("#c96a6a") },
		{ "warning", QColor("#c2a36c") },
		{ "info", QColor("#8e9faf") },
		{ "success", QColor("#8eab8e") },
		{ "gitAdded", QColor("#7f9d7f") },
		{ "gitModified", QColor("#a8946c") },
		{ "gitDeleted", QColor("#ad6b6b") },
		{ "gitUntracked", QColor("#8c9aa6") },
		{ "debugBreakpoint", QColor("#c25b5b") },
		{ "debugCurrentLine", QColor(194, 163, 108, 46) },
	};

	return t;
}

QColor Theme::color(const QString &key) const
{
	const auto it = colors.constFind(key);
	if (it != colors.constEnd()) {
		return *it;
	}
	static const Theme defaults = oledDefaults();
	return defaults.colors.value(key, QColor(Qt::magenta));
}

QColor Theme::panelColor(const QString &key) const
{
	QColor c = color(key);
	c.setAlphaF(c.alphaF() * panelOpacity);
	return c;
}

QJsonObject Theme::toJson() const
{
	QJsonObject o;
	o["$schema"] = "ryte-theme/1";
	o["id"] = id;
	o["name"] = name;
	o["author"] = author;
	o["dark"] = dark;

	QJsonObject c;
	for (auto it = colors.constBegin(); it != colors.constEnd(); ++it) {
		c[it.key()] = colorToString(it.value());
	}
	o["colors"] = c;

	o["shape"] = QJsonObject {
		{ "radiusSmall", radiusSmall },
		{ "radiusMedium", radiusMedium },
		{ "radiusLarge", radiusLarge },
		{ "borderWidth", borderWidth },
		{ "panelGap", panelGap },
	};
	o["transparency"] = QJsonObject {
		{ "window", windowOpacity },
		{ "panels", panelOpacity },
	};
	o["background"] = QJsonObject {
		{ "image", backgroundImage },
		{ "opacity", backgroundOpacity },
		{ "mode", backgroundMode },
	};
	QJsonObject icons;
	for (auto it = iconOverrides.constBegin(); it != iconOverrides.constEnd(); ++it) {
		icons[it.key()] = it.value();
	}
	o["icons"] = QJsonObject { { "size", iconSize }, { "overrides", icons } };
	QJsonObject languages;
	for (auto it = languageColors.constBegin(); it != languageColors.constEnd(); ++it) {
		QJsonObject colorsOfLanguage;
		for (auto c = it.value().constBegin(); c != it.value().constEnd(); ++c) {
			colorsOfLanguage[c.key()] = c.value().name(c.value().alpha() < 255 ? QColor::HexArgb : QColor::HexRgb);
		}
		if (!colorsOfLanguage.isEmpty()) {
			languages[it.key()] = colorsOfLanguage;
		}
	}
	o["languageSyntax"] = languages;
	o["fonts"] = QJsonObject {
		{ "ui", uiFontFamily },
		{ "uiSize", uiFontSize },
		{ "editor", editorFontFamily },
		{ "editorSize", editorFontSize },
	};
	o["motion"] = QJsonObject {
		{ "enabled", animations },
		{ "durationMs", animationMs },
		{ "easing", easing },
		{ "smoothCaret", smoothCaret },
		{ "caretFade", caretFade },
		{ "smoothScroll", smoothScroll },
	};
	return o;
}

Theme Theme::fromJson(const QJsonObject &o, const Theme &base)
{
	Theme t = base;
	t.builtIn = false;
	t.id = o.value("id").toString(base.id);
	t.name = o.value("name").toString(base.name);
	t.author = o.value("author").toString(base.author);
	t.dark = o.value("dark").toBool(base.dark);

	const QJsonObject c = o.value("colors").toObject();
	for (auto it = c.constBegin(); it != c.constEnd(); ++it) {
		const QColor col = colorFromString(it.value().toString());
		if (col.isValid()) {
			t.colors[it.key()] = col;
		}
	}

	const QJsonObject shape = o.value("shape").toObject();
	t.radiusSmall = shape.value("radiusSmall").toInt(base.radiusSmall);
	t.radiusMedium = shape.value("radiusMedium").toInt(base.radiusMedium);
	t.radiusLarge = shape.value("radiusLarge").toInt(base.radiusLarge);
	t.borderWidth = shape.value("borderWidth").toInt(base.borderWidth);
	t.panelGap = shape.value("panelGap").toInt(base.panelGap);

	const QJsonObject tr = o.value("transparency").toObject();
	t.windowOpacity = qBound(0.2, tr.value("window").toDouble(base.windowOpacity), 1.0);
	t.panelOpacity = qBound(0.0, tr.value("panels").toDouble(base.panelOpacity), 1.0);

	const QJsonObject bg = o.value("background").toObject();
	t.backgroundImage = bg.value("image").toString(base.backgroundImage);
	t.backgroundOpacity = qBound(0.0, bg.value("opacity").toDouble(base.backgroundOpacity), 1.0);
	t.backgroundMode = bg.value("mode").toString(base.backgroundMode);

	const QJsonObject icons = o.value("icons").toObject();
	t.iconSize = icons.value("size").toInt(base.iconSize);
	const QJsonObject overrides = icons.value("overrides").toObject();
	for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
		t.iconOverrides[it.key()] = it.value().toString();
	}

	const QJsonObject languages = o.value("languageSyntax").toObject();
	for (auto it = languages.constBegin(); it != languages.constEnd(); ++it) {
		const QJsonObject colorsOfLanguage = it.value().toObject();
		for (auto c = colorsOfLanguage.constBegin(); c != colorsOfLanguage.constEnd(); ++c) {
			const QColor color(c.value().toString());
			if (color.isValid() && c.key().startsWith(QLatin1String("syntax"))) {
				t.languageColors[it.key()][c.key()] = color;
			}
		}
	}

	const QJsonObject fonts = o.value("fonts").toObject();
	t.uiFontFamily = fonts.value("ui").toString(base.uiFontFamily);
	t.uiFontSize = fonts.value("uiSize").toInt(base.uiFontSize);
	t.editorFontFamily = fonts.value("editor").toString(base.editorFontFamily);
	t.editorFontSize = fonts.value("editorSize").toInt(base.editorFontSize);

	const QJsonObject motion = o.value("motion").toObject();
	t.animations = motion.value("enabled").toBool(base.animations);
	t.animationMs = motion.value("durationMs").toInt(base.animationMs);
	t.easing = motion.value("easing").toString(base.easing);
	t.smoothCaret = motion.value("smoothCaret").toBool(base.smoothCaret);
	t.caretFade = motion.value("caretFade").toBool(base.caretFade);
	t.smoothScroll = motion.value("smoothScroll").toBool(base.smoothScroll);
	return t;
}

QColor Theme::syntaxColor(const QString &key, const QString &languageId) const
{
	const auto language = languageColors.constFind(languageId);
	if (language != languageColors.constEnd()) {
		const auto c = language->constFind(key);
		if (c != language->constEnd()) {
			return c.value();
		}
	}
	return color(key);
}
