#include "plot/Expr.h"
#include "studio/home/DevProject.h"
#include "trace/Trace.h"

#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

class TestLab : public QObject
{
	Q_OBJECT

private slots:
	void devProjectScan()
	{
		QTemporaryDir dir;
		const QString root = dir.path();
		for (const char *rel : { "main.ryui", "b/Login.ryflow", "Level.ryscene", "art/hero.png", "effects/water.ryshader", "plugins/wobble.js", "tool.js",
				 ".git/x.ryui", "build/out.ryscene", "node_modules/a/pic.png" }) {
			const QString path = root + QLatin1Char('/') + QLatin1String(rel);
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			QVERIFY(f.open(QIODevice::WriteOnly));
		}
		const QList<QStringList> g = DevProject::scan(root);
		QCOMPARE(g.size(), 4);
		QCOMPARE(g[0], QStringList { root + "/main.ryui" });
		QCOMPARE(g[1], QStringList { root + "/b/Login.ryflow" });
		QCOMPARE(g[2], QStringList { root + "/Level.ryscene" }); // build/ is skipped
		QCOMPARE(g[3], (QStringList { root + "/art/hero.png", root + "/effects/water.ryshader", root + "/plugins/wobble.js" })); // tool.js is not a game plugin
		QVERIFY(DevProject::scan(QString())[0].isEmpty());
	}
	void expressions()
	{
		auto value = [](const QString &text, QHash<QString, double> vars = {}) {
			Expr e;
			QString error;
			if (!e.parse(text, &error)) return std::nan("");
			return e.eval(vars);
		};
		QCOMPARE(value("1 + 2 * 3"), 7.0);
		QCOMPARE(value("bezier(0, 1, 2, 3, 4)"),1.0);
		QCOMPARE(value("bezier(1, 1, 2, 3, 4)"),4.0);
		QCOMPARE(value("bezier(0.5, 0, 0, 1, 1)"),0.5);
		QCOMPARE(value("length3(3,4,0)"),5.0);
		QCOMPARE(value("dot3(1,2,3,4,5,6)"),32.0);
		QCOMPARE(value("raySphere(0,0,-5,0,0,1,0,0,0,1)"),4.0);
		QVERIFY(std::isnan(value("raySphere(0,5,-5,0,0,1,0,0,0,1)")));
		QCOMPARE(value("rayPlane(0,1,0,0,-1,0,0,1,0,0)"),1.0);
		QCOMPARE(value("(1 + 2) * 3"), 9.0);
		QCOMPARE(value("2^3^2"), 512.0); // right to left
		QCOMPARE(value("-2^2"), -4.0);
		QCOMPARE(value("2^-1"), 0.5);
		QCOMPARE(value("1.5e3 / 3"), 500.0);
		QCOMPARE(value("max(3, x) + abs(-1)", { { "x", 5 } }), 6.0);
		QVERIFY(std::fabs(value("sin(pi/2) + ln(e)") - 2.0) < 1e-12);
		QVERIFY(std::isnan(value("a + 1"))); // unknown name
		Expr e;
		QString error;
		QVERIFY(e.parse("a*sin(k*x - w*t)", &error));
		QCOMPARE(e.names(), (QSet<QString> { "a", "k", "x", "w", "t" }));
		QVERIFY(!e.parse("sin(1", &error));
		QVERIFY(error.contains("Missing )"));
		QVERIFY(!e.parse("foo(1)", &error));
		QVERIFY(error.contains("foo"));
		QVERIFY(!e.parse("min(1)", &error));
		QVERIFY(!e.parse("1 +", &error));
		QVERIFY(!e.parse("2 3", &error));
	}

	void recordsAndReplays()
	{
		const QString python = QStandardPaths::findExecutable("python3");
		if (python.isEmpty()) QSKIP("no python3");
		QTemporaryDir dir;
		QFile script(dir.filePath("prog.py"));
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("def double(n):\n"
					 "    r = n * 2\n"
					 "    return r\n"
					 "total = 0\n"
					 "for i in range(3):\n"
					 "    total += double(i)\n"
					 "print(total)\n");
		script.close();
		QFile rec(dir.filePath("rec.py"));
		QVERIFY(rec.open(QIODevice::WriteOnly));
		rec.write(Trace::pythonRecorder());
		rec.close();
		const QString out = dir.filePath("prog.trace");
		QProcess p;
		p.start(python, { rec.fileName(), out, script.fileName() });
		QVERIFY(p.waitForFinished(30000));
		QCOMPARE(QString::fromUtf8(p.readAllStandardOutput()).trimmed(), QString("6"));
		Trace t;
		QString problem;
		QVERIFY2(t.load(out, &problem), qPrintable(problem));
		QVERIFY(t.error.isEmpty());
		QVERIFY(!t.truncated);
		QVERIFY(t.steps.size() > 15);
		// three returns from double() with 0, 2, 4
		QStringList returns;
		for (const TraceStep &s : t.steps) {
			if (s.event == "return" && s.function == "double") returns << s.returnValue;
		}
		QCOMPARE(returns, (QStringList { "0", "2", "4" }));
		QCOMPARE(t.steps.first().line, 1);
		// inside double() the depth is one more than at module level
		int callee = -1;
		for (int i = 0; i < t.steps.size(); ++i) {
			if (t.steps[i].function == "double") {
				callee = i;
				break;
			}
		}
		QVERIFY(callee > 0);
		QCOMPARE(t.steps[callee].depth, t.steps.first().depth + 1);
		// the last step at module level: total is 6, and the line that set it was line 6
		int last = -1;
		for (int i = t.steps.size() - 1; i >= 0; --i) {
			if (t.steps[i].function == "<module>" && t.steps[i].event == "line") {
				last = i;
				break;
			}
		}
		QCOMPARE(t.steps[last].line, 7);
		const int who = t.lastChange(last, "total");
		QVERIFY(who >= 0);
		QCOMPARE(t.steps[who].line, 6);
	}

	void crashIsKept()
	{
		const QString python = QStandardPaths::findExecutable("python3");
		if (python.isEmpty()) QSKIP("no python3");
		QTemporaryDir dir;
		QFile script(dir.filePath("bad.py"));
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write("x = 1\ny = x / 0\n");
		script.close();
		QFile rec(dir.filePath("rec.py"));
		QVERIFY(rec.open(QIODevice::WriteOnly));
		rec.write(Trace::pythonRecorder());
		rec.close();
		QProcess p;
		p.start(python, { rec.fileName(), dir.filePath("bad.trace"), script.fileName() });
		QVERIFY(p.waitForFinished(30000));
		Trace t;
		QString problem;
		QVERIFY(t.load(dir.filePath("bad.trace"), &problem));
		QVERIFY(t.error.contains("ZeroDivisionError"));
		QCOMPARE(t.lastException(), int(t.steps.size()) - 2); // Python reports the frame's return after it
		QCOMPARE(t.steps[t.lastException()].line, 2);
		QVERIFY(t.steps[t.lastException()].returnValue.contains("division"));
		QFile junk(dir.filePath("junk.trace"));
		QVERIFY(junk.open(QIODevice::WriteOnly));
		junk.write("{\"hello\":1}\n");
		junk.close();
		QVERIFY(!t.load(junk.fileName(), &problem));
	}
};

QTEST_GUILESS_MAIN(TestLab)
#include "tst_lab.moc"
