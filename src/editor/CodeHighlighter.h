#pragma once

#include "editor/Languages.h"

#include "syntaxhighlighter.h"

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

private:
	const LanguageDef *m_lang;
};
