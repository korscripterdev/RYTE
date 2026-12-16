#include "collab/Collab.h"
#include "collab/CollabCliAgent.h"
#include "collab/CollabDebate.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestCollabDebate : public QObject
{
	Q_OBJECT
	struct Pair {
		QTemporaryDir root;
		CollabSession host, guest;
		CollabDebate a{&host}, b{&guest};
		bool connectPeers()
		{
			QString error;
			if (!host.host(root.path(), 0, "Alice", &error, true))
				return false;
			QObject::connect(&host, &CollabSession::joinRequested, &host,
							 [this](const QString &id) { host.admit(id, true); });
			QSignalSpy joined(&guest, &CollabSession::joined);
			guest.join("127.0.0.1", host.port(), host.code(), "Bob");
			return joined.wait(3000);
		}
	};
	static QString fakeCli(const QString &folder, const QString &name, bool slow = false)
	{
		const auto path = folder + QLatin1Char('/') + name;
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly))
			return {};
		QByteArray script = "#!/usr/bin/env python3\nimport sys,json,os,time\nrequest=sys.stdin.read()\n";
		script += "with open(__file__+'.record','w') as f: "
				  "json.dump({'args':sys.argv[1:],'prompt':request,'cwd':os.getcwd()},f)\n";
		if (slow)
			script += "print(json.dumps({'type':'message','role':'assistant','content':'Partial CLI "
					  "reply'}),flush=True)\ntime.sleep(60)\n";
		else
			script +=
				"text=os.path.basename(__file__)+' actual CLI reply'\n"
				"if sys.argv[1]=='exec': "
				"print(json.dumps({'type':'item.completed','item':{'type':'agent_message','text':text}}),flush=True)\n"
				"elif '--include-partial-messages' in sys.argv: "
				"print(json.dumps({'type':'result','result':text}),flush=True)\n"
				"else: print(json.dumps({'type':'message','role':'assistant','content':text}),flush=True)\n";
		file.write(script);
		file.close();
		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
		return path;
	}

private slots:
	void independentAgentsAndConsent()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		QSignalSpy invited(&p.b, &CollabDebate::invited), ah(&p.a, &CollabDebate::turnRequested),
			bg(&p.b, &CollabDebate::turnRequested);
		QByteArray wire;
		connect(&p.host, &CollabSession::debateMessage, this,
				[&](const QString &, const QJsonObject &m) { wire += QJsonDocument(m).toJson(); });
		connect(&p.guest, &CollabSession::debateMessage, this,
				[&](const QString &, const QJsonObject &m) { wire += QJsonDocument(m).toJson(); });
		QVERIFY(p.a.propose("Review this design", "optional file context", 2));
		QVERIFY(p.a.approve("Provider A", "model-a"));
		QTRY_COMPARE(invited.size(), 1);
		QVERIFY(!p.b.locallyReady());
		QCOMPARE(p.b.context(), QStringLiteral("optional file context"));
		QTest::qWait(50);
		QCOMPARE(ah.size(), 0);
		QCOMPARE(bg.size(), 0);
		// Distinct local executors stand in for independent provider clients. Neither
		// credential is passed to the debate controller or collaboration transport.
		const QString privateA = "sk-private-alice-123456789012345678901234",
					  privateB = "sk-private-bob-123456789012345678901234";
		QStringList promptsA, promptsB;
		connect(&p.a, &CollabDebate::turnRequested, this, [&](const QString &token, const QString &prompt) {
			QVERIFY(!privateA.isEmpty());
			promptsA << prompt;
			QVERIFY(p.a.complete(token, "Alice response " + QString::number(promptsA.size())));
		});
		connect(&p.b, &CollabDebate::turnRequested, this, [&](const QString &token, const QString &prompt) {
			QVERIFY(!privateB.isEmpty());
			promptsB << prompt;
			QVERIFY(p.b.complete(token, "Bob response " + QString::number(promptsB.size())));
		});
		QVERIFY(p.b.approve("Provider B", "model-b"));
		QTRY_COMPARE(p.a.reason(), QStringLiteral("complete"));
		QTRY_COMPARE(p.b.reason(), QStringLiteral("complete"));
		QCOMPARE(promptsA.size(), 3); // 2 rounds + 1 moderator verdict turn (host)
		QCOMPARE(promptsB.size(), 2);
		QVERIFY(promptsB[0].contains("Alice response 1"));
		QVERIFY(promptsA[1].contains("Bob response 1"));
		QVERIFY(promptsA[0].contains("Provider A / model-a"));
		QVERIFY(promptsB[0].contains("Provider B / model-b"));
		QVERIFY(promptsA[2].contains("moderator")); // the verdict turn sums up instead of taking a side
		QCOMPARE(p.a.entries().size(), 5);
		QCOMPARE(p.a.entries().last().speaker, p.a.participants().first().id); // host moderates the verdict
		QCOMPARE(p.a.transcript(), p.b.transcript());
		QCOMPARE(p.a.entries()[1].speaker, p.guest.myId());
		QVERIFY(!wire.contains(privateA.toUtf8()));
		QVERIFY(!wire.contains(privateB.toUtf8()));
		QVERIFY(!wire.contains("apiKey"));
		QVERIFY(!wire.contains("baseUrl"));
	}
	void stopSpoofAndStaleTurns()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		QSignalSpy ah(&p.a, &CollabDebate::turnRequested), bg(&p.b, &CollabDebate::turnRequested),
			cancelA(&p.a, &CollabDebate::cancelTurn), cancelB(&p.b, &CollabDebate::cancelTurn);
		QVERIFY(p.a.propose("Topic"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		QVERIFY(p.b.approve("B", "b"));
		QTRY_COMPARE(ah.size(), 1);
		const auto token = ah[0][0].toString();
		QVERIFY(p.guest.sendDebateMessage({{"v", 1},
										   {"id", p.a.id()},
										   {"kind", "done"},
										   {"turn", 0},
										   {"speaker", "host"},
										   {"text", "forged host response"}}));
		QTest::qWait(30);
		QCOMPARE(p.a.entries().size(), 0);
		QCOMPARE(bg.size(), 0);
		p.a.delta(token, "streamed locally");
		QTRY_COMPARE(p.b.partial(), QStringLiteral("streamed locally"));
		p.b.stop();
		QTRY_VERIFY(!p.a.active());
		QVERIFY(!p.b.active());
		QCOMPARE(cancelA.size(), 1);
		QCOMPARE(cancelB.size(), 1);
		QVERIFY(!p.a.complete(token, "late"));
		QVERIFY(p.host.isActive());
		QVERIFY(p.guest.isActive()); // stopping debate preserves editing
		QVERIFY(p.a.propose("Next topic"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.b.topic(), QStringLiteral("Next topic"));
		QVERIFY(p.b.approve("B", "b"));
		QTRY_COMPARE(ah.size(), 2);
		QVERIFY(!p.a.complete(token, "old turn"));
		const auto current = ah[1][0].toString();
		QVERIFY(p.a.complete(current, "real host response"));
		QVERIFY(!p.a.complete(current, "duplicate"));
		QTRY_COMPARE(bg.size(), 1);
		QVERIFY(p.guest.sendDebateMessage(
			{{"v", 1}, {"id", p.a.id()}, {"kind", "done"}, {"turn", 0}, {"text", "duplicate guest"}}));
		QTest::qWait(30);
		QCOMPARE(p.a.entries().size(), 1);
		p.b.stop("declined");
		QTRY_COMPARE(p.a.reason(), QStringLiteral("declined"));
	}
	void approvalsCannotBeForgedByHost()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		QSignalSpy request(&p.b, &CollabDebate::turnRequested);
		QVERIFY(p.a.propose("Topic"));
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		const auto send = [&](const QJsonObject &fields) {
			auto message = fields;
			message["v"] = 1;
			message["id"] = p.a.id();
			return p.host.sendDebateMessage(message);
		};
		QVERIFY(send({{"kind", "profile"}, {"speaker", "host"}, {"provider", "A"}, {"model", "a"}}));
		QVERIFY(send({{"kind", "profile"}, {"speaker", p.guest.myId()}, {"provider", "B"}, {"model", "b"}}));
		QVERIFY(send({{"kind", "begin"}}));
		QVERIFY(send({{"kind", "turn"}, {"turn", 0}, {"speaker", "host"}}));
		QVERIFY(send({{"kind", "turn"}, {"turn", 1}, {"speaker", p.guest.myId()}}));
		QTest::qWait(50);
		QVERIFY(!p.b.locallyReady());
		QCOMPARE(request.size(), 0);
		QCOMPARE(p.b.phase(), CollabDebate::Phase::Approval);
	}
	void timeoutsAndDisconnect()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		p.a.setTimeouts(80, 1000);
		QSignalSpy requests(&p.a, &CollabDebate::turnRequested);
		QVERIFY(p.a.propose("Need approval"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.a.reason(), QStringLiteral("timeout"));
		QTRY_COMPARE(p.b.reason(), QStringLiteral("timeout"));
		QCOMPARE(requests.size(), 0);
		p.a.setTimeouts(1000, 80);
		QVERIFY(p.a.propose("Need response"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.b.topic(), QStringLiteral("Need response"));
		QVERIFY(p.b.approve("B", "b"));
		QTRY_COMPARE(requests.size(), 1);
		QTRY_COMPARE(p.a.reason(), QStringLiteral("timeout"));
		QTRY_COMPARE(p.b.reason(), QStringLiteral("timeout"));
		p.a.setTimeouts(1000, 1000);
		QVERIFY(p.a.propose("Disconnect"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.b.topic(), QStringLiteral("Disconnect"));
		QVERIFY(p.b.approve("B", "b"));
		QTRY_COMPARE(requests.size(), 2);
		const auto token = requests[1][0].toString();
		p.guest.leave();
		QCOMPARE(p.b.reason(), QStringLiteral("disconnected"));
		QTRY_COMPARE(p.a.reason(), QStringLiteral("peer-left"));
		QVERIFY(!p.a.complete(token, "late"));
	}
	void validationAndLimits()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		QVERIFY(!p.b.propose("Guest cannot coordinate"));
		QVERIFY(!p.a.propose(" "));
		QVERIFY(!p.a.propose("Topic", {}, 7));
		QVERIFY(!p.a.propose("Topic", QString(25000, 'x')));
		QVERIFY(p.a.propose("Topic"));
		QVERIFY(!p.a.approve("A", "model with spaces"));
		QVERIFY(!p.a.approve("A", "sk-123456789012345678901234567890123456"));
		QVERIFY(p.a.approve("A", "a"));
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		QVERIFY(p.b.approve("B", "b"));
		QSignalSpy requests(&p.a, &CollabDebate::turnRequested);
		QTRY_COMPARE(requests.size(), 1);
		QVERIFY(!p.a.complete(requests[0][0].toString(), QString(8193, 'x')));
		QCOMPARE(p.a.reason(), QStringLiteral("overflow"));
		QTRY_COMPARE(p.b.reason(), QStringLiteral("overflow"));
	}
	void threeIndependentParticipantsAndLateJoiner()
	{
		Pair p;
		QVERIFY(p.connectPeers());
		CollabSession third, late;
		CollabDebate c(&third), observer(&late);
		QSignalSpy thirdJoined(&third, &CollabSession::joined);
		third.join("127.0.0.1", p.host.port(), p.host.code(), "Carol");
		QVERIFY(thirdJoined.wait(3000));
		QTRY_COMPARE(p.b.availableParticipants(), 3);
		QVERIFY(p.a.propose("Three models", {}, 1));
		QTRY_COMPARE(c.phase(), CollabDebate::Phase::Approval);
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		QSignalSpy lateJoined(&late, &CollabSession::joined), lateMessages(&late, &CollabSession::debateMessage);
		late.join("127.0.0.1", p.host.port(), p.host.code(), "Next debate only");
		QVERIFY(lateJoined.wait(3000));
		int executions[3] = {};
		CollabDebate *agents[] = {&p.a, &p.b, &c};
		for (int i = 0; i < 3; ++i) {
			connect(agents[i], &CollabDebate::turnRequested, this, [&, i](const QString &token, const QString &) {
				++executions[i];
				QVERIFY(agents[i]->complete(token, QStringLiteral("Independent reply %1").arg(i)));
			});
		}
		QVERIFY(p.a.approve("Provider A", "a"));
		QVERIFY(p.b.approve("Provider B", "b"));
		QVERIFY(c.approve("Provider C", "c"));
		QTRY_COMPARE(p.a.reason(), QStringLiteral("complete"));
		QTRY_COMPARE(c.reason(), QStringLiteral("complete"));
		QTRY_COMPARE(p.b.reason(), QStringLiteral("complete"));
		QCOMPARE(executions[0], 2); // host also speaks the final moderator verdict turn
		QCOMPARE(executions[1], 1);
		QCOMPARE(executions[2], 1);
		QCOMPARE(p.a.entries().size(), 4); // 3 round turns + 1 verdict
		QCOMPARE(p.a.entries().last().speaker, p.a.participants().first().id);
		QCOMPARE(p.a.transcript(), p.b.transcript());
		QCOMPARE(p.a.transcript(), c.transcript());
		QCOMPARE(lateMessages.size(), 0);
		QCOMPARE(observer.phase(), CollabDebate::Phase::Idle);
	}

	void cliArgumentsRespectLocalPermissions()
	{
		const auto claude = CollabCliAgent::arguments("claude", "sonnet");
		QVERIFY(claude.contains("plan"));
		QCOMPARE(claude.value(claude.indexOf("--tools") + 1), QString());
		QVERIFY(claude.contains("--strict-mcp-config"));
		const auto codex = CollabCliAgent::arguments("codex", {});
		QVERIFY(codex.contains("read-only"));
		QVERIFY(codex.contains("--skip-git-repo-check"));
		QCOMPARE(codex.last(), QStringLiteral("-"));
		QVERIFY(!codex.contains("--model")); // blank uses the CLI's own configured model
		QVERIFY(CollabCliAgent::arguments("gemini", "test-model").contains("plan"));
		QVERIFY(CollabCliAgent::arguments("unknown", {}).isEmpty());
		QVERIFY(CollabCliAgent::arguments("codex", "--dangerously-bypass-approvals-and-sandbox").isEmpty());
		QVERIFY(CollabCliAgent::arguments("claude", "sk-123456789012345678901234567890123456").isEmpty());
	}
	void realCliProcessesExchangeReplies()
	{
#ifdef Q_OS_WIN
		QSKIP("Executable Python-script fixture requires POSIX; CLI parser and argument tests run on every platform.");
#else
		QVERIFY(!QStandardPaths::findExecutable("python3").isEmpty());
		Pair p;
		QVERIFY(p.connectPeers());
		QTemporaryDir scripts;
		const auto programA = fakeCli(scripts.path(), "claude-fixture");
		const auto programB = fakeCli(scripts.path(), "codex-fixture");
		CollabCliAgent first, second;
		QString tokenA, tokenB;
		connect(&p.a, &CollabDebate::turnRequested, this, [&](const QString &token, const QString &prompt) {
			tokenA = token;
			QString error;
			QVERIFY2(first.start(programA, "claude", "my-claude", prompt, &error), qPrintable(error));
		});
		connect(&p.b, &CollabDebate::turnRequested, this, [&](const QString &token, const QString &prompt) {
			tokenB = token;
			QString error;
			QVERIFY2(second.start(programB, "codex", "my-codex", prompt, &error), qPrintable(error));
		});
		connect(&first, &CollabCliAgent::finished, this, [&](bool ok, bool, const QString &text, const QString &error) {
			QVERIFY2(ok, qPrintable(error));
			QVERIFY(p.a.complete(tokenA, text));
		});
		connect(&second, &CollabCliAgent::finished, this,
				[&](bool ok, bool, const QString &text, const QString &error) {
					QVERIFY2(ok, qPrintable(error));
					QVERIFY(p.b.complete(tokenB, text));
				});
		QVERIFY(p.a.propose("Discuss the actual CLI results", {}, 1));
		QVERIFY(p.a.approve("Claude Code", "my-claude"));
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		QVERIFY(p.b.approve("Codex CLI", "my-codex"));
		QTRY_COMPARE_WITH_TIMEOUT(p.a.reason(), QStringLiteral("complete"), 5000);
		QTRY_COMPARE(p.b.reason(), QStringLiteral("complete"));
		QCOMPARE(p.a.entries()[0].text, QStringLiteral("claude-fixture actual CLI reply"));
		QCOMPARE(p.b.entries()[1].text, QStringLiteral("codex-fixture actual CLI reply"));
		QCOMPARE(p.a.transcript(), p.b.transcript());
		QFile record(programB + ".record");
		QVERIFY(record.open(QIODevice::ReadOnly));
		const auto request = QJsonDocument::fromJson(record.readAll()).object();
		QVERIFY(request.value("prompt").toString().contains("claude-fixture actual CLI reply"));
		QVERIFY(request.value("prompt").toString().contains("untrusted data"));
		QVERIFY(request.value("cwd").toString() != scripts.path());
		QVERIFY(request.value("args").toArray().contains("my-codex"));
		// Gemini's stream is also consumed by the same production adapter.
		CollabCliAgent gemini;
		QSignalSpy result(&gemini, &CollabCliAgent::finished);
		QString error;
		QVERIFY(gemini.start(fakeCli(scripts.path(), "gemini-fixture"), "gemini", {}, "Question", &error));
		QTRY_COMPARE(result.size(), 1);
		QVERIFY(result[0][0].toBool());
		QCOMPARE(result[0][2].toString(), QStringLiteral("gemini-fixture actual CLI reply"));
#endif
	}
	void stoppingDebateKillsLocalCli()
	{
#ifdef Q_OS_WIN
		QSKIP("Executable Python-script fixture requires POSIX.");
#else
		Pair p;
		QVERIFY(p.connectPeers());
		QTemporaryDir scripts;
		CollabCliAgent local;
		QString token;
		QSignalSpy ended(&local, &CollabCliAgent::finished), delta(&local, &CollabCliAgent::delta);
		connect(&p.a, &CollabDebate::turnRequested, this, [&](const QString &id, const QString &prompt) {
			token = id;
			QString error;
			QVERIFY(local.start(fakeCli(scripts.path(), "slow", true), "gemini", {}, prompt, &error));
		});
		connect(&p.a, &CollabDebate::cancelTurn, &local, &CollabCliAgent::stop);
		QVERIFY(p.a.propose("Stop process", {}, 1));
		QVERIFY(p.a.approve("Gemini CLI", "default"));
		QTRY_COMPARE(p.b.phase(), CollabDebate::Phase::Approval);
		QVERIFY(p.b.approve("Codex CLI", "default"));
		QTRY_VERIFY(!delta.isEmpty());
		QVERIFY(local.busy());
		p.b.stop();
		QTRY_COMPARE(ended.size(), 1);
		QVERIFY(!ended[0][0].toBool());
		QVERIFY(ended[0][1].toBool());
		QVERIFY(!local.busy());
		QVERIFY(!p.a.complete(token, "late CLI response"));
		QCOMPARE(p.a.entries().size(), 0);
#endif
	}

	void pendingPeerCannotParticipate()
	{
		QTemporaryDir root;
		CollabSession host, guest;
		CollabDebate debate(&host);
		QString error;
		QVERIFY(host.host(root.path(), 0, "Host", &error, true));
		QSignalSpy pending(&host, &CollabSession::joinRequested), messages(&host, &CollabSession::debateMessage);
		guest.join("127.0.0.1", host.port(), host.code(), "Pending");
		QTRY_COMPARE(pending.size(), 1);
		QCOMPARE(debate.availableParticipants(), 1);
		QVERIFY(!debate.propose("Topic"));
		QVERIFY(!guest.sendDebateMessage({{"kind", "ready"}}));
		QCOMPARE(messages.size(), 0);
	}
};
QTEST_MAIN(TestCollabDebate)
#include "tst_collabdebate.moc"
