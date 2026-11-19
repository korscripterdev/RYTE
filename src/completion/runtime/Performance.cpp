#include "completion/runtime/Performance.h"

#include <QThread>

#include <algorithm>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <sys/sysctl.h>
#include <sys/types.h>
#else
#include <unistd.h>
#endif

namespace Completion {

Profile Profile::forLevel(Level level)
{
	Profile p;
	p.level = level;
	switch (level) {
	case Eco:
		p.firstPassMs = 60;
		p.budgetMs = 400;
		p.windowBefore = 60000;
		p.windowAfter = 8000;
		p.projectFiles = 3000;
		p.indexMemory = 16ll << 20;
		p.outlineChars = 1 << 20;
		p.listLimit = 50;
		p.retrieval = false;
		break;
	case Balanced:
		break;
	case Full:
		p.windowBefore = 600000;
		p.windowAfter = 40000;
		p.projectFiles = 50000;
		p.indexMemory = 64ll << 20;
		p.outlineChars = 8 << 20;
		p.listLimit = 120;
		p.threads = 2;
		break;
	}
	return p;
}

QString Profile::name() const
{
	return level == Eco ? QStringLiteral("Eco") : level == Full ? QStringLiteral("Full") : QStringLiteral("Balanced");
}

AdaptivePerformance::AdaptivePerformance(Mode mode)
	: m_mode(mode)
	, m_level(Profile::Balanced)
{
	m_level = baseLevel();
}

qint64 AdaptivePerformance::physicalMemory()
{
#if defined(Q_OS_WIN)
	MEMORYSTATUSEX status;
	status.dwLength = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? qint64(status.ullTotalPhys) : 0;
#elif defined(Q_OS_MACOS)
	int64_t bytes = 0;
	size_t size = sizeof(bytes);
	return sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? qint64(bytes) : 0;
#else
	const long pages = sysconf(_SC_PHYS_PAGES);
	const long pageSize = sysconf(_SC_PAGE_SIZE);
	return pages > 0 && pageSize > 0 ? qint64(pages) * pageSize : 0;
#endif
}

int AdaptivePerformance::cpuCount()
{
	return qMax(1, QThread::idealThreadCount());
}

Profile::Level AdaptivePerformance::machineLevel()
{
	const qint64 memory = physicalMemory();
	const qint64 gb = 1ll << 30;
	if (memory > 0 && memory < 6 * gb) {
		return Profile::Eco;
	}
	if ((memory > 0 && memory < 16 * gb) || cpuCount() < 4) {
		return Profile::Balanced;
	}
	return Profile::Full;
}

Profile::Level AdaptivePerformance::baseLevel() const
{
	switch (m_mode) {
	case Mode::Eco:
		return Profile::Eco;
	case Mode::Balanced:
		return Profile::Balanced;
	case Mode::Full:
		return Profile::Full;
	case Mode::Auto:
		break;
	}
	return machineLevel();
}

void AdaptivePerformance::setMode(Mode mode)
{
	QMutexLocker lock(&m_mutex);
	m_mode = mode;
	m_level = baseLevel();
	m_recent.clear();
	m_fastStreak = 0;
}

AdaptivePerformance::Mode AdaptivePerformance::mode() const
{
	QMutexLocker lock(&m_mutex);
	return m_mode;
}

Profile AdaptivePerformance::current() const
{
	QMutexLocker lock(&m_mutex);
	return Profile::forLevel(m_level);
}

void AdaptivePerformance::record(qint64 fullPassMs)
{
	QMutexLocker lock(&m_mutex);
	if (m_mode != Mode::Auto) {
		return; // a level the user chose stays
	}
	m_recent << fullPassMs;
	if (m_recent.size() > 32) {
		m_recent.removeFirst();
	}
	if (m_recent.size() < 16) {
		return;
	}
	QList<qint64> sorted = m_recent;
	std::sort(sorted.begin(), sorted.end());
	const qint64 p95 = sorted.at(int(sorted.size() * 0.95) - 1);
	const int budget = Profile::forLevel(m_level).budgetMs;
	if (p95 > budget * 7 / 10 && m_level > Profile::Eco) {
		m_level = Profile::Level(m_level - 1);
		m_recent.clear();
		m_fastStreak = 0;
	} else if (p95 < budget * 15 / 100 && m_level < baseLevel()) {
		if (++m_fastStreak >= 200) {
			m_level = Profile::Level(m_level + 1);
			m_recent.clear();
			m_fastStreak = 0;
		}
	} else {
		m_fastStreak = 0;
	}
}

} // namespace Completion
