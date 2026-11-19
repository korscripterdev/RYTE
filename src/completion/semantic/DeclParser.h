#pragma once

#include "completion/core/Cancellation.h"
#include "completion/semantic/FileModel.h"
#include "completion/syntax/Lexer.h"

namespace Completion {

// Reads declarations and scopes from code that may be incomplete or wrong: classes, functions with
// parameters and return types, variables with declared or inferred types, loop variables, fields,
// imports and doc comments. Brace languages are read statement by statement, Python by
// indentation. Unknown constructs are skipped, never guessed into symbols.
class DeclParser
{
public:
	explicit DeclParser(const LanguageRules &rules);
	FileModel parse(QStringView text, const QList<Token> &tokens, const Cancellation *cancel = nullptr) const;

private:
	void parseBraces(QStringView text, const QList<Token> &tokens, FileModel *model, const Cancellation *cancel) const;
	void parseIndented(QStringView text, const QList<Token> &tokens, FileModel *model, const Cancellation *cancel) const;
	bool startsNewStatement(QStringView text, const QList<Token> &tokens, int statementStart, int i) const;

	const LanguageRules &m_rules;
};

// Statement and header patterns for each language family (DeclHeaders.cpp, DeclStatements.cpp, DeclScripts.cpp).
namespace Patterns {

struct Span {
	QStringView text;
	const QList<Token> *tokens = nullptr;
	int from = 0; // first token index
	int to = 0;	  // one past the last
	int size() const { return to - from; }
	bool isEmpty() const { return to <= from; }
	const Token &at(int i) const { return tokens->at(from + i); }
	QString str(int i) const { return tokenText(text, at(i)).toString(); }
	bool is(int i, const char *s) const { return i >= 0 && i < size() && tokenText(text, at(i)) == QLatin1String(s); }
	QString join(int a, int b) const; // source text from token a to token b - 1, spaces normalized
};

struct Header {
	Scope::Kind kind = Scope::Block;
	QString name;
	QString owner;
	QString returnType;
	bool continues = false; // the statement goes on after the block (initializers, lambdas)
	bool enumBody = false;
	QList<Symbol> symbols;	// the class / function itself (in the outer scope)
	QList<Symbol> inner;	// parameters, loop variables (in the new scope)
};

Header header(const LanguageRules &rules, const Span &span, const Scope &outer);
// Declarations in one statement; className is set inside a class body.
QList<Symbol> statement(const LanguageRules &rules, const Span &span, const Scope &scope, QStringList *imports);
// Doc comment text without the comment markers.
QString cleanDoc(const QString &comment);

} // namespace Patterns

} // namespace Completion
