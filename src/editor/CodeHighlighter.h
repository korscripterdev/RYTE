#pragma once

#include "editor/Languages.h"

#include "syntaxhighlighter.h"

#include <QList>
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

protected:
	void highlightBlock(const QString &text) override;
	void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override;

private:
	const LanguageDef *m_lang;
	bool m_bracketColors = true;
	QList<QPair<int, int>> m_nonCode; // comment and string ranges of the current line
};
