#pragma once

#include "editor/Languages.h"

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class SyntaxHighlighter : public QSyntaxHighlighter
{
	Q_OBJECT

public:
	SyntaxHighlighter(QTextDocument *document, const LanguageDef &language);

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }
	void reloadTheme();

protected:
	void highlightBlock(const QString &text) override;

private:
	enum State { Normal = 0, BlockComment = 1, TripleDouble = 2, TripleSingle = 3, Backtick = 4 };

	void highlightDiff(const QString &text);
	int scanString(const QString &text, int start, QChar quote) const;
	bool isKeyword(const QString &word) const;

	const LanguageDef *m_lang;
	QTextCharFormat m_keyword, m_type, m_function, m_string, m_number, m_comment,
		m_preprocessor, m_operator, m_constant, m_annotation, m_tag;
	QColor m_added, m_removed;
};
