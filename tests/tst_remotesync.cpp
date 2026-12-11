#include "remote/RemoteSync.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

// A stand-in ssh: skips its options and the host, then runs the command here. rsync's
// "remote" side is then a local `rsync --server`, so the real protocol is exercised.
static const char *kFakeSsh = R"SH(#!/bin/sh
while [ $# -gt 0 ]; do
	case "$1" in
	-i|-o|-p|-l) shift 2 ;;
	-*) shift ;;
	*) break ;;
	esac
done
shift
exec sh -c "$*"
)SH";

namespace {

void write(const QString &path, const QByteArray &data)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	f.write(data);
}

QByteArray read(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}

} // namespace

class TestRemoteSync : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

	void shellPaths()
	{
		QCOMPARE(RemoteSync::shellPath("~"), QStringLiteral("~"));
		QCOMPARE(RemoteSync::shellPath("~/a b"), QStringLiteral("~/'a b'"));
		QCOMPARE(RemoteSync::shellPath("/srv/it's"), QStringLiteral("'/srv/it'\\''s'"));
		Remote::Host h;
		h.host = "example.com";
		h.user = "me";
		h.port = 2222;
		QVERIFY(RemoteSync::mirrorFor(h, "/srv/app").endsWith("/app"));
		QVERIFY(RemoteSync::mirrorFor(h, "/srv/app") != RemoteSync::mirrorFor(h, "/opt/app"));
		const QStringList t = RemoteSync(h, "~/x y", "/tmp/m").terminalArgs();
		QVERIFY(t.contains("-t") && t.contains("2222") && t.contains("me@example.com"));
		QCOMPARE(t.last(), QStringLiteral("cd ~/'x y' && exec \"$SHELL\" -l"));
	}

	void infoRoundTrip()
	{
		QTemporaryDir dir;
		Remote::Host h;
		h.id = "abc";
		h.host = "box";
		h.user = "u";
		h.port = 22;
		RemoteSync s(h, "/srv/p", dir.filePath("hash/p"));
		QVERIFY(s.writeInfo());
		Remote::Host found;
		QString remoteDir;
		QVERIFY(RemoteSync::find(dir.filePath("hash/p"), &found, &remoteDir));
		QCOMPARE(found.host, QStringLiteral("box"));
		QCOMPARE(remoteDir, QStringLiteral("/srv/p"));
		QVERIFY(!RemoteSync::find(dir.path(), &found, &remoteDir));
	}

	void pushAndPull()
	{
#ifdef Q_OS_WIN
		QSKIP("uses a shell-script ssh");
#endif
		if (QStandardPaths::findExecutable("rsync").isEmpty()) {
			QSKIP("rsync is not installed");
		}
		QTemporaryDir dir;
		const QString server = dir.filePath("server/my proj"); // a space: the remote path is escaped
		const QString local = dir.filePath("mirror/my proj");
		write(server + "/a.txt", "server a\n");
		write(server + "/sub/b.txt", "b\n");
		write(server + "/.git/HEAD", "ref: refs/heads/main\n");
		write(server + "/node_modules/x.js", "x\n");
		write(dir.filePath("ssh"), kFakeSsh);
		QFile::setPermissions(dir.filePath("ssh"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

		Remote::Host h;
		h.host = "server";
		h.port = 22;
		RemoteSync sync(h, server, local);
		sync.setPrograms("rsync", dir.filePath("ssh"));
		QSignalSpy done(&sync, &RemoteSync::finished);

		sync.pull();
		QVERIFY(done.wait(20000));
		QVERIFY2(done.last().at(1).toBool(), qPrintable(done.last().at(2).toString()));
		QCOMPARE(read(local + "/a.txt"), QByteArray("server a\n"));
		QCOMPARE(read(local + "/sub/b.txt"), QByteArray("b\n"));
		QVERIFY(!QFile::exists(local + "/.git/HEAD")); // not synced
		QVERIFY(!QFile::exists(local + "/node_modules/x.js"));

		// Local edits: a change, a new file, a deletion.
		QTest::qWait(1100); // a newer modification time than the server's copy
		write(local + "/a.txt", "local a\n");
		write(local + "/c.txt", "c\n");
		QVERIFY(QDir(local + "/sub").removeRecursively());
		done.clear();
		sync.push();
		QVERIFY(done.wait(20000));
		QVERIFY2(done.last().at(1).toBool(), qPrintable(done.last().at(2).toString()));
		QCOMPARE(read(server + "/a.txt"), QByteArray("local a\n"));
		QCOMPARE(read(server + "/c.txt"), QByteArray("c\n"));
		QVERIFY(!QFile::exists(server + "/sub/b.txt"));
		QVERIFY(!QDir(server + "/sub").exists()); // deleted here, and empty there
		QVERIFY(QFile::exists(server + "/.git/HEAD")); // the server's own files stay
		QVERIFY(done.last().at(3).toInt() >= 3);

		// A change made on the server (a build, git pull) comes back; push first changes nothing.
		write(server + "/sub2/new.txt", "new\n");
		QVERIFY(QFile::remove(server + "/c.txt"));
		done.clear();
		sync.sync();
		QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 20000);
		QVERIFY2(done.last().at(1).toBool(), qPrintable(done.last().at(2).toString()));
		QCOMPARE(read(local + "/sub2/new.txt"), QByteArray("new\n"));
		QVERIFY(!QFile::exists(local + "/c.txt")); // deleted on the server
		QCOMPARE(read(local + "/a.txt"), QByteArray("local a\n"));

		// A file made here but not pushed yet survives a pull.
		write(local + "/unpushed [1].txt", "mine\n");
		done.clear();
		sync.pull();
		QVERIFY(done.wait(20000));
		QVERIFY2(done.last().at(1).toBool(), qPrintable(done.last().at(2).toString()));
		QCOMPARE(read(local + "/unpushed [1].txt"), QByteArray("mine\n"));
	}

	void failureIsReported()
	{
#ifdef Q_OS_WIN
		QSKIP("uses a shell-script ssh");
#endif
		QTemporaryDir dir;
		Remote::Host h;
		h.host = "server";
		RemoteSync sync(h, dir.filePath("nowhere"), dir.filePath("m/x"));
		sync.setPrograms("rsync", "/bin/false"); // the connection fails
		QSignalSpy done(&sync, &RemoteSync::finished);
		sync.pull();
		sync.pull();
		QVERIFY(done.wait(20000));
		QVERIFY(!done.last().at(1).toBool());
		QVERIFY(!done.last().at(2).toString().isEmpty());
		QTest::qWait(300);
		QCOMPARE(done.size(), 1); // the queued second pull is dropped
		QVERIFY(!sync.isBusy());
	}
};

QTEST_GUILESS_MAIN(TestRemoteSync)
#include "tst_remotesync.moc"
