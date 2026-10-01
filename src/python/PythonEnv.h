#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QList>

// Python interpreter discovery and selection, like VS Code's Python extension:
// workspace virtual environments, conda environments, the py launcher and PATH.
// The selected interpreter is used for running, debugging, the REPL, the
// terminal and the language server.
namespace PythonEnv {

struct Interpreter {
	QString path;    // absolute path of the python executable
	QString version; // "3.12.4" (empty until probed)
	QString kind;    // "venv", "conda", "pyenv", "global"
	QString name;    // environment folder name, e.g. ".venv" or "base"
};

class Notifier : public QObject
{
	Q_OBJECT

Q_SIGNALS:
	void interpreterChanged(const QString &workspace, const QString &path);
};

Notifier *notifier();

// Finds interpreters for a workspace. Versions are probed when withVersions is
// true (runs each interpreter once; call it off the UI thread).
QList<Interpreter> discover(const QString &workspace, bool withVersions);

// The interpreter used for a workspace (selected one, the default setting,
// a workspace venv, or the first python on PATH). Empty if none was found.
QString interpreter(const QString &workspace = QString());
void select(const QString &workspace, const QString &path);

// Version of an interpreter ("3.12.4"), cached after the first call.
QString version(const QString &python);
// Environment folder of a venv/conda interpreter, empty for a global python.
QString environmentDir(const QString &python);
// Short label for the status bar, e.g. "3.12.4 ('.venv': venv)".
QString label(const QString &python);

// Puts the interpreter's environment first on PATH (and sets VIRTUAL_ENV /
// CONDA_PREFIX) so "python" and "pip" in the terminal use it.
void activate(QProcessEnvironment &env, const QString &python);

} // namespace PythonEnv
