#pragma once

#include "log/LogTypes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <functional>
#include <memory>

// RYTE Log Center: the one logging API for every part of RYTE (Workspace, Code / Dev / Designer
// Studio, editors, extensions). Modules include only this header; the engine behind it (queue,
// writer thread, files, crash reports) is in LogEngine / LogStorage. Docs: docs/LOGGING.md.
//
//   RYTE_LOG_INFO("Build") << "Built " << target << " in " << ms << " ms";
//   RYTE_LOG(Warning, "Network").field("status", 404).error("HTTP404") << "Not found: " << url;
//   Log::Span span("Export", QStringLiteral("export pdf")); // trace and span ids for what happens inside
//
// The level check comes first: a filtered-out line costs one comparison and builds no string.
// Nothing is ever sent anywhere; files are written in the user's data folder only.
namespace Log {

// ---- Writing ---------------------------------------------------------------------------------

// Cheap check before building a message (the macros do it for you).
bool enabled(Level level, const char *category);
bool enabled(Level level, const QString &category);

struct Fields {
	QString module;
	QJsonObject data;
	QString errorCode;
	QStringList stack;
	quint64 related = 0;
	Source source;
	bool captureStack = false; // add this thread's stack trace
};

// Returns the event's id (0 when it was filtered out or dropped).
quint64 write(Level level, const QString &category, const QString &message, const Fields &fields = {});

inline quint64 trace(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Trace, category, message, { {}, data }); }
inline quint64 debug(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Debug, category, message, { {}, data }); }
inline quint64 info(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Info, category, message, { {}, data }); }
inline quint64 notice(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Notice, category, message, { {}, data }); }
inline quint64 warning(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Warning, category, message, { {}, data }); }
inline quint64 error(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Error, category, message, { {}, data }); }
inline quint64 critical(const QString &category, const QString &message, const QJsonObject &data = {}) { return write(Level::Critical, category, message, { {}, data }); }

// A line built with <<, written when it goes out of scope. Use the macros below.
class Line
{
public:
	Line(Level level, const char *category, Source source);
	~Line();
	Line(const Line &) = delete;
	Line &operator=(const Line &) = delete;

	Line &operator<<(const QString &s);
	Line &operator<<(QStringView s);
	Line &operator<<(const char *s);
	Line &operator<<(const QByteArray &s);
	Line &operator<<(QChar c);
	Line &operator<<(char c);
	Line &operator<<(bool b);
	Line &operator<<(int n);
	Line &operator<<(unsigned n);
	Line &operator<<(long n);
	Line &operator<<(unsigned long n);
	Line &operator<<(long long n);
	Line &operator<<(unsigned long long n);
	Line &operator<<(double d);

	Line &field(const QString &key, const QJsonValue &value); // structured data
	Line &error(const QString &code);
	Line &module(const QString &name);
	Line &related(quint64 eventId);
	Line &withStack(); // this thread's stack trace

private:
	Level m_level;
	const char *m_category;
	QString m_message;
	Fields m_fields;
};

// A trace span: events written on this thread while it lives carry its trace and span ids
// (nested spans keep the trace and point to their parent). Ends with a Debug event with the time.
class Span
{
public:
	Span(const QString &category, const QString &name, const QJsonObject &data = {});
	~Span();
	Span(const Span &) = delete;
	Span &operator=(const Span &) = delete;
	QString traceId() const { return m_trace; }
	QString spanId() const { return m_span; }

private:
	QString m_category, m_name, m_trace, m_span, m_parent;
	qint64 m_startNs = 0;
};

// ---- Context ---------------------------------------------------------------------------------

void setStudio(const QString &studio);
// The project id and its display name (the name is hidden in the general log).
void setProject(const QString &projectId, const QString &name, const QString &folder);
void setActivity(const QString &activity); // what RYTE is doing now (crash reports show it)
void setExtensions(const QStringList &active); // for crash reports

// ---- Categories ------------------------------------------------------------------------------

bool registerCategory(const QString &name, const QString &description, const QString &owner = QString());
QStringList categories();
Level level(); // the global minimum level
Level levelFor(const QString &category);

// ---- Listening and outputs -------------------------------------------------------------------

struct Subscription {
	Level minimum = Level::Trace;
	QStringList categories; // empty: all
	bool generalOnly = true; // listeners outside RYTE's core get the de-identified event
};
using Listener = std::function<void(const Event &event)>;
// Called on the log writer thread, in order; keep it short. Returns an id for unsubscribe().
int subscribe(const Listener &listener, const Subscription &options = {});
void unsubscribe(int id);

// A custom output target (a module's own file, a socket the user configured…).
class Sink
{
public:
	virtual ~Sink() = default;
	virtual QString name() const = 0;
	// Both copies of each event; the writer thread calls this in batches.
	virtual void write(const QList<Event> &privateEvents, const QList<Event> &generalEvents) = 0;
	virtual void flush() { }
};
int addSink(std::shared_ptr<Sink> sink);
void removeSink(int id);

// ---- Lifetime --------------------------------------------------------------------------------

void flush(); // waits until everything queued is on disk
QString sessionId();
QJsonObject describeSecret(const QString &value); // for Authentication logs: length, encoding, format

} // namespace Log

#define RYTE_LOG(level, category)                                                                                                     \
	if (!::Log::enabled(::Log::Level::level, category)) {                                                                            \
	} else                                                                                                                            \
		::Log::Line(::Log::Level::level, category, ::Log::Source { __FILE__, __LINE__, static_cast<const char *>(Q_FUNC_INFO) })
#define RYTE_LOG_TRACE(category) RYTE_LOG(Trace, category)
#define RYTE_LOG_DEBUG(category) RYTE_LOG(Debug, category)
#define RYTE_LOG_VERBOSE(category) RYTE_LOG(Verbose, category)
#define RYTE_LOG_INFO(category) RYTE_LOG(Info, category)
#define RYTE_LOG_NOTICE(category) RYTE_LOG(Notice, category)
#define RYTE_LOG_WARNING(category) RYTE_LOG(Warning, category)
#define RYTE_LOG_ERROR(category) RYTE_LOG(Error, category)
#define RYTE_LOG_CRITICAL(category) RYTE_LOG(Critical, category)
#define RYTE_LOG_FATAL(category) RYTE_LOG(Fatal, category)
