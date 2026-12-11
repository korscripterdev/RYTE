#pragma once

#include "remote/Remote.h"

#include <QList>
#include <QObject>
#include <QHash>
#include <QTemporaryDir>

class QProcess;

// A folder on an SSH host worked on through a local mirror: the mirror is opened as the
// workspace (explorer, search, language servers all work on it) and kept in step with rsync
// over the shared OpenSSH login. Push sends only what changed here since the last sync (and
// deletes on the server what was deleted here), so files the server changed or deleted meanwhile
// are left to the pull, which brings the server's state. A file changed on both sides: the newer wins (-u).
// .git, node_modules, virtual environments and caches are not synced: git runs on the server,
// in a remote terminal.
class RemoteSync : public QObject
{
	Q_OBJECT

public:
	RemoteSync(const Remote::Host &host, const QString &remoteDir, const QString &localDir, QObject *parent = nullptr);

	const Remote::Host &host() const { return m_host; }
	QString remoteDir() const { return m_remoteDir; }
	QString localDir() const { return m_local; }
	QString label() const; // "user@host:dir"
	bool isBusy() const { return m_process != nullptr; }
	bool isIdle() const { return !m_process && m_queue.isEmpty(); } // nothing running or queued

	// Where the mirror of host:dir lives (in RYTE's data folder); the folder is named like the remote one.
	static QString mirrorFor(const Remote::Host &host, const QString &remoteDir);
	// The host and folder a mirror belongs to (false for an ordinary folder).
	static bool find(const QString &localDir, Remote::Host *host, QString *remoteDir);
	bool writeInfo() const;

	void push();
	void pull();
	void sync() { push(); pull(); } // local changes first, so the pull doesn't undo them

	// The ssh command that runs in a terminal: a login shell in the remote folder.
	QStringList terminalArgs() const;
	// The remote folder as a shell word ("~/a b" → ~/'a b').
	static QString shellPath(const QString &dir);
	static QStringList excludes();

	// Tests: a stand-in ssh (and rsync).
	void setPrograms(const QString &rsync, const QString &ssh);

signals:
	// changed: files written or deleted on the receiving side.
	void finished(bool push, bool ok, const QString &error, int changed);

private:
	enum class Job { Push, Pull };
	void startNext();
	void runRsync(Job job, const QStringList &files = {});
	// Relative path → "modified-ms size" ("d" for folders, whose paths end with '/').
	QHash<QString, QString> scanLocal() const;
	QHash<QString, QString> readManifest() const;
	void writeManifest(const QHash<QString, QString> &files) const;
	QString wrapper(); // a script that runs ssh with this host's options
	QString rsyncRemote() const;

	Remote::Host m_host;
	QString m_remoteDir;
	QString m_local;
	QString m_rsync;
	QString m_ssh;
	QTemporaryDir m_temp;
	QList<Job> m_queue;
	QProcess *m_process = nullptr;
	int m_deleted = 0; // server files the running push deleted
};
