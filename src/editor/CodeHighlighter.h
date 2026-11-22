#pragma once

#include "editor/Languages.h"
#include "editor/TextMate.h"

#include "syntaxhighlighter.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QTextCharFormat>
#include <QPair>
#include <QTimer>

#include <climits>

// Highlights a document with the KSyntaxHighlighting definition that matches the
// language, colored from the active RYTE theme.
class CodeHighlighter : public KSyntaxHighlighting::SyntaxHighlighter
{
	Q_OBJECT

public:
	CodeHighlighter(QTextDocument *document, const LanguageDef &language);

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }
	// Recolors after a theme change. Lines firstLine..lastLine (the visible ones) are redone
	// right away, the rest of the document a slice at a time; nothing happens when the
	// syntax colors did not change.
	void reloadTheme(int firstLine = 0, int lastLine = -1);

	// Theme built from the RYTE theme's syntax colors (cached until the theme changes).
	static KSyntaxHighlighting::Theme currentTheme(const QString &languageId = QString()); // with the theme's colors for that language

	// Bracket pair colorization: (), [] and {} colored by nesting depth.
	void setBracketPairColors(bool enabled);
	// Color codes (#rgb, rgb(), hsl() …) get room for a color swatch in front of them.
	void setColorSwatches(bool enabled, qreal width);
	// Lines longer than this are left uncolored (0: no limit): coloring a minified line adds
	// hundreds of thousands of format ranges that Qt has to shape again.
	void setMaxLineLength(int length);
	qreal colorSwatchWidth() const { return m_swatches ? m_swatchWidth : 0; }
	// For a large document about to be loaded: only the first lines are colored while the text
	// goes in, the rest a slice at a time afterwards (each line needs the state of the one
	// before, so coloring always moves down from the top).
	void colorProgressively();
	bool isColoring() const { return m_colorLimit != INT_MAX; }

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
	bool m_swatches = false;
	int m_maxLineLength = 20000;
	qreal m_swatchWidth = 0;
	QList<QPair<int, int>> m_nonCode; // comment and string ranges of the current line
	QHash<int, QList<SemanticSpan>> m_semantic;
	QHash<int, QList<InlayGap>> m_gaps;
	void rehighlightLines(const QSet<int> &lines);
	void recolorSlice();
	static QByteArray themeKey(const QString &languageId = QString());
	QByteArray m_themeKey;
	int m_recolorNext = -1; // next line still showing the previous theme's colors
	QTimer m_recolorTimer;
	void colorSlice();
	int m_colorLimit = INT_MAX; // lines after this one wait for colorSlice()
	QTimer m_colorTimer;
	// TextMate grammar (languages without a KSyntaxHighlighting definition). A line's state is
	// (index into m_tmStates << 10) | bracket depth; equal stacks share an index so an edit stops
	// re-highlighting as soon as the following lines end the same way.
	int highlightTextMate(const QString &text, int stateIn);
	QTextCharFormat textMateFormat(const QStringList &scopes);
	std::shared_ptr<const TextMate::Grammar> m_textMate;
	QList<TextMate::Stack> m_tmStates;
	QHash<QString, int> m_tmIndex;
	QHash<int, QTextCharFormat> m_tmFormats; // by KSyntaxHighlighting text style, for the current theme
};
