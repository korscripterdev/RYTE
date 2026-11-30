#pragma once

#include <QHash>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

// Tasks from .vscode/tasks.json (or .ryte/tasks.json), compatible with VS Code:
// "label", "type": "shell" | "process", "command", "args", "options": { "cwd", "env" },
// "group": "build" | "test" | { "kind", "isDefault" }, "dependsOn", "dependsOrder",
// "detail", and per-OS overrides under "windows" / "osx" / "linux".
namespace Tasks {

struct Task
{
	QString label;
	QString type;        // shell (default) or process
	QString command;
	QStringList args;
	QString cwd;
	QHash<QString, QString> env;
	QString group;       // build, test or empty
	bool isDefault = false;
	QStringList dependsOn;
	bool parallel = false;
	QString detail;
	QJsonValue problemMatcher; // as written in tasks.json (see ProblemMatchers)
};

QString filePath(const QString &root);   // the tasks.json in use (may not exist yet)
QList<Task> load(const QString &root, QString *error = nullptr);
const Task *find(const QList<Task> &tasks, const QString &label);
const Task *defaultTask(const QList<Task> &tasks, const QString &group); // isDefault, else the only one of the group

// ${workspaceFolder}, ${file}, ${fileBasename}, ${fileBasenameNoExtension}, ${fileDirname},
// ${fileExtname}, ${relativeFile}, ${lineNumber}, ${selectedText}, ${env:NAME}, …
struct Context
{
	QString root;
	QString file;
	int line = 0;
	QString selectedText;
};
QString substitute(const QString &text, const Context &context);

// The shell command line for a task and everything it depends on, in order.
QString commandLine(const QList<Task> &tasks, const Task &task, const Context &context, QString *cwd);

// The "problemMatcher" values of a task and everything it depends on.
QList<QJsonValue> problemMatchers(const QList<Task> &tasks, const Task &task);

QByteArray templateJson(); // for "Configure Tasks…"

// tasks.json and launch.json are JSON with comments and trailing commas (JSONC): both removed.
QByteArray stripJsonc(const QByteArray &json);

// "windows", "osx" or "linux": the key of the per-system blocks in tasks.json and launch.json.
QString osKey();

} // namespace Tasks
