#include "core/Updates.h"
#include "git/GitHub.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

class TestGitHub : public QObject
{
	Q_OBJECT

private slots:
	void remotes_data()
	{
		QTest::addColumn<QString>("url");
		QTest::addColumn<QString>("owner");
		QTest::addColumn<QString>("name");
		QTest::newRow("https") << QStringLiteral("https://github.com/korscripterdev/RYTE.git") << QStringLiteral("korscripterdev") << QStringLiteral("RYTE");
		QTest::newRow("https no .git") << QStringLiteral("https://github.com/a/b") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("https trailing slash") << QStringLiteral("https://github.com/a/b/") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("https with user") << QStringLiteral("https://me@github.com/a/b.git") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("scp ssh") << QStringLiteral("git@github.com:a/b.git") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("ssh url") << QStringLiteral("ssh://git@github.com/a/b.git") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("ssh url port") << QStringLiteral("ssh://git@github.com:22/a/b") << QStringLiteral("a") << QStringLiteral("b");
		QTest::newRow("dotted name") << QStringLiteral("https://github.com/a/my.repo.git") << QStringLiteral("a") << QStringLiteral("my.repo");
		QTest::newRow("gitlab") << QStringLiteral("https://gitlab.com/a/b.git") << QString() << QString();
		QTest::newRow("look-alike host") << QStringLiteral("https://github.com.evil.example/a/b") << QString() << QString();
		QTest::newRow("too deep") << QStringLiteral("https://github.com/a/b/c") << QString() << QString();
		QTest::newRow("empty") << QString() << QString() << QString();
	}

	void remotes()
	{
		QFETCH(QString, url);
		QFETCH(QString, owner);
		QFETCH(QString, name);
		const GitHub::Repo repo = GitHub::parseRemote(url);
		QCOMPARE(repo.owner, owner);
		QCOMPARE(repo.name, name);
		QCOMPARE(repo.isValid(), !owner.isEmpty());
	}

	void pullRequestFromPullsApi()
	{
		const QJsonObject json {
			{ "number", 42 }, { "title", "Add X" }, { "state", "open" }, { "draft", true }, { "html_url", "https://github.com/a/b/pull/42" },
			{ "user", QJsonObject { { "login", "kim" } } }, { "body", "Body" },
			{ "labels", QJsonArray { QJsonObject { { "name", "bug" } }, QJsonObject { { "name", "ui" } } } },
			{ "head", QJsonObject { { "ref", "feature/x" } } }, { "base", QJsonObject { { "ref", "main" } } },
			{ "merged_at", QJsonValue::Null }, { "updated_at", "2026-10-01T12:00:00Z" },
		};
		const GitHub::Item item = GitHub::parseItem(json);
		QCOMPARE(item.number, 42);
		QVERIFY(item.pullRequest);
		QVERIFY(item.draft);
		QCOMPARE(item.state, QStringLiteral("open"));
		QCOMPARE(item.author, QStringLiteral("kim"));
		QCOMPARE(item.headRef, QStringLiteral("feature/x"));
		QCOMPARE(item.baseRef, QStringLiteral("main"));
		QCOMPARE(item.labels, (QStringList { QStringLiteral("bug"), QStringLiteral("ui") }));
		QVERIFY(item.updated.isValid());
	}

	void mergedPullRequest()
	{
		const QJsonObject json { { "number", 1 }, { "state", "closed" }, { "head", QJsonObject { { "ref", "x" } } }, { "merged_at", "2026-10-01T12:00:00Z" } };
		QCOMPARE(GitHub::parseItem(json).state, QStringLiteral("merged"));
	}

	void versionOrder()
	{
		QVERIFY(Updates::compareVersions(QStringLiteral("0.17.0"), QStringLiteral("0.16.0")) > 0);
		QVERIFY(Updates::compareVersions(QStringLiteral("v0.16.0"), QStringLiteral("0.16.0")) == 0);
		QVERIFY(Updates::compareVersions(QStringLiteral("0.16"), QStringLiteral("0.16.0")) == 0);
		QVERIFY(Updates::compareVersions(QStringLiteral("0.10.0"), QStringLiteral("0.9.9")) > 0); // numbers, not text
		QVERIFY(Updates::compareVersions(QStringLiteral("1.0.0-beta.2"), QStringLiteral("1.0.0")) < 0);
		QVERIFY(Updates::compareVersions(QStringLiteral("1.0.0-beta.10"), QStringLiteral("1.0.0-beta.2")) > 0);
		QVERIFY(Updates::compareVersions(QStringLiteral("1.0.0-alpha"), QStringLiteral("1.0.0-beta")) < 0);
	}

	void releaseAssets()
	{
		const QJsonObject json {
			{ "tag_name", "v0.17.0" }, { "html_url", "https://github.com/o/r/releases/tag/v0.17.0" }, { "body", "Notes" }, { "prerelease", false },
			{ "assets", QJsonArray {
				QJsonObject { { "name", "RYTE-0.17.0-macOS.dmg" }, { "browser_download_url", "https://dl/mac.dmg" } },
				QJsonObject { { "name", "RYTE-windows-x64.zip" }, { "browser_download_url", "https://dl/win.zip" } },
				QJsonObject { { "name", "RYTE-Setup-0.17.0-x64.exe" }, { "browser_download_url", "https://dl/setup.exe" } } } },
		};
		const Updates::Release mac = Updates::parseRelease(json, QStringLiteral("mac"));
		QCOMPARE(mac.version, QStringLiteral("0.17.0"));
		QCOMPARE(mac.downloadUrl, QStringLiteral("https://dl/mac.dmg"));
		QCOMPARE(Updates::parseRelease(json, QStringLiteral("windows")).downloadUrl, QStringLiteral("https://dl/setup.exe")); // installer before zip
		QCOMPARE(Updates::parseRelease(json, QStringLiteral("linux")).downloadUrl, mac.pageUrl); // nothing for Linux: the page
	}

	void issuesApiMarksPullRequests()
	{
		const GitHub::Item issue = GitHub::parseItem(QJsonObject { { "number", 7 }, { "state", "open" }, { "comments", 3 } });
		QVERIFY(!issue.pullRequest);
		QCOMPARE(issue.comments, 3);
		const GitHub::Item pr = GitHub::parseItem(QJsonObject { { "number", 8 }, { "pull_request", QJsonObject { { "url", "x" } } } });
		QVERIFY(pr.pullRequest);
	}
};

QTEST_GUILESS_MAIN(TestGitHub)
#include "tst_github.moc"
