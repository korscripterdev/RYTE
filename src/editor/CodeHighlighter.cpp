#include "editor/CodeHighlighter.h"

#include "editor/CssColor.h"

#include <QTextBlock>
#include <QTextDocument>

#include "theme/ThemeManager.h"

#include "definition.h"
#include "repository.h"
#include "format.h"
#include "theme.h"

#include <QJsonDocument>
#include <QElapsedTimer>
#include <QJsonObject>

#include <algorithm>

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

// The theme with one language's own syntax colors in place of the general ones.
static Theme themeForLanguage(const QString &languageId)
{
	Theme t = RYTE_THEME.theme();
	const auto language = t.languageColors.constFind(languageId);
	if (language != t.languageColors.constEnd()) {
		for (auto c = language->constBegin(); c != language->constEnd(); ++c) {
			t.colors[c.key()] = c.value();
		}
	}
	return t;
}

KSyntaxHighlighting::Theme CodeHighlighter::currentTheme(const QString &languageId)
{
	static QHash<QByteArray, KSyntaxHighlighting::Theme> cache;
	const QByteArray json = themeJson(themeForLanguage(languageId));
	auto it = cache.find(json);
	if (it == cache.end()) {
		if (cache.size() > 64) {
			cache.clear(); // old themes after many edits in Theme Studio
		}
		it = cache.insert(json, KSyntaxHighlighting::Theme::fromJsonData(json));
	}
	return it.value();
}

QByteArray CodeHighlighter::themeKey(const QString &languageId)
{
	// Everything highlightBlock reads from the theme: the syntax colors plus the bracket colors.
	const Theme t = themeForLanguage(languageId);
	return themeJson(t) + (t.dark ? "d" : "l") + t.color("error").name(QColor::HexArgb).toLatin1();
}

CodeHighlighter::CodeHighlighter(QTextDocument *document, const LanguageDef &language)
	: KSyntaxHighlighting::SyntaxHighlighter(document)
	, m_lang(&language)
{
	m_recolorTimer.setInterval(0);
	connect(&m_recolorTimer, &QTimer::timeout, this, &CodeHighlighter::recolorSlice);
	m_colorTimer.setInterval(0);
	connect(&m_colorTimer, &QTimer::timeout, this, &CodeHighlighter::colorSlice);
	m_themeKey = themeKey(language.id);
	setTheme(currentTheme(language.id));
	setLanguage(language);
}

void CodeHighlighter::setLanguage(const LanguageDef &language)
{
	m_lang = &language;
	m_themeKey = themeKey(language.id);
	setTheme(currentTheme(language.id));
	m_textMate = language.definitionName.isEmpty() && !language.textMateScope.isEmpty()
		? TextMate::Registry::instance().grammar(language.textMateScope)
		: nullptr;
	m_tmStates = { TextMate::Stack() };
	m_tmIndex = { { TextMate::stackKey(TextMate::Stack()), 0 } };
	setDefinition(Languages::repository().definitionForName(language.definitionName));
	rehighlight();
}

namespace {

using Style = KSyntaxHighlighting::Theme::TextStyle;

// TextMate scope → the KSyntaxHighlighting style whose theme color it gets. The innermost scope
// that has an entry wins; an entry matches the scope itself and everything below it.
Style styleForScopes(const QStringList &scopes)
{
	static const QList<QPair<QString, Style>> table = {
		{ QStringLiteral("invalid"), Style::Error },
		{ QStringLiteral("comment.block.documentation"), Style::Documentation },
		{ QStringLiteral("punctuation.definition.comment"), Style::Comment },
		{ QStringLiteral("comment"), Style::Comment },
		{ QStringLiteral("string.regexp"), Style::SpecialString },
		{ QStringLiteral("constant.character.escape"), Style::SpecialChar },
		{ QStringLiteral("punctuation.definition.string"), Style::String },
		{ QStringLiteral("string"), Style::String },
		{ QStringLiteral("constant.numeric"), Style::DecVal },
		{ QStringLiteral("constant.language"), Style::Constant },
		{ QStringLiteral("constant.character"), Style::Char },
		{ QStringLiteral("constant"), Style::Constant },
		{ QStringLiteral("keyword.control.import"), Style::Import },
		{ QStringLiteral("keyword.control.directive"), Style::Preprocessor },
		{ QStringLiteral("meta.preprocessor"), Style::Preprocessor },
		{ QStringLiteral("keyword.control"), Style::ControlFlow },
		{ QStringLiteral("keyword.operator"), Style::Operator },
		{ QStringLiteral("keyword"), Style::Keyword },
		{ QStringLiteral("storage.type.annotation"), Style::Annotation },
		{ QStringLiteral("meta.annotation"), Style::Annotation },
		{ QStringLiteral("storage.type"), Style::DataType },
		{ QStringLiteral("storage"), Style::Keyword },
		{ QStringLiteral("entity.name.function"), Style::Function },
		{ QStringLiteral("support.function"), Style::BuiltIn },
		{ QStringLiteral("entity.name.type"), Style::DataType },
		{ QStringLiteral("entity.name.class"), Style::DataType },
		{ QStringLiteral("entity.other.inherited-class"), Style::DataType },
		{ QStringLiteral("support.type"), Style::DataType },
		{ QStringLiteral("support.class"), Style::DataType },
		{ QStringLiteral("entity.name.tag"), Style::Keyword },
		{ QStringLiteral("entity.other.attribute-name"), Style::Attribute },
		{ QStringLiteral("entity.name.section"), Style::Keyword },
		{ QStringLiteral("markup.heading"), Style::Keyword },
		{ QStringLiteral("markup.inline.raw"), Style::VerbatimString },
		{ QStringLiteral("markup.fenced_code"), Style::VerbatimString },
		{ QStringLiteral("markup.underline.link"), Style::Others },
		{ QStringLiteral("variable.language"), Style::Keyword },
		{ QStringLiteral("variable.other.constant"), Style::Constant },
		{ QStringLiteral("variable.parameter"), Style::Variable },
		{ QStringLiteral("variable"), Style::Variable },
		{ QStringLiteral("support.constant"), Style::Constant },
		{ QStringLiteral("support.variable"), Style::Variable },
	};
	for (auto scope = scopes.crbegin(); scope != scopes.crend(); ++scope) {
		for (const auto &entry : table) {
			if (scope->startsWith(entry.first) && (scope->size() == entry.first.size() || scope->at(entry.first.size()) == QLatin1Char('.'))) {
				return entry.second;
			}
		}
	}
	return Style::Normal;
}

} // namespace

QTextCharFormat CodeHighlighter::textMateFormat(const QStringList &scopes)
{
	const Style style = styleForScopes(scopes);
	bool bold = false;
	bool italic = false;
	for (const QString &s : scopes) {
		bold |= s.startsWith(QLatin1String("markup.bold"));
		italic |= s.startsWith(QLatin1String("markup.italic"));
	}
	const int key = int(style) | (bold ? 0x1000 : 0) | (italic ? 0x2000 : 0);
	auto it = m_tmFormats.find(key);
	if (it == m_tmFormats.end()) {
		const KSyntaxHighlighting::Theme theme = currentTheme(m_lang->id);
		QTextCharFormat f;
		if (style != Style::Normal) {
			if (const QRgb color = theme.textColor(style)) {
				f.setForeground(QColor::fromRgba(color));
			}
			if (theme.isBold(style)) {
				f.setFontWeight(QFont::Bold);
			}
			if (theme.isItalic(style)) {
				f.setFontItalic(true);
			}
		}
		if (bold) {
			f.setFontWeight(QFont::Bold);
		}
		if (italic) {
			f.setFontItalic(true);
		}
		it = m_tmFormats.insert(key, f);
	}
	return it.value();
}

int CodeHighlighter::highlightTextMate(const QString &text, int stateIn)
{
	TextMate::Stack stack = m_tmStates.value(stateIn);
	for (const TextMate::Token &t : m_textMate->tokenizeLine(text, stack)) {
		const QTextCharFormat f = textMateFormat(t.scopes);
		if (!f.properties().isEmpty()) {
			setFormat(t.start, t.length, f);
		}
		for (const QString &s : t.scopes) {
			if (s.startsWith(QLatin1String("comment")) || s.startsWith(QLatin1String("string"))) {
				m_nonCode << qMakePair(t.start, t.start + t.length); // for bracket colors
				break;
			}
		}
	}
	const QString key = TextMate::stackKey(stack);
	int index = m_tmIndex.value(key, -1);
	if (index < 0) {
		if (m_tmStates.size() >= (1 << 20)) {
			return 0; // absurdly many distinct states: start the next line fresh
		}
		index = int(m_tmStates.size());
		m_tmStates << stack;
		m_tmIndex.insert(key, index);
	}
	return index;
}

void CodeHighlighter::reloadTheme(int firstLine, int lastLine)
{
	const QByteArray key = themeKey(m_lang->id);
	if (key == m_themeKey) {
		return;
	}
	m_themeKey = key;
	m_tmFormats.clear();
	setTheme(currentTheme());
	// Only colors change, so every line keeps its parse state and can be redone on its own:
	// a full rehighlight() of every open file is what made theme changes freeze the app.
	QTextBlock block = document()->findBlockByNumber(qMax(0, firstLine));
	for (int line = firstLine; block.isValid() && line <= lastLine; ++line, block = block.next()) {
		rehighlightBlock(block);
	}
	m_recolorNext = 0;
	m_recolorTimer.start();
}

void CodeHighlighter::recolorSlice()
{
	QElapsedTimer budget;
	budget.start();
	QTextBlock block = document()->findBlockByNumber(m_recolorNext);
	while (block.isValid() && budget.elapsed() < 8) {
		for (int i = 0; i < 32 && block.isValid(); ++i, block = block.next()) {
			rehighlightBlock(block);
		}
	}
	m_recolorNext = block.isValid() ? block.blockNumber() : -1;
	if (m_recolorNext < 0) {
		m_recolorTimer.stop();
	}
}

namespace {

// The block state of a line still waiting to be colored. Real states are -1 and up, so the
// first colored line always differs from it and QSyntaxHighlighter carries on to the next line,
// stopping at the first line that is still waiting.
constexpr int kWaiting = -2;
constexpr int kFirstLines = 3000;

} // namespace

void CodeHighlighter::colorProgressively()
{
	m_colorLimit = kFirstLines;
	m_colorTimer.start();
}

void CodeHighlighter::colorSlice()
{
	const QTextBlock first = document()->findBlockByNumber(m_colorLimit + 1);
	if (!first.isValid()) {
		m_colorLimit = INT_MAX;
		m_colorTimer.stop();
		return;
	}
	// About 8 ms of work per slice keeps typing and scrolling smooth meanwhile.
	QElapsedTimer budget;
	budget.start();
	QTextBlock block = first;
	while (block.isValid() && budget.elapsed() < 8) {
		const int from = block.blockNumber();
		m_colorLimit = from + 499;
		rehighlightBlock(block); // carries on through the waiting lines up to the limit
		block = document()->findBlockByNumber(m_colorLimit + 1);
	}
	if (!block.isValid()) {
		m_colorLimit = INT_MAX;
		m_colorTimer.stop();
	}
}

void CodeHighlighter::setBracketPairColors(bool enabled)
{
	if (m_bracketColors != enabled) {
		m_bracketColors = enabled;
		rehighlight();
	}
}

void CodeHighlighter::setColorSwatches(bool enabled, qreal width)
{
	if (m_swatches != enabled || !qFuzzyCompare(m_swatchWidth + 1, width + 1)) {
		m_swatches = enabled;
		m_swatchWidth = width;
		rehighlight();
	}
}

void CodeHighlighter::setMaxLineLength(int length)
{
	if (m_maxLineLength != length) {
		m_maxLineLength = length;
		rehighlight();
	}
}

void CodeHighlighter::applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format)
{
	using Style = KSyntaxHighlighting::Theme::TextStyle;
	switch (format.textStyle()) {
	case Style::Comment:
	case Style::Documentation:
	case Style::CommentVar:
	case Style::String:
	case Style::VerbatimString:
	case Style::SpecialString:
	case Style::Char:
	case Style::SpecialChar:
	case Style::Alert:
		m_nonCode << qMakePair(offset, offset + length);
		break;
	default:
		break;
	}
	SyntaxHighlighter::applyFormat(offset, length, format);
}

void CodeHighlighter::highlightBlock(const QString &text)
{
	m_nonCode.clear();
	if (m_colorLimit != INT_MAX && currentBlock().blockNumber() > m_colorLimit) {
		setCurrentBlockState(kWaiting);
		return;
	}
	if (m_maxLineLength > 0 && text.size() > m_maxLineLength) {
		// Too long to color (minified code): plain text, and the next line starts fresh.
		setCurrentBlockState(-1);
		return;
	}
	const int previous = previousBlockState();
	int textMateOut = 0;
	int depthIn = qMax(0, previous);
	if (m_textMate) {
		depthIn = previous >= 0 ? (previous & 1023) : 0;
		textMateOut = highlightTextMate(text, previous >= 0 ? (previous >> 10) : 0);
	} else {
		SyntaxHighlighter::highlightBlock(text);
	}
	const auto blockState = [&](int depth) { return m_textMate ? (textMateOut << 10) | qMin(depth, 1023) : depth; };
	const int line = currentBlock().blockNumber();
	// Semantic tokens and inlay hint gaps go on top of the syntax colors.
	const auto applyOverlays = [&] {
		for (const SemanticSpan &span : m_semantic.value(line)) {
			if (span.start < 0 || span.start >= text.size()) {
				continue;
			}
			const int length = qMin(span.length, int(text.size()) - span.start);
			for (int i = span.start; i < span.start + length; ++i) {
				QTextCharFormat f = format(i);
				f.merge(span.format);
				setFormat(i, 1, f);
			}
		}
		for (const InlayGap &gap : m_gaps.value(line)) {
			const int at = qMin(gap.position, int(text.size())) - 1;
			if (at < 0) {
				continue;
			}
			QTextCharFormat f = format(at);
			f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
			f.setFontLetterSpacing(document()->defaultFont().letterSpacing() + gap.width);
			setFormat(at, 1, f);
		}
		// Room for a color swatch before each color code (CodeEditor paints it).
		// Plain substring checks: building a QRegularExpression here compiled one per line.
		if (m_swatches && text.size() < 2000
			&& (text.contains(QLatin1Char('#')) || text.contains(QLatin1String("rgb")) || text.contains(QLatin1String("hsl")))) {
			auto it = CssColor::pattern().globalMatch(text);
			while (it.hasNext()) {
				const QRegularExpressionMatch m = it.next();
				const int at = int(m.capturedStart()) - 1;
				if (at < 0 || !CssColor::parse(m.captured()).isValid()) {
					continue;
				}
				QTextCharFormat f = format(at);
				const qreal current = f.fontLetterSpacingType() == QFont::AbsoluteSpacing ? f.fontLetterSpacing() : document()->defaultFont().letterSpacing();
				f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
				f.setFontLetterSpacing(current + m_swatchWidth);
				setFormat(at, 1, f);
			}
		}
	};
	if (!m_bracketColors) {
		setCurrentBlockState(m_textMate ? blockState(0) : -1);
		applyOverlays();
		return;
	}
	// The nesting depth carries over from the previous line through the block state.
	int depth = depthIn;
	const bool dark = RYTE_THEME.theme().dark;
	static const QColor darkColors[] = { QColor("#ffd700"), QColor("#da70d6"), QColor("#179fff") };
	static const QColor lightColors[] = { QColor("#0431fa"), QColor("#319331"), QColor("#7b3814") };
	const QColor *colors = dark ? darkColors : lightColors;
	const QColor unmatched = RYTE_THEME.theme().color("error");
	// Walk the comment / string ranges alongside the text instead of searching them for each
	// bracket: a minified file has one line with hundreds of thousands of both.
	std::sort(m_nonCode.begin(), m_nonCode.end());
	qsizetype range = 0;
	for (int i = 0; i < text.size(); ++i) {
		const QChar ch = text[i];
		const bool open = ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{');
		const bool close = ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}');
		if (!open && !close) {
			continue;
		}
		while (range < m_nonCode.size() && m_nonCode.at(range).second <= i) {
			++range;
		}
		if (range < m_nonCode.size() && i >= m_nonCode.at(range).first) {
			continue;
		}
		QTextCharFormat f = format(i);
		if (open) {
			f.setForeground(colors[depth % 3]);
			++depth;
		} else if (depth == 0) {
			f.setForeground(unmatched); // a closing bracket without an opening one
		} else {
			--depth;
			f.setForeground(colors[depth % 3]);
		}
		setFormat(i, 1, f);
	}
	setCurrentBlockState(blockState(depth));
	applyOverlays();
}

void CodeHighlighter::rehighlightLines(const QSet<int> &lines)
{
	for (int line : lines) {
		const QTextBlock block = document()->findBlockByNumber(line);
		if (block.isValid()) {
			rehighlightBlock(block);
		}
	}
}

void CodeHighlighter::setSemanticSpans(const QHash<int, QList<SemanticSpan>> &byLine)
{
	QSet<int> changed;
	for (auto it = m_semantic.constBegin(); it != m_semantic.constEnd(); ++it) {
		changed.insert(it.key());
	}
	for (auto it = byLine.constBegin(); it != byLine.constEnd(); ++it) {
		changed.insert(it.key());
	}
	// Lines whose spans are identical need no work.
	for (auto it = changed.begin(); it != changed.end();) {
		const QList<SemanticSpan> a = m_semantic.value(*it);
		const QList<SemanticSpan> b = byLine.value(*it);
		bool same = a.size() == b.size();
		for (int i = 0; same && i < a.size(); ++i) {
			same = a.at(i).start == b.at(i).start && a.at(i).length == b.at(i).length && a.at(i).format == b.at(i).format;
		}
		it = same ? changed.erase(it) : std::next(it);
	}
	m_semantic = byLine;
	rehighlightLines(changed);
}

void CodeHighlighter::setInlayGaps(const QHash<int, QList<InlayGap>> &byLine)
{
	QSet<int> changed;
	for (auto it = m_gaps.constBegin(); it != m_gaps.constEnd(); ++it) {
		changed.insert(it.key());
	}
	for (auto it = byLine.constBegin(); it != byLine.constEnd(); ++it) {
		changed.insert(it.key());
	}
	for (auto it = changed.begin(); it != changed.end();) {
		const QList<InlayGap> a = m_gaps.value(*it);
		const QList<InlayGap> b = byLine.value(*it);
		bool same = a.size() == b.size();
		for (int i = 0; same && i < a.size(); ++i) {
			same = a.at(i).position == b.at(i).position && qFuzzyCompare(a.at(i).width, b.at(i).width);
		}
		it = same ? changed.erase(it) : std::next(it);
	}
	m_gaps = byLine;
	rehighlightLines(changed);
}

void CodeHighlighter::adjustForEdit(int line, int lineDelta)
{
	auto shift = [line, lineDelta](auto &map) {
		std::remove_reference_t<decltype(map)> moved;
		for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
			if (it.key() < line) {
				moved.insert(it.key(), it.value());
			} else if (it.key() > line) {
				moved.insert(it.key() + lineDelta, it.value());
			}
		}
		map = moved;
	};
	const bool hadGaps = m_gaps.contains(line);
	shift(m_semantic);
	shift(m_gaps);
	// The edited line no longer has a gap; lay it out again.
	if (hadGaps && lineDelta == 0) {
		const QTextBlock block = document()->findBlockByNumber(line);
		if (block.isValid()) {
			QMetaObject::invokeMethod(this, [this, line] { rehighlightLines({ line }); }, Qt::QueuedConnection);
		}
	}
}
