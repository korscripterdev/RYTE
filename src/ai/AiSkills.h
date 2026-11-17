#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Skills and slash commands in the same layout Claude Code uses, so existing ones work as is:
//   skills:   <folder>/<name>/SKILL.md with front matter "name" and "description"
//   commands: <folder>/<name>.md, the body a prompt where $ARGUMENTS (and $1, $2 …) are replaced
// Looked up in RYTE's data folder, ~/.claude, the workspace's .claude and .ryte, and the folders
// in the setting ai.skills.folders.
namespace AiSkills {

struct Skill {
	QString name;
	QString description;
	QString folder; // the skill's folder; its other files are read on demand
	QString body;	// SKILL.md without the front matter
};

struct Command {
	QString name;
	QString description;
	QString body;
	QString path;
};

// "---\nname: x\n---\nbody" → fields and body. Values may be quoted; unknown keys are kept.
struct FrontMatter {
	QHash<QString, QString> fields;
	QString body;
};
FrontMatter parseFrontMatter(const QString &text);

// The folders searched, most specific first (a skill in the workspace wins over a global one).
QStringList skillFolders(const QString &dataDir, const QString &home, const QStringList &workspace, const QStringList &extra);
QStringList commandFolders(const QString &dataDir, const QString &home, const QStringList &workspace);

QList<Skill> loadSkills(const QStringList &folders);
QList<Command> loadCommands(const QStringList &folders);

// $ARGUMENTS → all of args; $1 … $9 → the words of args.
QString expandArguments(const QString &body, const QString &args);

} // namespace AiSkills
