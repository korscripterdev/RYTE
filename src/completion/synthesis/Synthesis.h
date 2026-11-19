#pragma once

#include "completion/semantic/CursorContext.h"

#include <functional>

namespace Completion {

// What a synthesis rule sees: the request, the analyzed caret and the semantic model.
struct SynthesisInput {
	const Request &request;
	const LanguageRules &rules;
	const FileModel &model;
	const TypeResolver &types;
	const CursorContext &context;
	const Cancellation &cancel;
};

// Writing code in the language's style: blocks, indentation, placeholders, names.
namespace Template {

// "{\n" + body + "\n}" or ":\n" + body for the language; body lines are indented one unit deeper
// than `indent`. Lines in body are separated by '\n' and carry their own relative indentation.
QString block(const LanguageRules &rules, const QString &header, const QStringList &body, const QString &indent, const QString &unit);
QString statementEnd(const LanguageRules &rules);
// items → item, children → child, entries → entry, people → person; otherwise "item".
QString singular(const QString &plural);
// A name not visible at the caret: name, name2, name3 …
QString unique(const QString &name, const QList<ScopeQuery::Visible> &visible);
// "m_width" / "_width" / "width_" → "width"
QString bareName(const QString &field);
QString capitalized(const QString &name);
// The style the file uses for members: "m_", "_", "" (decided from the fields it declares).
QString memberPrefix(const FileModel &model);
// Makes text safe inside a snippet (escapes $ and }).
QString escapeSnippet(const QString &text);

} // namespace Template

// Picking variables that satisfy a type constraint, the closest first.
namespace Constraints {

struct Pick {
	const Symbol *symbol = nullptr;
	QString type;
	int score = 0;
};
// Visible variables / fields / parameters whose type is compatible with `expected` (container
// variables when expected is "@container"), best first.
QList<Pick> variables(const SynthesisInput &in, const QString &expected, int limit = 4);

} // namespace Constraints

// A code generation rule: gets the input, appends candidates. Rules are small and independent;
// each one only fires where it is sure about the shape of the code.
using SynthesisRule = std::function<void(const SynthesisInput &, QList<Candidate> *)>;

class RuleEngine
{
public:
	RuleEngine();
	// Runs the rules that apply to the caret's place; candidates are validated before they return.
	QList<Candidate> run(const SynthesisInput &input) const;
	QStringList ruleNames() const;

private:
	QList<QPair<QString, SynthesisRule>> m_rules;
};

// Rule sets (ControlRules.cpp, MemberRules.cpp).
void addControlRules(QList<QPair<QString, SynthesisRule>> *rules);
void addMemberRules(QList<QPair<QString, SynthesisRule>> *rules);

// Rejects candidates that would not fit: unbalanced brackets, text that duplicates what follows
// the caret or the next lines, names that do not exist, more lines than allowed.
bool validCandidate(const Candidate &candidate, const SynthesisInput &input);

} // namespace Completion
