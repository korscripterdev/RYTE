#include "log/StackTrace.h"

#include <QString>

#include <mutex>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#elif defined(__GLIBC__) || defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD)
#include <cxxabi.h>
#include <execinfo.h>
#define RYTE_HAVE_EXECINFO 1
#endif

namespace Log::StackTrace {

namespace {

#if defined(Q_OS_WIN)
std::mutex g_symMutex; // DbgHelp is single-threaded
bool g_symReady = false;

void ensureSymbols()
{
	if (g_symReady) return;
	SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
	g_symReady = SymInitialize(GetCurrentProcess(), nullptr, TRUE);
}

QString frameText(void *address)
{
	const DWORD64 addr = DWORD64(address);
	alignas(SYMBOL_INFOW) char buffer[sizeof(SYMBOL_INFOW) + 512 * sizeof(wchar_t)] = {};
	auto *symbol = reinterpret_cast<SYMBOL_INFOW *>(buffer);
	symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);
	symbol->MaxNameLen = 511;
	QString text;
	DWORD64 displacement = 0;
	if (g_symReady && SymFromAddrW(GetCurrentProcess(), addr, &displacement, symbol)) {
		text = QString::fromWCharArray(symbol->Name);
		IMAGEHLP_LINEW64 line = {};
		line.SizeOfStruct = sizeof(line);
		DWORD lineDisplacement = 0;
		if (SymGetLineFromAddrW64(GetCurrentProcess(), addr, &lineDisplacement, &line)) {
			QString file = QString::fromWCharArray(line.FileName).replace(QLatin1Char('\\'), QLatin1Char('/'));
			const int src = file.lastIndexOf(QLatin1String("/src/"));
			if (src >= 0) file = file.mid(src + 5);
			text += QStringLiteral(" (%1:%2)").arg(file).arg(line.LineNumber);
		}
	}
	HMODULE module = nullptr;
	wchar_t path[MAX_PATH] = {};
	if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(address), &module)
		&& GetModuleFileNameW(module, path, MAX_PATH)) {
		QString name = QString::fromWCharArray(path);
		name = name.mid(name.lastIndexOf(QLatin1Char('\\')) + 1);
		const QString offset = QStringLiteral("%1+0x%2").arg(name).arg(quint64(addr - DWORD64(module)), 0, 16);
		text = text.isEmpty() ? offset : text + QStringLiteral(" [") + offset + QLatin1Char(']');
	}
	return text.isEmpty() ? QStringLiteral("0x%1").arg(quint64(addr), 0, 16) : text;
}
#elif defined(RYTE_HAVE_EXECINFO)
QString demangled(const char *line)
{
	// "module(mangled+0x12) [0x...]" (Linux) or "3 module 0x... mangled + 18" (macOS)
	QString s = QString::fromLocal8Bit(line);
#if defined(Q_OS_MACOS)
	const QStringList parts = s.simplified().split(QLatin1Char(' '));
	if (parts.size() >= 4) {
		int status = 0;
		char *name = abi::__cxa_demangle(parts.at(3).toLatin1().constData(), nullptr, nullptr, &status);
		if (status == 0 && name) {
			s = QString::fromLatin1(name) + QStringLiteral(" [") + parts.at(1) + QLatin1Char(']');
			free(name);
		}
	}
#else
	const int open = s.indexOf(QLatin1Char('(')), plus = s.indexOf(QLatin1Char('+'), open);
	if (open >= 0 && plus > open + 1) {
		int status = 0;
		char *name = abi::__cxa_demangle(s.mid(open + 1, plus - open - 1).toLatin1().constData(), nullptr, nullptr, &status);
		if (status == 0 && name) {
			s = QString::fromLatin1(name) + QStringLiteral(" [") + s.left(open).section(QLatin1Char('/'), -1) + s.mid(plus, s.indexOf(QLatin1Char(')'), plus) - plus) + QLatin1Char(']');
			free(name);
		}
	}
#endif
	return s;
}
#endif

} // namespace

void prepare()
{
#if defined(Q_OS_WIN)
	std::lock_guard<std::mutex> lock(g_symMutex);
	ensureSymbols();
#elif defined(RYTE_HAVE_EXECINFO)
	// backtrace() loads libgcc on first use, which allocates: do it now, not in a signal handler.
	void *frames[2];
	backtrace(frames, 2);
#endif
}

int captureRaw(void **frames, int maxFrames)
{
#if defined(Q_OS_WIN)
	return int(CaptureStackBackTrace(1, DWORD(qMin(maxFrames, 62)), frames, nullptr));
#elif defined(RYTE_HAVE_EXECINFO)
	return backtrace(frames, maxFrames);
#else
	Q_UNUSED(frames);
	Q_UNUSED(maxFrames);
	return 0;
#endif
}

QStringList symbolize(void *const *frames, int count)
{
	QStringList out;
#if defined(Q_OS_WIN)
	std::lock_guard<std::mutex> lock(g_symMutex);
	ensureSymbols();
	for (int i = 0; i < count; ++i) out << frameText(frames[i]);
#elif defined(RYTE_HAVE_EXECINFO)
	char **lines = backtrace_symbols(frames, count);
	if (!lines) return out;
	for (int i = 0; i < count; ++i) out << demangled(lines[i]);
	free(lines);
#else
	for (int i = 0; i < count; ++i) out << QStringLiteral("0x%1").arg(quintptr(frames[i]), 0, 16);
#endif
	return out;
}

QStringList capture(int skip, int maxFrames)
{
	void *frames[64];
	const int n = captureRaw(frames, qBound(1, maxFrames + skip + 1, 64));
	const int from = qMin(n, skip + 1); // this function too
	return symbolize(frames + from, n - from);
}

} // namespace Log::StackTrace
