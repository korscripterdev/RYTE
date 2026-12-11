#include "notebook/Notebook.h"
#include "notebook/NotebookKernel.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

class TestNotebook : public QObject
{
	Q_OBJECT

	QString python() const
	{
		for (const char *name : { "python3", "python" }) {
			const QString path = QStandardPaths::findExecutable(QString::fromLatin1(name));
			if (!path.isEmpty()) {
				return path;
			}
		}
		return {};
	}

	// Runs code and collects its outputs until the cell is done.
	struct Run {
		QJsonArray outputs;
		int count = -2;
		bool ok = false;
	};
	Run run(NotebookKernel &kernel, const QString &code)
	{
		Run r;
		const int id = kernel.execute(code);
		auto onOutput = connect(&kernel, &NotebookKernel::output, this, [&](int i, const QJsonObject &o) {
			if (i == id) {
				Notebook::appendOutput(r.outputs, o);
			}
		});
		auto onDone = connect(&kernel, &NotebookKernel::finished, this, [&](int i, int count, bool ok) {
			if (i == id) {
				r.count = count;
				r.ok = ok;
			}
		});
		if (!QTest::qWaitFor([&] { return r.count != -2; }, 20000)) {
			qWarning("cell timed out: %s", qPrintable(code));
		}
		disconnect(onOutput);
		disconnect(onDone);
		return r;
	}

private slots:
	void parseAndSerializeKeepsFields()
	{
		const QByteArray data = R"JSON({
 "cells": [
  {"cell_type": "markdown", "id": "a1", "metadata": {"tags": ["x"]}, "source": ["# Title\n", "text"]},
  {"cell_type": "code", "execution_count": 3, "id": "b2", "metadata": {},
   "outputs": [{"name": "stdout", "output_type": "stream", "text": ["hi\n"]}], "source": "print('hi')"}
 ],
 "metadata": {"kernelspec": {"language": "python", "name": "python3"}, "custom": 1},
 "nbformat": 4, "nbformat_minor": 4
})JSON";
		Notebook nb;
		QString error;
		QVERIFY2(Notebook::parse(data, &nb, &error), qPrintable(error));
		QCOMPARE(nb.cells.size(), 2);
		QCOMPARE(nb.cells[0].type, QStringLiteral("markdown"));
		QCOMPARE(nb.cells[0].source, QStringLiteral("# Title\ntext"));
		QCOMPARE(nb.cells[1].executionCount.toInt(), 3);
		QCOMPARE(nb.language(), QStringLiteral("python"));

		const QByteArray saved = nb.serialize();
		QVERIFY(saved.contains("\n \"cells\": [")); // one-space indent like Jupyter
		QVERIFY(saved.contains("\"source\": [\n    \"# Title\\n\",\n    \"text\"\n   ]"));
		const QJsonObject root = QJsonDocument::fromJson(saved).object();
		QCOMPARE(root.value("nbformat_minor").toInt(), 4);
		QCOMPARE(root.value("metadata").toObject().value("custom").toInt(), 1);
		const QJsonObject md = root.value("cells").toArray().at(0).toObject();
		QCOMPARE(md.value("id").toString(), QStringLiteral("a1"));
		QCOMPARE(md.value("metadata").toObject().value("tags").toArray().at(0).toString(), QStringLiteral("x"));
		QVERIFY(!md.contains("outputs")); // markdown cells have no outputs
		const QJsonObject code = root.value("cells").toArray().at(1).toObject();
		QCOMPARE(code.value("outputs").toArray().size(), 1);

		Notebook again;
		QVERIFY(Notebook::parse(saved, &again, &error));
		QCOMPARE(again.serialize(), saved); // stable round trip
	}

	void emptyFileAndBadFiles()
	{
		Notebook nb;
		QString error;
		QVERIFY(Notebook::parse("  \n", &nb, &error));
		QCOMPARE(nb.cells.size(), 1);
		QCOMPARE(nb.cells[0].type, QStringLiteral("code"));
		QVERIFY(nb.serialize().contains("\"outputs\": []"));
		QVERIFY(!Notebook::parse("{\"nbformat\": 3, \"worksheets\": []}", &nb, &error));
		QVERIFY(error.contains('3'));
		QVERIFY(!Notebook::parse("not json", &nb, &error));
	}

	void streamsMergeAndAnsiIsStripped()
	{
		QJsonArray outputs;
		const auto stream = [](const char *name, const char *text) {
			return QJsonObject { { "output_type", "stream" }, { "name", name }, { "text", text } };
		};
		Notebook::appendOutput(outputs, stream("stdout", "a"));
		Notebook::appendOutput(outputs, stream("stdout", "b"));
		Notebook::appendOutput(outputs, stream("stderr", "c"));
		QCOMPARE(outputs.size(), 2);
		QCOMPARE(outputs[0].toObject().value("text").toString(), QStringLiteral("ab"));
		QCOMPARE(Notebook::stripAnsi(QStringLiteral("\x1b[0;31mError\x1b[0m!")), QStringLiteral("Error!"));
	}

	void kernelKeepsStateAndReportsResults()
	{
		const QString py = python();
		if (py.isEmpty()) {
			QSKIP("no python on PATH");
		}
		NotebookKernel kernel;
		kernel.setInterpreter(py, QDir::tempPath(), QProcessEnvironment::systemEnvironment());

		Run a = run(kernel, QStringLiteral("x = 21\nprint('hello')\nimport os\nos.write(1, b'raw\\n')\nos.write(2, b'err\\n')\nx * 2"));
		QVERIFY(a.ok);
		QCOMPARE(a.count, 1);
		QString stdoutText, stderrText, result;
		for (const QJsonValue &v : a.outputs) {
			const QJsonObject o = v.toObject();
			if (o.value("name") == "stdout") stdoutText += o.value("text").toString();
			if (o.value("name") == "stderr") stderrText += o.value("text").toString();
			if (o.value("output_type") == "execute_result") result = o.value("data").toObject().value("text/plain").toString();
		}
		QCOMPARE(stdoutText, QStringLiteral("hello\nraw\n")); // written below Python: still this cell's, protocol intact
		QCOMPARE(stderrText, QStringLiteral("err\n"));
		QCOMPARE(result, QStringLiteral("42"));

		Run b = run(kernel, QStringLiteral("class H:\n    def _repr_html_(self): return '<b>x</b>'\nH()"));
		QVERIFY(b.ok);
		QCOMPARE(b.count, 2);
		QCOMPARE(b.outputs.last().toObject().value("data").toObject().value("text/html").toString(), QStringLiteral("<b>x</b>"));

		Run c = run(kernel, QStringLiteral("def f():\n    return 1 / 0\nf()"));
		QVERIFY(!c.ok);
		const QJsonObject err = c.outputs.last().toObject();
		QCOMPARE(err.value("ename").toString(), QStringLiteral("ZeroDivisionError"));
		const QString tb = Notebook::joinText(err.value("traceback"));
		QVERIFY2(tb.contains("<cell 3>") && tb.contains("return 1 / 0") && !tb.contains("<string>"), qPrintable(tb));

		Run d = run(kernel, QStringLiteral("x"));
		QCOMPARE(d.outputs.last().toObject().value("data").toObject().value("text/plain").toString(), QStringLiteral("21"));

		// input() asks RYTE, and the answer comes back.
		connect(&kernel, &NotebookKernel::inputRequested, &kernel, [&](int, const QString &prompt) {
			kernel.sendInput(prompt + QStringLiteral("!"));
		});
		Run e = run(kernel, QStringLiteral("input('name?')"));
		QCOMPARE(e.outputs.last().toObject().value("data").toObject().value("text/plain").toString(), QStringLiteral("'name?!'"));
	}

	void kernelInterruptAndRestart()
	{
		const QString py = python();
		if (py.isEmpty()) {
			QSKIP("no python on PATH");
		}
		NotebookKernel kernel;
		kernel.setInterpreter(py, QDir::tempPath(), QProcessEnvironment::systemEnvironment());
		run(kernel, QStringLiteral("y = 5"));
#ifndef Q_OS_WIN
		Run slow;
		const int id = kernel.execute(QStringLiteral("import time\nprint('start', flush=True)\ntime.sleep(30)"));
		const int queued = kernel.execute(QStringLiteral("print('never')"));
		bool queuedDropped = false;
		connect(&kernel, &NotebookKernel::output, this, [&](int i, const QJsonObject &o) {
			if (i == id) Notebook::appendOutput(slow.outputs, o);
		});
		connect(&kernel, &NotebookKernel::finished, this, [&](int i, int count, bool ok) {
			if (i == id) { slow.count = count; slow.ok = ok; }
			if (i == queued) queuedDropped = count == -1;
		});
		QTRY_VERIFY_WITH_TIMEOUT(!slow.outputs.isEmpty(), 10000);
		kernel.interrupt();
		QTRY_VERIFY_WITH_TIMEOUT(slow.count != -2, 5000);
		QVERIFY(!slow.ok);
		QCOMPARE(slow.outputs.last().toObject().value("ename").toString(), QStringLiteral("KeyboardInterrupt"));
		QVERIFY(queuedDropped);
		QCOMPARE(run(kernel, QStringLiteral("y")).outputs.last().toObject().value("data").toObject().value("text/plain").toString(), QStringLiteral("5"));
#endif
		kernel.restart();
		Run after = run(kernel, QStringLiteral("y"));
		QVERIFY(!after.ok);
		QCOMPARE(after.outputs.last().toObject().value("ename").toString(), QStringLiteral("NameError"));
		QCOMPARE(after.count, 1); // counting starts again
	}
};

QTEST_GUILESS_MAIN(TestNotebook)
#include "tst_notebook.moc"
