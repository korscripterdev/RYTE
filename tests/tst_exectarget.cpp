#include "remote/ExecTarget.h"

#include <QTest>

using ExecTarget::Target;

class TestExecTarget : public QObject
{
	Q_OBJECT

	static Target ssh()
	{
		Target t;
		t.kind = Target::Ssh;
		t.localRoot = QStringLiteral("/Users/me/Library/Application Support/RYTE/remote/app");
		t.remoteRoot = QStringLiteral("/home/me/app");
		t.program = QStringLiteral("ssh");
		t.base = { QStringLiteral("-p"), QStringLiteral("2222"), QStringLiteral("me@host") };
		return t;
	}

private slots:
	void paths()
	{
		const Target t = ssh();
		QCOMPARE(t.toRemote(t.localRoot + QStringLiteral("/src/a.cpp")), QStringLiteral("/home/me/app/src/a.cpp"));
		QCOMPARE(t.toLocal(QStringLiteral("/home/me/app/src/a.cpp")), t.localRoot + QStringLiteral("/src/a.cpp"));
		QCOMPARE(t.toLocal(QStringLiteral("/home/me/apple/x")), QStringLiteral("/home/me/apple/x")); // not inside
		QCOMPARE(t.toLocal(QStringLiteral("/usr/include/stdio.h")), QStringLiteral("/usr/include/stdio.h"));
		Target unknown = t;
		unknown.remoteRoot.clear(); // not active yet: nothing is mapped
		QCOMPARE(unknown.toRemote(t.localRoot), t.localRoot);
	}

	void uris()
	{
		const Target t = ssh();
		const QByteArray out = "{\"uri\":\"file:///Users/me/Library/Application%20Support/RYTE/remote/app/src/a.cpp\",\"root\":\"file:///Users/me/Library/Application%20Support/RYTE/remote/app\",\"x\":\"file:///Users/me/Library/Application%20Support/RYTE/remote/apple\"}";
		const QByteArray there = t.mapUris(out, true);
		QVERIFY(there.contains("\"uri\":\"file:///home/me/app/src/a.cpp\""));
		QVERIFY(there.contains("\"root\":\"file:///home/me/app\""));
		QVERIFY(there.contains("remote/apple")); // a sibling folder is left alone
		QCOMPARE(t.mapUris(there, false), out);
	}

	void commands()
	{
		const Target t = ssh();
		QString program;
		QStringList args;
		t.command(QStringLiteral("make"), t.localRoot + QStringLiteral("/sub dir"), false, &program, &args);
		QCOMPARE(program, QStringLiteral("ssh"));
		QCOMPARE(args, (QStringList { QStringLiteral("-p"), QStringLiteral("2222"), QStringLiteral("-T"), QStringLiteral("me@host"), QStringLiteral("cd '/home/me/app/sub dir' && make") }));

		Target c;
		c.kind = Target::Container;
		c.localRoot = QStringLiteral("/p");
		c.remoteRoot = QStringLiteral("/workspaces/p");
		c.program = QStringLiteral("docker");
		c.container = QStringLiteral("ryte-dc");
		c.base = { QStringLiteral("-u"), QStringLiteral("vscode") };
		c.command(QStringLiteral("make"), {}, true, &program, &args);
		QCOMPARE(args, (QStringList { "exec", "-i", "-t", "-u", "vscode", "-w", "/workspaces/p", "ryte-dc", "sh", "-lc", "make" }));
		QCOMPARE(c.mapOutput(QStringLiteral("/workspaces/p/a.c:3:1: error")), QStringLiteral("/p/a.c:3:1: error"));
	}

	void registry()
	{
		QCOMPARE(ExecTarget::forFolder(QStringLiteral("/tmp/none")).kind, Target::Local);
		Target c;
		c.kind = Target::Container;
		c.remoteRoot = QStringLiteral("/workspaces/x");
		ExecTarget::setContainer(QStringLiteral("/tmp/x/"), c);
		QCOMPARE(ExecTarget::forFolder(QStringLiteral("/tmp/x")).kind, Target::Container);
		ExecTarget::setEnabled(false);
		QCOMPARE(ExecTarget::forFolder(QStringLiteral("/tmp/x")).kind, Target::Local);
		ExecTarget::setEnabled(true);
		ExecTarget::setContainer(QStringLiteral("/tmp/x"), {});
		QCOMPARE(ExecTarget::forFolder(QStringLiteral("/tmp/x")).kind, Target::Local);
		ExecTarget::setSshRoot(QStringLiteral("/tmp/y"), QString()); // asking the host failed: run here
		QCOMPARE(ExecTarget::forFolder(QStringLiteral("/tmp/y")).kind, Target::Local);
	}
};

QTEST_GUILESS_MAIN(TestExecTarget)
#include "tst_exectarget.moc"
