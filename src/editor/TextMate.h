#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <memory>

// TextMate grammars (.tmLanguage.json / .tmLanguage plist), the format of VS Code extensions,
// for languages that have no KSyntaxHighlighting definition. Supported: match, begin / end with
// back-references (\1 in end), name / contentName, captures / beginCaptures / endCaptures,
// patterns, repository, include (#name, $self, $base, other.scope, other.scope#name),
// applyEndPatternLast. Oniguruma patterns are run by PCRE2 (\h is translated); a pattern PCRE2
// can't compile is left out. "while" rules are treated like begin / end.
namespace TextMate {

struct Rule;
class Grammar;

struct Token
{
	int start = 0;
	int length = 0;
	QStringList scopes; // outermost first, e.g. source.x, string.quoted.double.x, constant.character.escape.x
};

// Where a line ends: the begin / end rules still open, innermost last.
struct Frame
{
	const Rule *rule = nullptr;
	QString end;          // the end pattern with back-references filled in
	QStringList outer;    // scopes of the begin and end text (the rule's name included)
	QStringList scopes;   // scopes inside this rule (contentName too)
	bool operator==(const Frame &o) const { return rule == o.rule && end == o.end && outer == o.outer && scopes == o.scopes; }
};
using Stack = QList<Frame>;
QString stackKey(const Stack &stack); // equal stacks give equal keys

class Grammar
{
public:
	~Grammar();
	QString scopeName() const { return m_scopeName; }
	// The tokens of one line (without its line break) and the stack for the next line.
	QList<Token> tokenizeLine(const QString &line, Stack &stack) const;
	// The rule an include names inside this grammar: $self / $base, or #name of the repository.
	const Rule *ruleFor(const QString &include) const;

private:
	friend class Registry;
	friend struct Builder;
	QString m_scopeName;
	Rule *m_root = nullptr;
	QHash<QString, Rule *> m_repository;
	QList<Rule *> m_rules; // owned
};

class Registry
{
public:
	static Registry &instance();
	// Loads a grammar file; returns its scope name, or an empty string with *error set.
	QString addFile(const QString &path, QString *error = nullptr);
	QString add(const QJsonObject &json, QString *error = nullptr);
	std::shared_ptr<const Grammar> grammar(const QString &scopeName) const;
	void clear();

private:
	QHash<QString, std::shared_ptr<Grammar>> m_grammars;
};

// A .tmLanguage plist (XML) as JSON.
QJsonObject plistToJson(const QByteArray &xml, QString *error = nullptr);

// Oniguruma pattern → PCRE2 (QRegularExpression).
QString translatePattern(const QString &oniguruma);

} // namespace TextMate
