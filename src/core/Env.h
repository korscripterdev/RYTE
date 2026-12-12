#pragma once

#include <QMap>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace Env {

// Call once at startup. On macOS, GUI apps get a minimal PATH, so the user's
// login-shell PATH is imported so toolchains (brew, sdkman, dotnet...) are found.
void initialize();

QProcessEnvironment environment();
// environment() plus the project's chosen .env profile: for programs the user runs (terminals,
// builds, tests, debugging), not for RYTE's own helpers.
QProcessEnvironment programEnvironment();
void setProfileVariables(const QMap<QString, QString> &variables);
QStringList searchPaths();
QString findTool(const QString &name);          // "" when not found
QString findFirstTool(const QStringList &names); // first match
QString defaultShell();
bool isWindows();
bool isMac();

}
