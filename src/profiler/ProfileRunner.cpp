#include "profiler/ProfileRunner.h"

#include <QFile>
#include <QStandardPaths>

#ifndef Q_OS_WIN
#include <csignal>
#endif

// The Python sampler: runs the script as __main__ while a thread records the main thread's
// stack every millisecond, then writes {"duration", "samples", "stacks": [[[name, file, line]…], count]}.
// The switch interval is lowered so the sampler gets the GIL about as often as it asks.
QByteArray ProfileRunner::pythonSampler()
{
	return QByteArrayLiteral(R"PY(
import collections, json, os, runpy, sys, threading, time
out, script = sys.argv[1], sys.argv[2]
sys.argv = sys.argv[2:]
me = os.path.abspath(__file__)
main = threading.get_ident()
counts = collections.Counter()
stop = threading.Event()
running = []  # samples only while the script runs, not while the sampler starts or stops

def sample():
    while not stop.is_set():
        frame = sys._current_frames().get(main)
        stack = []
        while frame is not None:
            code = frame.f_code
            # runpy may be frozen ("<frozen runpy>"), so it is known by module name
            if frame.f_globals.get('__name__') != 'runpy' and os.path.abspath(code.co_filename) != me:
                stack.append((code.co_name, code.co_filename, frame.f_lineno))
            frame = frame.f_back
        if stack and running:
            counts[tuple(reversed(stack))] += 1
        time.sleep(0.001)

sys.setswitchinterval(0.001)
sys.path.insert(0, os.path.dirname(os.path.abspath(script)))
thread = threading.Thread(target=sample, daemon=True)
started = time.time()
thread.start()
try:
    running.append(True)
    runpy.run_path(script, run_name='__main__')
finally:
    running.clear()
    stop.set()
    thread.join()
    with open(out, 'w', encoding='utf-8') as f:
        json.dump({'duration': time.time() - started, 'samples': sum(counts.values()),
                   'stacks': [[[list(fr) for fr in stack], n] for stack, n in counts.items()]}, f)
)PY");
}

ProfileRunner::ProfileRunner(QObject *parent)
	: QObject(parent)
{
}

ProfileRunner::~ProfileRunner()
{
	for (QProcess *p : { m_target, m_sampler }) {
		if (p) {
			p->disconnect(this);
			p->kill();
			p->waitForFinished(2000);
		}
	}
}

bool ProfileRunner::nativeAvailable(QString *why)
{
#if defined(Q_OS_MACOS)
	if (QFile::exists(QStringLiteral("/usr/bin/sample"))) {
		return true;
	}
	if (why) {
		*why = tr("/usr/bin/sample was not found.");
	}
	return false;
#elif defined(Q_OS_LINUX)
	if (!QStandardPaths::findExecutable(QStringLiteral("perf")).isEmpty()) {
		return true;
	}
	if (why) {
		*why = tr("perf was not found. Install it with your distribution's linux-tools or perf package.");
	}
	return false;
#else
	if (why) {
		*why = tr("Profiling native programs is available on macOS and Linux; Python scripts can be profiled here.");
	}
	return false;
#endif
}

bool ProfileRunner::isRunning() const
{
	return !m_finished && (m_target || m_sampler);
}

void ProfileRunner::watch(QProcess *process)
{
	process->setProcessChannelMode(QProcess::MergedChannels);
	connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
		emit output(QString::fromUtf8(process->readAllStandardOutput()));
	});
}

void ProfileRunner::startPython(const QString &python, const QProcessEnvironment &env, const QString &script, const QStringList &args, const QString &workingDir)
{
	m_kind = Kind::Python;
	m_dir = std::make_unique<QTemporaryDir>();
	QFile sampler(m_dir->filePath(QStringLiteral("ryte_sampler.py")));
	if (!m_dir->isValid() || !sampler.open(QIODevice::WriteOnly) || sampler.write(pythonSampler()) < 0) {
		m_finished = true;
		emit finished(Profile(), tr("Could not write the sampler to a temporary folder."));
		return;
	}
	sampler.close();
	m_target = new QProcess(this);
	m_target->setProcessEnvironment(env);
	m_target->setWorkingDirectory(workingDir);
	watch(m_target);
	connect(m_target, &QProcess::finished, this, &ProfileRunner::done);
	connect(m_target, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			done();
		}
	});
	m_target->start(python, QStringList { QStringLiteral("-u"), sampler.fileName(), m_dir->filePath(QStringLiteral("profile.json")), script } + args);
}

void ProfileRunner::startNative(const QString &program, const QStringList &args, const QString &workingDir)
{
	m_dir = std::make_unique<QTemporaryDir>();
	QString why;
	if (!nativeAvailable(&why) || !m_dir->isValid()) {
		m_finished = true;
		emit finished(Profile(), why.isEmpty() ? tr("Could not make a temporary folder.") : why);
		return;
	}
	m_target = new QProcess(this);
	m_target->setWorkingDirectory(workingDir);
	watch(m_target);
	connect(m_target, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			done();
		}
	});
#ifdef Q_OS_MACOS
	m_kind = Kind::Sample;
	connect(m_target, &QProcess::started, this, [this] {
		// Samples every millisecond until the program ends (a day at most); -mayDie reads the
		// symbols right away, so a program that exits still gets names.
		m_sampler = new QProcess(this);
		m_sampler->setProcessChannelMode(QProcess::MergedChannels);
		connect(m_sampler, &QProcess::finished, this, &ProfileRunner::done);
		m_sampler->start(QStringLiteral("/usr/bin/sample"), { QString::number(m_target->processId()), QStringLiteral("86400"), QStringLiteral("1"),
			QStringLiteral("-mayDie"), QStringLiteral("-file"), m_dir->filePath(QStringLiteral("sample.txt")) });
	});
	connect(m_target, &QProcess::finished, this, [this] {
		if (!m_sampler) {
			done();
		}
	});
	m_target->start(program, args);
#else
	// shortcut: perf is read but not run in RYTE's own tests (they run on macOS); check it on Linux
	m_kind = Kind::Perf;
	connect(m_target, &QProcess::finished, this, [this] {
		m_sampler = new QProcess(this);
		connect(m_sampler, &QProcess::finished, this, &ProfileRunner::done);
		m_sampler->start(QStringLiteral("perf"), { QStringLiteral("script"), QStringLiteral("-i"), m_dir->filePath(QStringLiteral("perf.data")) });
	});
	m_target->start(QStringLiteral("perf"), QStringList { QStringLiteral("record"), QStringLiteral("-F"), QStringLiteral("999"), QStringLiteral("-g"),
		QStringLiteral("-o"), m_dir->filePath(QStringLiteral("perf.data")), QStringLiteral("--"), program } + args);
#endif
}

void ProfileRunner::stop()
{
	if (!m_target || m_target->state() == QProcess::NotRunning) {
		return;
	}
#ifdef Q_OS_WIN
	m_target->kill(); // shortcut: on Windows a stopped Python script leaves no samples; a console Ctrl+C event would keep them
#else
	// Python: KeyboardInterrupt, and the sampler writes what it has. perf: stops recording and
	// writes its file. A native program under sample: ends, and sample reports.
	::kill(static_cast<pid_t>(m_target->processId()), m_kind == Kind::Sample ? SIGTERM : SIGINT);
#endif
}

void ProfileRunner::done()
{
	if (m_finished) {
		return;
	}
	m_finished = true;
	Profile profile;
	QString error;
	switch (m_kind) {
	case Kind::Python: {
		QFile file(m_dir->filePath(QStringLiteral("profile.json")));
		if (m_target->error() == QProcess::FailedToStart) {
			error = tr("Python could not be started: %1").arg(m_target->errorString());
		} else if (!file.open(QIODevice::ReadOnly)) {
			error = tr("The script ended without leaving samples (exit code %1).").arg(m_target->exitCode());
		} else {
			profile = Profile::fromPythonJson(file.readAll(), &error);
		}
		break;
	}
	case Kind::Sample: {
		QFile file(m_dir->filePath(QStringLiteral("sample.txt")));
		if (m_target->error() == QProcess::FailedToStart) {
			error = tr("The program could not be started: %1").arg(m_target->errorString());
		} else if (!file.open(QIODevice::ReadOnly)) {
			const QString said = m_sampler ? QString::fromUtf8(m_sampler->readAll()).trimmed() : QString();
			error = tr("The program ended before it could be sampled.") + (said.isEmpty() ? QString() : QLatin1Char('\n') + said);
		} else {
			profile = Profile::fromSampleText(QString::fromUtf8(file.readAll()));
		}
		break;
	}
	case Kind::Perf:
		if (m_target->error() == QProcess::FailedToStart) {
			error = tr("perf could not be started: %1").arg(m_target->errorString());
		} else {
			profile = Profile::fromPerfScript(QString::fromUtf8(m_sampler->readAllStandardOutput()));
			if (profile.isEmpty()) {
				error = QString::fromUtf8(m_sampler->readAllStandardError()).trimmed();
			}
		}
		break;
	}
	if (error.isEmpty() && profile.isEmpty()) {
		error = tr("No samples were taken: the program ended too quickly.");
	}
	emit finished(profile, error);
}
