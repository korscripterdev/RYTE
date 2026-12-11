#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Where the open folder's tools run. A remote folder (a local mirror of a folder on an SSH host) runs
// its language servers, tasks and run commands on the host; a folder reopened in a dev container runs
// them in the container. Everything else runs here (kind Local). Paths differ between the two sides,
// so the target maps them: the folder is `localRoot` here and `remoteRoot` there.
namespace ExecTarget {

struct Target
{
	enum Kind { Local, Ssh, Container };
	Kind kind = Local;
	QString label;		// "user@host:dir" or the container's name
	QString localRoot;
	QString remoteRoot; // absolute; empty until known (an SSH folder's real path is asked once)
	QString program;	// ssh or docker
	QStringList base;	// ssh: options, port, user@host; docker: exec options before the container
	QString container;

	bool active() const { return kind != Local && !remoteRoot.isEmpty(); }
	QString toRemote(const QString &localPath) const; // paths outside the folder stay as they are
	QString toLocal(const QString &remotePath) const;
	// The program and arguments that run `shellCommand` with sh in `cwd` (a local path) there.
	// interactive: a terminal (ssh -t / docker exec -t).
	void command(const QString &shellCommand, const QString &cwd, bool interactive, QString *program, QStringList *args) const;
	// Rewrites file URIs of the folder in a JSON-RPC message (language servers).
	QByteArray mapUris(const QByteArray &json, bool toRemote) const;
	// Rewrites absolute paths of the folder in tool output (compiler errors) to local ones.
	QString mapOutput(const QString &text) const;
};

// The target for a folder; Local when it is an ordinary folder or targets are turned off.
Target forFolder(const QString &localRoot);
// Settings › run.onRemoteHost (the main window keeps this in step).
void setEnabled(bool enabled);
// An SSH folder's absolute path on the host, once asked (`cd dir && pwd`); empty when that failed.
void setSshRoot(const QString &localRoot, const QString &remoteRoot);
// A dev container that serves the folder; an empty target forgets it.
void setContainer(const QString &localRoot, const Target &target);
QString shellQuote(const QString &text);

} // namespace ExecTarget
