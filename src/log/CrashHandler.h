#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// Crash reports in <logs>/crashes/. When RYTE crashes, the handler first writes what it can without
// allocating or locking (the signal or exception, raw stack addresses, the last log lines, memory,
// what RYTE was doing), then tries the rest (function names, events still queued). It never goes
// through the logging queue, so a crash inside the logger cannot deadlock or recurse.
// A session that ended without any of this (killed, power loss) gets a report at the next start,
// made from what its log files kept.
namespace Log::CrashHandler {

void install(const QString &root, const QString &session);
void uninstall();
// Short facts for the report, kept in fixed buffers the handler can read at crash time.
void note(const char *key, const QString &value); // "activity", "extensions", "project", "studio"

struct Report {
	QString path;
	QString session;
	QDateTime time;
	QString kind;	 // "crash" or "ended" (the session ended without quitting)
	QString summary; // the first line: the exception or signal
};
QList<Report> reports(const QString &root); // newest first

// For earlier sessions that never finished: writes crashes/<session>-ended.txt from their logs
// (unless a crash report exists) and returns the paths written.
QStringList reportUnclean(const QString &root, const QStringList &sessions);

// Tests: write a report as if `what` crashed, without crashing.
QString writeTestReport(const QString &what);

} // namespace Log::CrashHandler
