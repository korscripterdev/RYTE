#pragma once

#include "completion/semantic/DeclParser.h"
#include "completion/semantic/TypeResolver.h"

namespace Completion {

// Everything the generators need to know about the caret, computed once per request.
struct CursorContext {
	enum Place : quint8 {
		Statement,	// start of a statement / line
		Expression, // inside an expression
		Member,		// after "receiver." / "->" / "::"
		Argument,	// inside a call's parentheses
		Declaration, // naming a new variable ("int |", "let |")
		TypeName,	// where a type is expected ("new |", ": |", "-> |")
		Import,		// after import / #include / use
		InString,
		InComment,
		ClassBody,	// directly in a class body (members are declared here)
	};
	Place place = Statement;

	QString prefix;		  // identifier characters right before the caret
	int prefixStart = 0;  // offset where the prefix starts
	QString suffixWord;	  // identifier characters right after the caret (not replaced)
	QString linePrefix;	  // the line up to the caret
	QString lineSuffix;	  // the line after the caret
	QString indent;		  // indentation of the current line
	QString previousLine; // the closest non-empty line above
	int line = 0;

	QString receiver;	  // "items" in "items.|", "self.repo" in "self.repo.f|"
	QString accessOperator;
	QString receiverType; // resolved type of the receiver

	QString keywordBefore; // "return", "new", "case", "import" … right before the prefix
	QString expectedType;  // the type the expression should have, when it is known
	QString callee;		   // the function whose arguments the caret is in
	int argumentIndex = -1;
	QString assignedName;  // "count" in "int count = |"

	int scope = 0;		   // innermost scope index in the model
	int function = -1;	   // enclosing function scope, or -1
	QString className;	   // enclosing class
	QString returnType;	   // of the enclosing function
	bool atLineStart = false; // only whitespace before the prefix on this line
	bool afterOpenBlock = false; // the previous line opens a block ("{" or ":")
};

class CursorAnalyzer
{
public:
	CursorAnalyzer(const LanguageRules &rules, const FileModel &model, const QList<Token> &tokens, const TypeResolver &types);
	CursorContext analyze(QStringView text, int position) const;

private:
	void findReceiver(QStringView text, CursorContext *c) const;
	void findCall(QStringView text, int position, CursorContext *c) const;
	void findExpectedType(QStringView text, CursorContext *c) const;

	const LanguageRules &m_rules;
	const FileModel &m_model;
	const QList<Token> &m_tokens;
	const TypeResolver &m_types;
};

// Identifier characters for every language the engine knows ($ for PHP / JS, ! ? never).
bool isWordChar(QChar c);

} // namespace Completion
