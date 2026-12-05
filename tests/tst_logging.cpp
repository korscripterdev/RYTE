// The Log Center: levels, categories, masking, the engine (threads, queue limits, listeners,
// outputs), files (rotation, compression, cleanup, disk space, damaged files, abnormal exits and
// crashes), reading, searching and exporting, with timings printed for the performance report.
#include "log/CrashHandler.h"
#include "log/Log.h"
#include "log/LogCategories.h"
#include "log/LogEngine.h"
#include "log/LogExport.h"
#include "log/LogReader.h"
#include "log/LogRedactor.h"
#include "log/LogStorage.h"

#include "core/Zip.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QTimeZone>
#include <QtTest>

#include <atomic>
#include <thread>

#if defined(Q_OS_WIN)
#define NOMINMAX
#include <windows.h>
#include <aclapi.h>
#else
#include <unistd.h>
#endif

using namespace Log;

namespace {

QList<Event> readEvents(const QString &path)
{
	QList<Event> out;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) return out;
	while (!f.atEnd()) {
		Event e;
		if (Event::fromJson(QJsonDocument::fromJson(f.readLine()).object(), &e)) out << e;
	}
	return out;
}

// Every general .jsonl part of this session, in order (size rotation may have split it).
QList<Event> sessionEvents(bool privateLog = false)
{
	QList<Event> out;
	for (const LogStorage::SessionInfo &s : LogStorage::sessions(Engine::instance().root())) {
		if (s.id != Engine::instance().session()) continue;
		for (const QString &f : privateLog ? s.privateFiles : s.generalFiles) out += readEvents(f);
	}
	return out;
}

EngineConfig testConfig(const QString &root)
{
	EngineConfig c;
	c.level = Level::Trace;
	c.queueSize = 1000000;
	c.memoryEvents = 200000;
	c.flushIntervalMs = 50;
	c.storage.root = root;
	c.storage.privateLog = true;
	c.storage.generalLog = true;
	c.storage.compress = false; // the tests compress when they mean to
	c.storage.autoClean = false;
	c.storage.lowDiskBytes = 0;
	c.storage.stopDiskBytes = 0;
	c.rules.userName = QStringLiteral("alice");
	c.rules.homeFolders = { QStringLiteral("C:/Users/alice"), QStringLiteral("/home/alice") };
	return c;
}

Event sample(quint64 id, Level level, const QString &category, const QString &message)
{
	Event e;
	e.id = id;
	e.session = QStringLiteral("20260101-000000-abcd");
	e.utcMs = 1767225600000LL + qint64(id) * 10;
	e.level = level;
	e.category = category;
	e.module = QStringLiteral("editor");
	e.message = message;
	return e;
}

class SlowSink : public Sink
{
public:
	QString name() const override { return QStringLiteral("slow"); }
	void write(const QList<Event> &, const QList<Event> &) override { QThread::msleep(15); }
};

class CountingSink : public Sink
{
public:
	QString name() const override { return QStringLiteral("count"); }
	void write(const QList<Event> &p, const QList<Event> &g) override
	{
		privateCount += p.size();
		generalCount += g.size();
		if (!p.isEmpty()) lastPrivate = p.last().message, lastGeneral = g.last().message;
	}
	std::atomic<int> privateCount { 0 }, generalCount { 0 };
	QString lastPrivate, lastGeneral;
};

} // namespace

class TestLogging : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanupTestCase();
	void levels();
	void jsonLinesAndTimes();
	void categories();
	void redaction();
	void privateAndGeneralShareIds();
	void allLevelsAndCategories();
	void earlyFilterIsCheap();
	void multithreadedWrites();
	void queueSaturation();
	void listenersSinksAndRecursion();
	void spansAndContext();
	void rotationAndCompression();
	void retentionAndSizeLimit();
	void lowDiskSpace();
	void permissionError();
	void writeFailureFallback();
	void damagedFiles();
	void abnormalExitAndCrash();
	void searchFilterAndStatistics();
	void exportFormats();
	void throughput();
	void noDeadlockUnderStress();
	void memoryStaysBounded();

private:
	QTemporaryDir m_dir;
	QString m_root;
};

void TestLogging::initTestCase()
{
	qputenv("RYTE_LOG_ARCHIVE_KEY", "test-archive-key-0123456789abcdef");
	QVERIFY(m_dir.isValid());
	m_root = m_dir.path() + QStringLiteral("/logs");
	QString error;
	QVERIFY2(Engine::instance().start(testConfig(m_root), &error), qPrintable(error));
	QVERIFY(!Engine::instance().session().isEmpty());
	for (const char *dir : { "full/private/sessions", "full/general/archives", "categories", "crashes", "metadata/index" }) {
		QVERIFY2(QFileInfo::exists(m_root + QLatin1Char('/') + QLatin1String(dir)), dir);
	}
}

void TestLogging::cleanupTestCase()
{
	Engine::instance().stop(true);
	QVERIFY(!QFileInfo::exists(m_root + QStringLiteral("/metadata/running/") + Engine::instance().session() + QStringLiteral(".json")));
}

void TestLogging::levels()
{
	QCOMPARE(levelNames().size(), kLevelCount);
	for (int i = 0; i < kLevelCount; ++i) {
		Level l;
		QVERIFY(levelFromName(QString::fromLatin1(levelName(Level(i))).toLower(), &l));
		QCOMPARE(int(l), i);
	}
	Level l;
	QVERIFY(levelFromName(QStringLiteral("warn"), &l) && l == Level::Warning);
	QVERIFY(levelFromName(QStringLiteral("8"), &l) && l == Level::Fatal);
	QVERIFY(!levelFromName(QStringLiteral("loud"), &l));
}

void TestLogging::jsonLinesAndTimes()
{
	Event e = sample(42, Level::Critical, QStringLiteral("Network"), QStringLiteral("quote \" slash \\ tab \t newline \n 한글 \x01 end"));
	e.utcOffsetSeconds = 9 * 3600;
	e.data = QJsonObject { { "level", "TRACE" }, { "n", 1.5 }, { "nested", QJsonObject { { "a", QJsonArray { 1, 2 } } } } };
	e.stack = { QStringLiteral("main \"x\""), QStringLiteral("run") };
	e.related = 7;
	e.traceId = QStringLiteral("t");
	const QByteArray line = e.toJsonLine();
	QVERIFY(line.endsWith('\n'));
	QJsonParseError pe;
	const QJsonDocument doc = QJsonDocument::fromJson(line, &pe);
	QCOMPARE(pe.error, QJsonParseError::NoError);
	QCOMPARE(doc.object(), e.toJson()); // the same event as the QJsonObject form
	QCOMPARE(rawField(line, "level"), QByteArray("CRITICAL")); // not the "level" inside data
	Event back;
	QVERIFY(Event::fromJson(doc.object(), &back));
	QCOMPARE(back.message, e.message);
	QCOMPARE(back.utcMs, e.utcMs);
	// The fast time functions agree with QDateTime.
	for (qint64 ms : { 0LL, 951782400123LL, 1767225600000LL, 4102444799999LL, -86400000LL }) {
		const QString iso = isoTime(ms, 0, true);
		QCOMPARE(iso, QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs));
		const QByteArray b = iso.toLatin1();
		bool ok = false;
		QCOMPARE(parseIsoTime(b.constData(), int(b.size()), &ok), ms);
		QVERIFY(ok);
		const QByteArray local = isoTime(ms, -5 * 3600 - 1800, false).toLatin1();
		QCOMPARE(parseIsoTime(local.constData(), int(local.size()), &ok), ms);
		QCOMPARE(QString::fromLatin1(local), QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toOffsetFromUtc(-5 * 3600 - 1800).toString(Qt::ISODateWithMs));
	}
	bool ok = true;
	parseIsoTime("2026-13-01T00:00:00Z", 20, &ok);
	QVERIFY(!ok);
}

void TestLogging::categories(){
	Categories::registerBuiltins();
	const QStringList names = Categories::names();
	for (const char *n : { "System", "Core", "Startup", "Shutdown", "Crash", "Build", "Compiler", "Runtime", "GUI", "Command", "Plugin", "Extension", "Network",
			 "Performance", "Memory", "CPU", "GPU", "Filesystem", "Workspace", "Project", "Collaboration", "Recovery", "AI", "Security", "Authentication",
			 "Database", "Configuration", "Terminal", "Process", "Thread", "Rendering", "Input", "Audio", "Export", "Import" }) {
		QVERIFY2(names.contains(QLatin1String(n)), n);
	}
	QVERIFY(Categories::add(QStringLiteral("Ext.Sample"), QStringLiteral("An extension's"), QStringLiteral("ext.sample")));
	QVERIFY(Categories::add(QStringLiteral("Ext.Sample"), QStringLiteral("again"), QStringLiteral("ext.sample"))); // same owner
	QVERIFY(!Categories::add(QStringLiteral("Ext.Sample"), QString(), QStringLiteral("someone.else")));
	QVERIFY(!Categories::add(QStringLiteral("Core"), QString(), QStringLiteral("ext.sample")));
	QVERIFY(!Categories::add(QStringLiteral("bad name!"), QString(), QStringLiteral("x")));
	Categories::removeOwner(QStringLiteral("ext.sample"));
	QVERIFY(!Categories::contains(QStringLiteral("Ext.Sample")));

	Categories::setDisabled({ QStringLiteral("Input") });
	QVERIFY(!Categories::passes(QStringLiteral("Input"), Level::Error, Level::Info));
	QVERIFY(Categories::passes(QStringLiteral("Input"), Level::Critical, Level::Info));
	Categories::setLevels({ { QStringLiteral("Network"), int(Level::Debug) } });
	QVERIFY(Categories::passes(QStringLiteral("Network"), Level::Debug, Level::Warning));
	QVERIFY(!Categories::passes(QStringLiteral("Core"), Level::Info, Level::Warning));
	Categories::setDisabled({});
	Categories::setLevels({});
}

void TestLogging::redaction()
{
	Redactor r;
	Redactor::Rules rules;
	rules.userName = QStringLiteral("alice");
	rules.homeFolders = { QStringLiteral("C:/Users/alice") };
	rules.projectNames = { QStringLiteral("SecretGame") };
	rules.extraPatterns = { QStringLiteral("CUST-\\d+") };
	r.configure(rules);
	const QString t = r.text(QStringLiteral("alice opened C:/Users/alice/work/SecretGame/main.cpp from 192.168.1.20 for CUST-4411"));
	QVERIFY2(!t.contains(QLatin1String("alice")), qPrintable(t));
	QVERIFY2(!t.contains(QLatin1String("SecretGame")), qPrintable(t));
	QVERIFY2(!t.contains(QLatin1String("192.168.1.20")), qPrintable(t));
	QVERIFY2(!t.contains(QLatin1String("4411")), qPrintable(t));
	QVERIFY2(t.contains(QLatin1String("main.cpp")), qPrintable(t)); // the file name is kept
	QCOMPARE(Redactor::maskIp(QStringLiteral("127.0.0.1")), QStringLiteral("127.0.0.1"));
	// E-mail addresses become the same short hash each time; a version like 1.2@x isn't one.
	const QString mail = r.text(QStringLiteral("sent to Bob.Smith+ryte@mail.example.co.kr and bob.smith+ryte@mail.example.co.kr"));
	QVERIFY2(!mail.contains(QLatin1String("example")) && mail.count(QLatin1String("<email:")) == 2, qPrintable(mail));
	QCOMPARE(mail.section(QLatin1Char(' '), 2, 2), mail.section(QLatin1Char(' '), 4, 4));
	QCOMPARE(r.text(QStringLiteral("v1.2 @ noon")), QStringLiteral("v1.2 @ noon"));

	for (const char *secret : { "Authorization: Bearer abcdefghijklmnopqrstuvwxyz012345", "key sk-ant-api03-abcdefghijklmnopqrstuv", "password=hunter2hunter2",
			 "AIzaSyA1234567890abcdefghijklmnopqrstu", "https://bob:pa55word@example.com/x", "ghp_abcdefghijklmnopqrstuvwxyz0123456789" }) {
		const QString s = Redactor::secretText(QString::fromLatin1(secret));
		QVERIFY2(s.contains(QLatin1String("[secret]")), qPrintable(s));
	}
	Event e = sample(7, Level::Info, QStringLiteral("AI"), QStringLiteral("request to 10.0.0.5"));
	e.data = QJsonObject { { "apiKey", "sk-1234567890abcdefghijkl" }, { "prompt", "my private text" }, { "path", "C:/Users/alice/notes.txt" }, { "status", 200 } };
	e.project = QStringLiteral("SecretGame");
	r.stripSecrets(e);
	QVERIFY(!QJsonDocument(e.data).toJson().contains("sk-1234567890"));
	const Event g = r.general(e);
	QCOMPARE(g.id, e.id);
	QCOMPARE(g.data.value(QStringLiteral("prompt")).toString(), QStringLiteral("[removed]"));
	QCOMPARE(g.data.value(QStringLiteral("status")).toInt(), 200);
	QVERIFY(!g.data.value(QStringLiteral("path")).toString().contains(QLatin1String("alice")));
	QVERIFY(!g.project.contains(QLatin1String("SecretGame")));
	QVERIFY(!g.message.contains(QLatin1String("10.0.0.5")));
	const QJsonObject d = Redactor::describeSecret(QStringLiteral("sk-ant-0123456789"));
	QCOMPARE(d.value(QStringLiteral("length")).toInt(), 17);
	QVERIFY(!QJsonDocument(d).toJson().contains("0123456789"));
}

void TestLogging::privateAndGeneralShareIds()
{
	const quint64 id = Log::write(Level::Warning, QStringLiteral("Filesystem"), QStringLiteral("Cannot read C:/Users/alice/Documents/plan.txt (alice, 192.168.0.44)"),
		{ QStringLiteral("explorer"), QJsonObject { { "token", "abcd1234abcd1234" } } });
	QVERIFY(id > 0);
	Log::flush();
	const QList<Event> priv = sessionEvents(true);
	const QList<Event> gen = sessionEvents();
	const auto find = [&](const QList<Event> &list) {
		for (const Event &e : list) {
			if (e.id == id) return e;
		}
		return Event();
	};
	const Event p = find(priv), g = find(gen);
	QCOMPARE(p.id, id);
	QCOMPARE(g.id, id);
	QVERIFY(p.message.contains(QLatin1String("C:/Users/alice/Documents/plan.txt")));
	QVERIFY2(!g.message.contains(QLatin1String("alice")), qPrintable(g.message));
	QVERIFY(!g.message.contains(QLatin1String("192.168.0.44")));
	QVERIFY(g.message.contains(QLatin1String("plan.txt")));
	QVERIFY(!QJsonDocument(p.data).toJson().contains("abcd1234abcd1234")); // secrets in neither log
	QCOMPARE(p.module, QStringLiteral("explorer"));
	QVERIFY(p.monotonicNs > 0);
	QVERIFY(p.pid > 0 && p.thread > 0);
	QCOMPARE(p.session, Engine::instance().session());
	// The private file is readable by this account only.
	const QString privateFile = Engine::instance().root() + QStringLiteral("/full/private/latest.jsonl");
#if defined(Q_OS_WIN)
	// One access entry, for this user, nothing inherited.
	PACL dacl = nullptr;
	PSECURITY_DESCRIPTOR sd = nullptr;
	const std::wstring native = QDir::toNativeSeparators(privateFile).toStdWString();
	QCOMPARE(GetNamedSecurityInfoW(native.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &sd), DWORD(ERROR_SUCCESS));
	QVERIFY(dacl);
	QCOMPARE(int(dacl->AceCount), 1);
	LocalFree(sd);
#else
	const QFile::Permissions perms = QFile::permissions(privateFile);
	QVERIFY(!(perms & (QFile::ReadOther | QFile::ReadGroup)));
#endif
}

void TestLogging::allLevelsAndCategories()
{
	const quint64 before = Engine::instance().stats().processed;
	const QStringList cats = Categories::names();
	for (const QString &c : cats) {
		for (int l = 0; l < kLevelCount; ++l) Log::write(Level(l), c, QStringLiteral("every level %1").arg(l));
	}
	RYTE_LOG_INFO("Build") << "built " << 3 << " targets in " << 1.5 << " s";
	RYTE_LOG(Error, "Network").field("status", 503).error("HTTP503") << "Service unavailable";
	Log::flush();
	QCOMPARE(Engine::instance().stats().processed - before, quint64(cats.size() * kLevelCount + 2));
	const QList<Event> gen = sessionEvents();
	const Event last = gen.last();
	QCOMPARE(last.errorCode, QStringLiteral("HTTP503"));
	QCOMPARE(last.data.value(QStringLiteral("status")).toInt(), 503);
	QVERIFY(last.file.endsWith(QLatin1String("tst_logging.cpp")));
	QVERIFY(last.line > 0);
	QVERIFY(!last.function.isEmpty());
	QCOMPARE(gen.at(gen.size() - 2).message, QStringLiteral("built 3 targets in 1.5 s"));
	// The split files.
	QVERIFY(QDir(Engine::instance().root() + QStringLiteral("/categories/Network")).entryList(QDir::Files).size() == 1);
	QVERIFY(!QDir(Engine::instance().root() + QStringLiteral("/performance")).entryList(QDir::Files).isEmpty());
}

void TestLogging::earlyFilterIsCheap()
{
	EngineConfig c = testConfig(m_root);
	c.level = Level::Warning;
	Engine::instance().configure(c);
	const quint64 before = Engine::instance().stats().submitted;
	int built = 0;
	const auto expensive = [&] {
		++built;
		return QStringLiteral("expensive");
	};
	QElapsedTimer t;
	t.start();
	constexpr int kCalls = 2000000;
	for (int i = 0; i < kCalls; ++i) RYTE_LOG_DEBUG("Core") << expensive();
	const double ns = double(t.nsecsElapsed()) / kCalls;
	QCOMPARE(built, 0); // the message was never built
	QCOMPARE(Engine::instance().stats().submitted, before);
	qInfo("Filtered-out log line: %.1f ns per call", ns);
	QVERIFY(ns < 200);
	Engine::instance().configure(testConfig(m_root));
}

void TestLogging::multithreadedWrites()
{
	constexpr int kThreads = 8, kEach = 25000;
	const quint64 firstId = Engine::instance().lastId();
	std::vector<std::thread> threads;
	QElapsedTimer t;
	t.start();
	for (int n = 0; n < kThreads; ++n) {
		threads.emplace_back([n] {
			for (int i = 0; i < kEach; ++i) Log::write(Level::Info, QStringLiteral("Thread"), QStringLiteral("t%1 #%2").arg(n).arg(i));
		});
	}
	for (auto &th : threads) th.join();
	Log::flush();
	qInfo("%d events from %d threads written in %lld ms", kThreads * kEach, kThreads, t.elapsed());
	const QList<Event> gen = sessionEvents();
	QSet<quint64> ids;
	quint64 prev = 0;
	int ours = 0;
	for (const Event &e : gen) {
		QVERIFY(e.id > prev); // increasing in file order
		prev = e.id;
		if (e.id > firstId && e.category == QLatin1String("Thread")) {
			++ours;
			ids.insert(e.id);
		}
	}
	QCOMPARE(ours, kThreads * kEach);
	QCOMPARE(int(ids.size()), kThreads * kEach);
	QCOMPARE(Engine::instance().stats().dropped, quint64(0));
}

void TestLogging::queueSaturation()
{
	EngineConfig c = testConfig(m_root);
	c.queueSize = 256;
	Engine::instance().configure(c);
	auto slow = std::make_shared<SlowSink>();
	const int sinkId = Log::addSink(slow);
	const quint64 droppedBefore = Engine::instance().stats().dropped;
	const quint64 firstId = Engine::instance().lastId();
	std::vector<std::thread> threads;
	for (int n = 0; n < 4; ++n) {
		threads.emplace_back([] {
			for (int i = 0; i < 20000; ++i) {
				Log::write(Level::Trace, QStringLiteral("Performance"), QStringLiteral("noise"));
				if (i % 100 == 0) Log::write(Level::Error, QStringLiteral("Error"), QStringLiteral("must stay"));
			}
		});
	}
	for (auto &th : threads) th.join();
	Log::removeSink(sinkId);
	Log::flush();
	const EngineStats s = Engine::instance().stats();
	QVERIFY(s.dropped > droppedBefore);
	QVERIFY(s.droppedByLevel[int(Level::Trace)] > 0);
	QCOMPARE(s.droppedByLevel[int(Level::Error)], quint64(0));
	int errors = 0;
	for (const Event &e : sessionEvents()) {
		if (e.id > firstId && e.message == QLatin1String("must stay")) ++errors;
	}
	QCOMPARE(errors, 4 * 200);
	qInfo("Queue of 256 under 80,000 events: %llu trace events dropped, no errors lost", s.droppedByLevel[int(Level::Trace)]);
	Engine::instance().configure(testConfig(m_root));
}

void TestLogging::listenersSinksAndRecursion()
{
	QVERIFY(Log::registerCategory(QStringLiteral("Ext.Hello"), QStringLiteral("Hello extension"), QStringLiteral("ext.hello")));
	QList<Event> heard;
	std::mutex m;
	Subscription sub;
	sub.categories = { QStringLiteral("Ext.Hello") };
	sub.minimum = Level::Info;
	const quint64 recursiveBefore = Engine::instance().stats().recursive;
	const int id = Log::subscribe(
		[&](const Event &e) {
			std::lock_guard<std::mutex> lock(m);
			heard << e;
			Log::write(Level::Error, QStringLiteral("Ext.Hello"), QStringLiteral("from inside a listener")); // ignored, no loop
		},
		sub);
	auto sink = std::make_shared<CountingSink>();
	const int sinkId = Log::addSink(sink);
	Log::write(Level::Debug, QStringLiteral("Ext.Hello"), QStringLiteral("below the minimum"));
	Log::write(Level::Info, QStringLiteral("Ext.Hello"), QStringLiteral("hello from C:/Users/alice/x.txt"));
	Log::write(Level::Info, QStringLiteral("Core"), QStringLiteral("other category"));
	Log::flush();
	Log::unsubscribe(id);
	Log::removeSink(sinkId);
	QCOMPARE(heard.size(), 1);
	QVERIFY(!heard.first().message.contains(QLatin1String("alice"))); // listeners get the general copy
	QVERIFY(Engine::instance().stats().recursive > recursiveBefore);
	QVERIFY(sink->privateCount >= 3);
	QCOMPARE(int(sink->privateCount), int(sink->generalCount));
	QVERIFY(sink->lastPrivate.contains(QLatin1String("other category")));
	QCOMPARE(Log::levelFor(QStringLiteral("Ext.Hello")), Level::Trace);
	Categories::removeOwner(QStringLiteral("ext.hello"));
}

void TestLogging::spansAndContext()
{
	Log::setStudio(QStringLiteral("dev"));
	Log::setProject(QStringLiteral("proj-42"), QStringLiteral("Moonbase"), QStringLiteral("C:/Users/alice/Moonbase"));
	quint64 inner = 0, outerEvent = 0;
	QString trace;
	{
		Span outer(QStringLiteral("Export"), QStringLiteral("export pdf"));
		trace = outer.traceId();
		outerEvent = Log::info(QStringLiteral("Export"), QStringLiteral("Exporting Moonbase"));
		{
			Span nested(QStringLiteral("Export"), QStringLiteral("render pages"));
			inner = Log::info(QStringLiteral("Export"), QStringLiteral("page 1"));
		}
	}
	Log::flush();
	Event e1, e2;
	for (const Event &e : sessionEvents()) {
		if (e.id == outerEvent) e1 = e;
		if (e.id == inner) e2 = e;
	}
	QCOMPARE(e1.traceId, trace);
	QCOMPARE(e2.traceId, trace);
	QCOMPARE(e2.parentSpanId, e1.spanId);
	QCOMPARE(e1.studio, QStringLiteral("dev"));
	QVERIFY(!e1.project.isEmpty() && e1.project != QLatin1String("proj-42")); // hashed in the general log
	QVERIFY2(!e1.message.contains(QLatin1String("Moonbase")), qPrintable(e1.message));
	Log::setStudio(QString());
	Log::setProject(QString(), QString(), QString());
}

void TestLogging::rotationAndCompression()
{
	Log::info(QStringLiteral("Core"), QStringLiteral("before rotation"));
	Log::flush();
	QString error;
	QVERIFY2(Engine::instance().rotate(&error), qPrintable(error));
	const QString session = Engine::instance().session();
	QVERIFY(!QDir(m_root + QStringLiteral("/full/general/sessions")).entryList({ session + QStringLiteral("-p*.jsonl") }, QDir::Files).isEmpty());
	QVERIFY(!QDir(m_root + QStringLiteral("/full/private/sessions")).entryList({ session + QStringLiteral("-p*.jsonl") }, QDir::Files).isEmpty());
	Log::info(QStringLiteral("Core"), QStringLiteral("after rotation"));
	Log::flush();
	QCOMPARE(readEvents(m_root + QStringLiteral("/full/general/latest.jsonl")).size(), 1);

	// A finished session with two parts (copies of this session's first part under an older id).
	const QString old = QStringLiteral("20200101-000000-abcd");
	for (const QString kind : { QStringLiteral("general"), QStringLiteral("private") }) {
		const QString dir = m_root + QStringLiteral("/full/") + kind + QStringLiteral("/sessions/");
		// The part rotated just now (earlier tests rotated this session too).
		QByteArray lines;
		for (const QString &part : QDir(dir).entryList({ session + QStringLiteral("-p*.jsonl") }, QDir::Files)) {
			QFile in(dir + part);
			QVERIFY(in.open(QIODevice::ReadOnly));
			const QByteArray data = in.readAll();
			if (data.contains("before rotation")) lines = data;
		}
		QVERIFY(!lines.isEmpty());
		const int cut = lines.indexOf('\n', lines.size() / 2) + 1;
		for (const auto &[name, data] : { std::pair { old, lines.left(cut) }, std::pair { old + QStringLiteral("-p1"), lines.mid(cut) } }) {
			QFile out(dir + name + QStringLiteral(".jsonl"));
			QVERIFY(out.open(QIODevice::WriteOnly));
			out.write(data);
		}
	}

	QElapsedTimer t;
	t.start();
	const int packed = Engine::instance().compress(&error);
	QVERIFY2(packed == 2, qPrintable(error)); // one archive per finished session and log
	qInfo("Compressed a finished session's parts in %lld ms", t.elapsed());
	// This session's parts stay as they are: the Log Center reads them.
	QVERIFY(!QDir(m_root + QStringLiteral("/full/general/sessions")).entryList({ session + QStringLiteral("-p*.jsonl") }, QDir::Files).isEmpty());
	QVERIFY(QDir(m_root + QStringLiteral("/full/general/sessions")).entryList({ old + QStringLiteral("*") }, QDir::Files).isEmpty());
	const QString genZip = m_root + QStringLiteral("/full/general/archives/") + old + QStringLiteral(".zip");
	const QString privZip = m_root + QStringLiteral("/full/private/archives/") + old + QStringLiteral(".zip");
	QVERIFY(QFileInfo::exists(genZip));
	QVERIFY(QFileInfo::exists(privZip));
	// Decompression puts the parts back in order, and the private archive needs its key.
	const QByteArray general = LogStorage::readArchive(genZip, &error);
	QVERIFY2(general.contains("before rotation"), qPrintable(error));
	QList<quint64> ids;
	for (const QByteArray &line : general.split('\n')) {
		Event e;
		if (!line.isEmpty() && Event::fromJson(QJsonDocument::fromJson(line).object(), &e)) ids << e.id;
	}
	QVERIFY(ids.size() >= 2);
	QVERIFY(std::is_sorted(ids.begin(), ids.end()));
	QVERIFY(LogStorage::readArchive(privZip, &error).contains("before rotation"));
	Zip::Archive archive;
	QVERIFY(archive.open(privZip, &error));
	QCOMPARE(archive.entries().size(), 2);
	bool needsPassword = false;
	QVERIFY(archive.read(archive.entries().first().name, &error, 64 << 20, QByteArray(), &needsPassword).isEmpty());
	QVERIFY(needsPassword);
	// The sessions list sees one archive for the old session and this session's files; a reader opens both.
	bool foundOld = false, foundCurrent = false;
	for (const LogStorage::SessionInfo &s : LogStorage::sessions(m_root)) {
		if (s.id == old) foundOld = s.generalArchive == genZip && s.generalFiles.isEmpty() && !s.current;
		if (s.id == session) foundCurrent = s.generalArchive.isEmpty() && s.generalFiles.size() >= 2 && s.current;
	}
	QVERIFY(foundOld);
	QVERIFY(foundCurrent);
	LogSource source;
	QVERIFY(source.setFiles({ genZip }, &error));
	Event first;
	QVERIFY(source.event(0, &first));
	QCOMPARE(source.count(), int(ids.size()));
	QVERIFY(LogStorage::verify(m_root).isEmpty());
}

void TestLogging::retentionAndSizeLimit()
{
	QTemporaryDir dir;
	LogStorage::Options o;
	o.root = dir.path();
	o.retentionDays = 7;
	o.compress = false;
	o.maxTotalBytes = 300 * 1024;
	LogStorage storage;
	QVERIFY(storage.open(QStringLiteral("20260301-000000-aaaa"), o, nullptr, nullptr));
	const QString sessions = dir.path() + QStringLiteral("/full/general/sessions/");
	const QByteArray filler(100 * 1024, 'x');
	for (int i = 0; i < 6; ++i) {
		QFile f(sessions + QStringLiteral("2026020%1-000000-bbbb.jsonl").arg(i));
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(filler);
		f.close();
		QVERIFY(f.open(QIODevice::ReadWrite));
		f.setFileTime(QDateTime::currentDateTime().addDays(i < 2 ? -30 : -(5 - i)), QFileDevice::FileModificationTime);
	}
	const int removed = storage.clean(false, nullptr);
	QVERIFY2(removed >= 3, qPrintable(QString::number(removed))); // 2 too old + at least 1 for the size limit
	QVERIFY(!QFileInfo::exists(sessions + QStringLiteral("20260200-000000-bbbb.jsonl")));
	QVERIFY(QFileInfo::exists(sessions + QStringLiteral("20260205-000000-bbbb.jsonl"))); // the newest stays
	QVERIFY(LogStorage::folderSize(dir.path()) <= o.maxTotalBytes);
	QCOMPARE(storage.clean(true, nullptr) >= 1, true); // manual: every finished session
	QVERIFY(QDir(sessions).entryList(QDir::Files).isEmpty());
	storage.close(true);
}

void TestLogging::lowDiskSpace()
{
	QTemporaryDir dir;
	LogStorage::Options o;
	o.root = dir.path();
	o.stopDiskBytes = std::numeric_limits<qint64>::max(); // "the disk is full"
	o.lowDiskBytes = std::numeric_limits<qint64>::max();
	LogStorage storage;
	QVERIFY(storage.open(QStringLiteral("20260301-000000-cccc"), o, nullptr, nullptr));
	storage.write({ sample(1, Level::Error, QStringLiteral("Core"), QStringLiteral("x")) }, { sample(1, Level::Error, QStringLiteral("Core"), QStringLiteral("x")) });
	storage.flush();
	QVERIFY(storage.stats().stopped);
	QCOMPARE(QFileInfo(storage.currentFile(false, true)).size(), 0);
	QFile errors(dir.path() + QStringLiteral("/metadata/logging-errors.txt"));
	QVERIFY(errors.open(QIODevice::ReadOnly));
	QVERIFY(errors.readAll().contains("Disk almost full"));
	storage.close(true);
}

void TestLogging::permissionError()
{
	QTemporaryDir dir;
	QFile blocker(dir.path() + QStringLiteral("/not-a-folder"));
	QVERIFY(blocker.open(QIODevice::WriteOnly));
	blocker.close();
	LogStorage::Options o;
	o.root = blocker.fileName() + QStringLiteral("/logs");
	LogStorage storage;
	QString error;
	QVERIFY(!storage.open(QStringLiteral("20260301-000000-dddd"), o, nullptr, &error));
	QVERIFY(!error.isEmpty());
}

void TestLogging::writeFailureFallback()
{
	QTemporaryDir dir;
	QFile blocker(dir.path() + QStringLiteral("/not-a-folder"));
	QVERIFY(blocker.open(QIODevice::WriteOnly));
	blocker.close();
	LogStorage::Options o;
	o.root = dir.path() + QStringLiteral("/logs");
	LogStorage storage;
	QVERIFY(storage.open(QStringLiteral("20260301-000000-eeee"), o, nullptr, nullptr));
	o.root = blocker.fileName() + QStringLiteral("/logs"); // can no longer be written
	storage.setOptions(o);
	storage.write({ sample(1, Level::Error, QStringLiteral("Core"), QStringLiteral("kept")) }, { sample(1, Level::Error, QStringLiteral("Core"), QStringLiteral("kept")) });
	storage.flush();
	QVERIFY(storage.stats().fallback);
	const QString fallback = storage.stats().root;
	QVERIFY(QFile(storage.currentFile(false, true)).exists());
	storage.close(true);
	QVERIFY(readEvents(fallback + QStringLiteral("/full/general/sessions/20260301-000000-eeee.jsonl")).size() == 1
		|| readEvents(fallback + QStringLiteral("/full/general/latest.jsonl")).size() >= 1);
	QDir(fallback).removeRecursively();
}

void TestLogging::damagedFiles()
{
	QTemporaryDir dir;
	QDir().mkpath(dir.path() + QStringLiteral("/metadata"));
	const QString path = dir.path() + QStringLiteral("/damaged.jsonl");
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	for (int i = 1; i <= 10; ++i) {
		f.write(QJsonDocument(sample(quint64(i), Level::Info, QStringLiteral("Core"), QStringLiteral("line %1").arg(i)).toJson()).toJson(QJsonDocument::Compact) + '\n');
		if (i == 5) f.write("{this is not json\n");
	}
	f.write("{\"id\":\"99\",\"mess"); // cut off by a crash
	f.close();
	LogFile file;
	QVERIFY(file.open(path, nullptr));
	QCOMPARE(file.count(), 11); // the cut line isn't counted
	LogSource source;
	QVERIFY(source.setFiles({ path }, nullptr));
	Event bad;
	QVERIFY(source.event(5, &bad));
	QVERIFY(bad.message.startsWith(QLatin1String("(damaged line)")));
	int good = 0, broken = 0;
	QString error;
	QVERIFY(LogStorage::repair(path, &good, &broken, &error));
	QCOMPARE(good, 10);
	QCOMPARE(broken, 2);
	QVERIFY(QFileInfo::exists(path + QStringLiteral(".bad")));
	QCOMPARE(readEvents(path).size(), 10);

	// Checksums of finished files find changes made afterwards.
	LogStorage::Options o;
	o.root = dir.path() + QStringLiteral("/logs");
	LogStorage storage;
	QVERIFY(storage.open(QStringLiteral("20260301-000000-ffff"), o, nullptr, nullptr));
	storage.write({ sample(1, Level::Info, QStringLiteral("Core"), QStringLiteral("a")) }, { sample(1, Level::Info, QStringLiteral("Core"), QStringLiteral("a")) });
	storage.close(true);
	QVERIFY(LogStorage::verify(o.root).isEmpty());
	QFile tamper(o.root + QStringLiteral("/full/general/latest.jsonl"));
	QVERIFY(tamper.open(QIODevice::Append));
	tamper.write("{}\n");
	tamper.close();
	QCOMPARE(LogStorage::verify(o.root).size(), 1);
}

void TestLogging::abnormalExitAndCrash()
{
	QTemporaryDir dir;
	const QString root = dir.path() + QStringLiteral("/logs");
	for (const char *mode : { "kill", "crash" }) {
		QProcess child;
		child.setProcessChannelMode(QProcess::MergedChannels);
		child.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--log-child"), QLatin1String(mode), root });
		QVERIFY(child.waitForFinished(60000));
		QVERIFY2(child.exitStatus() == QProcess::CrashExit || child.exitCode() != 0, mode);
	}
	LogStorage storage;
	LogStorage::Options o;
	o.root = root;
	QStringList found;
	QVERIFY(storage.open(QStringLiteral("29990101-000000-0000"), o, &found, nullptr));
	// The second child already found the first one's session unfinished; this start finds the second.
	QCOMPARE(found.size(), 1);
	QStringList unclean;
	for (const LogStorage::SessionInfo &s : LogStorage::sessions(root)) {
		if (s.unclean) unclean << s.id;
	}
	QCOMPARE(unclean.size(), 2);
	const QStringList written = CrashHandler::reportUnclean(root, unclean);
	QCOMPARE(written.size(), 1); // the crashed one already has its report
	QFile ended(written.first());
	QVERIFY(ended.open(QIODevice::ReadOnly));
	const QByteArray endedText = ended.readAll();
	QVERIFY(endedText.contains("ended without quitting"));
	QVERIFY2(endedText.contains("child event 99"), endedText.right(400).constData()); // flushed before the kill
	const QList<CrashHandler::Report> reports = CrashHandler::reports(root);
	QCOMPARE(reports.size(), 2);
	bool crashSeen = false;
	for (const CrashHandler::Report &r : reports) {
		if (r.kind != QLatin1String("crash")) continue;
		crashSeen = true;
		QFile f(r.path);
		QVERIFY(f.open(QIODevice::ReadOnly));
		const QByteArray text = f.readAll();
		QVERIFY2(text.contains("Crash: "), text.left(500).constData());
		QVERIFY(text.contains("Stack (addresses)"));
		QVERIFY(text.contains("child event 49"));		 // the last events, from the crash ring
		QVERIFY(text.contains("Doing: testing crashes")); // what RYTE was doing
		QVERIFY(!r.summary.isEmpty());
	}
	QVERIFY(crashSeen);
	storage.close(true);
}

void TestLogging::searchFilterAndStatistics()
{
	QTemporaryDir dir;
	LogStorage::Options o;
	o.root = dir.path();
	o.text = false;
	o.categoryFiles = false;
	o.projectFiles = false;
	o.maxFileBytes = std::numeric_limits<qint64>::max();
	LogStorage storage;
	QVERIFY(storage.open(QStringLiteral("20260301-000000-1111"), o, nullptr, nullptr));
	constexpr int kEvents = 300000;
	QElapsedTimer t;
	t.start();
	const QStringList cats { QStringLiteral("Core"), QStringLiteral("Network"), QStringLiteral("Build"), QStringLiteral("GUI") };
	QList<Event> batch;
	for (int i = 1; i <= kEvents; ++i) {
		Event e = sample(quint64(i), i % 100 == 0 ? Level::Error : Level::Info, cats.at(i % 4), i % 1000 == 0 ? QStringLiteral("Disk quota EXCEEDED on volume %1").arg(i) : QStringLiteral("ordinary event %1").arg(i));
		batch << e;
		if (batch.size() == 5000) {
			storage.write(batch, batch);
			batch.clear();
		}
	}
	storage.close(true);
	qInfo("Wrote %d events in %lld ms (%.0f events/s)", kEvents, t.elapsed(), kEvents * 1000.0 / qMax<qint64>(1, t.elapsed()));
	const QString file = dir.path() + QStringLiteral("/full/general/latest.jsonl");
	t.restart();
	LogSource source;
	QVERIFY(source.setFiles({ file }, nullptr));
	qInfo("Opened %d events (stored index) in %lld ms", source.count(), t.elapsed());
	QCOMPARE(source.count(), kEvents);
	QFile::remove(dir.path() + QStringLiteral("/metadata/index/general-latest.jsonl.idx"));
	t.restart();
	LogSource scanned;
	QVERIFY(scanned.setFiles({ file }, nullptr));
	qInfo("Indexed %d events without the stored index in %lld ms", scanned.count(), t.elapsed());
	QCOMPARE(scanned.count(), kEvents);

	t.restart();
	for (int i = 0; i < 2000; ++i) {
		Event e;
		const int row = int((quint64(i) * 2654435761u) % kEvents);
		QVERIFY(source.event(row, &e));
		QCOMPARE(e.id, quint64(row + 1));
	}
	qInfo("2000 random rows read in %lld ms", t.elapsed());
	QCOMPARE(source.indexOfId(123456), 123455);

	Query q;
	q.levels = 1u << int(Level::Error);
	t.restart();
	QCOMPARE(int(filter(source, q, nullptr).size()), kEvents / 100);
	qInfo("Level filter over %d events: %lld ms", kEvents, t.elapsed());
	q = Query();
	q.categories = { QStringLiteral("Network") };
	QCOMPARE(int(filter(source, q, nullptr).size()), kEvents / 4);
	q = Query();
	q.text = QStringLiteral("quota exceeded");
	QVERIFY(q.compile().isEmpty());
	t.restart();
	QCOMPARE(int(filter(source, q, nullptr).size()), kEvents / 1000);
	qInfo("Text search over %d events: %lld ms", kEvents, t.elapsed());
	q.caseSensitive = true;
	q.compile();
	QCOMPARE(int(filter(source, q, nullptr).size()), 0);
	q = Query();
	q.text = QStringLiteral("volume \\d+000$");
	q.regex = true;
	QVERIFY(q.compile().isEmpty());
	t.restart();
	QCOMPARE(int(filter(source, q, nullptr).size()), kEvents / 1000);
	qInfo("Regex search over %d events: %lld ms", kEvents, t.elapsed());
	QCOMPARE(q.highlights(QStringLiteral("on volume 5000")).size(), 1);
	q.text = QStringLiteral("([");
	QVERIFY(!q.compile().isEmpty());
	q = Query();
	q.fromMs = 1767225600000LL + 100 * 10;
	q.toMs = 1767225600000LL + 199 * 10;
	QCOMPARE(int(filter(source, q, nullptr).size()), 100);
	std::atomic<bool> cancel { true };
	q = Query();
	q.text = QStringLiteral("x");
	q.compile();
	QVERIFY(filter(source, q, &cancel).empty());

	t.restart();
	const Statistics s = statistics(source, nullptr, nullptr);
	qInfo("Statistics over %d events: %lld ms", kEvents, t.elapsed());
	QCOMPARE(s.total, kEvents);
	QCOMPARE(s.byLevel[int(Level::Error)], kEvents / 100);
	QCOMPARE(s.byCategory.value(QStringLiteral("GUI")), kEvents / 4);
	QVERIFY(!s.perMinute.isEmpty());
}

void TestLogging::exportFormats()
{
	LogSource source;
	QList<Event> events;
	for (int i = 1; i <= 50; ++i) {
		Event e = sample(quint64(i), i % 10 ? Level::Info : Level::Error, QStringLiteral("Export"), QStringLiteral("row %1, with \"quotes\" <b>").arg(i));
		if (i == 10) e.stack = { QStringLiteral("main"), QStringLiteral("run") };
		events << e;
	}
	source.setEvents(events);
	const std::vector<int> rows { 0, 9, 19 };
	QTemporaryDir dir;
	for (const QString &name : Export::formatNames()) {
		Export::Format f;
		QVERIFY(Export::formatFromName(name, &f));
		const QString path = dir.path() + QStringLiteral("/out.") + name;
		const Export::Result r = Export::write(source, name == QLatin1String("csv") ? &rows : nullptr, f, path, QStringLiteral("Test export"));
		QVERIFY2(r.ok, qPrintable(name + QStringLiteral(": ") + r.error));
		QVERIFY(QFileInfo(path).size() > 0);
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QByteArray data = file.readAll();
		if (name == QLatin1String("json")) {
			QJsonParseError pe;
			QCOMPARE(QJsonDocument::fromJson(data, &pe).array().size(), 50);
		} else if (name == QLatin1String("jsonl")) {
			QCOMPARE(data.count('\n'), 50);
		} else if (name == QLatin1String("csv")) {
			QCOMPARE(data.count('\n'), 4); // header + 3 rows
			QVERIFY(data.contains("\"row 1, with \"\"quotes\"\" <b>\""));
		} else if (name == QLatin1String("html")) {
			QVERIFY(data.contains("&lt;b&gt;"));
			QVERIFY(!data.contains("<b>"));
		} else if (name == QLatin1String("zip")) {
			Zip::Archive a;
			QString e;
			QVERIFY(a.open(path, &e));
			QCOMPARE(a.entries().size(), 3);
		} else if (name == QLatin1String("txt")) {
			QVERIFY(data.contains("    at run"));
		}
	}
}

void TestLogging::throughput()
{
	EngineConfig c = testConfig(m_root);
	c.storage.privateLog = false;
	Engine::instance().configure(c);
	Log::flush();
	constexpr int kEvents = 200000;
	QElapsedTimer t;
	t.start();
	for (int i = 0; i < kEvents; ++i) Log::write(Level::Info, QStringLiteral("Performance"), QStringLiteral("event"), { {}, QJsonObject { { "i", i } } });
	const qint64 submitNs = t.nsecsElapsed();
	Engine::instance().flush(60000);
	const qint64 totalMs = t.elapsed();
	qInfo("Logging call: %.0f ns per event on the caller; %d events on disk in %lld ms (%.0f events/s)", double(submitNs) / kEvents, kEvents, totalMs,
		kEvents * 1000.0 / qMax<qint64>(1, totalMs));
	qInfo("Longest writer batch: %lld us", Engine::instance().stats().batchMaxUs);
	QVERIFY(double(submitNs) / kEvents < 20000); // 20 µs: generous for slow CI machines
	Engine::instance().configure(testConfig(m_root));
}

void TestLogging::noDeadlockUnderStress()
{
	std::atomic<bool> stop { false };
	std::vector<std::thread> threads;
	for (int n = 0; n < 4; ++n) {
		threads.emplace_back([&stop, n] {
			while (!stop) Log::write(Level(n % kLevelCount), QStringLiteral("Thread"), QStringLiteral("stress"));
		});
	}
	threads.emplace_back([&stop] {
		while (!stop) Engine::instance().flush(1000);
	});
	threads.emplace_back([&stop, this] {
		bool shrink = false;
		while (!stop) {
			EngineConfig c = testConfig(m_root);
			c.queueSize = shrink ? 512 : 100000;
			shrink = !shrink;
			Engine::instance().configure(c);
			QThread::msleep(5);
		}
	});
	threads.emplace_back([&stop] {
		while (!stop) {
			Engine::instance().recent(false, 0, 100);
			Engine::instance().stats();
		}
	});
	QThread::msleep(1500);
	stop = true;
	QElapsedTimer t;
	t.start();
	for (auto &th : threads) th.join();
	QVERIFY(t.elapsed() < 10000);
	Engine::instance().configure(testConfig(m_root));
	Log::flush();
}

void TestLogging::memoryStaysBounded()
{
	EngineConfig c = testConfig(m_root);
	c.memoryEvents = 5000;
	c.storage.privateLog = false;
	Engine::instance().configure(c);
	for (int round = 0; round < 10; ++round) {
		for (int i = 0; i < 20000; ++i) Log::write(Level::Info, QStringLiteral("Memory"), QStringLiteral("round %1").arg(round));
		Engine::instance().flush(60000);
	}
	QVERIFY(Engine::instance().recent(false, 0, 1000000).size() <= 5000);
	QVERIFY(Engine::instance().recent(true, 0, 1000000).size() <= 5000);
	Engine::instance().configure(testConfig(m_root));
}

// A child process for abnormalExitAndCrash: writes events, then dies without quitting.
static int runChild(const QString &mode, const QString &root)
{
	EngineConfig c = testConfig(root);
	Engine::instance().start(c, nullptr);
	CrashHandler::install(root, Engine::instance().session());
	Log::setActivity(QStringLiteral("testing crashes"));
	for (int i = 0; i < 100; ++i) Log::write(Level::Info, QStringLiteral("Core"), QStringLiteral("child event %1").arg(i));
	Log::flush();
	if (mode == QLatin1String("kill")) {
#if defined(Q_OS_WIN)
		TerminateProcess(GetCurrentProcess(), 3);
#else
		_exit(3);
#endif
	}
#if defined(Q_OS_WIN)
	SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
#endif
	for (int i = 0; i < 50; ++i) Log::write(Level::Info, QStringLiteral("Core"), QStringLiteral("child event %1").arg(i));
	Log::flush();
	volatile int *nothing = nullptr;
	*nothing = 1;
	return 0;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	QCoreApplication::setApplicationVersion(QStringLiteral("test"));
	const QStringList args = app.arguments();
	if (args.size() >= 4 && args.at(1) == QLatin1String("--log-child")) return runChild(args.at(2), args.at(3));
	TestLogging t;
	return QTest::qExec(&t, argc, argv);
}

#include "tst_logging.moc"
