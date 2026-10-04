// ryte-exthost: runs RYTE extensions (JavaScript) in their own process.
//
// RYTE starts this program and talks to it with JSON-RPC 2.0 messages, one per
// line, over stdin / stdout. An extension that hangs or crashes only takes this
// process down; RYTE notices and restarts it. JavaScript runs in QuickJS (modern
// JavaScript: async/await, classes, spread, modules); the `ryte` API (and the
// `vscode` alias) is defined in prelude.js.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QQueue>
#include <QSysInfo>
#include <QTimer>
#include <QWaitCondition>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

extern "C" {
#include <quickjs.h>
}

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {

QMutex g_mutex;
QWaitCondition g_arrived;
QQueue<QByteArray> g_incoming;
bool g_inputClosed = false;
QMutex g_writeMutex;

void writeLine(const QByteArray &line)
{
	QMutexLocker lock(&g_writeMutex);
	std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
	std::fputc('\n', stdout);
	std::fflush(stdout);
}

void logToRyte(const QString &message)
{
	const QJsonObject o { { "jsonrpc", "2.0" }, { "method", "log" },
		{ "params", QJsonObject { { "level", "error" }, { "extension", QString() }, { "message", message } } } };
	writeLine(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString toQString(JSContext *ctx, JSValueConst v)
{
	size_t len = 0;
	const char *s = JS_ToCStringLen(ctx, &len, v);
	if (!s) {
		return QString();
	}
	const QString out = QString::fromUtf8(s, qsizetype(len));
	JS_FreeCString(ctx, s);
	return out;
}

JSValue fromQString(JSContext *ctx, const QString &s)
{
	const QByteArray utf8 = s.toUtf8();
	return JS_NewStringLen(ctx, utf8.constData(), size_t(utf8.size()));
}

QString arg(JSContext *ctx, int argc, JSValueConst *argv, int i)
{
	return i < argc ? toQString(ctx, argv[i]) : QString();
}

// Text of the pending exception, with its stack.
QString takeException(JSContext *ctx)
{
	JSValue e = JS_GetException(ctx);
	QString text = toQString(ctx, e);
	if (JS_IsError(e)) {
		JSValue stack = JS_GetPropertyStr(ctx, e, "stack");
		if (JS_IsString(stack)) {
			text += QLatin1Char('\n') + toQString(ctx, stack);
		}
		JS_FreeValue(ctx, stack);
	}
	JS_FreeValue(ctx, e);
	return text;
}

class Host : public QObject
{
	Q_OBJECT

public:
	Host()
	{
		m_rt = JS_NewRuntime();
		JS_SetMaxStackSize(m_rt, 4 * 1024 * 1024);
		JS_SetHostPromiseRejectionTracker(m_rt, &Host::rejectionTracker, this);
		m_ctx = JS_NewContext(m_rt);
		JS_SetContextOpaque(m_ctx, this);
		installBridge();
	}

	~Host() override
	{
		JS_FreeContext(m_ctx);
		JS_FreeRuntime(m_rt);
	}

	bool evaluate(const QByteArray &code, const char *fileName)
	{
		JSValue r = JS_Eval(m_ctx, code.constData(), size_t(code.size()), fileName, JS_EVAL_TYPE_GLOBAL);
		bool ok = !JS_IsException(r);
		if (!ok) {
			std::fprintf(stderr, "ryte-exthost: %s\n", qPrintable(takeException(m_ctx)));
		}
		JS_FreeValue(m_ctx, r);
		runJobs();
		return ok;
	}

	// Calls a global function the prelude defines (__dispatch, __fireTimer).
	void callGlobal(const char *name, JSValue argument)
	{
		JSValue global = JS_GetGlobalObject(m_ctx);
		JSValue fn = JS_GetPropertyStr(m_ctx, global, name);
		if (JS_IsFunction(m_ctx, fn)) {
			JSValue r = JS_Call(m_ctx, fn, global, 1, &argument);
			if (JS_IsException(r)) {
				logToRyte(takeException(m_ctx));
			}
			JS_FreeValue(m_ctx, r);
		}
		JS_FreeValue(m_ctx, fn);
		JS_FreeValue(m_ctx, global);
		JS_FreeValue(m_ctx, argument);
		runJobs();
	}

	// Promise reactions (await continuations) run here, after every entry into JavaScript.
	void runJobs()
	{
		for (;;) {
			JSContext *ctx = nullptr;
			const int r = JS_ExecutePendingJob(m_rt, &ctx);
			if (r == 0) {
				break;
			}
			if (r < 0) {
				logToRyte(takeException(ctx));
			}
		}
	}

public Q_SLOTS:
	void drain()
	{
		for (;;) {
			QByteArray line;
			{
				QMutexLocker lock(&g_mutex);
				if (!g_incoming.isEmpty()) {
					line = g_incoming.dequeue();
				} else {
					if (g_inputClosed) {
						QCoreApplication::exit(0);
					}
					return;
				}
			}
			callGlobal("__dispatch", fromQString(m_ctx, QString::fromUtf8(line)));
		}
	}

private:
	static Host *self(JSContext *ctx) { return static_cast<Host *>(JS_GetContextOpaque(ctx)); }

	static void rejectionTracker(JSContext *ctx, JSValueConst, JSValueConst reason, bool isHandled, void *)
	{
		if (isHandled) {
			return;
		}
		QString text = toQString(ctx, reason);
		if (JS_IsError(reason)) {
			JSValue stack = JS_GetPropertyStr(ctx, reason, "stack");
			if (JS_IsString(stack)) {
				text += QLatin1Char('\n') + toQString(ctx, stack);
			}
			JS_FreeValue(ctx, stack);
		}
		logToRyte(QStringLiteral("Unhandled promise rejection: ") + text);
	}

	void define(JSValue object, const char *name, JSCFunction *fn, int length)
	{
		JS_SetPropertyStr(m_ctx, object, name, JS_NewCFunction(m_ctx, fn, name, length));
	}

	void installBridge()
	{
		JSValue global = JS_GetGlobalObject(m_ctx);
		JSValue host = JS_NewObject(m_ctx);
		define(host, "send", &Host::jsSend, 1);
		define(host, "call", &Host::jsCall, 2);
		define(host, "readFile", &Host::jsReadFile, 1);
		define(host, "exists", &Host::jsExists, 1);
		define(host, "isDir", &Host::jsIsDir, 1);
		define(host, "cleanPath", &Host::jsCleanPath, 1);
		define(host, "compileCommonJs", &Host::jsCompileCommonJs, 1);
		define(host, "startTimer", &Host::jsStartTimer, 2);
		define(host, "stopTimer", &Host::jsStopTimer, 1);
		define(host, "exit", &Host::jsExit, 1);
		define(host, "environment", &Host::jsEnvironment, 0);
		JS_SetPropertyStr(m_ctx, global, "__host", host);
		JS_FreeValue(m_ctx, global);
	}

	static JSValue jsSend(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		writeLine(arg(ctx, argc, argv, 0).toUtf8());
		return JS_UNDEFINED;
	}

	// A request whose answer the script needs right away (document text, settings).
	// Other messages that arrive meanwhile stay queued for drain().
	static JSValue jsCall(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		Host *h = self(ctx);
		const QString method = arg(ctx, argc, argv, 0);
		const int id = --h->m_syncId; // negative ids: synchronous calls
		QJsonObject message { { "jsonrpc", "2.0" }, { "id", id }, { "method", method } };
		message.insert(QStringLiteral("params"), QJsonDocument::fromJson(arg(ctx, argc, argv, 1).toUtf8()).object());
		writeLine(QJsonDocument(message).toJson(QJsonDocument::Compact));
		QMutexLocker lock(&g_mutex);
		for (;;) {
			for (qsizetype i = 0; i < g_incoming.size(); ++i) {
				const QJsonObject o = QJsonDocument::fromJson(g_incoming.at(i)).object();
				if (!o.contains(QStringLiteral("method")) && o.value(QStringLiteral("id")).toInt() == id) {
					g_incoming.removeAt(i);
					QJsonObject answer;
					if (o.contains(QStringLiteral("error"))) {
						answer.insert(QStringLiteral("error"), QJsonObject { { "message", o.value("error").toObject().value("message") } });
					} else {
						answer.insert(QStringLiteral("result"), o.value(QStringLiteral("result")));
					}
					return fromQString(ctx, QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)));
				}
			}
			if (g_inputClosed || !g_arrived.wait(&g_mutex, 60000)) {
				return fromQString(ctx, QStringLiteral("{\"error\":{\"message\":\"RYTE did not answer %1\"}}").arg(method));
			}
		}
	}

	static JSValue jsReadFile(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		QFile f(arg(ctx, argc, argv, 0));
		if (!f.open(QIODevice::ReadOnly)) {
			return JS_UNDEFINED;
		}
		const QByteArray data = f.readAll();
		return JS_NewStringLen(ctx, data.constData(), size_t(data.size()));
	}

	static JSValue jsExists(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		return JS_NewBool(ctx, QFileInfo(arg(ctx, argc, argv, 0)).isFile());
	}

	static JSValue jsIsDir(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		return JS_NewBool(ctx, QFileInfo(arg(ctx, argc, argv, 0)).isDir());
	}

	static JSValue jsCleanPath(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		return fromQString(ctx, QDir::toNativeSeparators(QDir::cleanPath(arg(ctx, argc, argv, 0))));
	}

	// CommonJS: the file's code wrapped in a function (on its first line, so line
	// numbers in stack traces stay right), compiled under its own file name.
	static JSValue jsCompileCommonJs(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		const QString path = arg(ctx, argc, argv, 0);
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			return JS_ThrowTypeError(ctx, "Cannot read %s", qPrintable(path));
		}
		QByteArray code = f.readAll();
		if (code.startsWith("#!")) {
			code.insert(0, "//");
		}
		code = "(function (exports, require, module, __filename, __dirname, console) {" + code + "\n})";
		const QByteArray name = path.toUtf8();
		return JS_Eval(ctx, code.constData(), size_t(code.size()), name.constData(), JS_EVAL_TYPE_GLOBAL);
	}

	static JSValue jsStartTimer(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		Host *h = self(ctx);
		int32_t ms = 0;
		if (argc > 0) {
			JS_ToInt32(ctx, &ms, argv[0]);
		}
		const bool repeat = argc > 1 && JS_ToBool(ctx, argv[1]) > 0;
		auto *timer = new QTimer(h);
		const int id = ++h->m_timerId;
		timer->setSingleShot(!repeat);
		timer->setInterval(qMax(0, int(ms)));
		connect(timer, &QTimer::timeout, h, [h, id, repeat] {
			if (!repeat) {
				h->removeTimer(id);
			}
			h->callGlobal("__fireTimer", JS_NewInt32(h->m_ctx, id));
		});
		h->m_timers.insert(id, timer);
		timer->start();
		return JS_NewInt32(ctx, id);
	}

	static JSValue jsStopTimer(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		int32_t id = 0;
		if (argc > 0) {
			JS_ToInt32(ctx, &id, argv[0]);
		}
		self(ctx)->removeTimer(id);
		return JS_UNDEFINED;
	}

	void removeTimer(int id)
	{
		if (QTimer *t = m_timers.take(id)) {
			t->stop();
			t->deleteLater();
		}
	}

	static JSValue jsExit(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
	{
		int32_t code = 0;
		if (argc > 0) {
			JS_ToInt32(ctx, &code, argv[0]);
		}
		QCoreApplication::exit(code);
		return JS_UNDEFINED;
	}

	// Facts the API needs before RYTE answers anything: the platform here, the rest
	// (UI language, version, shell) from RYTE through RYTE_EXTHOST_ENV.
	static JSValue jsEnvironment(JSContext *ctx, JSValueConst, int, JSValueConst *)
	{
		QJsonObject o = QJsonDocument::fromJson(qgetenv("RYTE_EXTHOST_ENV")).object();
#ifdef Q_OS_WIN
		o.insert(QStringLiteral("platform"), QStringLiteral("win32"));
		o.insert(QStringLiteral("pathSeparator"), QStringLiteral("\\"));
#elif defined(Q_OS_MACOS)
		o.insert(QStringLiteral("platform"), QStringLiteral("darwin"));
		o.insert(QStringLiteral("pathSeparator"), QStringLiteral("/"));
#else
		o.insert(QStringLiteral("platform"), QStringLiteral("linux"));
		o.insert(QStringLiteral("pathSeparator"), QStringLiteral("/"));
#endif
		const QString arch = QSysInfo::currentCpuArchitecture();
		o.insert(QStringLiteral("arch"), arch == QLatin1String("x86_64") ? QStringLiteral("x64") : arch);
		o.insert(QStringLiteral("home"), QDir::toNativeSeparators(QDir::homePath()));
		o.insert(QStringLiteral("temp"), QDir::toNativeSeparators(QDir::tempPath()));
		if (!o.contains(QStringLiteral("appRoot"))) {
			o.insert(QStringLiteral("appRoot"), QDir::toNativeSeparators(QCoreApplication::applicationDirPath()));
		}
		return fromQString(ctx, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
	}

	JSRuntime *m_rt = nullptr;
	JSContext *m_ctx = nullptr;
	int m_syncId = 0;
	int m_timerId = 0;
	QHash<int, QTimer *> m_timers;
};

} // namespace

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
#endif
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("ryte-exthost"));

	Host host;

	// RYTE_EXTHOST_PRELUDE: a prelude.js on disk instead of the built-in one (working on RYTE's API).
	const QString preludeOverride = qEnvironmentVariable("RYTE_EXTHOST_PRELUDE");
	QFile prelude(preludeOverride.isEmpty() ? QStringLiteral(":/exthost/prelude.js") : preludeOverride);
	if (!prelude.open(QIODevice::ReadOnly)) {
		std::fprintf(stderr, "ryte-exthost: prelude missing\n");
		return 2;
	}
	if (!host.evaluate(prelude.readAll(), "prelude.js")) {
		return 3;
	}

	// stdin is read on its own thread; messages are handled on the main thread.
	std::thread reader([&host] {
		std::string line;
		while (std::getline(std::cin, line)) {
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			if (line.empty()) {
				continue;
			}
			{
				QMutexLocker lock(&g_mutex);
				g_incoming.enqueue(QByteArray::fromStdString(line));
				g_arrived.wakeAll();
			}
			QMetaObject::invokeMethod(&host, "drain", Qt::QueuedConnection);
		}
		QMutexLocker lock(&g_mutex);
		g_inputClosed = true;
		g_arrived.wakeAll();
		QMetaObject::invokeMethod(&host, "drain", Qt::QueuedConnection);
	});
	reader.detach();

	writeLine(QByteArrayLiteral("{\"jsonrpc\":\"2.0\",\"method\":\"ready\",\"params\":{}}"));
	const int code = app.exec();
	std::fflush(stdout);
	std::_Exit(code); // the reader thread may still be blocked on stdin
}

#include "main.moc"
