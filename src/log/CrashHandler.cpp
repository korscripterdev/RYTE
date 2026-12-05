#include "log/CrashHandler.h"

#include "log/LogDiagnostics.h"
#include "log/LogEngine.h"
#include "log/LogStorage.h"
#include "log/StackTrace.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSysInfo>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <exception>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace Log::CrashHandler {

namespace {

constexpr int kPathBytes = 2048;
constexpr int kNoteBytes = 512;
constexpr int kTailBytes = 64 * 1024;

char g_path[kPathBytes] = {};	// crashes/<session>-crash.txt (UTF-8; wide on Windows below)
char g_header[1024] = {};		// version, OS, architecture, session
char g_activity[kNoteBytes] = {};
char g_extensions[kNoteBytes] = {};
char g_project[kNoteBytes] = {};
char g_studio[64] = {};
char g_tail[kTailBytes] = {};
std::atomic<bool> g_installed { false };
std::atomic_flag g_inCrash = ATOMIC_FLAG_INIT;
#if defined(Q_OS_WIN)
wchar_t g_wpath[kPathBytes] = {};
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
#else
char *g_altStack = nullptr;
struct sigaction g_previous[32];
const int kSignals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP };
#endif
std::terminate_handler g_previousTerminate = nullptr;

void copyTo(char *dst, int size, const QByteArray &src)
{
	const int n = qMin<int>(src.size(), size - 1);
	std::memcpy(dst, src.constData(), size_t(n));
	dst[n] = 0;
}

// ---- Signal-safe writing ----------------------------------------------------------------------

struct Out {
#if defined(Q_OS_WIN)
	HANDLE h = INVALID_HANDLE_VALUE;
#else
	int fd = -1;
#endif
	bool ok() const
	{
#if defined(Q_OS_WIN)
		return h != INVALID_HANDLE_VALUE;
#else
		return fd >= 0;
#endif
	}
	void put(const char *s, size_t n)
	{
		if (!ok() || !n) return;
#if defined(Q_OS_WIN)
		DWORD written = 0;
		WriteFile(h, s, DWORD(n), &written, nullptr);
#else
		while (n) {
			const ssize_t w = ::write(fd, s, n);
			if (w <= 0) return;
			s += w;
			n -= size_t(w);
		}
#endif
	}
	void put(const char *s) { put(s, strlen(s)); }
	void num(unsigned long long v, int base = 10)
	{
		char buf[32];
		int i = 31;
		buf[i] = 0;
		if (!v) buf[--i] = '0';
		while (v && i > 0) {
			const int digit = int(v % unsigned(base));
			buf[--i] = char(digit < 10 ? '0' + digit : 'a' + digit - 10);
			v /= unsigned(base);
		}
		put(buf + i);
	}
	void close()
	{
#if defined(Q_OS_WIN)
		if (ok()) CloseHandle(h);
		h = INVALID_HANDLE_VALUE;
#else
		if (ok()) ::close(fd);
		fd = -1;
#endif
	}
};

Out openReport()
{
	Out o;
#if defined(Q_OS_WIN)
	o.h = CreateFileW(g_wpath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (o.ok()) SetFilePointer(o.h, 0, nullptr, FILE_END);
#else
	o.fd = ::open(g_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
#endif
	return o;
}

void writeSafePart(Out &o, const char *what, unsigned long long code, void *const *frames, int frameCount)
{
	o.put("RYTE crash report\n=================\n");
	o.put(g_header);
	o.put("Crash: ");
	o.put(what);
	if (code) {
		o.put(" (code 0x");
		o.num(code, 16);
		o.put(")");
	}
	o.put("\n");
#if defined(Q_OS_WIN)
	SYSTEMTIME t;
	GetSystemTime(&t);
	o.put("Time (UTC): ");
	o.num(t.wYear);
	o.put("-");
	if (t.wMonth < 10) o.put("0");
	o.num(t.wMonth);
	o.put("-");
	if (t.wDay < 10) o.put("0");
	o.num(t.wDay);
	o.put(" ");
	if (t.wHour < 10) o.put("0");
	o.num(t.wHour);
	o.put(":");
	if (t.wMinute < 10) o.put("0");
	o.num(t.wMinute);
	o.put(":");
	if (t.wSecond < 10) o.put("0");
	o.num(t.wSecond);
	o.put("\nThread: ");
	o.num(GetCurrentThreadId());
	PROCESS_MEMORY_COUNTERS pmc = {};
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
		o.put("\nMemory: ");
		o.num(pmc.WorkingSetSize / (1024 * 1024));
		o.put(" MB in use, peak ");
		o.num(pmc.PeakWorkingSetSize / (1024 * 1024));
		o.put(" MB");
	}
#else
	o.put("Time (seconds since 1970): ");
	o.num((unsigned long long)time(nullptr));
	o.put("\nProcess: ");
	o.num((unsigned long long)getpid());
	rusage ru;
	if (getrusage(RUSAGE_SELF, &ru) == 0) {
		o.put("\nPeak memory: ");
#if defined(Q_OS_MACOS)
		o.num((unsigned long long)ru.ru_maxrss / (1024 * 1024));
#else
		o.num((unsigned long long)ru.ru_maxrss / 1024);
#endif
		o.put(" MB");
	}
#endif
	o.put("\nStudio: ");
	o.put(g_studio);
	o.put("\nProject: ");
	o.put(g_project);
	o.put("\nDoing: ");
	o.put(g_activity);
	o.put("\nActive extensions: ");
	o.put(g_extensions);
	o.put("\nRecoverable: no; unsaved files come back from RYTE's backups (hot exit) at the next start when that is on\n");
	o.put("\nStack (addresses):\n");
	for (int i = 0; i < frameCount; ++i) {
		o.put("  #");
		o.num((unsigned long long)i);
		o.put(" 0x");
		o.num((unsigned long long)(quintptr)frames[i], 16);
		o.put("\n");
	}
	o.put("\nLast log events (general log):\n");
	const int n = Engine::instance().crashTail(g_tail, kTailBytes);
	o.put(g_tail, size_t(n));
}

// After the safe part is on disk: things that allocate, which may fail in a broken process.
void writeUnsafePart(Out &o, void *const *frames, int frameCount)
{
	const QStringList names = StackTrace::symbolize(frames, frameCount);
	if (!names.isEmpty()) {
		o.put("\nStack (functions):\n");
		for (int i = 0; i < names.size(); ++i) o.put(("  #" + QByteArray::number(i) + ' ' + names.at(i).toUtf8() + '\n').constData());
	}
	o.close();
	Engine::instance().emergencyDump(g_path, 300);
}

void report(const char *what, unsigned long long code)
{
	if (g_inCrash.test_and_set()) return; // a crash while reporting: give up on the second one
	void *frames[64];
	const int count = StackTrace::captureRaw(frames, 64);
	Out o = openReport();
	writeSafePart(o, what, code, frames, count);
	writeUnsafePart(o, frames, count);
}

#if defined(Q_OS_WIN)
const char *exceptionName(DWORD code)
{
	switch (code) {
	case EXCEPTION_ACCESS_VIOLATION: return "Access violation";
	case EXCEPTION_STACK_OVERFLOW: return "Stack overflow";
	case EXCEPTION_ILLEGAL_INSTRUCTION: return "Illegal instruction";
	case EXCEPTION_INT_DIVIDE_BY_ZERO: return "Integer division by zero";
	case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "Array bounds exceeded";
	case EXCEPTION_IN_PAGE_ERROR: return "In-page error";
	case EXCEPTION_PRIV_INSTRUCTION: return "Privileged instruction";
	case EXCEPTION_DATATYPE_MISALIGNMENT: return "Misaligned data";
	case EXCEPTION_BREAKPOINT: return "Breakpoint";
	case 0xE06D7363: return "Unhandled C++ exception";
	default: return "Unhandled exception";
	}
}

LONG WINAPI exceptionFilter(EXCEPTION_POINTERS *info)
{
	const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
	report(exceptionName(code), code);
	return g_previousFilter ? g_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}
#else
const char *signalName(int sig)
{
	switch (sig) {
	case SIGSEGV: return "Segmentation fault (SIGSEGV)";
	case SIGBUS: return "Bus error (SIGBUS)";
	case SIGILL: return "Illegal instruction (SIGILL)";
	case SIGFPE: return "Arithmetic error (SIGFPE)";
	case SIGABRT: return "Aborted (SIGABRT)";
	case SIGTRAP: return "Trap (SIGTRAP)";
	default: return "Signal";
	}
}

void signalHandler(int sig, siginfo_t *, void *)
{
	report(signalName(sig), (unsigned long long)sig);
	// Let the system do what it does with this signal (core dump, crash reporter).
	if (sig >= 0 && sig < 32) sigaction(sig, &g_previous[sig], nullptr);
	raise(sig);
}
#endif

void onTerminate()
{
	QByteArray what = "Unhandled C++ exception";
	if (std::exception_ptr e = std::current_exception()) {
		try {
			std::rethrow_exception(e);
		} catch (const std::exception &ex) {
			what += ": ";
			what += ex.what();
		} catch (...) {
			what += " (not a std::exception)"; // nothing more to read from it
		}
	}
	report(what.constData(), 0);
	if (g_previousTerminate) g_previousTerminate();
	std::abort();
}

} // namespace

void note(const char *key, const QString &value)
{
	const QByteArray v = value.toUtf8();
	if (!qstrcmp(key, "activity")) copyTo(g_activity, kNoteBytes, v);
	else if (!qstrcmp(key, "extensions")) copyTo(g_extensions, kNoteBytes, v);
	else if (!qstrcmp(key, "project")) copyTo(g_project, kNoteBytes, v);
	else if (!qstrcmp(key, "studio")) copyTo(g_studio, int(sizeof(g_studio)), v);
}

void install(const QString &root, const QString &session)
{
	const QString dir = LogStorage::sub(root, QStringLiteral("crashes"));
	QDir().mkpath(dir);
	const QString path = dir + QLatin1Char('/') + session + QStringLiteral("-crash.txt");
	copyTo(g_path, kPathBytes, QFile::encodeName(path));
	const QJsonObject sys = Diagnostics::system();
	copyTo(g_header, int(sizeof(g_header)),
		QStringLiteral("RYTE %1 (Qt %2)\nSystem: %3, %4 (built for %5)\nSession: %6\n")
			.arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion()), sys.value(QStringLiteral("os")).toString(),
				sys.value(QStringLiteral("cpuArchitecture")).toString(), sys.value(QStringLiteral("buildAbi")).toString(), session)
			.toUtf8());
	StackTrace::prepare();
	if (g_installed.exchange(true)) return;
#if defined(Q_OS_WIN)
	const int n = QDir::toNativeSeparators(path).toWCharArray(g_wpath);
	g_wpath[qMin(n, kPathBytes - 1)] = 0;
	g_previousFilter = SetUnhandledExceptionFilter(exceptionFilter);
	// Room to write the report after a stack overflow.
	ULONG guarantee = 64 * 1024;
	SetThreadStackGuarantee(&guarantee);
#else
	const size_t altSize = 256 * 1024;
	g_altStack = static_cast<char *>(malloc(altSize));
	stack_t ss = {};
	ss.ss_sp = g_altStack;
	ss.ss_size = altSize;
	sigaltstack(&ss, nullptr);
	for (int sig : kSignals) {
		struct sigaction sa = {};
		sa.sa_sigaction = signalHandler;
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
		sigaction(sig, &sa, &g_previous[sig]);
	}
#endif
	g_previousTerminate = std::set_terminate(onTerminate);
}

void uninstall()
{
	if (!g_installed.exchange(false)) return;
#if defined(Q_OS_WIN)
	SetUnhandledExceptionFilter(g_previousFilter);
#else
	for (int sig : kSignals) sigaction(sig, &g_previous[sig], nullptr);
#endif
	std::set_terminate(g_previousTerminate);
}

QList<Report> reports(const QString &root)
{
	QList<Report> out;
	QDir dir(LogStorage::sub(root, QStringLiteral("crashes")));
	for (const QFileInfo &fi : dir.entryInfoList({ QStringLiteral("*.txt") }, QDir::Files, QDir::Time)) {
		Report r;
		r.path = fi.absoluteFilePath();
		r.time = fi.lastModified();
		const QString base = fi.completeBaseName();
		r.kind = base.endsWith(QLatin1String("-ended")) ? QStringLiteral("ended") : QStringLiteral("crash");
		r.session = base.left(base.lastIndexOf(QLatin1Char('-')));
		QFile f(r.path);
		if (f.open(QIODevice::ReadOnly)) {
			const QList<QByteArray> lines = f.read(8192).split('\n');
			for (const QByteArray &line : lines) {
				if (line.startsWith("Crash: ") || line.startsWith("Ended: ")) {
					r.summary = QString::fromUtf8(line.mid(7)).trimmed();
					break;
				}
			}
		}
		out << r;
	}
	return out;
}

QStringList reportUnclean(const QString &root, const QStringList &sessions)
{
	QStringList written;
	const QString dir = LogStorage::sub(root, QStringLiteral("crashes"));
	QDir().mkpath(dir);
	const QList<LogStorage::SessionInfo> all = LogStorage::sessions(root);
	for (const QString &id : sessions) {
		if (QFileInfo::exists(dir + QLatin1Char('/') + id + QStringLiteral("-crash.txt"))) continue;
		const QString path = dir + QLatin1Char('/') + id + QStringLiteral("-ended.txt");
		if (QFileInfo::exists(path)) continue;
		QStringList tail;
		for (const LogStorage::SessionInfo &s : all) {
			if (s.id != id || s.generalFiles.isEmpty()) continue;
			QFile f(s.generalFiles.constLast());
			if (!f.open(QIODevice::ReadOnly)) break;
			f.seek(qMax<qint64>(0, f.size() - 256 * 1024));
			QList<QByteArray> lines = f.readAll().split('\n');
			if (f.size() > 256 * 1024 && !lines.isEmpty()) lines.removeFirst(); // cut in the middle
			for (const QByteArray &line : std::as_const(lines)) {
				Event e;
				if (Event::fromJson(QJsonDocument::fromJson(line).object(), &e)) tail << e.toText(QStringLiteral("iso"));
			}
			while (tail.size() > 200) tail.removeFirst();
		}
		QFile out(path);
		if (!out.open(QIODevice::WriteOnly)) continue;
		QByteArray text = "RYTE crash report\n=================\nSession: " + id.toUtf8()
			+ "\nEnded: the session ended without quitting (RYTE was closed by the system, killed, lost power, or crashed where no report could be written)\n";
		text += "Found at the start of session " + Engine::instance().session().toUtf8() + "\n\nLast log events (general log):\n";
		text += tail.isEmpty() ? QByteArray("(none were saved)\n") : tail.join(QLatin1Char('\n')).toUtf8() + '\n';
		out.write(text);
		written << path;
	}
	return written;
}

QString writeTestReport(const QString &what)
{
	if (!g_path[0]) return QString();
	void *frames[64];
	const int count = StackTrace::captureRaw(frames, 64);
	Out o = openReport();
	writeSafePart(o, what.toUtf8().constData(), 0, frames, count);
	writeUnsafePart(o, frames, count);
	return QString::fromUtf8(g_path);
}

} // namespace Log::CrashHandler
