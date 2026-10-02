#include "terminal/Pty.h"

#include <QCoreApplication>
#include <QDir>
#include <QPointer>
#include <QTimer>

#ifdef Q_OS_WIN
#include <QWinEventNotifier>
#include <qt_windows.h>
#include <thread>
#else
#include <QSocketNotifier>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#if defined(Q_OS_MACOS)
#include <util.h>
#else
#include <pty.h>
#endif
extern char **environ;
#endif

// ===========================================================================
// Windows: ConPTY
// ===========================================================================
#ifdef Q_OS_WIN

#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE ProcThreadAttributeValue(22, FALSE, TRUE, FALSE)
#endif

namespace {

using HPCON_ = void *;
using CreatePseudoConsoleFn = HRESULT(WINAPI *)(COORD, HANDLE, HANDLE, DWORD, HPCON_ *);
using ResizePseudoConsoleFn = HRESULT(WINAPI *)(HPCON_, COORD);
using ClosePseudoConsoleFn = void(WINAPI *)(HPCON_);

struct ConPtyApi {
	CreatePseudoConsoleFn create = nullptr;
	ResizePseudoConsoleFn resize = nullptr;
	ClosePseudoConsoleFn close = nullptr;
	ConPtyApi()
	{
		HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
		if (kernel) {
			create = reinterpret_cast<CreatePseudoConsoleFn>(GetProcAddress(kernel, "CreatePseudoConsole"));
			resize = reinterpret_cast<ResizePseudoConsoleFn>(GetProcAddress(kernel, "ResizePseudoConsole"));
			close = reinterpret_cast<ClosePseudoConsoleFn>(GetProcAddress(kernel, "ClosePseudoConsole"));
		}
	}
	bool ok() const { return create && resize && close; }
};

const ConPtyApi &api()
{
	static const ConPtyApi a;
	return a;
}

// Quotes one argument the way CommandLineToArgvW reads it.
QString quoteArgument(const QString &arg)
{
	if (!arg.isEmpty() && !arg.contains(QLatin1Char(' ')) && !arg.contains(QLatin1Char('\t')) && !arg.contains(QLatin1Char('"'))) {
		return arg;
	}
	QString out = QStringLiteral("\"");
	int backslashes = 0;
	for (const QChar c : arg) {
		if (c == QLatin1Char('\\')) {
			++backslashes;
			continue;
		}
		if (c == QLatin1Char('"')) {
			out += QString(backslashes * 2 + 1, QLatin1Char('\\'));
		} else {
			out += QString(backslashes, QLatin1Char('\\'));
		}
		backslashes = 0;
		out += c;
	}
	out += QString(backslashes * 2, QLatin1Char('\\'));
	out += QLatin1Char('"');
	return out;
}

} // namespace

struct Pty::Private {
	HPCON_ console = nullptr;
	HANDLE input = INVALID_HANDLE_VALUE;  // we write here
	HANDLE output = INVALID_HANDLE_VALUE; // we read here
	HANDLE process = nullptr;
	HANDLE job = nullptr;
	QWinEventNotifier *exitNotifier = nullptr;
	std::thread reader;
	int exitCode = 0;
	bool exited = false;

	void closeConsole()
	{
		if (console) {
			api().close(console);
			console = nullptr;
		}
	}
};

bool Pty::isSupported()
{
	return api().ok();
}

Pty::Pty(QObject *parent)
	: QObject(parent)
	, d(new Private)
{
}

Pty::~Pty()
{
	if (d->exitNotifier) {
		d->exitNotifier->setEnabled(false);
	}
	if (d->process && !d->exited) {
		TerminateProcess(d->process, 1);
	}
	d->closeConsole(); // ends the reader thread's ReadFile
	if (d->reader.joinable()) {
		d->reader.join();
	}
	if (d->input != INVALID_HANDLE_VALUE) {
		CloseHandle(d->input);
	}
	if (d->output != INVALID_HANDLE_VALUE) {
		CloseHandle(d->output);
	}
	if (d->process) {
		CloseHandle(d->process);
	}
	if (d->job) {
		CloseHandle(d->job);
	}
	delete d;
}

bool Pty::start(const QString &program, const QStringList &arguments, const QString &workingDirectory, const QProcessEnvironment &environment, int columns, int rows)
{
	if (!api().ok()) {
		m_error = tr("This version of Windows has no pseudo console (ConPTY).");
		return false;
	}
	HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
	if (!CreatePipe(&inRead, &inWrite, nullptr, 0) || !CreatePipe(&outRead, &outWrite, nullptr, 0)) {
		m_error = tr("Could not create pipes.");
		return false;
	}
	const COORD size { SHORT(qBound(2, columns, 1000)), SHORT(qBound(1, rows, 500)) };
	if (FAILED(api().create(size, inRead, outWrite, 0, &d->console))) {
		CloseHandle(inRead);
		CloseHandle(inWrite);
		CloseHandle(outRead);
		CloseHandle(outWrite);
		m_error = tr("Could not create the pseudo console.");
		return false;
	}
	CloseHandle(inRead);
	CloseHandle(outWrite);
	d->input = inWrite;
	d->output = outRead;

	SIZE_T attrSize = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
	QByteArray attrBuffer(int(attrSize), 0);
	auto *attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuffer.data());
	InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize);
	UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, d->console, sizeof(d->console), nullptr, nullptr);

	STARTUPINFOEXW si {};
	si.StartupInfo.cb = sizeof(STARTUPINFOEXW);
	si.lpAttributeList = attrs;

	// A single argument starting with \x01 is a raw command line tail (cmd.exe /s /c "...").
	QString commandLine = quoteArgument(QDir::toNativeSeparators(program));
	if (arguments.size() == 1 && arguments.first().startsWith(QChar(1))) {
		commandLine += QLatin1Char(' ') + arguments.first().mid(1);
	} else {
		for (const QString &a : arguments) {
			commandLine += QLatin1Char(' ') + quoteArgument(a);
		}
	}
	std::wstring cmd = commandLine.toStdWString();
	std::wstring cwd = QDir::toNativeSeparators(workingDirectory).toStdWString();

	std::wstring envBlock;
	for (const QString &entry : environment.toStringList()) {
		envBlock += entry.toStdWString();
		envBlock.push_back(L'\0');
	}
	envBlock.push_back(L'\0');

	PROCESS_INFORMATION pi {};
	const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
		envBlock.data(), workingDirectory.isEmpty() ? nullptr : cwd.c_str(), &si.StartupInfo, &pi);
	DeleteProcThreadAttributeList(attrs);
	if (!ok) {
		m_error = tr("Could not start %1 (error %2).").arg(program).arg(GetLastError());
		d->closeConsole();
		return false;
	}
	// Kill the whole tree with the job when the terminal is closed.
	d->job = CreateJobObjectW(nullptr, nullptr);
	if (d->job) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
		info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(d->job, JobObjectExtendedLimitInformation, &info, sizeof(info));
		AssignProcessToJobObject(d->job, pi.hProcess);
	}
	ResumeThread(pi.hThread);
	CloseHandle(pi.hThread);
	d->process = pi.hProcess;
	m_pid = pi.dwProcessId;
	m_running = true;

	QPointer<Pty> self(this);
	HANDLE output = d->output;
	d->reader = std::thread([self, output] {
		char buffer[16384];
		for (;;) {
			DWORD read = 0;
			if (!ReadFile(output, buffer, sizeof(buffer), &read, nullptr) || read == 0) {
				break;
			}
			const QByteArray chunk(buffer, int(read));
			QMetaObject::invokeMethod(
				qApp, [self, chunk] {
					if (self) {
						emit self->dataReceived(chunk);
					}
				},
				Qt::QueuedConnection);
		}
		QMetaObject::invokeMethod(
			qApp, [self] {
				if (self && self->d->exited) {
					self->handleExit(self->d->exitCode);
				}
			},
			Qt::QueuedConnection);
	});

	d->exitNotifier = new QWinEventNotifier(d->process, this);
	connect(d->exitNotifier, &QWinEventNotifier::activated, this, [this] {
		d->exitNotifier->setEnabled(false);
		DWORD code = 0;
		GetExitCodeProcess(d->process, &code);
		d->exitCode = int(code);
		d->exited = true;
		// Closing the console flushes the remaining output; the reader then reports the exit.
		d->closeConsole();
	});
	return true;
}

void Pty::write(const QByteArray &data)
{
	if (d->input == INVALID_HANDLE_VALUE || !m_running) {
		return;
	}
	DWORD written = 0;
	WriteFile(d->input, data.constData(), DWORD(data.size()), &written, nullptr);
}

void Pty::resize(int columns, int rows)
{
	if (d->console) {
		api().resize(d->console, COORD { SHORT(qBound(2, columns, 1000)), SHORT(qBound(1, rows, 500)) });
	}
}

void Pty::terminate()
{
	if (!m_running) {
		return;
	}
	write(QByteArrayLiteral("\x03"));
	QPointer<Pty> self(this);
	QTimer::singleShot(400, this, [self] {
		if (self && self->m_running && self->d->process) {
			if (self->d->job) {
				TerminateJobObject(self->d->job, 1);
			} else {
				TerminateProcess(self->d->process, 1);
			}
		}
	});
}

bool Pty::hasForegroundJob() const
{
	return false;
}

// ===========================================================================
// macOS / Linux: forkpty
// ===========================================================================
#else

struct Pty::Private {
	int master = -1;
	QSocketNotifier *notifier = nullptr;
	QTimer *reaper = nullptr;
};

bool Pty::isSupported()
{
	return true;
}

Pty::Pty(QObject *parent)
	: QObject(parent)
	, d(new Private)
{
}

Pty::~Pty()
{
	if (d->notifier) {
		d->notifier->setEnabled(false);
	}
	if (m_running && m_pid > 0) {
		::kill(-pid_t(m_pid), SIGHUP);
		::kill(pid_t(m_pid), SIGHUP);
		int status = 0;
		if (::waitpid(pid_t(m_pid), &status, WNOHANG) == 0) {
			// Reap it later so it does not linger as a zombie.
			const pid_t pid = pid_t(m_pid);
			QTimer::singleShot(1500, [pid] {
				int s = 0;
				if (::waitpid(pid, &s, WNOHANG) == 0) {
					::kill(pid, SIGKILL);
					::waitpid(pid, &s, 0);
				}
			});
		}
	}
	if (d->master >= 0) {
		::close(d->master);
	}
	delete d;
}

bool Pty::start(const QString &program, const QStringList &arguments, const QString &workingDirectory, const QProcessEnvironment &environment, int columns, int rows)
{
	struct winsize ws {};
	ws.ws_col = (unsigned short)qBound(2, columns, 1000);
	ws.ws_row = (unsigned short)qBound(1, rows, 500);

	// Everything the child needs is prepared before fork().
	QList<QByteArray> argStorage;
	argStorage << program.toLocal8Bit();
	for (const QString &a : arguments) {
		argStorage << a.toLocal8Bit();
	}
	std::vector<char *> argv;
	for (QByteArray &a : argStorage) {
		argv.push_back(a.data());
	}
	argv.push_back(nullptr);
	QList<QByteArray> envStorage;
	for (const QString &e : environment.toStringList()) {
		envStorage << e.toLocal8Bit();
	}
	std::vector<char *> envp;
	for (QByteArray &e : envStorage) {
		envp.push_back(e.data());
	}
	envp.push_back(nullptr);
	const QByteArray cwd = workingDirectory.toLocal8Bit();

	int master = -1;
	const pid_t pid = ::forkpty(&master, nullptr, nullptr, &ws);
	if (pid < 0) {
		m_error = tr("Could not create a pseudo terminal: %1").arg(QString::fromLocal8Bit(strerror(errno)));
		return false;
	}
	if (pid == 0) {
		// Child.
		if (!cwd.isEmpty()) {
			if (::chdir(cwd.constData()) != 0) {
				// keep going in the inherited folder
			}
		}
		for (int sig : { SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGCHLD, SIGTSTP, SIGTTIN, SIGTTOU }) {
			::signal(sig, SIG_DFL);
		}
		environ = envp.data();
		::execvp(argv[0], argv.data());
		const char msg[] = "\r\nRYTE: could not start the program\r\n";
		::write(STDERR_FILENO, msg, sizeof(msg) - 1);
		::_exit(127);
	}
	d->master = master;
	::fcntl(master, F_SETFL, ::fcntl(master, F_GETFL) | O_NONBLOCK);
	::fcntl(master, F_SETFD, FD_CLOEXEC);
	m_pid = pid;
	m_running = true;

	d->notifier = new QSocketNotifier(master, QSocketNotifier::Read, this);
	connect(d->notifier, &QSocketNotifier::activated, this, [this] {
		char buffer[16384];
		QByteArray data;
		for (;;) {
			const ssize_t n = ::read(d->master, buffer, sizeof(buffer));
			if (n > 0) {
				data.append(buffer, int(n));
				if (data.size() > 1 << 20) {
					break;
				}
				continue;
			}
			if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
				break;
			}
			// EOF / EIO: the child side is gone.
			d->notifier->setEnabled(false);
			break;
		}
		if (!data.isEmpty()) {
			emit dataReceived(data);
		}
	});

	// Poll for the exit status (SIGCHLD handling would interfere with QProcess).
	d->reaper = new QTimer(this);
	d->reaper->setInterval(100);
	connect(d->reaper, &QTimer::timeout, this, [this] {
		int status = 0;
		const pid_t r = ::waitpid(pid_t(m_pid), &status, WNOHANG);
		if (r != pid_t(m_pid)) {
			return;
		}
		d->reaper->stop();
		// Drain what is left.
		char buffer[16384];
		QByteArray data;
		ssize_t n;
		while ((n = ::read(d->master, buffer, sizeof(buffer))) > 0) {
			data.append(buffer, int(n));
		}
		if (!data.isEmpty()) {
			emit dataReceived(data);
		}
		const int code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1);
		handleExit(code);
	});
	d->reaper->start();
	return true;
}

void Pty::write(const QByteArray &data)
{
	if (d->master < 0 || !m_running) {
		return;
	}
	qsizetype offset = 0;
	int spins = 0;
	while (offset < data.size() && spins < 200) {
		const ssize_t n = ::write(d->master, data.constData() + offset, size_t(data.size() - offset));
		if (n > 0) {
			offset += n;
			spins = 0;
		} else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
			++spins;
			::usleep(1000);
		} else {
			break;
		}
	}
}

void Pty::resize(int columns, int rows)
{
	if (d->master < 0) {
		return;
	}
	struct winsize ws {};
	ws.ws_col = (unsigned short)qBound(2, columns, 1000);
	ws.ws_row = (unsigned short)qBound(1, rows, 500);
	::ioctl(d->master, TIOCSWINSZ, &ws);
}

void Pty::terminate()
{
	if (!m_running || m_pid <= 0) {
		return;
	}
	const pid_t pid = pid_t(m_pid);
	::kill(-pid, SIGHUP);
	::kill(pid, SIGHUP);
	QPointer<Pty> self(this);
	QTimer::singleShot(800, this, [self, pid] {
		if (self && self->m_running) {
			::kill(-pid, SIGKILL);
			::kill(pid, SIGKILL);
		}
	});
}

bool Pty::hasForegroundJob() const
{
	if (d->master < 0 || !m_running) {
		return false;
	}
	const pid_t group = ::tcgetpgrp(d->master);
	return group > 0 && group != pid_t(m_pid);
}

#endif

void Pty::handleExit(int exitCode)
{
	if (!m_running) {
		return;
	}
	m_running = false;
	emit finished(exitCode);
}
