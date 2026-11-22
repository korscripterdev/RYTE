#include "core/Updates.h"
#include "git/GitHub.h"

#include <QJsonArray>
#include <QJsonObject>
#include "remote/Remote.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTest>

class TestGitHub : public QObject
{
	Q_OBJECT

private slots:

	void remoteHostsAndCommands()
	{
		Remote::Host h;
		h.port = 22;
		QVERIFY(Remote::parseAddress(QStringLiteral("deploy@example.com:2222"), &h));
		QCOMPARE(h.user, QStringLiteral("deploy"));
		QCOMPARE(h.host, QStringLiteral("example.com"));
		QCOMPARE(h.port, 2222);
		QVERIFY(!Remote::parseAddress(QStringLiteral("a b"), &h));
		QVERIFY(!Remote::parseAddress(QStringLiteral("host:70000"), &h));
		h.keyFile = QStringLiteral("/k/id_ed25519");
		const QStringList ssh = Remote::sshArgs(h);
		QCOMPARE(ssh.last(), QStringLiteral("deploy@example.com"));
		QVERIFY(ssh.join(QLatin1Char(' ')).contains(QStringLiteral("-p 2222")) && ssh.contains(QStringLiteral("/k/id_ed25519")));
		const QStringList sftp = Remote::sftpArgs(h);
		QVERIFY(sftp.join(QLatin1Char(' ')).contains(QStringLiteral("-P 2222")) && sftp.contains(QStringLiteral("BatchMode=yes")));
		QCOMPARE(Remote::sftpCommand(QStringLiteral("put"), { QStringLiteral("/l/a \"b\".txt"), QStringLiteral("x y") }), QStringLiteral("put \"/l/a \\\"b\\\".txt\" \"x y\""));
		Remote::Host f;
		f.protocol = Remote::Protocol::Ftp;
		f.host = QStringLiteral("ftp.example.com");
		f.port = 21;
		f.user = QStringLiteral("me");
		QCOMPARE(Remote::ftpUrl(f, QStringLiteral("/pub/my files"), true), QStringLiteral("ftp://ftp.example.com/pub/my%20files/"));
		QVERIFY(!Remote::curlBase(f, QStringLiteral("/n")).join(QLatin1Char(' ')).contains(QStringLiteral("pw")));
		QCOMPARE(Remote::netrc(f, QStringLiteral("p\"w")), QStringLiteral("machine ftp.example.com login \"me\" password \"p\\\"w\"\n"));
		QCOMPARE(Remote::joinPath(QStringLiteral("/a/"), QStringLiteral("b")), QStringLiteral("/a/b"));
		QCOMPARE(Remote::parentPath(QStringLiteral("/a/b/")), QStringLiteral("/a"));
		QCOMPARE(Remote::parentPath(QStringLiteral("/a")), QStringLiteral("/"));
		const QList<Remote::Entry> list = Remote::parseListing(QStringLiteral(
			"total 8\ndrwxr-xr-x    2 me staff   4096 Nov 22 12:00 src\n-rw-r--r--    1 me staff   1234 Jan  3  2025 read me.txt\n"
			"lrwxr-xr-x    1 me staff      7 Nov 22 12:00 link -> target\n11-22-26  12:00PM       <DIR>          Windows dir\n11-22-26  01:05AM               42 w.txt\n"));
		QCOMPARE(list.size(), 5);
		QVERIFY(list.at(0).isDir && list.at(0).name == QLatin1String("src"));
		QCOMPARE(list.at(1).name, QStringLiteral("read me.txt"));
		QCOMPARE(list.at(1).size, 1234);
		QVERIFY(list.at(2).isLink && list.at(2).name == QLatin1String("link"));
		QVERIFY(list.at(3).isDir && list.at(3).name == QLatin1String("Windows dir"));
		QCOMPARE(list.at(4).size, 42);
	}

	void remoteSftpForReal()
	{
		// The real sftp client against the local sftp-server, as RYTE's browser drives it.
		const QString server = QStringLiteral("/usr/libexec/sftp-server");
		if (!QFile::exists(server) || QStandardPaths::findExecutable(QStringLiteral("sftp")).isEmpty()) {
			QSKIP("no sftp-server here");
		}
		QTemporaryDir dir;
		const QString local = dir.filePath(QStringLiteral("up \"q\" file.txt"));
		QFile f(local);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write("payload\n");
		f.close();
		QDir().mkpath(dir.filePath(QStringLiteral("remote")));
		const QString remote = dir.filePath(QStringLiteral("remote"));
		const auto run = [&](const QStringList &commands) {
			QProcess p;
			p.start(QStringLiteral("sftp"), { QStringLiteral("-b"), QStringLiteral("-"), QStringLiteral("-D"), server });
			p.write(commands.join(QLatin1Char('\n')).toUtf8() + '\n');
			p.closeWriteChannel();
			[&] { QVERIFY(p.waitForFinished(20000)); }();
			return std::pair { p.exitCode(), QString::fromUtf8(p.readAllStandardOutput()) };
		};
		auto [code, out] = run({ Remote::sftpCommand(QStringLiteral("cd"), { remote }), Remote::sftpCommand(QStringLiteral("put"), { local, QStringLiteral("my \"file\".txt") }),
			Remote::sftpCommand(QStringLiteral("mkdir"), { QStringLiteral("new folder") }), QStringLiteral("ls -l") });
		QCOMPARE(code, 0);
		QList<Remote::Entry> list = Remote::parseListing(out);
		QStringList names;
		for (const Remote::Entry &e : list) {
			names << e.name;
		}
		QVERIFY2(names.contains(QStringLiteral("my \"file\".txt")) && names.contains(QStringLiteral("new folder")), qPrintable(out));
		std::tie(code, out) = run({ Remote::sftpCommand(QStringLiteral("cd"), { remote }), Remote::sftpCommand(QStringLiteral("rename"), { QStringLiteral("my \"file\".txt"), QStringLiteral("b.txt") }),
			Remote::sftpCommand(QStringLiteral("get"), { QStringLiteral("b.txt"), dir.filePath(QStringLiteral("down.txt")) }), Remote::sftpCommand(QStringLiteral("rm"), { QStringLiteral("b.txt") }),
			Remote::sftpCommand(QStringLiteral("rmdir"), { QStringLiteral("new folder") }), QStringLiteral("ls -l") });
		QCOMPARE(code, 0);
		QFile down(dir.filePath(QStringLiteral("down.txt")));
		QVERIFY(down.open(QIODevice::ReadOnly));
		QCOMPARE(down.readAll(), QByteArray("payload\n"));
		QVERIFY(Remote::parseListing(out).isEmpty());
	}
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
