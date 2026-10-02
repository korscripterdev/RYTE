#include "theme/VsCodeTheme.h"

#include "core/Workspace.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace VsCodeTheme {
namespace {

QJsonObject readJson(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	return QJsonDocument::fromJson(Workspace::stripJsonComments(f.readAll())).object();
}

// A theme with its "include" chain resolved (included values first, ours win).
void collect(const QString &path, QJsonObject *colors, QJsonArray *tokenColors, QString *type, int depth)
{
	if (depth > 8) {
		return;
	}
	const QJsonObject o = readJson(path);
	const QString include = o.value(QStringLiteral("include")).toString();
	if (!include.isEmpty()) {
		collect(QFileInfo(path).dir().filePath(include), colors, tokenColors, type, depth + 1);
	}
	if (o.contains(QStringLiteral("type"))) {
		*type = o.value(QStringLiteral("type")).toString();
	}
	const QJsonObject c = o.value(QStringLiteral("colors")).toObject();
	for (auto it = c.constBegin(); it != c.constEnd(); ++it) {
		colors->insert(it.key(), it.value());
	}
	const QJsonValue tc = o.value(QStringLiteral("tokenColors"));
	if (tc.isArray()) {
		for (const QJsonValue &v : tc.toArray()) {
			tokenColors->append(v);
		}
	} else if (tc.isString()) {
		const QJsonObject other = readJson(QFileInfo(path).dir().filePath(tc.toString()));
		for (const QJsonValue &v : other.value(QStringLiteral("tokenColors")).toArray()) {
			tokenColors->append(v);
		}
	}
	// Semantic token colors cover the same roles in many themes.
	const QJsonObject semantic = o.value(QStringLiteral("semanticTokenColors")).toObject();
	for (auto it = semantic.constBegin(); it != semantic.constEnd(); ++it) {
		const QJsonValue v = it.value();
		const QString fg = v.isString() ? v.toString() : v.toObject().value(QStringLiteral("foreground")).toString();
		if (!fg.isEmpty()) {
			tokenColors->append(QJsonObject { { "scope", QStringLiteral("semantic.") + it.key() }, { "settings", QJsonObject { { "foreground", fg } } } });
		}
	}
}

QStringList scopesOf(const QJsonObject &rule)
{
	const QJsonValue s = rule.value(QStringLiteral("scope"));
	QStringList out;
	if (s.isArray()) {
		for (const QJsonValue &v : s.toArray()) {
			out << v.toString().trimmed();
		}
	} else {
		for (const QString &part : s.toString().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			out << part.trimmed();
		}
	}
	return out;
}

// The foreground of the rule that best matches one of the scopes (in order of preference):
// the same scope, then the most specific parent ("keyword" for "keyword.control"),
// then a child ("keyword.control" for "keyword").
QString tokenColor(const QJsonArray &rules, const QStringList &targets)
{
	for (const QString &target : targets) {
		QString best;
		int bestRank = -1;
		for (const QJsonValue &v : rules) {
			const QJsonObject rule = v.toObject();
			const QString fg = rule.value(QStringLiteral("settings")).toObject().value(QStringLiteral("foreground")).toString();
			if (fg.isEmpty()) {
				continue;
			}
			for (QString scope : scopesOf(rule)) {
				// "source.js keyword" style selectors: the last part decides.
				scope = scope.section(QLatin1Char(' '), -1);
				int rank = -1;
				if (scope == target) {
					rank = 1000;
				} else if (target.startsWith(scope + QLatin1Char('.'))) {
					rank = 100 + int(scope.size());
				} else if (scope.startsWith(target + QLatin1Char('.'))) {
					rank = 50 - int(scope.size() - target.size());
				}
				if (rank > bestRank) {
					bestRank = rank;
					best = fg;
				}
			}
		}
		if (bestRank >= 0) {
			return best;
		}
	}
	return QString();
}

} // namespace

bool isVsCodeTheme(const QJsonObject &o)
{
	if (o.contains(QStringLiteral("tokenColors")) || o.contains(QStringLiteral("include")) || o.contains(QStringLiteral("semanticTokenColors"))) {
		return true;
	}
	const QJsonObject c = o.value(QStringLiteral("colors")).toObject();
	for (auto it = c.constBegin(); it != c.constEnd(); ++it) {
		if (it.key().contains(QLatin1Char('.'))) {
			return true;
		}
	}
	return false;
}

QJsonObject toRyteTheme(const QString &path, const QString &id, const QString &name, const QString &uiTheme)
{
	QJsonObject vs;
	QJsonArray tokens;
	QString type;
	collect(path, &vs, &tokens, &type, 0);
	if (type.isEmpty()) {
		type = uiTheme == QLatin1String("vs") || uiTheme == QLatin1String("hc-light") ? QStringLiteral("light") : QStringLiteral("dark");
	}
	const bool dark = !(type == QLatin1String("light") || type == QLatin1String("hc-light") || uiTheme == QLatin1String("vs"));

	const auto pick = [&vs](std::initializer_list<const char *> keys) {
		for (const char *k : keys) {
			const QString v = vs.value(QLatin1String(k)).toString();
			if (!v.isEmpty()) {
				return v;
			}
		}
		return QString();
	};
	QJsonObject colors;
	const auto set = [&colors](const char *key, const QString &value) {
		if (!value.isEmpty()) {
			colors.insert(QLatin1String(key), value);
		}
	};
	set("editorBackground", pick({ "editor.background" }));
	set("background", pick({ "editorGroupHeader.tabsBackground", "sideBar.background", "editor.background" }));
	set("surface", pick({ "sideBar.background", "editor.background" }));
	set("surfaceAlt", pick({ "editorGroupHeader.tabsBackground", "tab.inactiveBackground", "sideBar.background" }));
	set("elevated", pick({ "editorWidget.background", "quickInput.background", "dropdown.background", "menu.background" }));
	set("border", pick({ "panel.border", "sideBar.border", "editorGroup.border", "contrastBorder", "widget.border" }));
	set("hover", pick({ "list.hoverBackground", "toolbar.hoverBackground" }));
	set("text", pick({ "foreground", "editor.foreground", "sideBar.foreground" }));
	set("textMuted", pick({ "descriptionForeground", "disabledForeground", "tab.inactiveForeground" }));
	set("accent", pick({ "focusBorder", "button.background", "activityBarBadge.background", "progressBar.background" }));
	set("accentText", pick({ "button.foreground", "activityBarBadge.foreground" }));
	set("selection", pick({ "list.activeSelectionBackground", "list.inactiveSelectionBackground" }));
	set("activityBar", pick({ "activityBar.background", "sideBar.background" }));
	set("statusBar", pick({ "statusBar.background" }));
	set("statusBarText", pick({ "statusBar.foreground" }));
	set("tabActive", pick({ "tab.activeBackground", "editor.background" }));
	set("tabInactive", pick({ "tab.inactiveBackground" }));
	set("scrollbar", pick({ "scrollbarSlider.background" }));
	set("scrollbarHover", pick({ "scrollbarSlider.hoverBackground" }));
	set("icon", pick({ "icon.foreground", "activityBar.inactiveForeground" }));
	set("iconActive", pick({ "activityBar.foreground", "foreground" }));
	set("editorText", pick({ "editor.foreground", "foreground" }));
	set("editorLineHighlight", pick({ "editor.lineHighlightBackground" }));
	set("editorLineNumber", pick({ "editorLineNumber.foreground" }));
	set("editorLineNumberActive", pick({ "editorLineNumber.activeForeground" }));
	set("editorCursor", pick({ "editorCursor.foreground" }));
	set("editorSelection", pick({ "editor.selectionBackground" }));
	set("editorBracketMatch", pick({ "editorBracketMatch.background" }));
	set("editorFindMatch", pick({ "editor.findMatchHighlightBackground", "editor.findMatchBackground" }));
	set("error", pick({ "editorError.foreground", "errorForeground" }));
	set("warning", pick({ "editorWarning.foreground" }));
	set("info", pick({ "editorInfo.foreground" }));
	set("success", pick({ "testing.iconPassed", "gitDecoration.addedResourceForeground" }));
	set("gitAdded", pick({ "gitDecoration.addedResourceForeground", "editorGutter.addedBackground" }));
	set("gitModified", pick({ "gitDecoration.modifiedResourceForeground", "editorGutter.modifiedBackground" }));
	set("gitDeleted", pick({ "gitDecoration.deletedResourceForeground", "editorGutter.deletedBackground" }));
	set("gitUntracked", pick({ "gitDecoration.untrackedResourceForeground" }));
	set("debugBreakpoint", pick({ "debugIcon.breakpointForeground" }));
	set("debugCurrentLine", pick({ "editor.stackFrameHighlightBackground" }));

	set("syntaxKeyword", tokenColor(tokens, { "keyword.control", "keyword", "storage.modifier", "semantic.keyword" }));
	set("syntaxType", tokenColor(tokens, { "entity.name.type", "support.type", "entity.name.class", "storage.type", "semantic.type", "semantic.class" }));
	set("syntaxFunction", tokenColor(tokens, { "entity.name.function", "support.function", "meta.function-call", "semantic.function" }));
	set("syntaxString", tokenColor(tokens, { "string", "string.quoted" }));
	set("syntaxNumber", tokenColor(tokens, { "constant.numeric", "semantic.number" }));
	set("syntaxComment", tokenColor(tokens, { "comment", "punctuation.definition.comment" }));
	set("syntaxPreprocessor", tokenColor(tokens, { "meta.preprocessor", "keyword.control.directive", "keyword.other.preprocessor" }));
	set("syntaxOperator", tokenColor(tokens, { "keyword.operator" }));
	set("syntaxConstant", tokenColor(tokens, { "constant.language", "variable.other.constant", "constant", "support.constant" }));
	set("syntaxAnnotation", tokenColor(tokens, { "meta.decorator", "entity.name.function.decorator", "storage.type.annotation", "punctuation.decorator" }));
	set("syntaxTag", tokenColor(tokens, { "entity.name.tag" }));

	QJsonObject out;
	out.insert(QStringLiteral("id"), id);
	out.insert(QStringLiteral("name"), name);
	out.insert(QStringLiteral("dark"), dark);
	out.insert(QStringLiteral("colors"), colors);
	return out;
}

}
