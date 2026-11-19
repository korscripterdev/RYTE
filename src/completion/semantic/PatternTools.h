#pragma once

#include "completion/semantic/DeclParser.h"

#include <QPair>
#include <QSet>

#include <initializer_list>

// Token helpers shared by the declaration patterns (DeclHeaders.cpp, DeclStatements.cpp, DeclScripts.cpp).
namespace Completion::Patterns {

const QSet<QString> &modifiers();
const QSet<QString> &classWords();
const QSet<QString> &blockWords();
bool isIdent(const Span &s, int i);
// Index of the first top-level token equal to one of `what` (outside brackets; <> too when angles), or -1.
int findTop(const Span &s, std::initializer_list<const char *> what, int from = 0, bool angles = false);
// The matching close for the bracket at `open` (size() when unbalanced).
int matching(const Span &s, int open);
// Splits [a, b) at top-level commas.
QList<QPair<int, int>> splitCommas(const Span &s, int a, int b, bool angles);
// A type written before a name is plausible when it ends with a name, '>', '*', '&', ']' or '?'.
bool plausibleType(const Span &s, int a, int b, const LanguageRules &rules);
// Skips leading modifiers and access labels (recorded in *into); returns the first token after them.
int skipModifiers(const Span &s, int i, Symbol *into);
// One parameter as written: "const T &name = x", "name: T = x", "name T" (Go).
Symbol parameter(const LanguageRules &rules, const Span &s, int a, int b);
QList<Symbol> parameters(const LanguageRules &rules, const Span &s, int open, int close);
// The type of an initializer: a literal / constructor type, else an "@expr:" marker resolved later.
QString initializerType(const QString &init, const LanguageRules &rules);

// Per-family statements.
QList<Symbol> typedDeclaration(const LanguageRules &rules, const Span &s, int start, const Scope &scope);
QList<Symbol> enumMembers(const Span &s, const Scope &scope);
QList<Symbol> fieldList(const LanguageRules &rules, const Span &s, const Scope &scope);
QList<Symbol> pythonStatement(const LanguageRules &rules, const Span &span, const Scope &scope);
QList<Symbol> scriptStatement(const LanguageRules &rules, const Span &span, const Scope &scope);
QList<Symbol> loopVariables(const LanguageRules &rules, const Span &s, int from, int to);

} // namespace Completion::Patterns
