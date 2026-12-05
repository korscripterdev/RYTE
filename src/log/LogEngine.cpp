#include "log/LogEngine.h"

#include "log/LogCategories.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QRandomGenerator>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <thread>

namespace Log {

namespace {

thread_local bool t_writer = false; // this thread is the writer: its own writes are ignored

constexpr int kRingSlots = 160;
constexpr int kRingSlotBytes = 400;
constexpr int kWakeBatch = 256; // events that wake the writer before its interval
constexpr int kMaxBatch = 4096; // events the writer takes at once (keeps flushes and commands timely)
constexpr auto kIdleWait = std::chrono::milliseconds(100);
constexpr qint64 kMaintenanceEveryMs = 5000;

bool lowPriority(Level l)
{
	return l <= Level::Verbose;
}

QString newSessionId()
{
	return QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-")) + QString::number(QRandomGenerator::global()->bounded(0x1000, 0xFFFF), 16);
}

} // namespace

qint64 monotonicNs()
{
	static const QElapsedTimer timer = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();
	return timer.nsecsElapsed();
}

struct Engine::Private {
	// Queue (callers → writer).
	mutable std::timed_mutex qm;
	std::condition_variable_any qcv;
	std::condition_variable_any doneCv;
	std::condition_variable_any spaceCv; // errors wait here for room instead of being dropped
	std::deque<Event> queue;
	int lowInQueue = 0;
	quint64 nextId = 1;
	quint64 flushedId = 0;
	bool flushRequested = false;
	bool stopRequested = false;
	std::deque<std::function<void()>> tasks;
	std::thread writer;
	std::atomic<bool> running { false };
	std::atomic<int> capacity { 20000 };

	// Configuration.
	mutable std::shared_mutex cfgm;
	EngineConfig cfg;
	bool cfgDirty = true;
	std::atomic<int> floor { int(Level::Info) };
	std::atomic<int> global { int(Level::Info) };
	std::atomic<bool> overrides { false };
	QHash<QString, int> moduleLevels;
	QStringList projectNames;

	// Writer-thread state.
	LogStorage storage;
	bool storageOpen = false;
	Redactor redactor;
	EngineConfig applied;
	qint64 lastFlushMs = 0;
	qint64 lastMaintenanceMs = 0;
	int utcOffset = 0;

	// Memory for the Log Center.
	mutable std::mutex memm;
	std::deque<Event> memPrivate, memGeneral;

	// Outputs.
	std::mutex lm;
	int nextListener = 1;
	std::map<int, std::pair<Listener, Subscription>> listeners;
	std::map<int, std::shared_ptr<Sink>> sinks;

	// Context.
	mutable std::mutex ctxm;
	QHash<QString, QString> context;

	// Statistics.
	std::atomic<quint64> submitted { 0 }, processed { 0 }, dropped { 0 }, recursive { 0 };
	std::atomic<quint64> droppedBy[kLevelCount] = {};
	std::atomic<qint64> batchMaxUs { 0 };
	mutable std::mutex statsm;
	LogStorage::Stats storageStats;
	mutable std::mutex rootm;
	QString session, root;
	QStringList unclean;

	// Crash ring: preformatted lines, read by the crash handler without locks.
	char ring[kRingSlots][kRingSlotBytes] = {};
	std::atomic<unsigned> ringNext { 0 };

	void applyConfig();
	void process(std::deque<Event> &batch);
	void loop();
	void ringPut(const Event &e);
	template<typename R> R onWriter(const std::function<R()> &fn, R fallback);
};

Engine &Engine::instance()
{
	static Engine engine;
	return engine;
}

Engine::Engine()
	: d(new Private)
{
	Categories::registerBuiltins();
	monotonicNs();
}

Engine::~Engine()
{
	// A static: by now main() returned. Whatever is left is written as long as the thread runs.
	if (d->running) stop(true);
	delete d;
}

bool Engine::running() const
{
	return d->running;
}

QString Engine::session() const
{
	std::lock_guard<std::mutex> lock(d->rootm);
	return d->session;
}

QString Engine::root() const
{
	std::lock_guard<std::mutex> lock(d->rootm);
	return d->root;
}

QStringList Engine::uncleanSessions() const
{
	std::lock_guard<std::mutex> lock(d->rootm);
	return d->unclean;
}

void Engine::configure(const EngineConfig &config)
{
	{
		std::unique_lock<std::shared_mutex> lock(d->cfgm);
		d->cfg = config;
		d->cfgDirty = true;
		d->moduleLevels = config.moduleLevels;
		int floor = int(config.level);
		for (int l : config.moduleLevels) floor = qMin(floor, l);
		for (int l : config.categoryLevels) floor = qMin(floor, l);
		d->floor = qBound(0, floor, kLevelCount - 1);
		d->global = int(config.level);
		d->overrides = !config.moduleLevels.isEmpty() || !config.categoryLevels.isEmpty() || !config.disabledCategories.isEmpty();
	}
	Categories::setDisabled(config.disabledCategories);
	Categories::setLevels(config.categoryLevels);
	d->capacity = qMax(256, config.queueSize);
	std::lock_guard<std::timed_mutex> lock(d->qm);
	d->qcv.notify_all();
}

EngineConfig Engine::config() const
{
	std::shared_lock<std::shared_mutex> lock(d->cfgm);
	return d->cfg;
}

bool Engine::quickPasses(Level level) const
{
	return int(level) >= d->floor.load(std::memory_order_relaxed);
}

bool Engine::hasOverrides() const
{
	return d->overrides.load(std::memory_order_relaxed);
}

bool Engine::passes(Level level, const QString &category, const QString &module) const
{
	if (!quickPasses(level)) return false;
	Level global = Level(d->global.load(std::memory_order_relaxed));
	if (!hasOverrides()) return level >= global;
	if (!module.isEmpty()) {
		std::shared_lock<std::shared_mutex> lock(d->cfgm);
		const auto it = d->moduleLevels.constFind(module);
		if (it != d->moduleLevels.cend()) global = Level(qBound(0, it.value(), kLevelCount - 1));
	}
	return Categories::passes(category, level, global);
}

void Engine::setContext(const QString &key, const QString &value)
{
	std::lock_guard<std::mutex> lock(d->ctxm);
	if (value.isEmpty()) {
		d->context.remove(key);
	} else {
		d->context.insert(key, value);
	}
}

QString Engine::context(const QString &key) const
{
	std::lock_guard<std::mutex> lock(d->ctxm);
	return d->context.value(key);
}

void Engine::addProjectName(const QString &name)
{
	if (name.trimmed().size() < 3) return; // too short to mask without hiding ordinary words
	std::unique_lock<std::shared_mutex> lock(d->cfgm);
	if (d->projectNames.contains(name)) return;
	d->projectNames << name;
	d->cfgDirty = true;
}

Redactor Engine::redactor() const
{
	std::shared_lock<std::shared_mutex> lock(d->cfgm);
	Redactor r;
	Redactor::Rules rules = d->cfg.rules;
	rules.projectNames << d->projectNames;
	r.configure(rules);
	return r;
}

bool Engine::start(const EngineConfig &config, QString *error)
{
	if (d->running) return true;
	configure(config);
	const QString session = newSessionId();
	QString err;
	QStringList unclean;
	bool ok = true;
	if (config.files) {
		ok = d->storage.open(session, config.storage, &unclean, &err);
		d->storageOpen = ok;
	}
	{
		std::lock_guard<std::mutex> lock(d->rootm);
		d->session = session;
		d->root = d->storage.stats().root.isEmpty() ? LogStorage::sub(config.storage.root.isEmpty() ? LogStorage::defaultRoot() : config.storage.root, QString())
													: d->storage.stats().root;
		d->unclean = unclean;
	}
	d->applied = config;
	{
		std::lock_guard<std::timed_mutex> lock(d->qm);
		d->stopRequested = false;
		// Events written before the start get this session's id when they are processed.
	}
	d->running = true;
	d->writer = std::thread([this] { d->loop(); });
	if (!ok && error) *error = err;
	return ok;
}

void Engine::stop(bool cleanExit)
{
	if (!d->running) return;
	{
		std::lock_guard<std::timed_mutex> lock(d->qm);
		d->stopRequested = true;
		d->qcv.notify_all();
	}
	if (d->writer.joinable()) d->writer.join();
	d->running = false;
	d->spaceCv.notify_all();
	if (d->storageOpen) {
		d->storage.close(cleanExit);
		d->storageOpen = false;
	}
	std::lock_guard<std::timed_mutex> lock(d->qm);
	d->doneCv.notify_all();
}

quint64 Engine::submit(Event &&e, bool waitForDisk)
{
	if (t_writer) {
		++d->recursive;
		return 0;
	}
	quint64 id = 0;
	{
		std::unique_lock<std::timed_mutex> lock(d->qm);
		const int cap = d->capacity.load(std::memory_order_relaxed);
		if (e.level >= Level::Error && int(d->queue.size()) >= cap * 2 && d->running) {
			// Errors are rare and matter: wait (a little) for the writer rather than lose them.
			d->spaceCv.wait_for(lock, std::chrono::milliseconds(2000), [&] { return int(d->queue.size()) < cap * 2 || !d->running; });
		}
		if (int(d->queue.size()) >= cap) {
			bool accept = false;
			if (e.level >= Level::Warning) {
				accept = int(d->queue.size()) < cap * 2;
			}
			if (!accept && !lowPriority(e.level) && d->lowInQueue > 0) {
				// Make room by dropping the oldest low-level event.
				for (auto it = d->queue.begin(); it != d->queue.end(); ++it) {
					if (lowPriority(it->level)) {
						++d->droppedBy[int(it->level)];
						++d->dropped;
						--d->lowInQueue;
						d->queue.erase(it);
						accept = true;
						break;
					}
				}
			}
			if (!accept) {
				++d->droppedBy[int(e.level)];
				++d->dropped;
				d->qcv.notify_one();
				return 0;
			}
		}
		id = d->nextId++;
		e.id = id;
		if (lowPriority(e.level)) ++d->lowInQueue;
		const bool wake = e.level >= Level::Error || waitForDisk || d->queue.size() % kWakeBatch == kWakeBatch - 1;
		d->queue.push_back(std::move(e));
		if (wake) d->qcv.notify_one();
	}
	++d->submitted;
	if (waitForDisk) flush(2000);
	return id;
}

void Engine::flush(int timeoutMs)
{
	if (t_writer || !d->running) return;
	std::unique_lock<std::timed_mutex> lock(d->qm);
	const quint64 target = d->nextId - 1;
	d->flushRequested = true;
	d->qcv.notify_all();
	d->doneCv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return d->flushedId >= target || !d->running; });
}

void Engine::Private::applyConfig()
{
	EngineConfig next;
	QStringList names;
	{
		std::unique_lock<std::shared_mutex> lock(cfgm);
		if (!cfgDirty) return;
		cfgDirty = false;
		next = cfg;
		names = projectNames;
	}
	Redactor::Rules rules = next.rules;
	rules.projectNames << names;
	redactor.configure(rules);
	if (next.files && !storageOpen) {
		QString err;
		QStringList uncleanNow;
		storageOpen = storage.open(session, next.storage, &uncleanNow, &err);
		if (!storageOpen) LogStorage::internalError(next.storage.root.isEmpty() ? LogStorage::defaultRoot() : next.storage.root, err);
	} else if (!next.files && storageOpen) {
		storage.close(true);
		storageOpen = false;
	} else if (storageOpen) {
		storage.setOptions(next.storage);
	}
	applied = next;
	std::lock_guard<std::mutex> lock(rootm);
	if (storageOpen) root = storage.stats().root;
}

void Engine::Private::ringPut(const Event &e)
{
	const unsigned slot = ringNext.fetch_add(1, std::memory_order_relaxed) % kRingSlots;
	const QByteArray text = e.toText(QStringLiteral("iso")).left(kRingSlotBytes * 2).toUtf8();
	const int n = qMin<int>(text.size(), kRingSlotBytes - 1);
	char *dst = ring[slot];
	dst[0] = 0;
	std::memcpy(dst, text.constData(), size_t(n));
	dst[n] = 0;
}

void Engine::Private::process(std::deque<Event> &batch)
{
	if (batch.empty()) return;
	QElapsedTimer timer;
	timer.start();
	QList<Event> priv, gen;
	priv.reserve(int(batch.size()));
	gen.reserve(int(batch.size()));
	QString sessionNow;
	{
		std::lock_guard<std::mutex> lock(rootm);
		sessionNow = session;
	}
	for (Event &e : batch) {
		e.session = sessionNow;
		e.utcOffsetSeconds = utcOffset;
		redactor.stripSecrets(e);
		Event g = redactor.general(e);
		ringPut(g);
		if (applied.echoStderr) {
			const QByteArray line = e.toText(applied.storage.timestampFormat).toUtf8() + '\n';
			fwrite(line.constData(), 1, size_t(line.size()), stderr);
		}
		priv << std::move(e);
		gen << std::move(g);
	}
	{
		std::lock_guard<std::mutex> lock(memm);
		const int keep = qMax(1000, applied.memoryEvents);
		for (const Event &e : std::as_const(priv)) memPrivate.push_back(e);
		for (const Event &e : std::as_const(gen)) memGeneral.push_back(e);
		while (int(memPrivate.size()) > keep) memPrivate.pop_front();
		while (int(memGeneral.size()) > keep) memGeneral.pop_front();
	}
	std::vector<std::pair<Listener, Subscription>> ls;
	std::vector<std::shared_ptr<Sink>> ss;
	{
		std::lock_guard<std::mutex> lock(lm);
		for (const auto &l : listeners) ls.push_back(l.second);
		for (const auto &s : sinks) ss.push_back(s.second);
	}
	for (const auto &l : ls) {
		const QList<Event> &events = l.second.generalOnly ? gen : priv;
		for (const Event &e : events) {
			if (e.level < l.second.minimum) continue;
			if (!l.second.categories.isEmpty() && !l.second.categories.contains(e.category)) continue;
			try {
				l.first(e);
			} catch (...) {
				LogStorage::internalError(root, QStringLiteral("A log listener threw an exception"));
			}
		}
	}
	if (storageOpen) storage.write(priv, gen);
	for (const auto &s : ss) {
		try {
			s->write(priv, gen);
		} catch (...) {
			LogStorage::internalError(root, QStringLiteral("Log output %1 threw an exception").arg(s->name()));
		}
	}
	processed += quint64(priv.size());
	const qint64 us = timer.nsecsElapsed() / 1000;
	qint64 prev = batchMaxUs.load();
	while (us > prev && !batchMaxUs.compare_exchange_weak(prev, us)) {
	}
}

void Engine::Private::loop()
{
	t_writer = true;
	utcOffset = QDateTime::currentDateTime().offsetFromUtc();
	for (;;) {
		std::deque<Event> batch;
		std::deque<std::function<void()>> todo;
		bool flushNow = false, stopping = false;
		quint64 lastInBatch = 0;
		{
			std::unique_lock<std::timed_mutex> lock(qm);
			qcv.wait_for(lock, kIdleWait, [&] { return stopRequested || flushRequested || !tasks.empty() || int(queue.size()) >= kWakeBatch; });
			if (int(queue.size()) <= kMaxBatch) {
				batch.swap(queue);
				lowInQueue = 0;
			} else {
				for (int i = 0; i < kMaxBatch; ++i) {
					if (lowPriority(queue.front().level)) --lowInQueue;
					batch.push_back(std::move(queue.front()));
					queue.pop_front();
				}
			}
			spaceCv.notify_all();
			todo.swap(tasks);
			const bool more = !queue.empty();
			flushNow = flushRequested && !more; // the flush is answered once everything asked for is written
			if (flushNow) flushRequested = false;
			stopping = stopRequested && !more;
			lastInBatch = batch.empty() ? nextId - 1 - quint64(queue.size()) : batch.back().id;
		}
		applyConfig();
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (now - lastMaintenanceMs >= kMaintenanceEveryMs) {
			utcOffset = QDateTime::currentDateTime().offsetFromUtc();
		}
		process(batch);
		for (auto &task : todo) task();
		if (flushNow || stopping || now - lastFlushMs >= qMax(50, applied.flushIntervalMs)) {
			if (storageOpen) storage.flush();
			std::vector<std::shared_ptr<Sink>> ss;
			{
				std::lock_guard<std::mutex> lock(lm);
				for (const auto &s : sinks) ss.push_back(s.second);
			}
			for (const auto &s : ss) s->flush();
			lastFlushMs = now;
			std::lock_guard<std::timed_mutex> lock(qm);
			flushedId = qMax(flushedId, lastInBatch);
			doneCv.notify_all();
		}
		if (now - lastMaintenanceMs >= kMaintenanceEveryMs) {
			lastMaintenanceMs = now;
			if (storageOpen) storage.maintenance(false);
		}
		if (storageOpen) {
			std::lock_guard<std::mutex> lock(statsm);
			storageStats = storage.stats();
		}
		if (stopping) {
			std::lock_guard<std::timed_mutex> lock(qm);
			if (queue.empty() && tasks.empty()) break;
		}
	}
	t_writer = false;
}

template<typename R> R Engine::Private::onWriter(const std::function<R()> &fn, R fallback)
{
	if (!running || t_writer) return t_writer ? fn() : fallback;
	auto promise = std::make_shared<std::promise<R>>();
	std::future<R> result = promise->get_future();
	{
		std::lock_guard<std::timed_mutex> lock(qm);
		tasks.push_back([fn, promise] { promise->set_value(fn()); });
		qcv.notify_all();
	}
	if (result.wait_for(std::chrono::seconds(120)) != std::future_status::ready) return fallback;
	return result.get();
}

bool Engine::rotate(QString *error)
{
	auto msg = std::make_shared<QString>();
	const bool ok = d->onWriter<bool>([this, msg] { return d->storageOpen && d->storage.rotate(msg.get()); }, false);
	if (error) *error = *msg;
	return ok;
}

int Engine::compress(QString *error)
{
	auto msg = std::make_shared<QString>();
	const int n = d->onWriter<int>([this, msg] { return d->storageOpen ? d->storage.compressOld(msg.get()) : 0; }, 0);
	if (error) *error = *msg;
	return n;
}

int Engine::clean(bool all, QString *error)
{
	auto msg = std::make_shared<QString>();
	const int n = d->onWriter<int>([this, all, msg] { return d->storageOpen ? d->storage.clean(all, msg.get()) : 0; }, 0);
	if (error) *error = *msg;
	return n;
}

void Engine::maintenance()
{
	d->onWriter<bool>(
		[this] {
			if (d->storageOpen) d->storage.maintenance(true);
			return true;
		},
		false);
}

QList<Event> Engine::recent(bool privateLog, quint64 afterId, int max) const
{
	std::lock_guard<std::mutex> lock(d->memm);
	const std::deque<Event> &mem = privateLog ? d->memPrivate : d->memGeneral;
	auto it = std::upper_bound(mem.begin(), mem.end(), afterId, [](quint64 id, const Event &e) { return id < e.id; });
	QList<Event> out;
	out.reserve(qMin<int>(max, int(mem.end() - it)));
	for (; it != mem.end() && out.size() < max; ++it) out << *it;
	return out;
}

quint64 Engine::lastId() const
{
	std::lock_guard<std::mutex> lock(d->memm);
	return d->memGeneral.empty() ? 0 : d->memGeneral.back().id;
}

void Engine::clearMemory()
{
	std::lock_guard<std::mutex> lock(d->memm);
	d->memPrivate.clear();
	d->memGeneral.clear();
}

EngineStats Engine::stats() const
{
	EngineStats s;
	s.submitted = d->submitted;
	s.processed = d->processed;
	s.dropped = d->dropped;
	s.recursive = d->recursive;
	for (int i = 0; i < kLevelCount; ++i) s.droppedByLevel[i] = d->droppedBy[i];
	s.batchMaxUs = d->batchMaxUs;
	s.queueCapacity = d->capacity;
	{
		std::lock_guard<std::timed_mutex> lock(d->qm);
		s.queueDepth = int(d->queue.size());
	}
	std::lock_guard<std::mutex> lock(d->statsm);
	s.storage = d->storageStats;
	return s;
}

int Engine::subscribe(const Listener &listener, const Subscription &options)
{
	std::lock_guard<std::mutex> lock(d->lm);
	const int id = d->nextListener++;
	d->listeners[id] = { listener, options };
	return id;
}

void Engine::unsubscribe(int id)
{
	std::lock_guard<std::mutex> lock(d->lm);
	d->listeners.erase(id);
}

int Engine::addSink(std::shared_ptr<Sink> sink)
{
	std::lock_guard<std::mutex> lock(d->lm);
	const int id = d->nextListener++;
	d->sinks[id] = std::move(sink);
	return id;
}

void Engine::removeSink(int id)
{
	std::lock_guard<std::mutex> lock(d->lm);
	d->sinks.erase(id);
}

int Engine::crashTail(char *out, int capacity) const
{
	int used = 0;
	const unsigned next = d->ringNext.load(std::memory_order_relaxed);
	const unsigned first = next > unsigned(kRingSlots) ? next - kRingSlots : 0;
	for (unsigned i = first; i < next && used < capacity - 1; ++i) {
		const char *line = d->ring[i % kRingSlots];
		const int len = int(strnlen(line, kRingSlotBytes));
		const int n = qMin(len, capacity - 2 - used);
		if (n <= 0) break;
		std::memcpy(out + used, line, size_t(n));
		used += n;
		out[used++] = '\n';
	}
	if (used < capacity) out[used] = 0;
	return used;
}

void Engine::emergencyDump(const char *path, int timeoutMs)
{
	std::unique_lock<std::timed_mutex> lock(d->qm, std::defer_lock);
	if (!lock.try_lock_for(std::chrono::milliseconds(timeoutMs))) return;
	if (d->queue.empty()) return;
	QFile f(QString::fromLocal8Bit(path));
	if (!f.open(QIODevice::Append)) return;
	f.write("\n--- Events still waiting to be written ---\n");
	Redactor r = redactor();
	for (Event &e : d->queue) {
		r.stripSecrets(e);
		f.write(r.general(e).toText(QStringLiteral("iso")).toUtf8() + '\n');
	}
}

} // namespace Log
