#include "ai/AiCli.h"
#include "ai/AiProtocol.h"
#include "ai/AiSkills.h"
#include "core/Secrets.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QScopeGuard>

using namespace Ai;

class TestAi : public QObject
{
	Q_OBJECT

private:
	static Provider make(Kind kind)
	{
		Provider p;
		p.id = QStringLiteral("x");
		p.kind = kind;
		p.model = QStringLiteral("m1");
		return p;
	}

	static QList<Message> conversation()
	{
		Message user { QStringLiteral("user"), QStringLiteral("read a.txt and b.txt") };
		Message call { QStringLiteral("assistant"), QStringLiteral("Reading.") };
		call.toolCalls = { { QStringLiteral("t1"), QStringLiteral("read_file"), QJsonObject { { QStringLiteral("path"), QStringLiteral("a.txt") } } },
			{ QStringLiteral("t2"), QStringLiteral("read_file"), QJsonObject { { QStringLiteral("path"), QStringLiteral("b.txt") } } } };
		Message r1 { QStringLiteral("tool"), QStringLiteral("A") };
		r1.toolCallId = QStringLiteral("t1");
		Message r2 { QStringLiteral("tool"), QStringLiteral("B") };
		r2.toolCallId = QStringLiteral("t2");
		r2.isError = true;
		return { user, call, r1, r2 };
	}

private slots:
	void toolPictures()
	{
		QTemporaryDir dir;
		const QString jpg = dir.filePath(QStringLiteral("shot.jpg"));
		QFile f(jpg);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write("JPEGDATA");
		f.close();
		QList<Message> messages = conversation();
		messages[2].imagePath = jpg; // the first result carries a picture
		Message more { QStringLiteral("user"), QStringLiteral("and now?") };
		messages << more;
		QCOMPARE(messageFromJson(messageToJson(messages[2])).imagePath, jpg);

		// Anthropic: the picture is part of that tool_result
		const QJsonArray a = requestBody(make(Kind::Anthropic), messages, {}, {}).value("messages").toArray();
		const QJsonArray results = a[2].toObject().value("content").toArray();
		const QJsonArray content = results[0].toObject().value("content").toArray();
		QCOMPARE(content.size(), 2);
		QCOMPARE(content[1].toObject().value("source").toObject().value("media_type").toString(), QString("image/jpeg"));
		QCOMPARE(content[1].toObject().value("source").toObject().value("data").toString(), QString::fromLatin1(QByteArray("JPEGDATA").toBase64()));
		QCOMPARE(results[1].toObject().value("content").toString(), QString("B")); // no picture: plain text

		// OpenAI: both tool messages first, then one user message with the picture, then the next turn
		const QJsonArray o = requestBody(make(Kind::OpenAI), messages, {}, {}).value("messages").toArray();
		QCOMPARE(o[2].toObject().value("role").toString(), QString("tool"));
		QCOMPARE(o[3].toObject().value("role").toString(), QString("tool"));
		QCOMPARE(o[4].toObject().value("role").toString(), QString("user"));
		QVERIFY(o[4].toObject().value("content").toArray()[1].toObject().value("image_url").toObject().value("url").toString().startsWith("data:image/jpeg;base64,"));
		QCOMPARE(o[5].toObject().value("content").toString(), QString("and now?"));

		// a picture whose file is gone is left out
		QFile::remove(jpg);
		QCOMPARE(requestBody(make(Kind::OpenAI), messages, {}, {}).value("messages").toArray().size(), 5);
	}


	void aiCliCatalog()
	{
		QVERIFY(AiCli::all().size() >= 12);
		const AiCli::Cli *claude = AiCli::find(QStringLiteral("claude"));
		QVERIFY(claude);
		QCOMPARE(AiCli::headlessCommand(*claude, QStringLiteral("fix it")), (QStringList { QStringLiteral("-p"), QStringLiteral("fix it") }));
		QVERIFY(AiCli::headlessCommand(*AiCli::find(QStringLiteral("copilot")), QStringLiteral("x")).isEmpty());
		QCOMPARE(AiCli::shellCommand(QStringLiteral("claude"), { QStringLiteral("-p"), QStringLiteral("it's \"ok\"") }, false), QStringLiteral("claude -p 'it'\\''s \"ok\"'"));
		QCOMPARE(AiCli::shellCommand(QStringLiteral("C:\\Program Files\\x.exe"), { QStringLiteral("a b") }, true), QStringLiteral("\"C:\\Program Files\\x.exe\" \"a b\""));
		const QList<AiCli::Worktree> list = AiCli::parseWorktreeList(QStringLiteral(
			"worktree /r/app\nHEAD 1111\nbranch refs/heads/main\n\nworktree /r/app-agents/claude-1\nHEAD 2222\nbranch refs/heads/ryte/claude-1\n\nworktree /r/x\nHEAD 3333\ndetached\n"));
		QCOMPARE(list.size(), 3);
		QCOMPARE(list.at(1).branch, QStringLiteral("ryte/claude-1"));
		QVERIFY(!list.at(0).agent && list.at(1).agent && !list.at(2).agent);
	}

	void cliDiscoveryCacheInvalidation()
	{
		QTemporaryDir dir;
		QDir().mkpath(dir.filePath("first"));
		QDir().mkpath(dir.filePath("second"));
#ifdef Q_OS_WIN
		const QString name = "ryte-cache-test.exe";
#else
		const QString name = "ryte-cache-test";
#endif
		AiCli::Cli cli;
		cli.executables = {name};
		const QStringList paths{dir.filePath("first"), dir.filePath("second")};
		const auto create = [&](const QString &path) {
			QFile file(path);
			if (!file.open(QIODevice::WriteOnly))
				return false;
			file.write("#!/bin/sh\nexit 0\n");
			file.close();
			return file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
		};
		AiCli::invalidateExecutables();
		QVERIFY(AiCli::executable(cli, paths).isEmpty());
		const auto first = paths[0] + QLatin1Char('/') + name, second = paths[1] + QLatin1Char('/') + name;
		QVERIFY(create(second));
		// A missing tool is discovered without restarting RYTE once the short
		// negative-cache deadline expires.
		QTRY_COMPARE_WITH_TIMEOUT(AiCli::executable(cli, paths), second, 2500);
		QVERIFY(create(first));
		QCOMPARE(AiCli::executable(cli, paths), second);
		AiCli::invalidateExecutables(); // install-complete / refresh notification
		QCOMPARE(AiCli::executable(cli, paths), first);
		QVERIFY(QFile::remove(first));
		QCOMPARE(AiCli::executable(cli, paths), second); // deletion checked even on a cache hit
		QCOMPARE(AiCli::executable(cli, {paths[1]}), second);
		QVERIFY(AiCli::executable(cli, {paths[0]}).isEmpty()); // PATH changes invalidate immediately
		const auto previous = QDir::currentPath();
		const auto restore = qScopeGuard([&] {
			QDir::setCurrent(previous);
			AiCli::invalidateExecutables();
		});
		QVERIFY(QDir::setCurrent(paths[1]));
		QCOMPARE(QFileInfo(AiCli::executable(cli, {"."})).canonicalFilePath(), QFileInfo(second).canonicalFilePath());
		QVERIFY(QDir::setCurrent(paths[0]));
		QVERIFY(AiCli::executable(cli, {"."}).isEmpty());
	}

	void aiCliWorktrees()
	{
		if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
			QSKIP("git not found");
		}
		QTemporaryDir dir;
		const QString repo = dir.filePath(QStringLiteral("app"));
		QDir().mkpath(repo);
		const auto run = [&](const QStringList &args, const QString &cwd) {
			QProcess p;
			p.setWorkingDirectory(cwd);
			p.start(QStringLiteral("git"), args);
			QVERIFY(p.waitForFinished(30000));
			QVERIFY2(p.exitCode() == 0, p.readAllStandardError().constData());
		};
		const auto write = [](const QString &path, const QByteArray &data) {
			QFile f(path);
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(data);
		};
		run({ QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }, repo);
		run({ QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Test") }, repo);
		run({ QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.invalid") }, repo);
		QString error;
		AiCli::Worktree w;
		QVERIFY(!AiCli::addAgentWorktree(repo, QStringLiteral("claude"), &w, &error)); // no commit yet
		write(repo + QStringLiteral("/a.txt"), "one\n");
		run({ QStringLiteral("add"), QStringLiteral(".") }, repo);
		run({ QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("first") }, repo);
		QVERIFY2(AiCli::addAgentWorktree(repo, QStringLiteral("claude"), &w, &error), qPrintable(error));
		QVERIFY(w.branch.startsWith(QStringLiteral("ryte/claude-")));
		QVERIFY(QFile::exists(w.path + QStringLiteral("/a.txt")));
		QVERIFY(w.path.contains(QStringLiteral("app-agents")));
		// The agent works in its own folder; the main folder doesn't change.
		write(w.path + QStringLiteral("/b.txt"), "from the agent\n");
		QVERIFY(!QFile::exists(repo + QStringLiteral("/b.txt")));
		QCOMPARE(AiCli::changedFiles(repo, w, &error), QStringList { QStringLiteral("b.txt") });
		bool listed = false;
		for (const AiCli::Worktree &t : AiCli::worktrees(repo, &error)) {
			listed = listed || (t.agent && t.branch == w.branch);
		}
		QVERIFY(listed);
		// Uncommitted work blocks removal without force.
		QVERIFY(!AiCli::removeAgent(repo, w, false, &error));
		QString message;
		QVERIFY2(AiCli::mergeAgent(repo, w, &message), qPrintable(message));
		QVERIFY(QFile::exists(repo + QStringLiteral("/b.txt")));
		QVERIFY2(AiCli::removeAgent(repo, w, false, &error), qPrintable(error));
		QVERIFY(!QFile::exists(w.path));
	}
	void suggestedModel()
	{
		const QString google = QStringLiteral("[{ \"error\": { \"code\": 404, \"message\": \"This model models/gemini-2.5-flash-lite is no longer available to new users. "
			"Please update your code to use models/gemini-3.5-flash-lite for the latest features and improvements. We recommend you to use the Interactions API\" } }] (HTTP 404)");
		QCOMPARE(Ai::suggestedModel(google), QStringLiteral("gemini-3.5-flash-lite"));
		QCOMPARE(Ai::suggestedModel(QStringLiteral("The model gpt-4-0314 has been deprecated, use gpt-4o instead.")), QStringLiteral("gpt-4o"));
		QCOMPARE(Ai::suggestedModel(QStringLiteral("Please try `claude-sonnet-4-5`.")), QStringLiteral("claude-sonnet-4-5"));
		QVERIFY(Ai::suggestedModel(QStringLiteral("unexpected model name format")).isEmpty());
		QVERIFY(Ai::suggestedModel(QStringLiteral("We recommend you to use the Interactions API")).isEmpty());
	}

	void apiKeyInModelBox()
	{
		// Made-up keys in the shapes providers use.
		for (const char *key : { "AQ.Ab8RN6Lxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", "AIzaSyDxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", "sk-proj-abcdefghijklmnopqrstuvwxyz012345",
				 "sk-ant-api03-abcdefghijklmnopqrstuvwxyz", "xai-abcdefghijklmnopqrstuvwxyz0123", "nvapi-abcdefghijklmnopqrstuvwxyz0123",
				 "Ab8RN6L9iDbn8sFPT4CxKPW7t4YA7PBCeY8ve" }) {
			QVERIFY2(Ai::looksLikeApiKey(QString::fromLatin1(key)), key);
		}
		for (const char *model : { "gemini-2.5-flash", "gpt-4o-mini", "claude-sonnet-4-5", "anthropic/claude-3.5-sonnet", "llama3.1:8b",
				 "meta/llama-3.1-405b-instruct", "Qwen/Qwen2.5-Coder-32B-Instruct", "Meta-Llama-3.1-70B-Instruct-Turbo", "deepseek-r1:14b",
				 "models/gemini-1.5-pro-latest", "skynet-model" }) {
			QVERIFY2(!Ai::looksLikeApiKey(QString::fromLatin1(model)), model);
		}
	}

	void anthropicBody()
	{
		Options o;
		o.system = QStringLiteral("sys");
		const QList<Tool> tools { { QStringLiteral("read_file"), QStringLiteral("d"), QJsonObject { { QStringLiteral("type"), QStringLiteral("object") } } } };
		const QJsonObject b = requestBody(make(Kind::Anthropic), conversation(), tools, o);
		QCOMPARE(b.value(QStringLiteral("system")).toString(), QStringLiteral("sys"));
		QVERIFY(!b.contains(QStringLiteral("temperature"))); // left to the model
		const QJsonArray m = b.value(QStringLiteral("messages")).toArray();
		QCOMPARE(m.size(), 3); // two tool results share one user message
		const QJsonArray use = m.at(1).toObject().value(QStringLiteral("content")).toArray();
		QCOMPARE(use.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("tool_use"));
		const QJsonArray results = m.at(2).toObject().value(QStringLiteral("content")).toArray();
		QCOMPARE(results.size(), 2);
		QCOMPARE(results.at(1).toObject().value(QStringLiteral("is_error")).toBool(), true);
		QCOMPARE(b.value(QStringLiteral("tools")).toArray().at(0).toObject().value(QStringLiteral("input_schema")).toObject().value(QStringLiteral("type")).toString(),
			QStringLiteral("object"));
	}

	void openAiBody()
	{
		Options o;
		o.system = QStringLiteral("sys");
		o.temperature = 0.5;
		const QJsonObject b = requestBody(make(Kind::OpenAI), conversation(), {}, o);
		const QJsonArray m = b.value(QStringLiteral("messages")).toArray();
		QCOMPARE(m.size(), 5); // system, user, assistant, tool, tool
		QCOMPARE(m.at(0).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("system"));
		const QJsonObject fn = m.at(2).toObject().value(QStringLiteral("tool_calls")).toArray().at(0).toObject().value(QStringLiteral("function")).toObject();
		QCOMPARE(QJsonDocument::fromJson(fn.value(QStringLiteral("arguments")).toString().toUtf8()).object().value(QStringLiteral("path")).toString(), QStringLiteral("a.txt"));
		QCOMPARE(m.at(4).toObject().value(QStringLiteral("tool_call_id")).toString(), QStringLiteral("t2"));
		QCOMPARE(b.value(QStringLiteral("temperature")).toDouble(), 0.5);
		QVERIFY(!b.contains(QStringLiteral("tools")));
	}

	void openAiStream()
	{
		StreamParser p(Kind::OpenAI);
		const QByteArray sse =
			"data: {\"choices\":[{\"delta\":{\"content\":\"Hel\"}}]}\n\n"
			"data: {\"choices\":[{\"delta\":{\"content\":\"lo\",\"tool_calls\":[{\"index\":0,\"id\":\"c1\",\"function\":{\"name\":\"read_file\",\"arguments\":\"{\\\"pa\"}}]}}]}\n\n"
			"data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"function\":{\"arguments\":\"th\\\":\\\"x\\\"}\"}}]},\"finish_reason\":\"tool_calls\"}]}\n\n"
			"data: [DONE]\n\n";
		// Delivered in awkward pieces, cutting lines in half.
		for (int i = 0; i < sse.size(); i += 7) {
			p.feed(sse.mid(i, 7));
		}
		QCOMPARE(p.takeText(), QStringLiteral("Hello"));
		QVERIFY(p.finished());
		QCOMPARE(p.stopReason(), QStringLiteral("tool_calls"));
		const QList<ToolCall> calls = p.toolCalls();
		QCOMPARE(calls.size(), 1);
		QCOMPARE(calls.first().id, QStringLiteral("c1"));
		QCOMPARE(calls.first().arguments.value(QStringLiteral("path")).toString(), QStringLiteral("x"));
	}

	void anthropicStream()
	{
		StreamParser p(Kind::Anthropic);
		p.feed("event: message_start\r\ndata: {\"type\":\"message_start\"}\r\n\r\n"
			   "data: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"text\"}}\n"
			   "data: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"안녕\"}}\n"
			   "data: {\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"tool_use\",\"id\":\"tu1\",\"name\":\"list_files\"}}\n"
			   "data: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"{\\\"path\\\": \\\"src\"}}\n"
			   "data: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"\\\"}\"}}\n"
			   "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"tool_use\"}}\n"
			   "data: {\"type\":\"message_stop\"}\n");
		QCOMPARE(p.takeText(), QStringLiteral("안녕"));
		QVERIFY(p.finished());
		QCOMPARE(p.stopReason(), QStringLiteral("tool_use"));
		QCOMPARE(p.toolCalls().first().arguments.value(QStringLiteral("path")).toString(), QStringLiteral("src"));
		StreamParser e(Kind::Anthropic);
		e.feed("data: {\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}\n");
		QCOMPARE(e.error(), QStringLiteral("Overloaded"));
	}

	void modelsAndErrors()
	{
		QCOMPARE(parseModels("{\"data\":[{\"id\":\"b\"},{\"id\":\"a\"}]}"), (QStringList { QStringLiteral("a"), QStringLiteral("b") }));
		QCOMPARE(parseModels("{\"models\":[{\"name\":\"qwen\"}]}"), QStringList { QStringLiteral("qwen") });
		QCOMPARE(errorMessage("{\"error\":{\"message\":\"bad key\"}}"), QStringLiteral("bad key"));
		QCOMPARE(defaultProviders().size(), 7);
		for (const Provider &p : defaultProviders()) {
			QVERIFY(p.model.isEmpty()); // no hard-coded models
			QCOMPARE(providerFromJson(providerToJson(p)).baseUrl, p.baseUrl);
		}
	}

	// Whole answers, as inline suggestions get them from any provider.
	void answers()
	{
		bool refused = true;
		QCOMPARE(answerText(Kind::Anthropic, R"({"content":[{"type":"thinking","thinking":"x"},{"type":"text","text":"a + b;"}],"stop_reason":"end_turn"})", &refused),
			QStringLiteral("a + b;"));
		QVERIFY(!refused);
		QCOMPARE(answerText(Kind::Anthropic, R"({"content":[],"stop_reason":"refusal"})", &refused), QString());
		QVERIFY(refused);
		QCOMPARE(answerText(Kind::OpenAI, R"({"choices":[{"message":{"role":"assistant","content":"return x;"},"finish_reason":"stop"}]})", &refused),
			QStringLiteral("return x;"));
		QVERIFY(!refused);
		QCOMPARE(answerText(Kind::OpenAI, R"({"choices":[{"message":{"content":[{"type":"text","text":"a"},{"type":"text","text":"b"}]}}]})"),
			QStringLiteral("ab"));
		QCOMPARE(answerText(Kind::OpenAI, R"({"choices":[{"message":{"content":null},"finish_reason":"content_filter"}]})", &refused), QString());
		QVERIFY(refused);
		QCOMPARE(answerText(Kind::OpenAI, "not json"), QString());
	}

	void skills()
	{
		const AiSkills::FrontMatter fm = AiSkills::parseFrontMatter(QStringLiteral("---\r\nname: pdf\r\ndescription: \"Work with PDFs\"\r\nlong: >\r\n  one\r\n  two\r\n---\r\n# Body\n"));
		QCOMPARE(fm.fields.value(QStringLiteral("name")), QStringLiteral("pdf"));
		QCOMPARE(fm.fields.value(QStringLiteral("description")), QStringLiteral("Work with PDFs"));
		QCOMPARE(fm.fields.value(QStringLiteral("long")), QStringLiteral("one two"));
		QCOMPARE(fm.body, QStringLiteral("# Body\n"));
		QCOMPARE(AiSkills::parseFrontMatter(QStringLiteral("no front matter")).body, QStringLiteral("no front matter"));
		QCOMPARE(AiSkills::expandArguments(QStringLiteral("Fix $1 in $ARGUMENTS"), QStringLiteral("bug a.c")), QStringLiteral("Fix bug in bug a.c"));

		QTemporaryDir dir;
		QDir(dir.path()).mkpath(QStringLiteral("ws/.claude/skills/review"));
		QDir(dir.path()).mkpath(QStringLiteral("home/.claude/skills/review")); // shadowed by the workspace one
		QDir(dir.path()).mkpath(QStringLiteral("ws/.claude/commands"));
		const auto write = [&dir](const QString &rel, const QByteArray &data) {
			QFile f(dir.filePath(rel));
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(data);
		};
		write(QStringLiteral("ws/.claude/skills/review/SKILL.md"), "---\nname: review\ndescription: workspace\n---\nW");
		write(QStringLiteral("home/.claude/skills/review/SKILL.md"), "---\nname: review\ndescription: global\n---\nG");
		write(QStringLiteral("ws/.claude/commands/test.md"), "Run the tests for $ARGUMENTS\n");
		const QStringList skillDirs = AiSkills::skillFolders(dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("home")), { dir.filePath(QStringLiteral("ws")) }, {});
		const QList<AiSkills::Skill> skills = AiSkills::loadSkills(skillDirs);
		QCOMPARE(skills.size(), 1);
		QCOMPARE(skills.first().description, QStringLiteral("workspace"));
		const QList<AiSkills::Command> commands = AiSkills::loadCommands(AiSkills::commandFolders(dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("home")), { dir.filePath(QStringLiteral("ws")) }));
		QCOMPARE(commands.size(), 1);
		QCOMPARE(commands.first().name, QStringLiteral("test"));
		QCOMPARE(commands.first().description, QStringLiteral("Run the tests for $ARGUMENTS"));
	}

	void secrets()
	{
		QStandardPaths::setTestModeEnabled(true); // the Linux fallback file goes to a test folder
		const QString name = QStringLiteral("unit-test/%1").arg(QCoreApplication::applicationPid());
		if (!Secrets::set(name, QStringLiteral("s3cr3t ✓"))) {
			QSKIP("this system's keychain is not available here");
		}
		QCOMPARE(Secrets::get(name), QStringLiteral("s3cr3t ✓"));
		// Long keys come back whole (OpenAI project keys are 164 characters; they used to come back as 93).
		const QString longKey = QStringLiteral("sk-proj-") + QString(192, QLatin1Char('x'));
		QVERIFY(Secrets::set(name, longKey));
		QCOMPARE(Secrets::get(name).size(), longKey.size());
		QCOMPARE(Secrets::get(name), longKey);
		QVERIFY(Secrets::remove(name));
		QCOMPARE(Secrets::get(name), QString());
	}
};

QTEST_GUILESS_MAIN(TestAi)
#include "tst_ai.moc"
