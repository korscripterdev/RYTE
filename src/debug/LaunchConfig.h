#pragma once

#include "core/Tasks.h"

#include <QJsonObject>
#include <QList>
#include <QString>

// Debug configurations from .vscode/launch.json, compatible with VS Code: "name", "type",
// "request" (launch / attach), "preLaunchTask" and the adapter's own fields ("program", "args",
// "cwd", "env", "module", "stopOnEntry", "pid", "connect" …). ${workspaceFolder}, ${file} and the
// other task variables are filled in by substitute().
namespace LaunchConfig {

struct Configuration
{
	QString name;
	QString type;    // python / debugpy, lldb / lldb-dap / cppdbg / gdb, coreclr …
	QString request; // launch or attach
	QJsonObject raw; // everything as written
};

QString filePath(const QString &root); // .vscode/launch.json (may not exist yet)
QList<Configuration> load(const QString &root, QString *error = nullptr);
const Configuration *find(const QList<Configuration> &configurations, const QString &name);

// Variables replaced in every string of the configuration, in nested objects and arrays too.
QJsonObject substitute(const QJsonObject &configuration, const Tasks::Context &context);

// Which of RYTE's adapters runs a configuration type: "debugpy", "native", "netcoredbg", or ""
// when the type is not supported.
QString adapterFor(const QString &type);

// The arguments for the adapter's launch / attach request: the configuration without the
// fields only the editor reads (name, type, request, preLaunchTask …), with VS Code's C++
// fields ("environment", "stopAtEntry") turned into what lldb-dap or GDB expects.
QJsonObject requestArguments(const QJsonObject &configuration, const QString &nativeDebugger = QString());

// A launch.json to start from, with a configuration for the language of the active file.
QByteArray templateJson(const QString &languageId);

} // namespace LaunchConfig
