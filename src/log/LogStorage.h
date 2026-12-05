#pragma once

#include "log/LogTypes.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

#include <memory>

class QFile;
class QLockFile;

// Where log files go and how they are kept. The layout under the logs folder (by default
// <app data>/logs, setting logging.folder):
//
//   full/private/  latest.log latest.jsonl sessions/ archives/   everything, on this computer only
//   full/general/  latest.log latest.jsonl sessions/ archives/   the same events, de-identified
//   categories/<Category>/<date>.log   projects/<id>/<date>.log   workspaces/<id>/<date>.log
//   performance/<date>.jsonl   recovery/<date>.log   crashes/   diagnostics/   exports/
//   metadata/  latest.json, running/, index/, checksums.json, quarantine/, logging-errors.txt
//
// The split files (categories, projects, workspaces, performance, recovery) hold general events.
// Only the writer thread uses an open LogStorage; the static functions work on any thread.
namespace Log {

class LogStorage
{
public:
	struct Options {
		QString root;
		bool privateLog = false;
		bool generalLog = true;
		bool text = true; // .log files
		bool json = true; // .jsonl files (the Log Center reads these)
		bool categoryFiles = true;
		bool projectFiles = true;
		qint64 maxFileBytes = 20LL * 1024 * 1024;
		qint64 maxTotalBytes = 1024LL * 1024 * 1024;
		int retentionDays = 30;
		bool compress = true;
		bool encryptPrivateArchives = true;
		bool autoClean = true;
		QString timestampFormat = QStringLiteral("iso");
		qint64 lowDiskBytes = 64LL * 1024 * 1024; // below this only the full logs are written
		qint64 stopDiskBytes = 8LL * 1024 * 1024; // below this nothing is written until space returns
	};
	struct Stats {
		qint64 bytesWritten = 0;
		qint64 eventsWritten = 0;
		int writeErrors = 0;
		int rotations = 0;
		int compressed = 0;
		int cleaned = 0;
		bool lowDisk = false;
		bool stopped = false; // out of disk space
		bool fallback = false; // writing to the temporary folder after a failure
		QString root;		   // where files go now
	};
	struct SessionInfo {
		QString id;
		QStringList privateFiles, generalFiles; // .jsonl parts in order (latest last)
		QString privateArchive, generalArchive; // .zip when compressed
		QDateTime start;
		bool current = false;
		bool unclean = false; // ended without quitting (crash or killed)
		qint64 bytes = 0;
	};

	LogStorage();
	~LogStorage();

	static QString defaultRoot();
	static QString sub(const QString &root, const QString &relative);

	// Takes over latest.* when no other RYTE holds them, moves the previous session's files to
	// sessions/, and marks this session running. Returns the ids of earlier sessions that never
	// finished (their running marker is left from a crash or a kill).
	bool open(const QString &session, const Options &options, QStringList *unclean, QString *error);
	void setOptions(const Options &options); // a new root reopens the files
	Options options() const { return m_options; }
	void write(const QList<Event> &privateEvents, const QList<Event> &generalEvents);
	void flush();
	void close(bool cleanExit);
	bool rotate(QString *error);
	// Size and date rotation, compression, retention, the total size limit, disk space. `force`
	// runs the cleanup even if it ran recently.
	void maintenance(bool force);
	int compressOld(QString *error); // sessions/ → archives/; returns files compressed
	int clean(bool all, QString *error); // all: every finished session, not just old ones
	Stats stats() const { return m_stats; }
	QString currentFile(bool privateLog, bool json) const;
	void markSessionCrashed(const QString &session); // the crash handler's report is written

	// Any thread.
	static QList<SessionInfo> sessions(const QString &root);
	static bool repair(const QString &jsonl, int *good, int *bad, QString *error);
	static QStringList verify(const QString &root); // files whose checksum changed
	static QByteArray archiveKey(bool create);	 // the private archives' key, from the system key store
	static QByteArray readArchive(const QString &zip, QString *error); // the .jsonl inside
	static qint64 folderSize(const QString &path);
	static void internalError(const QString &root, const QString &message); // metadata/logging-errors.txt

private:
	struct Out;
	Out *out(const QString &path, bool owner);
	void closeAll();
	bool openCurrent(QString *error);
	void moveLatestAway(const QString &session);
	void writeLine(Out *o, const QByteArray &line, bool index);
	void writeSplits(const QList<Event> &general, const QList<QByteArray> &generalText);
	Out *outOrFallback(bool privateLog, bool json);
	void recordChecksum(const QString &path);
	bool checkDisk();
	void fail(const QString &what);
	QString currentPath(bool privateLog, bool json) const;

	Options m_options;
	QString m_root;
	QString m_session;
	bool m_ownsLatest = false;
	int m_part = 0;
	QDate m_day;
	std::unique_ptr<QLockFile> m_lock;	   // this session's running marker
	std::unique_ptr<QLockFile> m_latestLock; // held while this RYTE owns latest.*
	QHash<QString, Out *> m_outs; // open files by path (the split ones are closed when idle)
	QList<QString> m_splitOrder;  // least recently used split files first
	Stats m_stats;
	qint64 m_lastMaintenance = 0;
	qint64 m_lastDiskCheck = 0;
	int m_errorsLogged = 0;
};

} // namespace Log
