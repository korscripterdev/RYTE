#pragma once

#include "completion/syntax/LanguageRules.h"

#include <QList>
#include <QString>
#include <QStringView>

namespace Completion {

struct Token {
	enum Kind : quint8 { Identifier, Keyword, Number, String, Comment, Operator, Open, Close, Separator, Preprocessor, Newline };
	Kind kind = Identifier;
	int start = 0;	// offset in the lexed text
	int length = 0;
	int line = 0;	// 0-based
	int depth = 0;	// bracket depth before the token

	int end() const { return start + length; }
};

// A forgiving tokenizer for code that is being typed: unterminated strings end at the line end,
// unterminated comments at the end of the text, unbalanced brackets are fine. Never more than
// maxTokens tokens, so a minified or binary-looking file can't stall it.
class Lexer
{
public:
	explicit Lexer(const LanguageRules &rules);

	QList<Token> tokenize(QStringView text, int firstLine = 0, int maxTokens = 400000) const;

	// What kind of text the offset is in (looked up in tokens from tokenize()).
	enum Place { Code, InString, InComment };
	static Place placeAt(const QList<Token> &tokens, QStringView text, int offset);
	// The token that ends at or contains offset - 1 (the one just before the caret), or -1.
	static int tokenBefore(const QList<Token> &tokens, int offset);

private:
	const LanguageRules &m_rules;
};

inline QStringView tokenText(QStringView text, const Token &t)
{
	return text.mid(t.start, t.length);
}

} // namespace Completion
