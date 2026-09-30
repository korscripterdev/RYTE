#include "editor/CodeHighlighter.h"

#include "theme/ThemeManager.h"

#include "definition.h"
#include "repository.h"
#include "theme.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace {

QString hex(const QColor &c)
{
	return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
}

QJsonObject style(const Theme &t, const char *key, bool bold = false, bool italic = false, bool underline = false)
{
	QJsonObject o { { "text-color", hex(t.color(QString::fromLatin1(key))) } };
	if (bold) {
		o["bold"] = true;
	}
	if (italic) {
		o["italic"] = true;
	}
	if (underline) {
		o["underline"] = true;
	}
	return o;
}

QByteArray themeJson(const Theme &t)
{
	const QJsonObject styles {
		{ "Normal", style(t, "editorText") },
		{ "Keyword", style(t, "syntaxKeyword") },
		{ "ControlFlow", style(t, "syntaxKeyword") },
		{ "Function", style(t, "syntaxFunction") },
		{ "Variable", style(t, "editorText") },
		{ "Operator", style(t, "syntaxOperator") },
		{ "BuiltIn", style(t, "syntaxType") },
		{ "Extension", style(t, "syntaxFunction") },
		{ "Preprocessor", style(t, "syntaxPreprocessor") },
		{ "Attribute", style(t, "syntaxAnnotation") },
		{ "Char", style(t, "syntaxString") },
		{ "SpecialChar", style(t, "syntaxConstant") },
		{ "String", style(t, "syntaxString") },
		{ "VerbatimString", style(t, "syntaxString") },
		{ "SpecialString", style(t, "syntaxString") },
		{ "Import", style(t, "syntaxPreprocessor") },
		{ "DataType", style(t, "syntaxType") },
		{ "DecVal", style(t, "syntaxNumber") },
		{ "BaseN", style(t, "syntaxNumber") },
		{ "Float", style(t, "syntaxNumber") },
		{ "Constant", style(t, "syntaxConstant") },
		{ "Comment", style(t, "syntaxComment", false, true) },
		{ "Documentation", style(t, "syntaxComment", false, true) },
		{ "Annotation", style(t, "syntaxAnnotation") },
		{ "CommentVar", style(t, "syntaxAnnotation", false, true) },
		{ "RegionMarker", style(t, "syntaxComment") },
		{ "Information", style(t, "info") },
		{ "Warning", style(t, "warning") },
		{ "Alert", style(t, "error", true) },
		{ "Others", style(t, "syntaxTag") },
		{ "Error", style(t, "error", false, false, true) },
	};
	const QJsonObject editorColors {
		{ "BackgroundColor", hex(t.color("editorBackground")) },
		{ "CurrentLine", hex(t.color("editorLineHighlight")) },
		{ "LineNumbers", hex(t.color("editorLineNumber")) },
		{ "CurrentLineNumber", hex(t.color("editorLineNumberActive")) },
		{ "TextSelection", hex(t.color("editorSelection")) },
		{ "BracketMatching", hex(t.color("editorBracketMatch")) },
		{ "SearchHighlight", hex(t.color("editorFindMatch")) },
	};
	const QJsonObject root {
		{ "metadata", QJsonObject { { "name", QStringLiteral("RYTE") }, { "revision", 1 } } },
		{ "text-styles", styles },
		{ "editor-colors", editorColors },
	};
	return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

} // namespace

KSyntaxHighlighting::Theme CodeHighlighter::currentTheme()
{
	static QByteArray cachedJson;
	static KSyntaxHighlighting::Theme cached;
	const QByteArray json = themeJson(RYTE_THEME.theme());
	if (json != cachedJson || !cached.isValid()) {
		cachedJson = json;
		cached = KSyntaxHighlighting::Theme::fromJsonData(json);
	}
	return cached;
}

CodeHighlighter::CodeHighlighter(QTextDocument *document, const LanguageDef &language)
	: KSyntaxHighlighting::SyntaxHighlighter(document)
	, m_lang(&language)
{
	setTheme(currentTheme());
	setLanguage(language);
}

void CodeHighlighter::setLanguage(const LanguageDef &language)
{
	m_lang = &language;
	setDefinition(Languages::repository().definitionForName(language.definitionName));
	rehighlight();
}

void CodeHighlighter::reloadTheme()
{
	setTheme(currentTheme());
	rehighlight();
}
