#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// The RYTE Log Center's basic types: levels, source locations and the event every part of the
// logging pipeline passes along. No Qt GUI, so tests and every module can use it.
namespace Log {

enum class Level : int { Trace = 0, Debug, Verbose, Info, Notice, Warning, Error, Critical, Fatal };
constexpr int kLevelCount = 9;

const char *levelName(Level level);		 // "TRACE" … "FATAL"
bool levelFromName(const QString &name, Level *out); // case-insensitive; also "warn", "err"
QStringList levelNames();
const char *levelTitle(Level level); // "Trace" … for translated display (QT_TRANSLATE_NOOP("Log", …))

// ISO 8601 times without QDateTime (the writer formats and the reader parses millions of them).
// "2026-01-31T09:05:07.042Z" (utc) or "2026-01-31T18:05:07.042+09:00"; "sep" ' ' gives "2026-01-31 18:05:07.042".
QString isoTime(qint64 utcMs, int offsetSeconds, bool utc, char sep = 'T', bool withZone = true);
// Milliseconds since 1970 (UTC); false in *ok for anything else than the forms above.
qint64 parseIsoTime(const char *s, int length, bool *ok = nullptr);

struct Source {
	const char *file = nullptr;
	int line = 0;
	const char *function = nullptr;
};

// One log event. The private and general logs carry the same id for the same event.
struct Event {
	quint64 id = 0;			// increasing within a session
	QString session;		// the session's id
	qint64 utcMs = 0;		// wall clock, milliseconds since 1970 (UTC)
	int utcOffsetSeconds = 0; // the local time zone at that moment
	qint64 monotonicNs = 0; // since the session started; never goes back
	Level level = Level::Info;
	QString category;
	QString module;	 // the part of RYTE or the extension that wrote it
	QString studio;	 // code, dev, designer or empty
	QString project;   // a project id when known
	QString workspace; // the workspace folder when known
	qint64 pid = 0;
	quint64 thread = 0;
	QString threadName;
	QString file;
	int line = 0;
	QString function;
	QString message;
	QJsonObject data; // structured fields
	QString errorCode;
	QStringList stack;
	QString traceId;
	QString spanId;
	QString parentSpanId;
	quint64 related = 0; // an earlier event of the same session this one follows from

	QJsonObject toJson() const;
	// The same as one compact JSON line (with its newline), written directly: top-level fields first,
	// then message, data and stack, so readers can pick fields out of the raw line (rawField).
	QByteArray toJsonLine() const;
	static bool fromJson(const QJsonObject &o, Event *out);
	// One human-readable line (more lines for a stack trace).
	QString toText(const QString &timestampFormat) const;
	QString timeText(const QString &timestampFormat) const; // "iso", "utc", "local" or a QDateTime format
};

} // namespace Log
