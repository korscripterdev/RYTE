// Listening ports from lsof / netstat output.
#include "ports/Ports.h"

#include <QTest>

class TestPorts : public QObject
{
	Q_OBJECT

private slots:
	void lsof()
	{
		const auto l = Ports::parseLsof(QStringLiteral("p689\ncrapportd\nLme\nf10\nn*:49159\nf12\nn*:49159\np900\ncnode\nLme\nf20\nn127.0.0.1:3000\nf21\nn[::1]:3000\n"));
		QCOMPARE(l.size(), 2);
		QCOMPARE(l[0].port, 3000); // sorted by port
		QCOMPARE(l[0].process, QStringLiteral("node"));
		QCOMPARE(l[0].pid, 900);
		QCOMPARE(l[0].addresses, (QStringList { QStringLiteral("127.0.0.1"), QStringLiteral("[::1]") }));
		QCOMPARE(l[1].addresses, QStringList { QStringLiteral("*") }); // IPv4 and IPv6 * join
		QCOMPARE(l[1].user, QStringLiteral("me"));
		QVERIFY(Ports::parseLsof(QString()).isEmpty());
	}

	void netstat()
	{
		const auto names = Ports::parseTasklist(QStringLiteral("\"node.exe\",\"1234\",\"Console\",\"1\",\"45,000 K\"\r\n\"System\",\"4\",\"Services\",\"0\",\"1 K\"\r\n"));
		QCOMPARE(names.value(1234), QStringLiteral("node.exe"));
		const auto l = Ports::parseNetstat(QStringLiteral("Active Connections\r\n\r\n  Proto  Local Address  Foreign Address  State  PID\r\n"
														  "  TCP    0.0.0.0:3000   0.0.0.0:0   LISTENING   1234\r\n"
														  "  TCP    [::]:3000      [::]:0      LISTENING   1234\r\n"
														  "  TCP    10.0.0.2:5000  1.2.3.4:443 ESTABLISHED 1234\r\n"),
			names);
		QCOMPARE(l.size(), 1);
		QCOMPARE(l[0].process, QStringLiteral("node.exe"));
		QCOMPARE(l[0].addresses.size(), 2);
	}

	void killArguments()
	{
		QVERIFY(Ports::killArguments(42, false).contains(QStringLiteral("42")));
		QVERIFY(Ports::killArguments(42, true) != Ports::killArguments(42, false));
	}
};

QTEST_GUILESS_MAIN(TestPorts)
#include "tst_ports.moc"
