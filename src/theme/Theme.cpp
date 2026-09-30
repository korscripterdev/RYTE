#include "theme/Theme.h"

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
		{ "background", "Window background", "Workbench" },
		{ "surface", "Panels", "Workbench" },
		{ "surfaceAlt", "Inputs & wells", "Workbench" },
		{ "elevated", "Popups & menus", "Workbench" },
		{ "border", "Borders", "Workbench" },
		{ "hover", "Hover", "Workbench" },
		{ "text", "Text", "Workbench" },
		{ "textMuted", "Muted text", "Workbench" },
		{ "accent", "Accent", "Workbench" },
		{ "accentText", "Text on accent", "Workbench" },
		{ "selection", "Selection", "Workbench" },
		{ "activityBar", "Activity bar", "Workbench" },
		{ "statusBar", "Status bar", "Workbench" },
		{ "statusBarText", "Status bar text", "Workbench" },
		{ "tabActive", "Active tab", "Workbench" },
		{ "tabInactive", "Inactive tab", "Workbench" },
		{ "scrollbar", "Scrollbar", "Workbench" },
		{ "scrollbarHover", "Scrollbar (hover)", "Workbench" },
		{ "icon", "Icons", "Workbench" },
		{ "iconActive", "Icons (active)", "Workbench" },

		{ "editorBackground", "Editor background", "Editor" },
		{ "editorText", "Editor text", "Editor" },
		{ "editorLineHighlight", "Current line", "Editor" },
		{ "editorLineNumber", "Line numbers", "Editor" },
		{ "editorLineNumberActive", "Active line number", "Editor" },
		{ "editorCursor", "Cursor", "Editor" },
		{ "editorSelection", "Selection", "Editor" },
		{ "editorBracketMatch", "Bracket match", "Editor" },
		{ "editorFindMatch", "Find match", "Editor" },

		{ "syntaxKeyword", "Keywords", "Syntax" },
		{ "syntaxType", "Types", "Syntax" },
		{ "syntaxFunction", "Functions", "Syntax" },
		{ "syntaxString", "Strings", "Syntax" },
		{ "syntaxNumber", "Numbers", "Syntax" },
		{ "syntaxComment", "Comments", "Syntax" },
		{ "syntaxPreprocessor", "Preprocessor", "Syntax" },
		{ "syntaxOperator", "Operators", "Syntax" },
		{ "syntaxConstant", "Constants", "Syntax" },
		{ "syntaxAnnotation", "Annotations", "Syntax" },
		{ "syntaxTag", "Tags / keys", "Syntax" },

		{ "error", "Error", "Status" },
		{ "warning", "Warning", "Status" },
		{ "info", "Info", "Status" },
		{ "success", "Success", "Status" },
		{ "gitAdded", "Git added", "Status" },
		{ "gitModified", "Git modified", "Status" },
		{ "gitDeleted", "Git deleted", "Status" },
		{ "gitUntracked", "Git untracked", "Status" },
	};
	return keys;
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
	t.colors = {
		{ "background", QColor("#000000") },
		{ "surface", QColor("#07070a") },
		{ "surfaceAlt", QColor("#0e0e13") },
		{ "elevated", QColor("#121218") },
		{ "border", QColor("#1b1b24") },
		{ "hover", QColor("#17171f") },
		{ "text", QColor("#e7e7ee") },
		{ "textMuted", QColor("#80808f") },
		{ "accent", QColor("#8b7bff") },
		{ "accentText", QColor("#ffffff") },
		{ "selection", QColor(139, 123, 255, 70) },
		{ "activityBar", QColor("#000000") },
		{ "statusBar", QColor("#000000") },
		{ "statusBarText", QColor("#9a9aab") },
		{ "tabActive", QColor("#101016") },
		{ "tabInactive", QColor("#000000") },
		{ "scrollbar", QColor(255, 255, 255, 28) },
		{ "scrollbarHover", QColor(255, 255, 255, 70) },
		{ "icon", QColor("#8e8ea0") },
		{ "iconActive", QColor("#ffffff") },

		{ "editorBackground", QColor("#000000") },
		{ "editorText", QColor("#dcdce6") },
		{ "editorLineHighlight", QColor("#0c0c12") },
		{ "editorLineNumber", QColor("#34343f") },
		{ "editorLineNumberActive", QColor("#c9c9d6") },
		{ "editorCursor", QColor("#a799ff") },
		{ "editorSelection", QColor(139, 123, 255, 72) },
		{ "editorBracketMatch", QColor(139, 123, 255, 60) },
		{ "editorFindMatch", QColor(255, 196, 84, 80) },

		{ "syntaxKeyword", QColor("#c792ea") },
		{ "syntaxType", QColor("#6fdcff") },
		{ "syntaxFunction", QColor("#82aaff") },
		{ "syntaxString", QColor("#b5e890") },
		{ "syntaxNumber", QColor("#ff9e6d") },
		{ "syntaxComment", QColor("#4f5566") },
		{ "syntaxPreprocessor", QColor("#ff7ac6") },
		{ "syntaxOperator", QColor("#89ddff") },
		{ "syntaxConstant", QColor("#ffcb6b") },
		{ "syntaxAnnotation", QColor("#ffcb6b") },
		{ "syntaxTag", QColor("#f07178") },

		{ "error", QColor("#ff5c7a") },
		{ "warning", QColor("#ffb454") },
		{ "info", QColor("#5cc8ff") },
		{ "success", QColor("#5cf2a0") },
		{ "gitAdded", QColor("#5cf2a0") },
		{ "gitModified", QColor("#ffcb6b") },
		{ "gitDeleted", QColor("#ff5c7a") },
		{ "gitUntracked", QColor("#7fdbff") },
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
