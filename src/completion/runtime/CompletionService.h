#pragma once

#include "completion/runtime/CompletionEngine.h"

#include <QObject>
#include <QThreadPool>
#include <QTimer>

namespace Completion {

// The engine for an application: requests run on a small worker pool, each one in two passes
// (a quick one within ~100 ms, then the full one), older requests of the same document are
// cancelled, and answers for an outdated document version are dropped. Owns the project index,
// the learning store and the statistics.
class CompletionService : public QObject
{
	Q_OBJECT

public:
	struct Settings {
		bool enabled = true;
		AdaptivePerformance::Mode performance = AdaptivePerformance::Mode::Auto;
		bool learning = true;
		bool projectIndex = true;
		QStringList excludes;
		double minimumConfidence = 0.5;
		bool synthesis = true;
		bool prediction = true;
		bool retrieval = true;
		QString dataDir; // learning data, statistics
		QString cacheDir; // project index caches
	};

	explicit CompletionService(QObject *parent = nullptr);
	~CompletionService() override;

	void configure(const Settings &settings);
	Settings settings() const;
	void setProjectRoot(const QString &root);
	QString projectRoot() const;

	// Starts a request; completed() is emitted with its ticket, first with a partial result, then
	// the final one (or only the final one when the quick pass already had everything).
	int request(const Request &request);
	void cancel(int ticket);
	// Synchronous, for tests and other front ends.
	Result completeNow(const Request &request);
	std::optional<CompletionEngine::Description> describe(const Request &request);

	void documentSaved(const QString &path, const QString &text);
	void accepted(const Request &request, const Candidate &candidate);
	void rejected(const Request &request, const Candidate &candidate);
	void shown(const Candidate &candidate);
	void clearLearning();
	// Waits for indexing to finish (tests).
	void waitForIndex(int timeoutMs);

	struct Status {
		QString profile;
		ProjectIndex::Stats index;
		qint64 memoryBytes = 0; // index + caches, estimated
		QualityStats::Percentiles first;
		QualityStats::Percentiles full;
		int learned = 0;
		bool indexing = false;
	};
	Status status() const;
	QualityStats &quality() { return m_quality; }
	ProjectIndex &index() { return m_index; }
	AdaptivePerformance &performance() { return m_performance; }

signals:
	void completed(int ticket, const Completion::Result &result);
	void indexChanged();

private:
	void scheduleScan(int delayMs);
	void runScan();
	void saveData();
	QString learningFile() const;
	QString indexCacheFile(const QString &root) const;

	ProjectIndex m_index;
	LearningStore m_learning;
	QualityStats m_quality;
	AdaptivePerformance m_performance;
	CompletionEngine m_engine;
	QThreadPool m_pool;		 // requests
	QThreadPool m_indexPool; // project scans
	Settings m_settings;
	QString m_root;
	int m_nextTicket = 1;
	QHash<QString, QPair<int, Cancellation>> m_running; // per document: latest ticket and its cancellation
	Cancellation m_scanCancel;
	std::atomic_bool m_scanning { false };
	QTimer m_scanTimer;
	QTimer m_saveTimer;
	mutable QMutex m_mutex;
};

} // namespace Completion

Q_DECLARE_METATYPE(Completion::Result)
