#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// A small YARA-rule subset: text and hex strings with an "N of them" / "any of them" / "all of them"
// condition, matched against a file's bytes. Enough for simple signature rules.
// shortcut: no regex strings, offsets, string modifiers (nocase/wide/ascii) or boolean conditions
// beyond the "of them" family. Bind libyara if full YARA is needed.
namespace YaraScan {

enum class Mode { AnyOf, AllOf, NOf };

struct Rule
{
	QString name;
	QList<QByteArray> strings;
	Mode mode = Mode::AnyOf;
	int n = 1; // for NOf
};

// Parse rule text. Malformed rules are skipped. errors (optional) collects why.
QList<Rule> parseRules(const QString &text, QStringList *errors = nullptr);

// How many of a rule's strings appear in data.
int matchCount(const QByteArray &data, const Rule &rule);
bool matches(const QByteArray &data, const Rule &rule);

// Names of the rules that match data.
QStringList scan(const QByteArray &data, const QList<Rule> &rules);

} // namespace YaraScan
