#pragma once

#include "completion/synthesis/Synthesis.h"

namespace Completion {

// Candidates for the suggestion list: visible names, members of the receiver's type, keywords,
// project declarations and, for languages the engine only tokenizes, words of the file.
namespace ListSources {

QList<Candidate> scope(const SynthesisInput &in);
QList<Candidate> members(const SynthesisInput &in);
QList<Candidate> keywords(const SynthesisInput &in);
QList<Candidate> project(const SynthesisInput &in, const SymbolSource *index);
QList<Candidate> words(const SynthesisInput &in, const QList<Token> &tokens);
// Turns a symbol into a list candidate (label, detail, kind, call parentheses).
Candidate fromSymbol(const Symbol &symbol, const SynthesisInput &in, Origin origin, const QString &type);

} // namespace ListSources

// Ghost text predictions of the rest of the line or of the next line.
namespace Predictors {

// The line being typed resembles an earlier line with some names exchanged ("x = p.x;" above,
// "y = p.|" now → "y;"); the rest of that line is predicted with the same exchange applied.
QList<Candidate> analogy(const SynthesisInput &in);
// The lines above form a sequence over an ordered list (fields of a struct, parameters, enum
// members): the next line continues it with the next item.
QList<Candidate> sequence(const SynthesisInput &in);
// Lines of the current file and the project that start like the line being typed.
QList<Candidate> retrieval(const SynthesisInput &in, const SymbolSource *index);

// Identifier-level tokens of one line: words, and everything else as single characters / operators.
struct LineToken {
	QString text;
	bool word = false;
	int start = 0; // offset in the line
};
QList<LineToken> splitLine(const QString &line);

} // namespace Predictors

} // namespace Completion
