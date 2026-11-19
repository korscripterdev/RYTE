#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

namespace Completion {

// How deeply the engine understands a language: languages are not all analyzed alike, and the
// engine keeps its confidence low where it understands less.
enum class Depth : quint8 {
	Words,	 // tokens only: words, keywords, repeated lines
	Shallow, // declarations and scopes, simple type inference
	Typed,	 // declared types, members of classes, containers, return types
};

enum class Family : quint8 {
	Other,
	CLike,	   // C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP
	Script,	   // JavaScript, TypeScript
	Python,
	Rust,
	Go,
	Lua,
	Ruby,
};

// What the lexer and the parsers need to know about a language. New languages are one entry in
// LanguageRules.cpp; the engine itself does not change.
struct LanguageRules {
	QString id;
	Family family = Family::Other;
	Depth depth = Depth::Words;
	QStringList lineComments;	  // "//", "#", "--"
	QString blockCommentStart;	  // "/*"
	QString blockCommentEnd;	  // "*/"
	QString docPrefix;			  // "///", "/**", "#"
	bool indentBlocks = false;	  // blocks by indentation (Python)
	bool typeBeforeName = false;  // "int x" (C family) rather than "x: int"
	bool hasPointers = false;	  // "->" member access
	bool hasScopeOperator = false; // "::"
	bool templateBrackets = false; // "<…>" generic arguments are part of a type
	QString memberAccess = QStringLiteral(".");
	QString selfName;			  // "this", "self"
	QString nullLiteral;		  // "nullptr", "None", "null", "nil"
	QString statementEnd;		  // ";" or empty
	QSet<QString> keywords;
	QSet<QString> declarationKeywords; // let / const / var / def / fn / func / class …
	QSet<QString> typeKeywords;		   // int / bool / str / i32 …
	QSet<QString> controlKeywords;	   // if / for / while / switch / try …
	QStringList stringQuotes { QStringLiteral("\""), QStringLiteral("'") };

	bool isKeyword(const QString &word) const { return keywords.contains(word); }
};

const LanguageRules &rulesFor(const QString &languageId);
// Every language the engine has rules for (for documentation and tests).
QStringList knownLanguages();
// The language of a file by its extension ("" when the engine has no rules for it).
QString languageForFile(const QString &path);
// Languages that share declarations: C / C++ / Objective-C headers, JavaScript / TypeScript.
bool sameLanguageGroup(const QString &a, const QString &b);

} // namespace Completion
