#pragma once

#include "profiler/Profile.h"

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <memory>

// Runs a program under a sampling profiler and reads the result into a Profile.
//   Python scripts: RYTE's own sampler (a thread that records the main thread's stack every
//   millisecond), so it works with any Python 3 and needs nothing installed.
//   Native programs: /usr/bin/sample on macOS, perf on Linux. Not available on Windows.
class ProfileRunner : public QObject
{
	Q_OBJECT

public:
	explicit ProfileRunner(QObject *parent = nullptr);
	~ProfileRunner() override;

	void startPython(const QString &python, const QProcessEnvironment &env, const QString &script, const QStringList &args, const QString &workingDir);
	void startNative(const QString &program, const QStringList &args, const QString &workingDir);
	// Ends the program; what was sampled until then is still shown.
	void stop();
	bool isRunning() const;

	static bool nativeAvailable(QString *why = nullptr);
	static QByteArray pythonSampler();

signals:
	void output(const QString &text);
	void finished(const Profile &profile, const QString &error);

private:
	void watch(QProcess *process);
	void done();

	std::unique_ptr<QTemporaryDir> m_dir;
	QProcess *m_target = nullptr;  // the program (native) or the Python process
	QProcess *m_sampler = nullptr; // sample / perf
	enum class Kind { Python, Sample, Perf } m_kind = Kind::Python;
	bool m_finished = false;
};
