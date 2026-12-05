#pragma once

#include "log/Log.h"
#include "log/LogRedactor.h"
#include "log/LogStorage.h"

#include <QHash>
#include <QList>
#include <QString>

#include <functional>

// The engine behind Log.h: a bounded queue the callers push to, one writer thread that redacts,
// fans out (memory ring for the Log Center, listeners, files, custom sinks) and flushes in batches.
// Modules use Log.h; the Log Center, the commands, the crash handler and tests use this.
namespace Log {

struct EngineConfig {
	bool files = true; // write log files (the Log Center's memory view works either way)
	Level level = Level::Info;
	QHash<QString, int> moduleLevels;   // module → minimum level
	QHash<QString, int> categoryLevels; // category → minimum level
	QStringList disabledCategories;	   // only Critical and Fatal pass
	int queueSize = 20000;	  // events waiting for the writer; beyond it low levels are dropped first
	int memoryEvents = 50000; // events the Log Center keeps in memory (each log)
	int flushIntervalMs = 1000;
	bool echoStderr = false;
	bool detailed = false; // detailed diagnostics: periodic resource samples, stack traces on errors
	LogStorage::Options storage;
	Redactor::Rules rules;
};

struct EngineStats {
	quint64 submitted = 0;
	quint64 processed = 0;
	quint64 dropped = 0; // queue full
	quint64 droppedByLevel[kLevelCount] = {};
	quint64 recursive = 0; // written from inside the logging code and ignored
	int queueDepth = 0;
	int queueCapacity = 0;
	qint64 batchMaxUs = 0; // the longest writer batch
	LogStorage::Stats storage;
};

class Engine
{
public:
	static Engine &instance();

	// Opens the files and starts the writer thread. Events written before start() wait in the queue.
	bool start(const EngineConfig &config, QString *error = nullptr);
	void stop(bool cleanExit); // drains the queue, flushes, closes the files
	bool running() const;
	void configure(const EngineConfig &config); // at any time; the writer applies it between batches
	EngineConfig config() const;
	QString session() const;
	QString root() const; // where files go now (a fallback folder after a write failure)
	QStringList uncleanSessions() const; // earlier sessions that ended without quitting

	// Writing (Log.h goes through these).
	bool passes(Level level, const QString &category, const QString &module) const;
	bool quickPasses(Level level) const; // the level floor: false means nothing at this level is written
	bool hasOverrides() const;			 // category or module levels, disabled categories
	quint64 submit(Event &&event, bool waitForDisk);
	void flush(int timeoutMs = 5000);

	// The Log Center: events kept in memory, after `afterId` (0: from the oldest), at most `max`.
	QList<Event> recent(bool privateLog, quint64 afterId, int max) const;
	quint64 lastId() const;
	void clearMemory();
	EngineStats stats() const;

	// Run on the writer thread (file operations), waiting for the result.
	bool rotate(QString *error);
	int compress(QString *error);
	int clean(bool all, QString *error);
	void maintenance();

	// Listeners and sinks.
	int subscribe(const Listener &listener, const Subscription &options);
	void unsubscribe(int id);
	int addSink(std::shared_ptr<Sink> sink);
	void removeSink(int id);

	// The crash handler: the last events as text, without locks or allocation.
	int crashTail(char *out, int capacity) const;
	// Best effort after a crash: whatever is still queued goes to `path` as text.
	void emergencyDump(const char *path, int timeoutMs);

	// Context added to every event.
	void setContext(const QString &key, const QString &value);
	QString context(const QString &key) const;
	void addProjectName(const QString &name);

	Redactor redactor() const;

private:
	Engine();
	~Engine();
	struct Private;
	Private *d;
};

// Engine time: nanoseconds since the process started; never goes back.
qint64 monotonicNs();

} // namespace Log
