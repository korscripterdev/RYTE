#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

// A project's structure read from its source text: classes and what they derive from,
// functions with their length, cyclomatic complexity and the project functions they call,
// which files include / import which, and functions nobody names (possibly unused).
// shortcut: pattern-based, not a compiler; same-named functions merge and dynamic calls are
// missed. Moving to language servers' call hierarchy would make it exact for one language.
namespace CodeMap {

struct ClassInfo
{
	QString name;
	QString file; // relative
	int line = 0;
	QStringList bases;
};

struct Function
{
	QString displayName;
	QSet<QString> reads, writes;
	QString name;  // Class::method when the class is known
	QString file;
	int line = 0;
	int lines = 0;
	int complexity = 1;
	int references = 0; // times the bare name appears in the project outside its definition
	QSet<QString> calls; // other project functions (bare names) it names
	bool entry = false;  // called from outside the code: main, overrides, tests, dunders
	QString shortName() const { return (displayName.isEmpty()?name:displayName).section(QStringLiteral("::"), -1); }
};

struct Map
{
	QList<ClassInfo> classes;
	QList<Function> functions;
	QHash<QString, QStringList> imports; // file -> files it includes / imports
	int files = 0;
	bool compilerBacked = false;
	QStringList diagnostics;
	bool truncated = false; // stopped at the file limit
};

Map analyze(const QString &root, int maxFiles = 4000);
Map analyzeCompiler(const QString &root);
void addClangAst(Map &map, const QJsonObject &ast, const QString &root, const QString &source);
QSet<QString> impacted(const Map &map, const QString &changed);
// One file's text (tests), `files` are the project's relative paths for resolving imports.
void addFile(Map &map, const QString &relativePath, const QString &text, const QSet<QString> &files);
void finish(Map &map, const QHash<QString, int> &wordCounts);
QHash<QString, int> countWords(const QString &text);
bool possiblyUnused(const Function &f);

} // namespace CodeMap
