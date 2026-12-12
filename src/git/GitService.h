#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <functional>

struct GitFileStatus {
	QString path;      // relative to repository root
	QString origPath;  // for renames
	QChar index;       // staged status (X)
	QChar worktree;    // unstaged status (Y)

	bool isUntracked() const { return index == QLatin1Char('?'); }
	bool isStaged() const { return !isUntracked() && index != QLatin1Char(' '); }
	bool isUnstaged() const { return isUntracked() || worktree != QLatin1Char(' '); }
	bool isConflicted() const { return index == QLatin1Char('U') || worktree == QLatin1Char('U'); }
};

struct GitCommit {
	QString hash;
	QString author;
	QDateTime date;
	QString subject;
};

struct GitBlameLine {
	QString hash;
	QString author;
	QDateTime time;
	QString summary;
	bool uncommitted() const { return hash.startsWith(QLatin1String("0000000")); }
};

class GitService : public QObject
{
	Q_OBJECT

public:
	using Callback = std::function<void(bool ok, const QString &output)>;

	static GitService &instance();

	void setRoot(const QString &path);
	QString root() const { return m_root; }
	bool isRepository() const { return m_isRepo; }
	bool gitAvailable() const;

	QString branch() const { return m_branch; }
	QString upstream() const { return m_upstream; }
	int ahead() const { return m_ahead; }
	int behind() const { return m_behind; }
	const QList<GitFileStatus> &files() const { return m_files; }
	QChar statusFor(const QString &absolutePath) const; // M, A, D, ?, U or null

	void refresh();
	void scheduleRefresh();

	// environment: extra variables for this git process (GIT_SEQUENCE_EDITOR for rebase …).
	void run(const QStringList &args, Callback callback = {}, bool quiet = false, const QHash<QString, QString> &environment = {});
	void stage(const QStringList &paths);
	void unstage(const QStringList &paths);
	void discard(const QStringList &paths);
	// Checks the staged lines for secrets first (security.secrets.checkCommits): when some are found
	// commitHasSecrets is emitted instead and commitUnchecked() commits anyway.
	void commit(const QString &message, bool amend = false);
	void commitUnchecked(const QString &message, bool amend = false);
	void push();
	void pull();
	void pullThenPush();
	void fetch();
	void init();
	void clone(const QString &url, const QString &directory, Callback callback);
	void checkout(const QString &branch, bool create = false);
	// How to switch when local changes are in the way: stash them first, or carry them over (merge).
	void checkoutWith(const QString &branch, bool stashFirst);
	// A remote branch ("origin/feature"): a local branch of the same name that tracks it.
	void checkoutRemote(const QString &remoteBranch);
	// Local branches, the ones checked out most recently first, then by last commit.
	void branches(std::function<void(QStringList, QString)> callback);
	// Remote branches without a local branch of the same name.
	void remoteOnlyBranches(std::function<void(QStringList)> callback);
	// Commits push would send ("abc1234 subject"), and where to.
	void outgoing(std::function<void(QStringList commits, QString target)> callback);
	void diff(const QString &path, bool staged, std::function<void(QString)> callback);
	// The bytes of a file at a revision ("HEAD", or "" for the staged version); ok is false when it isn't there.
	void showFile(const QString &revision, const QString &absolutePath, std::function<void(bool ok, QByteArray data)> callback);
	void remotes(std::function<void(QString)> callback);
	// Who last changed each line (0-based line -> commit).
	void blame(const QString &absolutePath, std::function<void(QHash<int, GitBlameLine>)> callback);
	void stash(const QString &message, bool includeUntracked);
	void stashList(std::function<void(QStringList)> callback); // "stash@{0}: On main: message"
	void stashApply(const QString &ref, bool pop);
	void stashDrop(const QString &ref);
	// Commits that changed a file, newest first (follows renames).
	void log(const QString &absolutePath, int count, std::function<void(QList<GitCommit>)> callback);
	void addRemote(const QString &name, const QString &url);
	// Puts content into the index as the staged version of a file (Stage Selected Ranges).
	void stageContent(const QString &absolutePath, const QByteArray &content, Callback callback);

signals:
	void statusChanged();
	void busyChanged(bool busy);
	void operationFinished(const QString &operation, bool ok, const QString &message);
	void committed(const QString &subject);
	void commitHasSecrets(const QString &message, bool amend, const QStringList &findings);
	void commitHasLeftovers(const QString &message, bool amend, const QStringList &findings); // TODO, console.log … (git.checkLeftovers)
	// A pull brought new commits: from and to are commit ids.
	void pulled(const QString &from, const QString &to);
	// Local changes would be overwritten by switching to branch.
	void checkoutBlocked(const QString &branch, const QString &message);
	// git clone / fetch / push with --progress: percent of the current phase.
	void progress(const QString &operation, int percent);
	void output(const QString &text);

private:
	GitService();
	void parseStatus(const QByteArray &data);
	void watchRepository();

	QString m_root;
	bool m_isRepo = false;
	QString m_branch;
	QString m_upstream;
	int m_ahead = 0;
	int m_behind = 0;
	QList<GitFileStatus> m_files;
	QHash<QString, QChar> m_statusByPath;
	QTimer m_refreshTimer;
	QTimer m_fetchTimer;
	void applySettings();
	QString gitExecutable() const;
	QFileSystemWatcher m_watcher;
	int m_running = 0;
};
