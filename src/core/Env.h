#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace Env {

// Call once at startup. On macOS, GUI apps get a minimal PATH, so the user's
// login-shell PATH is imported so toolchains (brew, sdkman, dotnet...) are found.
void initialize();

QProcessEnvironment environment();
QStringList searchPaths();
QString findTool(const QString &name);          // "" when not found
QString findFirstTool(const QStringList &names); // first match
QString defaultShell();
bool isWindows();
bool isMac();

}
