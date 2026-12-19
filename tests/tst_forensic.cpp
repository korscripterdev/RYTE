// Forensics engines: hash identify/crack, access-log attack detection, YARA-subset matching.
#include "forensic/HashId.h"
#include "forensic/JwtScan.h"
#include "forensic/LogScan.h"
#include "forensic/YaraScan.h"

#include <QTest>

class TestForensic : public QObject
{
	Q_OBJECT
private slots:
	void hashIdentifyByShape()
	{
		QCOMPARE(HashId::identify(QStringLiteral("5f4dcc3b5aa765d61d8327deb882cf99")).first(), QStringLiteral("MD5"));
		QCOMPARE(HashId::identify(QStringLiteral("aaf4c61ddcc5e8a2dabede0f3b482cd9aea9434d")).first(), QStringLiteral("SHA-1"));
		QVERIFY(HashId::identify(QStringLiteral("$2b$12$abcdefghijklmnopqrstuv")).contains(QStringLiteral("bcrypt")));
		QVERIFY(HashId::identify(QStringLiteral("not a hash!!")).isEmpty());
	}

	void hashCrackWithWordlist()
	{
		// md5("password") = 5f4dcc3b5aa765d61d8327deb882cf99
		bool ok = false;
		const auto algo = HashId::algorithmFor(QStringLiteral("MD5"), &ok);
		QVERIFY(ok);
		QCOMPARE(HashId::crack(QStringLiteral("5f4dcc3b5aa765d61d8327deb882cf99"), algo,
			{ QStringLiteral("admin"), QStringLiteral("password"), QStringLiteral("123456") }),
			QStringLiteral("password"));
		QVERIFY(HashId::crack(QStringLiteral("5f4dcc3b5aa765d61d8327deb882cf99"), algo, { QStringLiteral("nope") }).isEmpty());
		bool bok = true;
		HashId::algorithmFor(QStringLiteral("bcrypt"), &bok);
		QVERIFY(!bok); // bcrypt isn't a plain Qt digest
	}

	void logDetectsPayloadAndScanner()
	{
		QVERIFY(LogScan::urlHasAttack(QStringLiteral("GET /p?id=1' OR '1'='1 HTTP/1.1")));
		QVERIFY(LogScan::urlHasAttack(QStringLiteral("GET /?f=../../etc/passwd HTTP/1.1")));
		QVERIFY(!LogScan::urlHasAttack(QStringLiteral("GET /home HTTP/1.1")));
		QVERIFY(LogScan::isScannerAgent(QStringLiteral("sqlmap/1.7")));

		const auto e = LogScan::parse(QStringLiteral(
			"1.2.3.4 - - [10/Oct/2000:13:55:36 -0700] \"GET /a?x=<script> HTTP/1.1\" 200 2326 \"-\" \"nikto\""));
		QVERIFY(e.ok);
		QCOMPARE(e.ip, QStringLiteral("1.2.3.4"));
		QCOMPARE(e.status, 200);

		QStringList lines;
		for (int i = 0; i < 25; ++i)
			lines << QStringLiteral("9.9.9.9 - - [x] \"GET /missing%1 HTTP/1.1\" 404 0 \"-\" \"-\"").arg(i);
		bool sawEnum = false;
		for (const auto &f : LogScan::detect(lines))
			if (f.kind == LogScan::Kind::Enumeration && f.subject == QStringLiteral("9.9.9.9")) sawEnum = true;
		QVERIFY(sawEnum);
	}

	void yaraSubsetMatches()
	{
		const auto rules = YaraScan::parseRules(QStringLiteral(
			"rule Evil { strings: $a = \"malware\" $b = { DE AD BE EF } condition: any of them }\n"
			"rule Both { strings: $a = \"foo\" $b = \"bar\" condition: all of them }"));
		QCOMPARE(rules.size(), 2);

		QByteArray data("this contains malware somewhere");
		QVERIFY(YaraScan::scan(data, rules).contains(QStringLiteral("Evil")));

		QByteArray hexData = QByteArray::fromHex("0011deadbeef2233");
		QVERIFY(YaraScan::scan(hexData, rules).contains(QStringLiteral("Evil")));

		QVERIFY(!YaraScan::scan(QByteArray("only foo here"), rules).contains(QStringLiteral("Both"))); // all-of needs both
		QVERIFY(YaraScan::scan(QByteArray("foo and bar"), rules).contains(QStringLiteral("Both")));
	}

	void jwtDecodeAlgAndCrack()
	{
		// The well-known jwt.io sample token, signed HS256 with secret "your-256-bit-secret".
		const QString tok = QStringLiteral(
			"eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9."
			"eyJzdWIiOiIxMjM0NTY3ODkwIiwibmFtZSI6IkpvaG4gRG9lIiwiaWF0IjoxNTE2MjM5MDIyfQ."
			"SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c");
		const auto t = Jwt::parse(tok);
		QVERIFY(t.ok);
		QCOMPARE(t.alg, QStringLiteral("HS256"));
		QVERIFY(t.payload.contains(QStringLiteral("John Doe")));
		QVERIFY(Jwt::isHmac(t.alg));
		QCOMPARE(Jwt::crackHmac(t, { QStringLiteral("wrong"), QStringLiteral("your-256-bit-secret"), QStringLiteral("x") }),
			QStringLiteral("your-256-bit-secret"));
		QVERIFY(Jwt::crackHmac(t, { QStringLiteral("wrong") }).isEmpty());

		QVERIFY(Jwt::algNone(QStringLiteral("none")));
		QVERIFY(!Jwt::parse(QStringLiteral("not.a.jwt.at.all")).ok);
	}
};

QTEST_MAIN(TestForensic)
#include "tst_forensic.moc"
