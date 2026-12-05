#include "log/Log.h"

#include "log/CrashHandler.h"
#include "log/LogCategories.h"
#include "log/LogEngine.h"
#include "log/LogRedactor.h"
#include "log/StackTrace.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QRandomGenerator>
#include <QThread>

#include <vector>

namespace Log {

namespace {

struct SpanFrame {
	QString trace, span;
};
thread_local std::vector<SpanFrame> t_spans;
thread_local QString t_threadName;
thread_local quint64 t_threadId = 0;

QString randomHex(int bytes)
{
	QString s;
	for (int i = 0; i < bytes; i += 4) s += QStringLiteral("%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
	return s.left(bytes * 2);
}

// "C:/??RYTE-IDE/src/editor/EditorTab.cpp" ??"editor/EditorTab.cpp"
QString sourceFile(const char *file)
{
	if (!file) return QString();
	QString f = QString::fromUtf8(file).replace(QLatin1Char('\\'), QLatin1Char('/'));
	const int src = f.lastIndexOf(QLatin1String("/src/"));
	return src >= 0 ? f.mid(src + 5) : f.section(QLatin1Char('/'), -2);
}

QString moduleOf(const QString &file)
{
	const int slash = file.indexOf(QLatin1Char('/'));
	return slash > 0 ? file.left(slash) : QString();
}

// "void Foo::bar(int)" ??"Foo::bar"
QString functionName(const char *function)
{
	if (!function) return QString();
	QString f = QString::fromUtf8(function);
	const int paren = f.indexOf(QLatin1Char('('));
	if (paren > 0) f.truncate(paren);
	const int space = f.lastIndexOf(QLatin1Char(' '));
	return space >= 0 ? f.mid(space + 1) : f;
}

void threadInfo(Event &e)
{
	if (!t_threadId) {
		t_threadId = quint64(quintptr(QThread::currentThreadId()));
		QThread *t = QThread::currentThread();
		const QCoreApplication *app = QCoreApplication::instance();
		t_threadName = app && t == app->thread() ? QStringLiteral("main") : t->objectName();
	}
	e.thread = t_threadId;
	e.threadName = t_threadName;
}

QString validCategory(const QString &category)
{
	if (Categories::contains(category)) return category;
	// Unknown names are registered on first use so they can be filtered and switched off.
	return Categories::add(category, QString(), QStringLiteral("runtime")) ? category : QStringLiteral("Core");
}

} // namespace

bool enabled(Level level, const char *category)
{
	Engine &engine = Engine::instance();
	if (!engine.quickPasses(level)) return false;
	if (!engine.hasOverrides()) return true;
	return engine.passes(level, QString::fromLatin1(category), QString());
}

bool enabled(Level level, const QString &category)
{
	Engine &engine = Engine::instance();
	if (!engine.quickPasses(level)) return false;
	return !engine.hasOverrides() || engine.passes(level, category, QString());
}

quint64 write(Level level, const QString &categoryIn, const QString &message, const Fields &fields)
{
	Engine &engine = Engine::instance();
	if (!engine.quickPasses(level)) return 0;
	const QString category = validCategory(categoryIn);
	Event e;
	e.file = sourceFile(fields.source.file);
	e.module = fields.module.isEmpty() ? moduleOf(e.file) : fields.module;
	if (!engine.passes(level, category, e.module)) return 0;
	e.utcMs = QDateTime::currentMSecsSinceEpoch();
	e.monotonicNs = monotonicNs();
	e.level = level;
	e.category = category;
	e.line = fields.source.line;
	e.function = functionName(fields.source.function);
	e.studio = engine.context(QStringLiteral("studio"));
	e.project = engine.context(QStringLiteral("project"));
	e.workspace = engine.context(QStringLiteral("workspace"));
	e.pid = QCoreApplication::applicationPid();
	threadInfo(e);
	e.message = message;
	e.data = fields.data;
	e.errorCode = fields.errorCode;
	e.stack = fields.stack;
	if (e.stack.isEmpty() && (fields.captureStack || (level >= Level::Error && engine.config().detailed))) e.stack = StackTrace::capture(2, 32);
	e.related = fields.related;
	if (!t_spans.empty()) {
		e.traceId = t_spans.back().trace;
		e.spanId = t_spans.back().span;
		if (t_spans.size() > 1) e.parentSpanId = t_spans[t_spans.size() - 2].span;
	}
	return engine.submit(std::move(e), level >= Level::Critical);
}

// ---- Line ------------------------------------------------------------------------------------

Line::Line(Level level, const char *category, Source source)
	: m_level(level)
	, m_category(category)
{
	m_fields.source = source;
}

Line::~Line()
{
	write(m_level, QString::fromLatin1(m_category), m_message, m_fields);
}

Line &Line::operator<<(const QString &s) { m_message += s; return *this; }
Line &Line::operator<<(QStringView s) { m_message += s; return *this; }
Line &Line::operator<<(const char *s) { m_message += QString::fromUtf8(s); return *this; }
Line &Line::operator<<(const QByteArray &s) { m_message += QString::fromUtf8(s); return *this; }
Line &Line::operator<<(QChar c) { m_message += c; return *this; }
Line &Line::operator<<(char c) { m_message += QLatin1Char(c); return *this; }
Line &Line::operator<<(bool b) { m_message += QLatin1String(b ? "true" : "false"); return *this; }
Line &Line::operator<<(int n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(unsigned n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(long n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(unsigned long n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(long long n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(unsigned long long n) { m_message += QString::number(n); return *this; }
Line &Line::operator<<(double d) { m_message += QString::number(d); return *this; }

Line &Line::field(const QString &key, const QJsonValue &value)
{
	m_fields.data.insert(key, value);
	return *this;
}

Line &Line::error(const QString &code)
{
	m_fields.errorCode = code;
	return *this;
}

Line &Line::module(const QString &name)
{
	m_fields.module = name;
	return *this;
}

Line &Line::related(quint64 eventId)
{
	m_fields.related = eventId;
	return *this;
}

Line &Line::withStack()
{
	m_fields.captureStack = true;
	return *this;
}

// ---- Span ------------------------------------------------------------------------------------

Span::Span(const QString &category, const QString &name, const QJsonObject &data)
	: m_category(category)
	, m_name(name)
	, m_startNs(monotonicNs())
{
	m_trace = t_spans.empty() ? randomHex(16) : t_spans.back().trace;
	m_span = randomHex(8);
	m_parent = t_spans.empty() ? QString() : t_spans.back().span;
	t_spans.push_back({ m_trace, m_span });
	if (enabled(Level::Trace, category)) {
		Fields f;
		f.data = data;
		write(Level::Trace, category, QStringLiteral("Started %1").arg(name), f);
	}
}

Span::~Span()
{
	const qint64 ms100 = (monotonicNs() - m_startNs) / 100000; // tenths of a millisecond
	if (enabled(Level::Debug, m_category)) {
		Fields f;
		f.data.insert(QStringLiteral("durationMs"), double(ms100) / 10.0);
		write(Level::Debug, m_category, QStringLiteral("Finished %1 in %2 ms").arg(m_name).arg(double(ms100) / 10.0), f);
	}
	if (!t_spans.empty()) t_spans.pop_back();
}

// ---- Context, categories, outputs ------------------------------------------------------------

void setStudio(const QString &studio)
{
	Engine::instance().setContext(QStringLiteral("studio"), studio);
	CrashHandler::note("studio", studio);
}

void setProject(const QString &projectId, const QString &name, const QString &folder)
{
	Engine &engine = Engine::instance();
	engine.setContext(QStringLiteral("project"), projectId);
	engine.setContext(QStringLiteral("workspace"), folder);
	if (!name.isEmpty()) engine.addProjectName(name);
	CrashHandler::note("project", name.isEmpty() ? projectId : name);
}

void setActivity(const QString &activity)
{
	Engine::instance().setContext(QStringLiteral("activity"), activity);
	CrashHandler::note("activity", activity);
}

void setExtensions(const QStringList &active)
{
	Engine::instance().setContext(QStringLiteral("extensions"), active.join(QStringLiteral(", ")));
	CrashHandler::note("extensions", active.join(QStringLiteral(", ")));
}

bool registerCategory(const QString &name, const QString &description, const QString &owner)
{
	return Categories::add(name, description, owner);
}

QStringList categories()
{
	return Categories::names();
}

Level level()
{
	return Engine::instance().config().level;
}

Level levelFor(const QString &category)
{
	const EngineConfig cfg = Engine::instance().config();
	const auto it = cfg.categoryLevels.constFind(category);
	return it != cfg.categoryLevels.cend() ? Level(qBound(0, it.value(), kLevelCount - 1)) : cfg.level;
}

int subscribe(const Listener &listener, const Subscription &options)
{
	return Engine::instance().subscribe(listener, options);
}

void unsubscribe(int id)
{
	Engine::instance().unsubscribe(id);
}

int addSink(std::shared_ptr<Sink> sink)
{
	return Engine::instance().addSink(std::move(sink));
}

void removeSink(int id)
{
	Engine::instance().removeSink(id);
}

void flush()
{
	Engine::instance().flush();
}

QString sessionId()
{
	return Engine::instance().session();
}

QJsonObject describeSecret(const QString &value)
{
	return Redactor::describeSecret(value);
}

} // namespace Log
