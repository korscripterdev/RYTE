#pragma once

#include "editor/Languages.h"

#include "syntaxhighlighter.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QTextCharFormat>
#include <QPair>

// Highlights a document with the KSyntaxHighlighting definition that matches the
// language, colored from the active RYTE theme.
class CodeHighlighter : public KSyntaxHighlighting::SyntaxHighlighter
{
	Q_OBJECT

public:
	CodeHighlighter(QTextDocument *document, const LanguageDef &language);

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }
	void reloadTheme();

	// Theme built from the RYTE theme's syntax colors (cached until the theme changes).
	static KSyntaxHighlighting::Theme currentTheme();

	// Bracket pair colorization: (), [] and {} colored by nesting depth.
	void setBracketPairColors(bool enabled);

	// Semantic highlighting from the language server, drawn over the syntax colors.
	struct SemanticSpan {
		int start;
		int length;
		QTextCharFormat format;
	};
	void setSemanticSpans(const QHash<int, QList<SemanticSpan>> &byLine);
	// Inlay hints: room (in pixels) made before character `position` of a line by
	// widening the previous character; CodeEditor paints the hint into the gap.
	struct InlayGap {
		int position;
		qreal width;
	};
	void setInlayGaps(const QHash<int, QList<InlayGap>> &byLine);
	const QHash<int, QList<InlayGap>> &inlayGaps() const { return m_gaps; }
	// After an edit on `line` that added (or removed, negative) lines: drop that
	// line's semantic data and move the rest so it stays on its text until the server answers.
	void adjustForEdit(int line, int lineDelta);

protected:
	void highlightBlock(const QString &text) override;
	void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override;

private:
	const LanguageDef *m_lang;
	bool m_bracketColors = true;
	QList<QPair<int, int>> m_nonCode; // comment and string ranges of the current line
	QHash<int, QList<SemanticSpan>> m_semantic;
	QHash<int, QList<InlayGap>> m_gaps;
	void rehighlightLines(const QSet<int> &lines);
};
