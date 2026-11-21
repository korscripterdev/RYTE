#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

// Project snapshots for the Recovery Center, kept in <project>/.ryte/snapshots:
//   objects/<sha256>   each file content once (content-addressed: a large asset that did not change
//                      costs nothing in the next snapshot)
//   <id>.json          the snapshot: name, time, and every file's path, hash and size
// Writes go to a temporary file renamed into place, so a crash never leaves a half-written object or
// snapshot. Restoring first takes a snapshot of the current state, and never deletes a file.
namespace Snapshots {

struct FileEntry {
	QString path; // relative to the project, '/' separators
	QString hash;
	qint64 size = 0;
};

struct Snapshot {
	QString id;
	QString name;
	QDateTime time;
	bool automatic = false;
	QList<FileEntry> files;
	qint64 totalSize() const;
};

struct Limits {
	qint64 maxFileBytes = 200LL * 1024 * 1024;	// larger files are left out (and listed)
	qint64 maxTotalBytes = 2LL * 1024 * 1024 * 1024; // a project bigger than this is not snapshotted
};

QString storeDir(const QString &root);
// A relative path read from a file (snapshot, .rypack): never absolute, never climbing out.
bool safeRelative(const QString &path);
// Project files that a snapshot holds: everything except .git, .ryte, build output, dependency
// folders and symlinks.
QStringList projectFiles(const QString &root);

// Returns the new snapshot, or an empty id with `error` set. `skipped` lists files over the size limit.
Snapshot create(const QString &root, const QString &name, bool automatic, const Limits &limits, QString *error, QStringList *skipped = nullptr);
QList<Snapshot> list(const QString &root); // newest first; unreadable snapshot files are left out
bool load(const QString &root, const QString &id, Snapshot *out);
QByteArray content(const QString &root, const QString &hash); // empty when missing

struct Difference {
	QStringList added;	 // in `to`, not in `from`
	QStringList removed; // in `from`, not in `to`
	QStringList changed;
};
Difference compare(const Snapshot &from, const Snapshot &to);
// The project as it is now, as a snapshot that stores nothing (hashes only).
Snapshot current(const QString &root, const Limits &limits);

struct RestoreResult {
	bool ok = false;
	QString error;
	QString safetySnapshot; // id of the snapshot taken just before restoring
	QStringList restored;
	QStringList failed;
	QStringList keptExtra; // files that are not in the snapshot: left as they are
};
// Puts the files back (all when `paths` is empty). Files the snapshot does not know are never deleted.
RestoreResult restore(const QString &root, const QString &id, const QStringList &paths, const Limits &limits);

// Objects whose content no longer matches their name (a damaged disk or a manual edit).
QStringList verify(const QString &root);
// Removes the snapshot file; then objects no snapshot uses. The caller asks the user first.
bool remove(const QString &root, const QString &id);
// Keeps the newest `keepAutomatic` automatic snapshots (manual ones are never pruned); returns how many went.
int prune(const QString &root, int keepAutomatic);

} // namespace Snapshots
