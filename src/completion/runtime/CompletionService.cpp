#include "completion/runtime/CompletionService.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QThread>

namespace Completion {

CompletionService::CompletionService(QObject *parent)
	: QObject(parent)
	, m_engine(&m_index, &m_learning, &m_performance)
{
	qRegisterMetaType<Completion::Result>("Completion::Result");
	m_pool.setMaxThreadCount(m_performance.current().threads);
	m_pool.setExpiryTimeout(30000);
	m_indexPool.setMaxThreadCount(1);
	m_indexPool.setThreadPriority(QThread::LowPriority);
	m_scanTimer.setSingleShot(true);
	connect(&m_scanTimer, &QTimer::timeout, this, &CompletionService::runScan);
	m_saveTimer.setInterval(60000);
	connect(&m_saveTimer, &QTimer::timeout, this, &CompletionService::saveData);
	m_saveTimer.start();
}

CompletionService::~CompletionService()
{
	m_scanCancel.cancel();
	{
		QMutexLocker lock(&m_mutex);
		for (auto &r : m_running) {
			r.second.cancel();
		}
	}
	m_pool.waitForDone();
	m_indexPool.waitForDone();
	saveData();
}

QString CompletionService::learningFile() const
{
	return m_settings.dataDir.isEmpty() ? QString() : QDir(m_settings.dataDir).filePath(QStringLiteral("completion-learning.json"));
}

QString CompletionService::indexCacheFile(const QString &root) const
{
	if (m_settings.cacheDir.isEmpty() || root.isEmpty()) {
		return QString();
	}
	const QByteArray hash = QCryptographicHash::hash(QDir::cleanPath(root).toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
	return QDir(m_settings.cacheDir).filePath(QStringLiteral("completion-index-%1.bin").arg(QString::fromLatin1(hash)));
}

void CompletionService::configure(const Settings &settings)
{
	const bool dataChanged = settings.dataDir != m_settings.dataDir;
	const bool indexChanged = settings.projectIndex != m_settings.projectIndex || settings.excludes != m_settings.excludes
		|| settings.cacheDir != m_settings.cacheDir || settings.performance != m_settings.performance;
	m_settings = settings;
	m_performance.setMode(settings.performance);
	m_pool.setMaxThreadCount(m_performance.current().threads);
	m_learning.setEnabled(settings.learning);
	if (dataChanged && !learningFile().isEmpty()) {
		m_learning.load(learningFile());
	}
	CompletionEngine::Options options;
	options.synthesis = settings.synthesis;
	options.prediction = settings.prediction;
	options.retrieval = settings.retrieval;
	options.projectSymbols = settings.projectIndex;
	options.minimumConfidence = settings.minimumConfidence;
	m_engine.setOptions(options);
	if (indexChanged && !m_root.isEmpty()) {
		const QString root = m_root;
		m_root.clear();
		setProjectRoot(root);
	}
}

CompletionService::Settings CompletionService::settings() const
{
	return m_settings;
}

QString CompletionService::projectRoot() const
{
	return m_root;
}

void CompletionService::setProjectRoot(const QString &root)
{
	if (root == m_root) {
		return;
	}
	m_scanCancel.cancel();
	m_indexPool.waitForDone();
	if (!m_root.isEmpty()) {
		m_index.saveCache();
	}
	m_root = root;
	const Profile profile = m_performance.current();
	ProjectIndex::Options options;
	options.root = root;
	options.excludes = m_settings.excludes;
	options.maxFiles = profile.projectFiles;
	options.memoryBudget = profile.indexMemory;
	options.cacheFile = indexCacheFile(root);
	options.retrievalLines = m_settings.retrieval && profile.retrieval;
	m_index.setOptions(options);
	m_engine.clearCaches();
	if (root.isEmpty() || !m_settings.projectIndex || !m_settings.enabled) {
		m_index.clear();
		return;
	}
	scheduleScan(300);
}

void CompletionService::scheduleScan(int delayMs)
{
	m_scanTimer.start(delayMs);
}

void CompletionService::runScan()
{
	if (m_scanning.exchange(true)) {
		return;
	}
	m_scanCancel = Cancellation(10 * 60 * 1000); // a scan may take minutes on a huge tree; it yields to cancel()
	const Cancellation cancel = m_scanCancel;
	QPointer<CompletionService> self(this);
	m_indexPool.start([this, self, cancel] {
		if (m_index.stats().files == 0) {
			m_index.loadCache();
		}
		const int parsed = m_index.scan(cancel);
		if (parsed > 0 && !cancel.cancelled()) {
			m_index.saveCache();
		}
		m_scanning = false;
		if (self) {
			QMetaObject::invokeMethod(self, &CompletionService::indexChanged, Qt::QueuedConnection);
		}
	});
}

void CompletionService::waitForIndex(int timeoutMs)
{
	if (m_scanTimer.isActive()) {
		m_scanTimer.stop();
		runScan();
	}
	m_indexPool.waitForDone(timeoutMs);
}

int CompletionService::request(const Request &request)
{
	const int ticket = m_nextTicket++;
	if (!m_settings.enabled) {
		return ticket;
	}
	const Profile profile = m_performance.current();
	Cancellation cancel(qMin(request.budgetMs, profile.budgetMs));
	// One running request per document and mode: the list and the ghost text don't cancel each other.
	const QString key = request.filePath + QLatin1Char('|') + QString::number(int(request.mode));
	{
		QMutexLocker lock(&m_mutex);
		auto it = m_running.find(key);
		if (it != m_running.end()) {
			it->second.cancel(); // typing on: the older request is useless now
		}
		m_running.insert(key, qMakePair(ticket, cancel));
	}
	QPointer<CompletionService> self(this);
	m_pool.start([this, self, request, cancel, ticket, profile, key] {
		QElapsedTimer timer;
		timer.start();
		const auto current = [&] {
			QMutexLocker lock(&m_mutex);
			const auto it = m_running.constFind(key);
			return it != m_running.cend() && it->first == ticket;
		};
		const Cancellation quick = cancel.stage(profile.firstPassMs);
		Result first = m_engine.complete(request, CompletionEngine::Stage::Quick, quick);
		m_quality.latency(timer.elapsed(), true);
		if (cancel.cancelled() || !current()) {
			return;
		}
		first.elapsedMs = timer.elapsed();
		if (self && !first.candidates.isEmpty()) {
			QMetaObject::invokeMethod(self, [self, ticket, first] {
				if (self) {
					emit self->completed(ticket, first);
				}
			}, Qt::QueuedConnection);
		}
		Result full = m_engine.complete(request, CompletionEngine::Stage::Full, cancel);
		const qint64 elapsed = timer.elapsed();
		m_quality.latency(elapsed, false);
		m_performance.record(elapsed);
		if (cancel.cancelled() || !current()) {
			return;
		}
		full.elapsedMs = elapsed;
		{
			QMutexLocker lock(&m_mutex);
			m_running.remove(key);
		}
		if (self) {
			QMetaObject::invokeMethod(self, [self, ticket, full] {
				if (self) {
					emit self->completed(ticket, full);
				}
			}, Qt::QueuedConnection);
		}
	});
	return ticket;
}

void CompletionService::cancel(int ticket)
{
	QMutexLocker lock(&m_mutex);
	for (auto it = m_running.begin(); it != m_running.end(); ++it) {
		if (it->first == ticket) {
			it->second.cancel();
			m_running.erase(it);
			return;
		}
	}
}

Result CompletionService::completeNow(const Request &request)
{
	QElapsedTimer timer;
	timer.start();
	const Cancellation cancel(qMin(request.budgetMs, m_performance.current().budgetMs));
	Result r = m_engine.complete(request, CompletionEngine::Stage::Full, cancel);
	r.elapsedMs = timer.elapsed();
	m_quality.latency(r.elapsedMs, false);
	return r;
}

std::optional<CompletionEngine::Description> CompletionService::describe(const Request &request)
{
	return m_settings.enabled ? m_engine.describe(request) : std::nullopt;
}

void CompletionService::documentSaved(const QString &path, const QString &text)
{
	if (!m_settings.enabled || !m_settings.projectIndex || m_root.isEmpty() || !QDir::cleanPath(path).startsWith(QDir::cleanPath(m_root))) {
		return;
	}
	const QString rel = QDir(m_root).relativeFilePath(path);
	if (m_index.excluded(rel, false)) {
		return;
	}
	m_indexPool.start([this, path, text] { m_index.updateFile(path, text); });
}

void CompletionService::accepted(const Request &request, const Candidate &candidate)
{
	m_quality.accepted(candidate);
	m_learning.accepted(request.languageId, candidate.context, candidate);
}

void CompletionService::rejected(const Request &request, const Candidate &candidate)
{
	m_quality.rejected(candidate);
	m_learning.rejected(request.languageId, candidate.context, candidate);
}

void CompletionService::shown(const Candidate &candidate)
{
	m_quality.shown(candidate);
}

void CompletionService::clearLearning()
{
	m_learning.clear();
	m_quality.clear();
	if (!learningFile().isEmpty()) {
		QFile::remove(learningFile());
	}
}

void CompletionService::saveData()
{
	if (!learningFile().isEmpty() && m_learning.enabled()) {
		m_learning.save(learningFile());
	}
}

CompletionService::Status CompletionService::status() const
{
	Status s;
	s.profile = m_performance.current().name();
	s.index = m_index.stats();
	s.memoryBytes = s.index.bytes + m_engine.cacheBytes() + qint64(m_learning.size()) * 96;
	s.first = m_quality.percentiles(true);
	s.full = m_quality.percentiles(false);
	s.learned = m_learning.size();
	s.indexing = m_scanning;
	return s;
}

} // namespace Completion
