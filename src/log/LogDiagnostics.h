#pragma once

#include <QJsonObject>
#include <QObject>

class QTimer;

// What a diagnostics report and a crash report say about the system and RYTE's process.
namespace Log::Diagnostics {

struct ProcessUsage {
	qint64 residentBytes = -1; // working set / resident set
	qint64 peakBytes = -1;
	qint64 cpuMs = -1; // user + system time so far
	int threads = -1;
};

QJsonObject system();	// RYTE and Qt versions, OS, architecture, CPUs, memory, locale
ProcessUsage process(); // this process now
qint64 totalMemoryBytes();

// The Log Center's diagnostics report: system, process, engine and storage statistics, categories,
// the logging settings. Written to diagnostics/<session>-<time>.json; returns the path.
QString writeReport(QString *error);
QJsonObject report();

// Detailed diagnostics mode: memory and CPU events every `intervalMs` (Performance, Memory, CPU).
class Sampler : public QObject
{
	Q_OBJECT
public:
	explicit Sampler(QObject *parent = nullptr);
	void setEnabled(bool enabled, int intervalMs = 30000);

private:
	void sample();
	QTimer *m_timer;
	qint64 m_lastCpuMs = -1;
	qint64 m_lastWallMs = 0;
};

} // namespace Log::Diagnostics
