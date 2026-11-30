#include "data/CsvData.h"
#include "data/JsonNode.h"
#include "git/GitGraphLayout.h"
#include "http/HttpRequest.h"

#include <QJsonDocument>
#include <QTemporaryDir>
#include "core/ContentLength.h"

#include <QTest>

class TestDataParsers : public QObject
{
	Q_OBJECT

private slots:
	void contentLengthFramesSplitAndBadHeaders()
	{
		// LSP / DAP streams: messages arrive in pieces, several at once, or with a broken header.
		QByteArray buffer = ContentLength::frame("{\"a\":1}") + ContentLength::frame("{\"b\":2}");
		const QByteArray first = buffer.left(10);
		QByteArray stream = first;
		QByteArray body;
		QVERIFY(!ContentLength::take(stream, &body)); // header not finished
		stream += buffer.mid(10);
		QVERIFY(ContentLength::take(stream, &body));
		QCOMPARE(body, QByteArray("{\"a\":1}"));
		QVERIFY(ContentLength::take(stream, &body));
		QCOMPARE(body, QByteArray("{\"b\":2}"));
		QVERIFY(stream.isEmpty());
		// No usable length: that header is dropped and the next message still comes through.
		stream = "Content-Length: nope\r\n\r\n" + ContentLength::frame("{}");
		QVERIFY(ContentLength::take(stream, &body));
		QCOMPARE(body, QByteArray("{}"));
		stream = "Content-Length: -5\r\n\r\n" + ContentLength::frame("[]");
		QVERIFY(ContentLength::take(stream, &body));
		QCOMPARE(body, QByteArray("[]"));
		// A length past what int holds waits for the bytes instead of overflowing.
		stream = "Content-Length: 4294967296\r\n\r\n{}";
		QVERIFY(!ContentLength::take(stream, &body));
		// Other headers are allowed, in any case.
		stream = "content-type: x\r\nCONTENT-LENGTH: 2\r\n\r\n{}";
		QVERIFY(ContentLength::take(stream, &body));
		QCOMPARE(body, QByteArray("{}"));
	}

	// ---- CSV -------------------------------------------------------------------------------

	void csvSimple()
	{
		const CsvData d = CsvData::parse(QStringLiteral("a,b,c\n1,2,3\n"), QLatin1Char(','), 100);
		QCOMPARE(d.rows.size(), 2);
		QCOMPARE(d.columns, 3);
		QCOMPARE(d.rows.at(1).at(2).text, QStringLiteral("3"));
		QCOMPARE(d.lines, (QList<int> { 0, 1 }));
	}

	void csvQuotedFields()
	{
		const QString text = QStringLiteral("name,note\n\"Kim, Ahn\",\"say \"\"hi\"\"\"\n\"two\nlines\",x\nlast,y\n");
		const CsvData d = CsvData::parse(text, QLatin1Char(','), 100);
		QCOMPARE(d.rows.size(), 4);
		QCOMPARE(d.rows.at(1).at(0).text, QStringLiteral("Kim, Ahn"));
		QCOMPARE(d.rows.at(1).at(1).text, QStringLiteral("say \"hi\""));
		QCOMPARE(d.rows.at(2).at(0).text, QStringLiteral("two\nlines"));
		// The row after a quoted line break starts two lines further down.
		QCOMPARE(d.lines.at(3), 4);
	}

	void csvFieldRangesCoverTheWrittenText()
	{
		const QString text = QStringLiteral("a,\"b,c\",d\n");
		const CsvData d = CsvData::parse(text, QLatin1Char(','), 100);
		const CsvData::Field &f = d.rows.at(0).at(1);
		QCOMPARE(text.mid(f.start, f.end - f.start), QStringLiteral("\"b,c\""));
	}

	void csvCrlfRangesExcludeCarriageReturn()
	{
		// Editing the last cell of a row must not swallow the \r of a Windows line ending.
		const QString text = QStringLiteral("a,b\r\nc,d\r\n");
		const CsvData d = CsvData::parse(text, QLatin1Char(','), 100);
		QCOMPARE(d.rows.size(), 2);
		QCOMPARE(d.rows.at(0).at(1).text, QStringLiteral("b"));
		const CsvData::Field &f = d.rows.at(0).at(1);
		QCOMPARE(text.mid(f.start, f.end - f.start), QStringLiteral("b"));
	}

	void csvLastLineWithoutNewline()
	{
		const CsvData d = CsvData::parse(QStringLiteral("a,b\nc,d"), QLatin1Char(','), 100);
		QCOMPARE(d.rows.size(), 2);
		QCOMPARE(d.rows.at(1).at(1).text, QStringLiteral("d"));
	}

	void csvMaxRows()
	{
		const CsvData d = CsvData::parse(QStringLiteral("1\n2\n3\n4\n"), QLatin1Char(','), 2);
		QCOMPARE(d.rows.size(), 2);
	}

	void csvGuessDelimiter()
	{
		QCOMPARE(CsvData::guessDelimiter(QStringLiteral("a;b;c\n1;2;3\n"), QStringLiteral("csv")), QLatin1Char(';'));
		QCOMPARE(CsvData::guessDelimiter(QStringLiteral("a\tb\n1\t2\n"), QStringLiteral("txt")), QLatin1Char('\t'));
		QCOMPARE(CsvData::guessDelimiter(QStringLiteral("a,b\n"), QStringLiteral("tsv")), QLatin1Char('\t'));
		QCOMPARE(CsvData::guessDelimiter(QStringLiteral("a|b|c\n1|2|3\n"), QStringLiteral("csv")), QLatin1Char('|'));
	}

	void csvQuoted()
	{
		QCOMPARE(CsvData::quoted(QStringLiteral("plain"), QLatin1Char(',')), QStringLiteral("plain"));
		QCOMPARE(CsvData::quoted(QStringLiteral("a,b"), QLatin1Char(',')), QStringLiteral("\"a,b\""));
		QCOMPARE(CsvData::quoted(QStringLiteral("say \"hi\""), QLatin1Char(',')), QStringLiteral("\"say \"\"hi\"\"\""));
		QCOMPARE(CsvData::quoted(QStringLiteral(" padded"), QLatin1Char(',')), QStringLiteral("\" padded\""));
	}

	// ---- JSON ------------------------------------------------------------------------------

	void jsonParsesWithCommentsAndTrailingCommas()
	{
		const QString text = QStringLiteral("{\n  // comment\n  \"a\": [1, 2, ],\n  /* block */ \"b\": {\"c\": \"x\\ny\"},\n}\n");
		JsonNode root;
		QString error;
		int pos = -1;
		QVERIFY2(JsonNode::parse(text, &root, &error, &pos), qPrintable(error));
		QCOMPARE(root.type, JsonNode::Object);
		QCOMPARE(root.children.size(), 2);
		const JsonNode &a = root.children.at(0);
		QCOMPARE(a.key, QStringLiteral("a"));
		QCOMPARE(a.type, JsonNode::Array);
		QCOMPARE(a.children.size(), 2);
		QCOMPARE(a.children.at(1).scalar, QStringLiteral("2"));
		QCOMPARE(a.line, 2);
		const JsonNode &c = root.children.at(1).children.at(0);
		QCOMPARE(c.scalar, QStringLiteral("x\ny"));
		QCOMPARE(text.mid(c.start, c.end - c.start), QStringLiteral("\"x\\ny\""));
	}

	void jsonScalars()
	{
		JsonNode root;
		QString error;
		int pos = -1;
		QVERIFY(JsonNode::parse(QStringLiteral("[true, null, -1.5e3, \"\\u00e9\"]"), &root, &error, &pos));
		QCOMPARE(root.children.at(0).type, JsonNode::Bool);
		QCOMPARE(root.children.at(1).type, JsonNode::Null);
		QCOMPARE(root.children.at(2).type, JsonNode::Number);
		QCOMPARE(root.children.at(2).scalar, QStringLiteral("-1.5e3"));
		QCOMPARE(root.children.at(3).scalar, QStringLiteral("é"));
	}

	void jsonErrors_data()
	{
		QTest::addColumn<QString>("text");
		QTest::newRow("unclosed string") << QStringLiteral("{\"a\": \"x}");
		QTest::newRow("missing colon") << QStringLiteral("{\"a\" 1}");
		QTest::newRow("trailing text") << QStringLiteral("{} x");
		QTest::newRow("bad literal") << QStringLiteral("[tru]");
		QTest::newRow("empty") << QString();
		QTest::newRow("unclosed object") << QStringLiteral("{\"a\": 1");
	}

	void jsonErrors()
	{
		QFETCH(QString, text);
		JsonNode root;
		QString error;
		int pos = -1;
		QVERIFY(!JsonNode::parse(text, &root, &error, &pos));
		QVERIFY(!error.isEmpty());
		QVERIFY(pos >= 0 && pos <= text.size());
	}

	void jsonChildPath()
	{
		JsonNode object;
		object.type = JsonNode::Object;
		JsonNode array;
		array.type = JsonNode::Array;
		JsonNode child;
		child.key = QStringLiteral("name");
		QCOMPARE(JsonNode::childPath(QStringLiteral("$"), object, child), QStringLiteral("$.name"));
		child.key = QStringLiteral("odd key's");
		QCOMPARE(JsonNode::childPath(QStringLiteral("$"), object, child), QStringLiteral("$['odd key\\'s']"));
		child.key = QStringLiteral("3");
		QCOMPARE(JsonNode::childPath(QStringLiteral("$.a"), array, child), QStringLiteral("$.a[3]"));
	}

	void jsonDeepNestingDoesNotCrash()
	{
		// A hostile or broken file must not overflow the stack.
		const QString text = QString(100000, QLatin1Char('[')) + QString(100000, QLatin1Char(']'));
		JsonNode root;
		QString error;
		int pos = -1;
		JsonNode::parse(text, &root, &error, &pos); // either result is fine, as long as it returns
		QVERIFY(true);
	}

	// ---- HTTP ------------------------------------------------------------------------------

	void httpBasicRequest()
	{
		const QString text = QStringLiteral(
			"@host = https://api.example.com\n"
			"@token = abc\n"
			"\n"
			"### List items\n"
			"GET {{host}}/items\n"
			"    ?page=2\n"
			"    &size=10\n"
			"Authorization: Bearer {{token}}\n"
			"\n"
			"###\n"
			"# @name create\n"
			"POST {{host}}/items HTTP/1.1\n"
			"Content-Type: application/json\n"
			"\n"
			"{\"name\": \"{{token}}\"}\n"
			"\n");
		const HttpRequest a = HttpRequest::at(text, 4, QStringLiteral("/tmp/api.http"));
		QVERIFY2(a.error.isEmpty(), qPrintable(a.error));
		QCOMPARE(a.name, QStringLiteral("List items"));
		QCOMPARE(a.method, QStringLiteral("GET"));
		QCOMPARE(a.url, QStringLiteral("https://api.example.com/items?page=2&size=10"));
		QCOMPARE(a.headers.size(), 1);
		QCOMPARE(a.headers.at(0).second, QStringLiteral("Bearer abc"));
		QCOMPARE(a.line, 4);

		const HttpRequest b = HttpRequest::at(text, 13, QStringLiteral("/tmp/api.http"));
		QVERIFY2(b.error.isEmpty(), qPrintable(b.error));
		QCOMPARE(b.name, QStringLiteral("create"));
		QCOMPARE(b.method, QStringLiteral("POST"));
		QCOMPARE(b.body, QByteArray("{\"name\": \"abc\"}"));
	}

	void httpCrlfFile()
	{
		const QString text = QStringLiteral("POST https://x.test/a\r\nX-A: 1\r\n\r\nbody\r\n");
		const HttpRequest r = HttpRequest::at(text, 0, QStringLiteral("/tmp/a.http"));
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QCOMPARE(r.headers.at(0).second, QStringLiteral("1"));
		QCOMPARE(r.body, QByteArray("body"));
	}

	void httpBodyFromFile()
	{
		QTemporaryDir dir;
		QFile f(dir.filePath(QStringLiteral("payload.json")));
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write("{\"x\":1}");
		f.close();
		const HttpRequest r = HttpRequest::at(QStringLiteral("POST https://x.test\n\n< ./payload.json\n"), 0, dir.filePath(QStringLiteral("a.http")));
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QCOMPARE(r.body, QByteArray("{\"x\":1}"));
	}

	void httpErrors()
	{
		QVERIFY(!HttpRequest::at(QStringLiteral("# only a comment\n"), 0, QString()).error.isEmpty());
		QVERIFY(!HttpRequest::at(QStringLiteral("FETCH something\n"), 0, QString()).error.isEmpty());
	}

	void httpBuiltInVariables()
	{
		const HttpRequest r = HttpRequest::at(QStringLiteral("GET https://x.test/{{$uuid}}/{{$randomInt 5 6}}\n"), 0, QString());
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
		QVERIFY(!r.url.contains(QLatin1String("{{")));
		QVERIFY(r.url.endsWith(QLatin1String("/5")));
	}

	void curlRoundTrip()
	{
		HttpRequest r;
		r.method = QStringLiteral("POST");
		r.url = QStringLiteral("https://x.test/a?b=1");
		r.headers << qMakePair(QStringLiteral("Content-Type"), QStringLiteral("application/json"));
		r.body = "{\"it's\": 1}";
		const QString curl = r.toCurl();
		const QString http = HttpRequest::fromCurl(curl);
		const HttpRequest back = HttpRequest::at(http, 0, QString());
		QVERIFY2(back.error.isEmpty(), qPrintable(back.error + QStringLiteral("\n") + http));
		QCOMPARE(back.method, r.method);
		QCOMPARE(back.url, r.url);
		QCOMPARE(back.headers, r.headers);
		// A JSON body is pretty-printed for reading; the value stays the same.
		QCOMPARE(QJsonDocument::fromJson(back.body), QJsonDocument::fromJson(r.body));
	}

	void curlFromBrowserCopy()
	{
		// What browsers' "Copy as cURL" produces: line continuations and --data.
		const QString http = HttpRequest::fromCurl(QStringLiteral("curl 'https://x.test/api' \\\n  -H 'accept: */*' \\\n  --data '{\"a\":1}'"));
		const HttpRequest r = HttpRequest::at(http, 0, QString());
		QVERIFY2(r.error.isEmpty(), qPrintable(r.error + QStringLiteral("\n") + http));
		QCOMPARE(r.method, QStringLiteral("POST"));
		QCOMPARE(r.url, QStringLiteral("https://x.test/api"));
		QCOMPARE(QJsonDocument::fromJson(r.body), QJsonDocument::fromJson("{\"a\":1}"));
	}

	// ---- Git graph -------------------------------------------------------------------------

	static GraphCommit commit(const QString &hash, const QStringList &parents)
	{
		GraphCommit c;
		c.hash = hash;
		c.parents = parents;
		return c;
	}

	void lanesLinearHistory()
	{
		QList<GraphCommit> commits { commit(QStringLiteral("c"), { QStringLiteral("b") }), commit(QStringLiteral("b"), { QStringLiteral("a") }),
			commit(QStringLiteral("a"), {}) };
		layoutLanes(commits);
		for (const GraphCommit &c : commits) {
			QCOMPARE(c.lane, 0);
		}
		QVERIFY(commits.last().after.isEmpty());
	}

	void lanesMerge()
	{
		// m merges f into main; f and b both come from a.
		QList<GraphCommit> commits { commit(QStringLiteral("m"), { QStringLiteral("b"), QStringLiteral("f") }),
			commit(QStringLiteral("f"), { QStringLiteral("a") }), commit(QStringLiteral("b"), { QStringLiteral("a") }),
			commit(QStringLiteral("a"), {}) };
		layoutLanes(commits);
		QCOMPARE(commits.at(0).lane, 0);
		QCOMPARE(commits.at(0).after, (QStringList { QStringLiteral("b"), QStringLiteral("f") }));
		QCOMPARE(commits.at(1).lane, 1); // the merged branch
		QCOMPARE(commits.at(2).lane, 0);
		QCOMPARE(commits.at(3).lane, 0); // both lanes join at a
		QVERIFY(commits.at(3).after.isEmpty());
	}

	void lanesTwoUnrelatedTips()
	{
		QList<GraphCommit> commits { commit(QStringLiteral("x"), { QStringLiteral("a") }), commit(QStringLiteral("y"), { QStringLiteral("a") }),
			commit(QStringLiteral("a"), {}) };
		layoutLanes(commits);
		QCOMPARE(commits.at(0).lane, 0);
		QCOMPARE(commits.at(1).lane, 1);
		QCOMPARE(commits.at(2).lane, 0);
	}
};

QTEST_GUILESS_MAIN(TestDataParsers)
#include "tst_dataparsers.moc"
