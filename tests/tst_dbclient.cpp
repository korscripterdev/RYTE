#include "dbclient/DbClient.h"

#include <QSignalSpy>
#include <QTest>

// The live test needs a PostgreSQL server: RYTE_TEST_PG="host port user password database".
class TestDbClient : public QObject
{
	Q_OBJECT

private slots:
	void psqlCsvKeepsNullsQuotesAndNewlines()
	{
		const QString out = QStringLiteral("CREATE TABLE\n~~ryte-statement-end~~\n"
										   "id,name,note\n1,\"a,\"\"b\"\"\",\\N\n2,\"line\ntwo\",\"\\N\"\n~~ryte-statement-end~~\n");
		const DbResult r = DbClient::parsePsqlCsv(out);
		QCOMPARE(r.columns, QStringList({ "id", "name", "note" }));
		QCOMPARE(r.rows.size(), 2);
		QCOMPARE(r.rows[0][1].toString(), QStringLiteral("a,\"b\""));
		QVERIFY(!r.rows[0][2].isValid()); // NULL
		QCOMPARE(r.rows[1][1].toString(), QStringLiteral("line\ntwo"));
		QCOMPARE(r.rows[1][2].toString(), QStringLiteral("\\N")); // a quoted marker is text
		QCOMPARE(r.status, QStringLiteral("CREATE TABLE · SELECT 2"));
		QCOMPARE(DbClient::parsePsqlCsv(QStringLiteral("UPDATE 3\n~~ryte-statement-end~~\n")).status, QStringLiteral("UPDATE 3"));
	}

	void mysqlXml()
	{
		const QByteArray xml = "<?xml version=\"1.0\"?>\n<resultset statement=\"select\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">\n"
							   "  <row>\n\t<field name=\"id\">1</field>\n\t<field name=\"n\" xsi:nil=\"true\" />\n  </row>\n"
							   "  <row>\n\t<field name=\"id\">2</field>\n\t<field name=\"n\">x &amp; y</field>\n  </row>\n</resultset>\n";
		const DbResult r = DbClient::parseMysqlXml(xml);
		QCOMPARE(r.columns, QStringList({ "id", "n" }));
		QCOMPARE(r.rows.size(), 2);
		QVERIFY(!r.rows[0][1].isValid());
		QCOMPARE(r.rows[1][1].toString(), QStringLiteral("x & y"));
	}

	void statementsSkipStringsCommentsAndDollarBodies()
	{
		const QString sql = QStringLiteral("select ';' as a; -- x;y\nselect 2;\ncreate function f() returns int as $b$ begin; return 1; end $b$ language plpgsql;");
		QCOMPARE(DbClient::splitStatements(sql, false).size(), 4); // the last one is empty
		QCOMPARE(DbClient::statementAt(sql, 3, false), QStringLiteral("select ';' as a"));
		QCOMPARE(DbClient::statementAt(sql, int(sql.indexOf("select 2")) + 2, false), QStringLiteral("-- x;y\nselect 2"));
		QVERIFY(DbClient::statementAt(sql, int(sql.size()), false).startsWith("create function"));
		QCOMPARE(DbClient::splitStatements(QStringLiteral("select 'a\\';b'; select 1"), true).size(), 2); // MySQL backslash escape
	}

	void quoting()
	{
		DbConnectionInfo pg;
		pg.kind = "postgres";
		DbClient p(pg, {});
		QCOMPARE(p.quoteIdentifier("a\"b"), QStringLiteral("\"a\"\"b\""));
		QCOMPARE(p.quoteLiteral(QVariant()), QStringLiteral("NULL"));
		QCOMPARE(p.quoteLiteral("it's"), QStringLiteral("'it''s'"));
		DbConnectionInfo my;
		my.kind = "mysql";
		DbClient m(my, {});
		QCOMPARE(m.quoteIdentifier("a`b"), QStringLiteral("`a``b`"));
		QCOMPARE(m.quoteLiteral("a\\b'"), QStringLiteral("'a\\\\b'''"));
	}

	void livePostgres()
	{
		const QStringList cfg = qEnvironmentVariable("RYTE_TEST_PG").split(' ');
		if (cfg.size() < 5 || DbClient::findTool("postgres").isEmpty()) {
			QSKIP("set RYTE_TEST_PG and install psql to test against a server");
		}
		DbConnectionInfo info;
		info.kind = "postgres";
		info.host = cfg[0];
		info.port = cfg[1].toInt();
		info.user = cfg[2];
		info.database = cfg[4];
		DbClient c(info, cfg[3]);
		auto runSync = [&c](const QString &sql) {
			DbResult out;
			bool done = false;
			c.run(sql, [&](const DbResult &r) { out = r; done = true; });
			[[maybe_unused]] const bool ok = QTest::qWaitFor([&] { return done; }, 20000);
			return out;
		};
		DbResult r = runSync("drop table if exists ryte_t; create table ryte_t(id int primary key, name text); insert into ryte_t values (1, 'a;b'), (2, null)");
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		r = runSync("select * from ryte_t order by id");
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QCOMPARE(r.rows.size(), 2);
		QCOMPARE(r.rows[0][1].toString(), QStringLiteral("a;b"));
		QVERIFY(!r.rows[1][1].isValid());
		r = runSync(c.primaryKeySql("public", "ryte_t"));
		QCOMPARE(r.rows.value(0).value(0).toString(), QStringLiteral("id"));
		r = runSync(c.schemaSql());
		QVERIFY(r.rows.size() >= 2);
		r = runSync("select * from nope");
		QVERIFY(r.error.contains("nope"));
		DbClient bad(info, "wrong password");
		bool done = false;
		bad.run("select 1", [&](const DbResult &res) { r = res; done = true; });
		QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
		QVERIFY(!r.error.isEmpty()); // no prompt waits for input
		runSync("drop table ryte_t");
	}
};

QTEST_GUILESS_MAIN(TestDbClient)
#include "tst_dbclient.moc"
