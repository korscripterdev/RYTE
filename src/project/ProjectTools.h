#pragma once

#include <QString>
#include <QStringList>

struct ToolInfo {
	QString id;
	QString name;
	QStringList candidates;   // executable names to look for
	QStringList versionArgs;
	QString path;
	QString version;
};

// Knowledge about build systems and toolchains RYTE supports out of the box:
// CMake/Ninja, Gradle (Groovy & Kotlin DSL), Maven, .NET, Python, plain C/C++.
namespace ProjectTools {

enum class Action { Build, Run, Test, Clean };

QStringList detectSystems(const QString &root);
QString commandFor(const QString &root, Action action, QString *cwd = nullptr);
QString runFileCommand(const QString &filePath, const QString &root, QString *cwd);
QString gradleCommand(const QString &root);
QString findBuiltExecutable(const QString &root);
QString quote(const QString &path);
// Fills ${cppStd}, ${cppStdMsvc}, ${cflags} and ${python} from the settings.
QString applySettingsVariables(QString command);

QList<ToolInfo> knownTools();

// Gradle and Maven tasks to pick from: `gradle tasks --all` read into groups, and Maven's
// lifecycle phases with the goals people run most.
struct BuildTask {
	QString name;
	QString group;
	QString description;
};
QList<BuildTask> parseGradleTasks(const QString &output);
QList<BuildTask> mavenGoals();

}
