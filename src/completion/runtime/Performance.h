#pragma once

#include <QList>
#include <QMutex>
#include <QString>

namespace Completion {

// How much work one request may do. Chosen from the machine's memory and adjusted from measured
// latency, so the engine stays responsive on an 8 GB laptop without a GPU.
struct Profile {
	enum Level : quint8 { Eco, Balanced, Full };
	Level level = Balanced;
	int firstPassMs = 100;		 // the quick pass (local names) answers within this
	int budgetMs = 1000;		 // the full pass stops here
	int windowBefore = 200000;	 // characters analyzed before the caret
	int windowAfter = 20000;	 // and after it
	int projectFiles = 20000;	 // files the project index keeps
	qint64 indexMemory = 48ll << 20;
	int outlineChars = 4 << 20;	 // files larger than this get no whole-file outline
	int listLimit = 80;
	bool retrieval = true;		 // project line retrieval
	int threads = 1;			 // worker threads for requests

	static Profile forLevel(Level level);
	QString name() const;
};

class AdaptivePerformance
{
public:
	enum class Mode : quint8 { Auto, Eco, Balanced, Full };
	explicit AdaptivePerformance(Mode mode = Mode::Auto);

	void setMode(Mode mode);
	Mode mode() const;
	Profile current() const;
	// Feeds the latency of a full pass; steps down when the 95th percentile nears the budget and
	// back up when it has been far below it for a while.
	void record(qint64 fullPassMs);

	// Total physical memory in bytes (0 when unknown).
	static qint64 physicalMemory();
	static int cpuCount();
	// The level the machine supports: < 6 GB → Eco, < 16 GB → Balanced, else Full.
	static Profile::Level machineLevel();
	// The engine's whole memory budget (index, outlines, caches, learning).
	static constexpr qint64 kMemoryBudget = 96ll << 20;

private:
	Profile::Level baseLevel() const;

	mutable QMutex m_mutex;
	Mode m_mode;
	Profile::Level m_level;
	QList<qint64> m_recent;
	int m_fastStreak = 0;
};

} // namespace Completion
