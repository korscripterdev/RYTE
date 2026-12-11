#include "docker/DevContainer.h"

#include <QTest>

class TestDevContainer : public QObject
{
	Q_OBJECT
private slots:
	void imageConfigWithComments()
	{
		const QByteArray text = "{\n"
			"\t// a comment, and a URL in a string is not one: \"http://x\"\n"
			"\t\"name\": \"App\", /* block */\n"
			"\t\"image\": \"mcr.microsoft.com/devcontainers/base:ubuntu\",\n"
			"\t\"url\": \"http://example.com/a//b\",\n"
			"\t\"remoteUser\": \"vscode\",\n"
			"\t\"containerEnv\": { \"HOME_DIR\": \"${containerWorkspaceFolder}/home\", },\n"
			"\t\"forwardPorts\": [3000, \"8080\", \"db:5432\"],\n"
			"\t\"runArgs\": [\"--cap-add=SYS_PTRACE\"],\n"
			"\t\"postCreateCommand\": [\"npm\", \"install\", \"it's\"],\n"
			"}";
		DevContainer::Config c;
		QString error;
		QVERIFY2(DevContainer::parse(text, "/home/me/my app", "/home/me/my app/.devcontainer/devcontainer.json", &c, &error), qPrintable(error));
		QCOMPARE(c.name, QStringLiteral("App"));
		QCOMPARE(c.workspaceFolder, QStringLiteral("/workspaces/my app"));
		QCOMPARE(c.containerEnv.first().second, QStringLiteral("/workspaces/my app/home"));
		QCOMPARE(c.forwardPorts, (QStringList { "3000", "8080" }));
		QCOMPARE(c.postCreateCommand, QStringLiteral("'npm' 'install' 'it'\\''s'"));
		const QStringList run = DevContainer::runArguments(c, "/home/me/my app", c.image);
		QVERIFY(run.contains(QStringLiteral("/home/me/my app:/workspaces/my app")));
		QVERIFY(run.contains(QStringLiteral("127.0.0.1:3000:3000")));
		QVERIFY(run.contains(QStringLiteral("--cap-add=SYS_PTRACE")));
		QCOMPARE(run.indexOf(QStringLiteral("--entrypoint")) + 2, run.indexOf(c.image)); // image right after the entrypoint
		QCOMPARE(DevContainer::execOptions(c), (QStringList { "-u", "vscode" }));
	}

	void dockerfileConfig()
	{
		DevContainer::Config c;
		QString error;
		QVERIFY(DevContainer::parse("{\"build\": {\"dockerfile\": \"Dockerfile\", \"context\": \"..\", \"args\": {\"V\": \"1\"}}, \"workspaceFolder\": \"/src\"}",
			"/p", "/p/.devcontainer/devcontainer.json", &c, &error));
		QCOMPARE(c.dockerfile, QStringLiteral("/p/.devcontainer/Dockerfile"));
		QCOMPARE(c.context, QStringLiteral("/p"));
		QCOMPARE(DevContainer::buildArguments(c, "/p"),
			(QStringList { "build", "-f", "/p/.devcontainer/Dockerfile", "-t", DevContainer::imageTag("/p"), "--build-arg", "V=1", "/p" }));
		QCOMPARE(c.workspaceFolder, QStringLiteral("/src"));
	}

	void unsupported()
	{
		DevContainer::Config c;
		QString error;
		QVERIFY(!DevContainer::parse("{\"dockerComposeFile\": \"x.yml\", \"service\": \"app\"}", "/p", "/p/.devcontainer.json", &c, &error));
		QVERIFY(error.contains("Compose"));
		QVERIFY(!DevContainer::parse("{\"name\": \"x\"}", "/p", "/p/.devcontainer.json", &c, &error));
		QVERIFY(!DevContainer::parse("{", "/p", "/p/.devcontainer.json", &c, &error));
		QVERIFY(DevContainer::containerName("/a/My Project!").startsWith("ryte-my-project-"));
		QVERIFY(DevContainer::containerName("/a/x") != DevContainer::containerName("/b/x"));
	}
};

QTEST_GUILESS_MAIN(TestDevContainer)
#include "tst_devcontainer.moc"
