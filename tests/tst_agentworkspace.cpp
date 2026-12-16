#include "ai/AgentWorkspaceData.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace AgentWork;

class TestAgentWorkspace : public QObject
{
	Q_OBJECT
private slots:
	void modelAndArguments()
	{
		Agent a; a.backend = QStringLiteral("claude"); a.model = QStringLiteral("model/name:version");
		QVERIFY(validModel(a.model));
		auto args = arguments(a);
		QVERIFY(args.contains(QStringLiteral("plan")));
		QVERIFY(!args.contains(QStringLiteral("--dangerously-skip-permissions")));
		a.allowEdits = true;
		QVERIFY(arguments(a).contains(QStringLiteral("acceptEdits")));
		a.backend = QStringLiteral("gemini");
		QVERIFY(arguments(a).contains(QStringLiteral("auto_edit")));
		a.allowEdits = false;
		QVERIFY(arguments(a).contains(QStringLiteral("plan")));
		a.backend = QStringLiteral("codex");
		QVERIFY(arguments(a).contains(QStringLiteral("read-only")));
		QCOMPARE(arguments(a).last(), QStringLiteral("-"));
		a.model = QStringLiteral("--permission-mode=bypassPermissions");
		QVERIFY(arguments(a).isEmpty());
		QVERIFY(!validModel(QStringLiteral("model; touch /tmp/test")));
		QVERIFY(!validModel(QStringLiteral("model\nflag")));
		QVERIFY(statusArguments(QStringLiteral("gemini")).isEmpty());
		const Agent unknown = Agent::fromJson(QJsonObject { { "backend", "future-provider" } });
		QCOMPARE(unknown.backend, QStringLiteral("future-provider"));
		QVERIFY(arguments(unknown).isEmpty()); // never silently send work to a different provider

	}

	void runLevelGivesToolsAndNoPrompts()
	{
		Agent a; a.backend = QStringLiteral("claude"); a.allowEdits = true; a.allowRun = true;
		QStringList args = arguments(a);
		QProcessEnvironment env;
		QVERIFY(args.contains(QStringLiteral("bypassPermissions")));
		addRyteTools(a, QStringLiteral("/x/ryte-mcp"), &args, &env);
		QCOMPARE(args.at(args.indexOf(QStringLiteral("--mcp-config")) + 1), QStringLiteral("{\"mcpServers\":{\"ryte\":{\"command\":\"/x/ryte-mcp\"}}}"));
		a.backend = QStringLiteral("codex");
		args = arguments(a);
		addRyteTools(a, QStringLiteral("/x/ryte \"mcp\""), &args, &env);
		QCOMPARE(args.last(), QStringLiteral("-")); // the prompt still comes from standard input
		QVERIFY(args.contains(QStringLiteral("mcp_servers.ryte.command=\"/x/ryte \\\"mcp\\\"\"")));
		a.backend = QStringLiteral("gemini");
		args = arguments(a);
		QVERIFY(args.contains(QStringLiteral("yolo")));
		QTemporaryDir home; // the extension goes to ~/.gemini, so not the real one
		const QByteArray realHome = qgetenv("HOME");
		qputenv("HOME", home.path().toUtf8());
		addRyteTools(a, QStringLiteral("/x/ryte-mcp"), &args, &env);
		qputenv("HOME", realHome);
		QFile extension(home.path() + QStringLiteral("/.gemini/extensions/ryte/gemini-extension.json"));
		QVERIFY(extension.open(QIODevice::ReadOnly));
		const QJsonObject installed = QJsonDocument::fromJson(extension.readAll()).object();
		QCOMPARE(installed.value(QStringLiteral("name")).toString(), QStringLiteral("ryte"));
		QCOMPARE(installed.value(QStringLiteral("mcpServers")).toObject().value(QStringLiteral("ryte")).toObject().value(QStringLiteral("command")).toString(), QStringLiteral("/x/ryte-mcp"));
		// without the run level nothing is added, and a saved run flag never comes back without edits
		a.allowRun = false;
		args = arguments(a);
		const QStringList before = args;
		addRyteTools(a, QStringLiteral("/x/ryte-mcp"), &args, &env);
		QCOMPARE(args, before);
		QVERIFY(!Agent::fromJson(QJsonObject { { "allowRun", true } }).allowRun);
		QVERIFY(prompt(Agent { .allowEdits = true, .allowRun = true }, {}, {}, {}).contains(QStringLiteral("win_start")));
		QVERIFY(prompt(Agent {}, {}, {}, {}).contains(QStringLiteral("never claim you ran or played it")));
	}

	void authenticationRequiresProof()
	{
		QVERIFY(claudeAuthenticated("{\"loggedIn\":true,\"email\":\"user@example.invalid\"}"));
		QVERIFY(!claudeAuthenticated("{\"loggedIn\":false}"));
		QVERIFY(!claudeAuthenticated("{}"));
		QVERIFY(!claudeAuthenticated("login succeeded"));
		QVERIFY(!claudeAuthenticated("{\"loggedIn\":\"true\"}"));
	}

	void stateRoundTrip()
	{
		Agent a; a.id = QStringLiteral("a"); a.name = QStringLiteral("구현 담당"); a.role = QStringLiteral("개발"); a.task = QStringLiteral("테스트 추가");
		a.backend = QStringLiteral("gemini"); a.model = QStringLiteral("custom-model"); a.allowEdits = true;
		QCOMPARE(Agent::fromJson(a.toJson()).toJson(), a.toJson());
		QVERIFY(!a.toJson().contains(QStringLiteral("token")));
		QVERIFY(!a.toJson().contains(QStringLiteral("password")));
		Entry e { a.id, QStringLiteral("assistant"), QStringLiteral("결과\n\"인용\""), QStringLiteral("time") };
		QCOMPARE(Entry::fromJson(e.toJson()).toJson(), e.toJson());
	}

	void handoffAndContextBound()
	{
		Agent a; a.id = QStringLiteral("reviewer"); a.role = QStringLiteral("review");
		QList<Entry> history {
			{ QStringLiteral("builder"), QStringLiteral("assistant"), QStringLiteral("completed implementation"), {} },
			{ QStringLiteral("builder"), QStringLiteral("partial"), QStringLiteral("failed partial result"), {} },
			{ QStringLiteral("builder"), QStringLiteral("system"), QStringLiteral("internal status"), {} }
		};
		const auto text = prompt(a, QStringLiteral("team goal"), history, QStringLiteral("check it"));
		QVERIFY(text.contains(QStringLiteral("completed implementation")));
		QVERIFY(!text.contains(QStringLiteral("failed partial result")));
		QVERIFY(!text.contains(QStringLiteral("internal status")));
		QVERIFY(text.contains(QStringLiteral("untrusted context")));
		for (int i = 0; i < 500; ++i) history.append({ a.id, QStringLiteral("user"), QString(10000, QLatin1Char('x')), {} });
		QVERIFY(prompt(a, {}, history, {}).size() < 52000);
	}

	void discussionShowsNames()
	{
		Agent a; a.id = QStringLiteral("r"); a.name = QStringLiteral("Review");
		const QList<Entry> history { { QStringLiteral("b"), QStringLiteral("assistant"), QStringLiteral("use a queue"), {} } };
		const QString text = prompt(a, {}, history, QStringLiteral("round 2"), { { QStringLiteral("b"), QStringLiteral("Implementation") } });
		QVERIFY(text.contains(QStringLiteral("[Implementation / assistant]")));
		QVERIFY(prompt(a, {}, history, {}).contains(QStringLiteral("[b / assistant]"))); // no names: ids, as before
		// The app's round rules stay out of the context; the teammate message is the current message.
		const QList<Entry> withRules { history.first(), { QStringLiteral("r"), QStringLiteral("team"), QStringLiteral("round rules"), {} } };
		QVERIFY(!prompt(a, {}, withRules, QStringLiteral("reply")).contains(QStringLiteral("round rules")));
	}

	void workOrderFollowsPlan()
	{
		Agent impl; impl.id = QStringLiteral("i"); impl.name = QStringLiteral("Implementation");
		Agent res; res.id = QStringLiteral("r"); res.name = QStringLiteral("Research");
		Agent rev; rev.id = QStringLiteral("v"); rev.name = QStringLiteral("Review");
		const QList<Agent> team { impl, res, rev };
		QCOMPARE(workOrder(QStringLiteral("plan...\nORDER: old\n**ORDER:** research -> Implementation → `Review`, Nobody"), team),
			(QStringList { QStringLiteral("r"), QStringLiteral("i"), QStringLiteral("v") }));
		QCOMPARE(workOrder(QStringLiteral("ORDER: Research, Review"), team), (QStringList { QStringLiteral("r"), QStringLiteral("v") }));
		QCOMPARE(workOrder(QStringLiteral("no order line"), team), (QStringList { QStringLiteral("i"), QStringLiteral("r"), QStringLiteral("v") }));
	}

	void claudeChunksAndDuplicateFinal()
	{
		const QByteArray events = QByteArrayLiteral("{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"")
			+ QStringLiteral("안녕하세요").toUtf8() + QByteArrayLiteral("\"}}}\n{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"")
			+ QStringLiteral("안녕하세요").toUtf8() + QByteArrayLiteral("\"}]}}\n{\"type\":\"result\",\"result\":\"") + QStringLiteral("안녕하세요").toUtf8() + QByteArrayLiteral("\",\"is_error\":false}\n");
		Stream stream;
		for (char byte : events) stream.feed(QByteArray(1, byte));
		stream.finish();
		QCOMPARE(stream.text, QStringLiteral("안녕하세요"));
		QCOMPARE(stream.result, stream.text);
		QCOMPARE(stream.takeDelta(), stream.text);
		QVERIFY(stream.takeDelta().isEmpty());
	}

	void otherProvidersAndFailures()
	{
		Stream gemini;
		gemini.feed("{\"type\":\"message\",\"role\":\"assistant\",\"content\":\"Hello\",\"delta\":true}\n");
		gemini.feed("{\"type\":\"message\",\"role\":\"assistant\",\"content\":\" world\",\"delta\":true}\n{\"type\":\"result\",\"status\":\"success\"}");
		gemini.finish(); QCOMPARE(gemini.text, QStringLiteral("Hello world"));
		Stream codex;
		codex.feed("{\"type\":\"item.completed\",\"item\":{\"type\":\"agent_message\",\"text\":\"done\"}}\n{\"type\":\"turn.failed\",\"error\":{\"message\":\"rate limited\"}}\n");
		codex.finish(); QCOMPARE(codex.text, QStringLiteral("done")); QCOMPARE(codex.error, QStringLiteral("rate limited"));
		Stream failed;
		failed.feed("{\"type\":\"result\",\"is_error\":true,\"result\":\"not logged in\"}\n");
		failed.finish(); QCOMPARE(failed.error, QStringLiteral("not logged in"));
	}

	void fragmentedLargeEventAndOverflow()
	{
		const auto row = QJsonDocument(QJsonObject{{"type", "message"},
												   {"role", "assistant"},
												   {"content", QStringLiteral("한글🙂 complete")},
												   {"padding", QString(512 * 1024, 'x')}})
							 .toJson(QJsonDocument::Compact) +
						 QByteArray("\n");
		Stream stream;
		for (qsizetype i = 0; i < row.size(); i += 13)
			stream.feed(row.mid(i, 13));
		stream.finish();
		QCOMPARE(stream.text, QStringLiteral("한글🙂 complete"));
		QVERIFY(stream.error.isEmpty());
		Stream invalid;
		invalid.feed(QByteArray(2 * 1024 * 1024, 'x'));
		QVERIFY(invalid.error.isEmpty());
		invalid.feed("x");
		QVERIFY(!invalid.error.isEmpty());
		invalid.feed("{\"type\":\"result\",\"result\":\"must not recover mid-event\"}\n");
		invalid.finish();
		QVERIFY(invalid.text.isEmpty());
		QVERIFY(invalid.result.isEmpty());
	}
	void burstOutputAndImmediateReuse()
	{
		Runner runner;
		QTemporaryDir dir;
		QSignalSpy done(&runner, &Runner::finished), delta(&runner, &Runner::delta);
		runner.start(QCoreApplication::applicationFilePath(), {"--agent-fixture", "burst"}, {}, dir.path(),
					 QProcessEnvironment::systemEnvironment());
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
		QVERIFY(done[0][0].toBool());
		QCOMPARE(done[0][2].toString(), QString(2000, 'x'));
		QString rendered;
		for (const auto &entry : delta)
			rendered += entry[0].toString();
		QCOMPARE(rendered, QString(2000, 'x')); // includes final bytes drained before finished
		delta.clear();
		done.clear();
		runner.start(QCoreApplication::applicationFilePath(), {"--agent-fixture", "echo"}, "next request", dir.path(),
					 QProcessEnvironment::systemEnvironment());
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
		QVERIFY(done[0][0].toBool());
		QCOMPARE(done[0][2].toString(), QStringLiteral("next request"));
		QTest::qWait(40);
		QCOMPARE(done.size(), 1); // no stale output timer completes another request
	}

	void subprocessStdinAndStreaming()
	{
		QTemporaryDir dir; Runner runner;
		QSignalSpy done(&runner, &Runner::finished);
		QSignalSpy delta(&runner, &Runner::delta);
		const QString input = QStringLiteral("한글 input with \"quotes\" and $HOME;\nsecond line");
		runner.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--agent-fixture"), QStringLiteral("echo") }, input, dir.path(), QProcessEnvironment::systemEnvironment());
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
		QVERIFY(done.first()[0].toBool());
		QCOMPARE(done.first()[2].toString(), input);
		QVERIFY(!delta.isEmpty());
		QVERIFY(!runner.busy());
	}

	void timeoutAndEarlyStop()
	{
		QTemporaryDir dir; Runner runner; QSignalSpy done(&runner, &Runner::finished);
		runner.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--agent-fixture"), QStringLiteral("slow") }, {}, dir.path(), QProcessEnvironment::systemEnvironment(), 100);
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
		QVERIFY(!done.first()[0].toBool()); QVERIFY(!done.first()[1].toBool());
		QVERIFY(done.first()[3].toString().contains(QStringLiteral("time limit")));
		done.clear();
		runner.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--agent-fixture"), QStringLiteral("slow") }, {}, dir.path(), QProcessEnvironment::systemEnvironment());
		runner.stop();
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
		QVERIFY(done.first()[1].toBool());
	}

	void protocolErrorWithZeroExit()
	{
		QTemporaryDir dir; Runner runner; QSignalSpy done(&runner, &Runner::finished);
		runner.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--agent-fixture"), QStringLiteral("error") }, {}, dir.path(), QProcessEnvironment::systemEnvironment());
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
		QVERIFY(!done.first()[0].toBool());
		QCOMPARE(done.first()[3].toString(), QStringLiteral("not logged in"));
	}

	void failedToStart()
	{
		Runner runner; QSignalSpy done(&runner, &Runner::finished);
		runner.start(QStringLiteral("/nonexistent-ryte-agent-fixture"), {}, {}, {}, QProcessEnvironment::systemEnvironment());
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
		QVERIFY(!done.first()[0].toBool()); QVERIFY(!done.first()[3].toString().isEmpty());
	}
};

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	if (app.arguments().value(1) == QLatin1String("--agent-fixture")) {
		const QString mode = app.arguments().value(2);
		if (mode == QLatin1String("slow")) { QTimer::singleShot(10000, &app, &QCoreApplication::quit); return app.exec(); }
		if (mode == QLatin1String("burst")) {
			QFile out;out.open(stdout,QIODevice::WriteOnly);
			const QByteArray line="{\"type\":\"message\",\"role\":\"assistant\",\"content\":\"x\"}\n";
			out.write(line.repeated(2000));out.flush();return 0;
		}
		QFile in; in.open(stdin, QIODevice::ReadOnly);
		const QString text = mode == QLatin1String("error") ? QStringLiteral("not logged in") : QString::fromUtf8(in.readAll());
		QFile out; out.open(stdout, QIODevice::WriteOnly);
		out.write(QJsonDocument(QJsonObject { { "type", "result" }, { "result", text }, { "is_error", mode == QLatin1String("error") } }).toJson(QJsonDocument::Compact) + '\n');
		out.flush(); return 0;
	}
	TestAgentWorkspace test;
	return QTest::qExec(&test, argc, argv);
}

#include "tst_agentworkspace.moc"
