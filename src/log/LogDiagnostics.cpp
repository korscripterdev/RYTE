#include "log/LogDiagnostics.h"

#include "log/Log.h"
#include "log/LogCategories.h"
#include "log/LogEngine.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QStorageInfo>
#include <QSysInfo>
#include <QThread>
#include <QTimer>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#elif defined(Q_OS_MACOS)
#include <mach/mach.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace Log::Diagnostics {

qint64 totalMemoryBytes()
{
#if defined(Q_OS_WIN)
	MEMORYSTATUSEX status = {};
	status.dwLength = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? qint64(status.ullTotalPhys) : -1;
#elif defined(Q_OS_MACOS)
	int64_t bytes = 0;
	size_t size = sizeof(bytes);
	return sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? qint64(bytes) : -1;
#else
	const long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGE_SIZE);
	return pages > 0 && page > 0 ? qint64(pages) * page : -1;
#endif
}

ProcessUsage process()
{
	ProcessUsage u;
#if defined(Q_OS_WIN)
	PROCESS_MEMORY_COUNTERS pmc = {};
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
		u.residentBytes = qint64(pmc.WorkingSetSize);
		u.peakBytes = qint64(pmc.PeakWorkingSetSize);
	}
	FILETIME created, exited, kernel, user;
	if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
		const auto ms = [](const FILETIME &t) { return qint64((quint64(t.dwHighDateTime) << 32 | t.dwLowDateTime) / 10000); };
		u.cpuMs = ms(kernel) + ms(user);
	}
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	if (snap != INVALID_HANDLE_VALUE) {
		THREADENTRY32 te = {};
		te.dwSize = sizeof(te);
		int n = 0;
		const DWORD pid = GetCurrentProcessId();
		for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
			if (te.th32OwnerProcessID == pid) ++n;
		}
		CloseHandle(snap);
		u.threads = n;
	}
#elif defined(Q_OS_MACOS)
	mach_task_basic_info info = {};
	mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
	if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, task_info_t(&info), &count) == KERN_SUCCESS) {
		u.residentBytes = qint64(info.resident_size);
		u.peakBytes = qint64(info.resident_size_max);
	}
	thread_act_array_t threads;
	mach_msg_type_number_t threadCount = 0;
	if (task_threads(mach_task_self(), &threads, &threadCount) == KERN_SUCCESS) {
		u.threads = int(threadCount);
		for (mach_msg_type_number_t i = 0; i < threadCount; ++i) mach_port_deallocate(mach_task_self(), threads[i]);
		vm_deallocate(mach_task_self(), vm_address_t(threads), threadCount * sizeof(thread_act_t));
	}
	rusage ru = {};
	if (getrusage(RUSAGE_SELF, &ru) == 0) u.cpuMs = qint64(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000 + (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000;
#else
	QFile status(QStringLiteral("/proc/self/status"));
	if (status.open(QIODevice::ReadOnly)) {
		const QList<QByteArray> lines = status.readAll().split('\n');
		for (const QByteArray &line : lines) {
			const auto kb = [&] { return line.mid(line.indexOf(':') + 1).trimmed().split(' ').value(0).toLongLong() * 1024; };
			if (line.startsWith("VmRSS:")) u.residentBytes = kb();
			if (line.startsWith("VmHWM:")) u.peakBytes = kb();
			if (line.startsWith("Threads:")) u.threads = line.mid(8).trimmed().toInt();
		}
	}
	rusage ru = {};
	if (getrusage(RUSAGE_SELF, &ru) == 0) u.cpuMs = qint64(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000 + (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000;
#endif
	return u;
}

QJsonObject system()
{
	QJsonObject o;
	o.insert(QStringLiteral("ryteVersion"), QCoreApplication::applicationVersion());
	o.insert(QStringLiteral("qtVersion"), QString::fromLatin1(qVersion()));
	o.insert(QStringLiteral("os"), QSysInfo::prettyProductName());
	o.insert(QStringLiteral("kernel"), QSysInfo::kernelType() + QLatin1Char(' ') + QSysInfo::kernelVersion());
	o.insert(QStringLiteral("cpuArchitecture"), QSysInfo::currentCpuArchitecture());
	o.insert(QStringLiteral("buildArchitecture"), QSysInfo::buildCpuArchitecture());
	o.insert(QStringLiteral("buildAbi"), QSysInfo::buildAbi());
	o.insert(QStringLiteral("cpuCount"), QThread::idealThreadCount());
	o.insert(QStringLiteral("memoryBytes"), double(totalMemoryBytes()));
	o.insert(QStringLiteral("locale"), QLocale().name());
	o.insert(QStringLiteral("timeZone"), QString::fromUtf8(QDateTime::currentDateTime().timeZone().id()));
	return o;
}

QJsonObject report()
{
	Engine &engine = Engine::instance();
	QJsonObject o;
	o.insert(QStringLiteral("created"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
	o.insert(QStringLiteral("session"), engine.session());
	o.insert(QStringLiteral("system"), system());
	const ProcessUsage u = process();
	o.insert(QStringLiteral("process"), QJsonObject { { "pid", double(QCoreApplication::applicationPid()) }, { "residentBytes", double(u.residentBytes) },
											{ "peakBytes", double(u.peakBytes) }, { "cpuMs", double(u.cpuMs) }, { "threads", u.threads } });
	const EngineStats s = engine.stats();
	QJsonObject dropped;
	for (int i = 0; i < kLevelCount; ++i) {
		if (s.droppedByLevel[i]) dropped.insert(QString::fromLatin1(levelName(Level(i))), double(s.droppedByLevel[i]));
	}
	o.insert(QStringLiteral("engine"), QJsonObject { { "submitted", double(s.submitted) }, { "processed", double(s.processed) }, { "dropped", double(s.dropped) },
										   { "droppedByLevel", dropped }, { "ignoredRecursive", double(s.recursive) }, { "queueDepth", s.queueDepth },
										   { "queueCapacity", s.queueCapacity }, { "longestBatchUs", double(s.batchMaxUs) } });
	QStorageInfo disk(s.storage.root.isEmpty() ? engine.root() : s.storage.root);
	o.insert(QStringLiteral("storage"), QJsonObject { { "bytesWritten", double(s.storage.bytesWritten) }, { "eventsWritten", double(s.storage.eventsWritten) },
											{ "writeErrors", s.storage.writeErrors }, { "rotations", s.storage.rotations }, { "compressed", s.storage.compressed },
											{ "cleaned", s.storage.cleaned }, { "lowDisk", s.storage.lowDisk }, { "paused", s.storage.stopped },
											{ "fallbackFolder", s.storage.fallback }, { "folderBytes", double(LogStorage::folderSize(engine.root())) },
											{ "diskFreeBytes", double(disk.bytesAvailable()) } });
	const EngineConfig c = engine.config();
	QJsonObject levels;
	for (auto it = c.categoryLevels.cbegin(); it != c.categoryLevels.cend(); ++it) levels.insert(it.key(), QString::fromLatin1(levelName(Level(it.value()))));
	QJsonObject modules;
	for (auto it = c.moduleLevels.cbegin(); it != c.moduleLevels.cend(); ++it) modules.insert(it.key(), QString::fromLatin1(levelName(Level(it.value()))));
	o.insert(QStringLiteral("settings"), QJsonObject { { "files", c.files }, { "level", QString::fromLatin1(levelName(c.level)) }, { "privateLog", c.storage.privateLog },
											 { "generalLog", c.storage.generalLog }, { "categoryLevels", levels }, { "moduleLevels", modules },
											 { "disabledCategories", QJsonArray::fromStringList(c.disabledCategories) }, { "maxFileBytes", double(c.storage.maxFileBytes) },
											 { "maxTotalBytes", double(c.storage.maxTotalBytes) }, { "retentionDays", c.storage.retentionDays },
											 { "compress", c.storage.compress }, { "flushIntervalMs", c.flushIntervalMs }, { "queueSize", c.queueSize },
											 { "detailed", c.detailed } });
	QJsonArray cats;
	for (const Categories::Category &cat : Categories::all()) {
		cats.append(QJsonObject { { "name", cat.name }, { "owner", cat.owner }, { "enabled", cat.enabled } });
	}
	o.insert(QStringLiteral("categories"), cats);
	o.insert(QStringLiteral("uncleanSessions"), QJsonArray::fromStringList(engine.uncleanSessions()));
	o.insert(QStringLiteral("brokenFiles"), QJsonArray::fromStringList(LogStorage::verify(engine.root())));
	return o;
}

QString writeReport(QString *error)
{
	Engine &engine = Engine::instance();
	const QString dir = LogStorage::sub(engine.root(), QStringLiteral("diagnostics"));
	QDir().mkpath(dir);
	const QString path = dir + QLatin1Char('/') + engine.session() + QStringLiteral("-") + QDateTime::currentDateTime().toString(QStringLiteral("HHmmss")) + QStringLiteral(".json");
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		if (error) *error = f.errorString();
		return QString();
	}
	f.write(QJsonDocument(report()).toJson(QJsonDocument::Indented));
	return path;
}

Sampler::Sampler(QObject *parent)
	: QObject(parent)
	, m_timer(new QTimer(this))
{
	connect(m_timer, &QTimer::timeout, this, &Sampler::sample);
}

void Sampler::setEnabled(bool enabled, int intervalMs)
{
	if (!enabled) {
		m_timer->stop();
		return;
	}
	m_timer->start(qMax(1000, intervalMs));
	sample();
}

void Sampler::sample()
{
	const ProcessUsage u = process();
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	if (u.residentBytes >= 0) {
		Log::write(Level::Verbose, QStringLiteral("Memory"), QStringLiteral("Memory in use: %1 MB").arg(double(u.residentBytes) / (1024 * 1024), 0, 'f', 1),
			{ QStringLiteral("diagnostics"), QJsonObject { { "residentBytes", double(u.residentBytes) }, { "peakBytes", double(u.peakBytes) }, { "threads", u.threads } } });
	}
	if (u.cpuMs >= 0 && m_lastCpuMs >= 0 && now > m_lastWallMs) {
		const double percent = 100.0 * double(u.cpuMs - m_lastCpuMs) / double(now - m_lastWallMs);
		Log::write(Level::Verbose, QStringLiteral("CPU"), QStringLiteral("CPU use: %1%").arg(percent, 0, 'f', 1),
			{ QStringLiteral("diagnostics"), QJsonObject { { "percent", percent }, { "cpuMs", double(u.cpuMs) }, { "cores", QThread::idealThreadCount() } } });
	}
	m_lastCpuMs = u.cpuMs;
	m_lastWallMs = now;
	const EngineStats s = Engine::instance().stats();
	Log::write(Level::Verbose, QStringLiteral("Performance"), QStringLiteral("Logging: %1 events, %2 dropped, queue %3/%4").arg(s.processed).arg(s.dropped).arg(s.queueDepth).arg(s.queueCapacity),
		{ QStringLiteral("diagnostics"), QJsonObject { { "events", double(s.processed) }, { "dropped", double(s.dropped) }, { "longestBatchUs", double(s.batchMaxUs) } } });
}

} // namespace Log::Diagnostics
