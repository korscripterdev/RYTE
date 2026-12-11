#include "coverage/Coverage.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

void write(const QString &path, const QByteArray &data)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	f.write(data);
}

} // namespace

class TestCoverage : public QObject
{
	Q_OBJECT

private slots:
	void lcovRelativeNamesAndRepeatedFiles()
	{
		QTemporaryDir dir;
		write(dir.filePath("src/a.c"), "int a;\n");
		const QString text = QStringLiteral(
			"TN:\nSF:src/a.c\nDA:1,3\nDA:2,0\nDA:3,1\nLF:3\nLH:2\nend_of_record\n"
			"TN:\nSF:src/a.c\nDA:2,4\nend_of_record\n"
			"SF:/nowhere/b.c\nDA:7,0\nend_of_record\n");
		Coverage c;
		QVERIFY(Coverage::parseLcov(text, { dir.path() }, &c));
		QCOMPARE(c.files.size(), 2);
		const FileCoverage *a = c.file(dir.filePath("src/a.c"));
		QVERIFY(a);
		QVERIFY(a->found);
		QCOMPARE(a->lines.value(2), qint64(4)); // two runs add up
		QCOMPARE(a->covered(), 3);
		const FileCoverage *b = c.file("/nowhere/b.c");
		QVERIFY(b && !b->found);
		int covered = 0, total = 0;
		c.totals(&covered, &total);
		QCOMPARE(covered, 3);
		QCOMPARE(total, 4);
	}

	void coberturaUsesSourcesAndSkipsMethodLines()
	{
		QTemporaryDir dir;
		write(dir.filePath("pkg/mod.py"), "x = 1\n");
		const QByteArray xml = "<?xml version=\"1.0\" ?>\n<coverage line-rate=\"0.5\">\n"
							   " <sources><source>" + dir.path().toUtf8() + "</source></sources>\n"
							   " <packages><package name=\"pkg\"><classes>\n"
							   "  <class name=\"mod.py\" filename=\"pkg/mod.py\">\n"
							   "   <methods><method name=\"f\"><lines><line number=\"2\" hits=\"9\"/></lines></method></methods>\n"
							   "   <lines><line number=\"1\" hits=\"1\"/><line number=\"2\" hits=\"0\"/></lines>\n"
							   "  </class>\n"
							   " </classes></package></packages>\n</coverage>\n";
		Coverage c;
		QString error;
		QVERIFY2(Coverage::parseCobertura(xml, {}, &c, &error), qPrintable(error));
		const FileCoverage *f = c.file(dir.filePath("pkg/mod.py"));
		QVERIFY(f && f->found);
		QCOMPARE(f->lines.value(2), qint64(0)); // the method's copy of line 2 is not counted
		QCOMPARE(f->covered(), 1);
		QVERIFY(!Coverage::parseCobertura("<coverage><broken", {}, &c, &error));
	}

	void goProfileMapsImportPaths()
	{
		QTemporaryDir dir;
		write(dir.filePath("go.mod"), "module example.com/m\n\ngo 1.22\n");
		write(dir.filePath("calc/calc.go"), "package calc\n");
		const QString text = QStringLiteral(
			"mode: set\n"
			"example.com/m/calc/calc.go:3.20,5.2 1 1\n"
			"example.com/m/calc/calc.go:7.20,9.2 1 0\n");
		Coverage c;
		QVERIFY(Coverage::parseGo(text, dir.path(), &c));
		const FileCoverage *f = c.file(dir.filePath("calc/calc.go"));
		QVERIFY(f && f->found);
		QCOMPARE(f->total(), 6);
		QCOMPARE(f->covered(), 3);
	}

	void loadDetectsFormatAndFindsReports()
	{
		QTemporaryDir dir;
		write(dir.filePath("coverage/lcov.info"), "SF:a.js\nDA:1,1\nend_of_record\n");
		write(dir.filePath("node_modules/x/coverage/lcov.info"), "SF:z.js\nDA:1,1\nend_of_record\n");
		write(dir.filePath("coverage.out"), "mode: count\nm/a.go:1.1,2.1 1 2\n");
		write(dir.filePath("notes.txt"), "hello\n");
		const QStringList found = Coverage::findReports(dir.path());
		QCOMPARE(found.size(), 2); // node_modules is skipped
		Coverage c;
		QString error;
		QVERIFY(Coverage::load(dir.filePath("coverage/lcov.info"), dir.path(), &c, &error));
		QCOMPARE(c.files.first().lines.value(1), qint64(1));
		QVERIFY(Coverage::load(dir.filePath("coverage.out"), dir.path(), &c, &error));
		QCOMPARE(c.files.first().lines.value(2), qint64(2));
		QVERIFY(!Coverage::load(dir.filePath("notes.txt"), dir.path(), &c, &error));
		QVERIFY(error.contains("notes.txt"));
	}

	void pythonTracerReportsRunAndMissedLines()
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
		const QString root = QFileInfo(dir.path()).canonicalFilePath();
		write(root + "/pkg/calc.py",
			"def add(a, b):\n"         // 1
			"    return a + b\n"       // 2
			"\n"                       // 3
			"def unused(x):\n"         // 4
			"    if x > 0:\n"          // 5
			"        return x\n"       // 6
			"    return -x\n");        // 7
		write(root + "/main.py", "from pkg.calc import add\nfor i in range(3):\n    add(i, 1)\n");
		write(root + "/tracer.py", Coverage::pythonTracer());
		QProcess p;
		p.setWorkingDirectory(root);
		p.start(python, { root + "/tracer.py", root + "/out.info", root, "run", root + "/main.py" });
		QVERIFY(p.waitForFinished(30000));
		QCOMPARE(p.exitCode(), 0);
		Coverage c;
		QString error;
		QVERIFY2(Coverage::load(root + "/out.info", root, &c, &error), qPrintable(error));
		QCOMPARE(c.files.size(), 2); // the tracer's own file is left out
		const FileCoverage *calc = c.file(root + "/pkg/calc.py");
		QVERIFY(calc);
		QCOMPARE(calc->lines.value(2), qint64(3));
		QCOMPARE(calc->lines.value(1), qint64(1)); // the def line ran when the module loaded
		QVERIFY(calc->lines.contains(5) && calc->lines.value(5) == 0);
		QVERIFY(calc->lines.contains(7) && calc->lines.value(7) == 0);
		QVERIFY(!calc->lines.contains(3)); // blank lines are not code
	}
};

QTEST_GUILESS_MAIN(TestCoverage)
#include "tst_coverage.moc"
