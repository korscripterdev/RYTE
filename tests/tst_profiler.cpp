#include "profiler/Profile.h"
#include "profiler/ProfileRunner.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const ProfileFunction *find(const QList<ProfileFunction> &list, const QString &name)
{
	for (const ProfileFunction &f : list) {
		if (f.name == name) {
			return &f;
		}
	}
	return nullptr;
}

} // namespace

class TestProfiler : public QObject
{
	Q_OBJECT

private slots:
	void readsMacSampleCallGraph()
	{
		// Trimmed from real /usr/bin/sample output.
		const QString text = QStringLiteral(
			"Analysis of sampling busy (pid 1) every 1 millisecond\n"
			"Call graph:\n"
			"    4 Thread_42: Main Thread\n"
			"    + 4 _dyld_start  (in dyld) + 0  [0x1]\n"
			"    100 Thread_42   DispatchQueue_1: com.apple.main-thread  (serial)\n"
			"      100 start  (in dyld) + 6652  [0x185000d7c]\n"
			"      ! 90 main  (in busy) + 64  [0x1]  busy.c:4\n"
			"      !   60 mid  (in busy) + 24  [0x2]  busy.c:3\n"
			"      !   : 60 leaf  (in busy) + 28,24,...  [0x3,0x4,...]  busy.c:2\n"
			"      !   25 mid  (in busy) + 44  [0x5]  busy.c:3\n"
			"      !     20 leaf  (in busy) + 28  [0x3]  busy.c:2\n"
			"      10 exit  (in libsystem_c.dylib) + 44  [0x6]\n"
			"\n"
			"Total number in stack (recursive counted multiple, when >=5):\n"
			"        5       not  (in part) + 1  [0x7]\n");
		const Profile p = Profile::fromSampleText(text);
		QCOMPARE(p.totalSamples(), qint64(104));
		const QList<ProfileFunction> fns = p.functions();
		const ProfileFunction *mid = find(fns, QStringLiteral("mid"));
		QVERIFY(mid);
		QCOMPARE(mid->total, qint64(85)); // both call sites in main are one function
		QCOMPARE(mid->self, qint64(5));   // 25 - 20 below it
		QCOMPARE(mid->file, QStringLiteral("busy.c"));
		QCOMPARE(mid->line, 3);
		QCOMPARE(mid->module, QStringLiteral("busy"));
		const ProfileFunction *leaf = find(fns, QStringLiteral("leaf"));
		QCOMPARE(leaf->self, qint64(80));
		QCOMPARE(find(fns, QStringLiteral("main"))->self, qint64(5));
		QCOMPARE(find(fns, QStringLiteral("start"))->total, qint64(100));
		QVERIFY(!find(fns, QStringLiteral("not"))); // the summary after the graph is not read
		// One thread although sample lists it twice.
		QCOMPARE(p.node(0).children.size(), 1);
		QCOMPARE(p.node(p.node(0).children.first()).name, QStringLiteral("Thread_42"));
	}

	void readsPerfScript()
	{
		const QString text = QStringLiteral(
			"busy  1234 100.000001:     1001 cycles:u: \n"
			"\t    55d4c0e0113d leaf+0x14 (/home/u/busy)\n"
			"\t    55d4c0e01171 mid+0x1d (/home/u/busy)\n"
			"\t    55d4c0e011a0 main+0x30 (/home/u/busy)\n"
			"\n"
			"busy  1234 100.000002:     1001 cycles:u: \n"
			"\t    55d4c0e01171 mid+0x1d (/home/u/busy)\n"
			"\t    55d4c0e011a0 main+0x30 (/home/u/busy)\n"
			"\t    7f00 [unknown] ([unknown])\n"
			"\n");
		const Profile p = Profile::fromPerfScript(text);
		QCOMPARE(p.totalSamples(), qint64(2));
		const QList<ProfileFunction> fns = p.functions();
		QCOMPARE(find(fns, QStringLiteral("mid"))->total, qint64(2));
		QCOMPARE(find(fns, QStringLiteral("mid"))->self, qint64(1));
		QCOMPARE(find(fns, QStringLiteral("leaf"))->module, QStringLiteral("busy"));
		QVERIFY(find(fns, QStringLiteral("[unknown]")));
	}

	void recursionCountsOnce()
	{
		Profile p;
		const ProfileFrame f { QStringLiteral("fib"), QString(), QStringLiteral("a.py"), 1 };
		p.addStack({ f, f, f }, 3);
		p.addStack({ f }, 1);
		const QList<ProfileFunction> fns = p.functions();
		const ProfileFunction *fib = find(fns, QStringLiteral("fib"));
		QCOMPARE(fib->total, qint64(4));
		QCOMPARE(fib->self, qint64(4));
		QString error;
		QVERIFY(Profile::fromPythonJson("nope", &error).isEmpty());
		QVERIFY(!error.isEmpty());
	}

	void profilesPythonScript()
	{
		QString python;
		for (const char *name : { "python3", "python" }) {
			if (python.isEmpty()) {
				python = QStandardPaths::findExecutable(QString::fromLatin1(name));
			}
		}
		if (python.isEmpty()) {
			QSKIP("no python on PATH");
		}
		QTemporaryDir dir;
		QFile script(dir.filePath(QStringLiteral("work.py")));
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("import sys\n"
					 "def hot():\n    s = 0\n    for i in range(3_000_000):\n        s += i\n    return s\n"
					 "def cold():\n    return sum(range(10))\n"
					 "print('args', sys.argv[1:])\n"
					 "for _ in range(3):\n    hot()\n    cold()\n");
		script.close();
		ProfileRunner runner;
		QSignalSpy done(&runner, &ProfileRunner::finished);
		QString out;
		connect(&runner, &ProfileRunner::output, this, [&](const QString &t) { out += t; });
		runner.startPython(python, QProcessEnvironment::systemEnvironment(), script.fileName(), { QStringLiteral("x") }, dir.path());
		QVERIFY(done.wait(60000));
		const Profile p = done.first().at(0).value<Profile>();
		QVERIFY2(done.first().at(1).toString().isEmpty(), qPrintable(done.first().at(1).toString()));
		QVERIFY(out.contains(QStringLiteral("args ['x']")));
		const QList<ProfileFunction> fns = p.functions();
		const ProfileFunction *hot = find(fns, QStringLiteral("hot"));
		QVERIFY(hot);
		QVERIFY(hot->total > p.totalSamples() / 2);
		QCOMPARE(QFileInfo(hot->file).fileName(), QStringLiteral("work.py"));
		QCOMPARE(p.node(p.node(0).children.first()).name, QStringLiteral("<module>")); // the sampler's own frames are hidden
	}

	void profilesNativeProgram()
	{
		QString why;
		if (!ProfileRunner::nativeAvailable(&why)) {
			QSKIP(qPrintable(why));
		}
		const QString cc = QStandardPaths::findExecutable(QStringLiteral("cc"));
		if (cc.isEmpty()) {
			QSKIP("no C compiler to build the test program");
		}
		QTemporaryDir dir;
		QFile src(dir.filePath(QStringLiteral("busy.c")));
		QVERIFY(src.open(QIODevice::WriteOnly));
		src.write("#include <stdio.h>\n"
				  "static double leaf(int n){double s=0;for(int i=0;i<n;i++)s+=i*0.5;return s;}\n"
				  "int main(void){double t=0;for(int k=0;k<20000;k++)t+=leaf(200000);printf(\"%f\\n\",t);return 0;}\n");
		src.close();
		QCOMPARE(QProcess::execute(cc, { QStringLiteral("-g"), QStringLiteral("-O0"), src.fileName(), QStringLiteral("-o"), dir.filePath(QStringLiteral("busy")) }), 0);
		ProfileRunner runner;
		QSignalSpy done(&runner, &ProfileRunner::finished);
		runner.startNative(dir.filePath(QStringLiteral("busy")), {}, dir.path());
		QTest::qWait(1500);
		runner.stop(); // the program would run for a while; what was sampled still counts
		QVERIFY(done.wait(30000));
		QVERIFY2(done.first().at(1).toString().isEmpty(), qPrintable(done.first().at(1).toString()));
		const Profile p = done.first().at(0).value<Profile>();
		const QList<ProfileFunction> fns = p.functions();
		const ProfileFunction *leaf = find(fns, QStringLiteral("leaf"));
		QVERIFY(leaf);
		QVERIFY2(leaf->self >= 100, qPrintable(QString::number(leaf->self))); // about a second at one sample a millisecond
		QCOMPARE(leaf->file, QStringLiteral("busy.c"));
	}
};

QTEST_GUILESS_MAIN(TestProfiler)
#include "tst_profiler.moc"
