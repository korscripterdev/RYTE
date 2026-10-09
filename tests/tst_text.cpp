#include "core/Diff.h"
#include "core/Hangul.h"
#include "core/TextCodec.h"
#include "editor/CssColor.h"
#include "editor/Emmet.h"
#include "editor/Fuzzy.h"
#include "editor/JsonToCode.h"

#include <QColor>
#include <QTest>

class TestText : public QObject
{
	Q_OBJECT

private slots:
	// ---- Diff ------------------------------------------------------------------------------

	void diffIdentical()
	{
		const QStringList a { QStringLiteral("x"), QStringLiteral("y") };
		QVERIFY(Diff::lines(a, a).isEmpty());
	}

	void diffReplaceInsertDelete()
	{
		const QStringList left { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d") };
		const QStringList right { QStringLiteral("a"), QStringLiteral("B"), QStringLiteral("c"), QStringLiteral("d"), QStringLiteral("e") };
		const QList<Diff::Hunk> hunks = Diff::lines(left, right);
		QCOMPARE(hunks.size(), 2);
		QCOMPARE(hunks.at(0).leftStart, 1);
		QCOMPARE(hunks.at(0).leftCount, 1);
		QCOMPARE(hunks.at(0).rightCount, 1);
		QCOMPARE(hunks.at(1).leftCount, 0); // pure insert
		QCOMPARE(hunks.at(1).rightStart, 4);
		QCOMPARE(Diff::mapLine(hunks, 3, true), 3);
	}

	void diffIgnoreWhitespace()
	{
		const QStringList left { QStringLiteral("  a"), QStringLiteral("b ") };
		const QStringList right { QStringLiteral("a"), QStringLiteral("b") };
		QVERIFY(!Diff::lines(left, right).isEmpty());
		QVERIFY(Diff::lines(left, right, true).isEmpty());
	}

	void diffChangedSpan()
	{
		int start = 0, leftEnd = 0, rightEnd = 0;
		Diff::changedSpan(QStringLiteral("hello world!"), QStringLiteral("hello there!"), &start, &leftEnd, &rightEnd);
		QCOMPARE(start, 6);
		QCOMPARE(leftEnd, 11);
		QCOMPARE(rightEnd, 11);
	}

	// ---- Hangul ----------------------------------------------------------------------------

	void hangulChoseong()
	{
		QVERIFY(Hangul::hasChoseong(QStringLiteral("ㅍㅇ")));
		QVERIFY(Hangul::matches(QChar(u'ㅍ'), QChar(u'파')));
		QVERIFY(!Hangul::matches(QChar(u'ㅍ'), QChar(u'가')));
		QVERIFY(Hangul::contains(QStringLiteral("파일열기"), QStringLiteral("ㅍㅇㅇㄱ")));
		QVERIFY(Hangul::contains(QStringLiteral("새 파일"), QStringLiteral("ㅍ일")));
	}

	void hangulKeyboard()
	{
		QCOMPARE(Hangul::fromQwerty(QStringLiteral("dkssud")), QStringLiteral("안녕"));
		QCOMPARE(Hangul::fromQwerty(QStringLiteral("gksrmf")), QStringLiteral("한글"));
		QCOMPARE(Hangul::toQwerty(QStringLiteral("ㅗ디ㅣㅐ")), QStringLiteral("hello"));
		QVERIFY(Hangul::looksLikeQwertyKorean(QStringLiteral("dkssud")));
		QVERIFY(!Hangul::looksLikeQwertyKorean(QStringLiteral("hello world")));
	}

	void hangulParticles()
	{
		QCOMPARE(Hangul::particleLength(QStringLiteral("파일을")), 1);
		QCOMPARE(Hangul::particleLength(QStringLiteral("폴더에서")), 2);
		QCOMPARE(Hangul::particleLength(QStringLiteral("을")), 0); // keeps a syllable
		QCOMPARE(Hangul::particleLength(QStringLiteral("file")), 0);
	}

	void hangulRomanize()
	{
		QCOMPARE(Hangul::romanize(QStringLiteral("한국어")), QStringLiteral("hangugeo"));
		QCOMPARE(Hangul::romanize(QStringLiteral("서울")), QStringLiteral("seoul"));
	}

	void hangulNaturalCompare()
	{
		QVERIFY(Hangul::naturalCompare(QStringLiteral("file2"), QStringLiteral("file10")) < 0);
		QVERIFY(Hangul::naturalCompare(QStringLiteral("가방"), QStringLiteral("나무")) < 0);
		QVERIFY(Hangul::naturalCompare(QStringLiteral("B"), QStringLiteral("a")) > 0);
		QCOMPARE(Hangul::naturalCompare(QStringLiteral("x"), QStringLiteral("x")), 0);
	}

	// ---- Fuzzy -----------------------------------------------------------------------------

	void fuzzyMatches()
	{
		const Fuzzy::Match m = Fuzzy::match(QStringLiteral("gs"), QStringLiteral("getString"));
		QVERIFY(m.ok);
		QCOMPARE(m.positions, (QList<int> { 0, 3 }));
		QVERIFY(!Fuzzy::match(QStringLiteral("xyz"), QStringLiteral("getString")).ok);
		QVERIFY(!Fuzzy::match(QStringLiteral("rtg"), QStringLiteral("getString")).ok); // order matters
	}

	void fuzzyRanksBoundariesHigher()
	{
		const int hump = Fuzzy::match(QStringLiteral("fb"), QStringLiteral("fooBar")).score;
		const int inside = Fuzzy::match(QStringLiteral("fb"), QStringLiteral("fabric")).score;
		QVERIFY2(hump > inside, qPrintable(QStringLiteral("%1 vs %2").arg(hump).arg(inside)));
		const int prefix = Fuzzy::match(QStringLiteral("get"), QStringLiteral("getValue")).score;
		const int later = Fuzzy::match(QStringLiteral("get"), QStringLiteral("budgetValue"), true).score;
		QVERIFY(prefix > later);
	}

	// ---- Emmet -----------------------------------------------------------------------------

	void emmetHtml()
	{
		const Emmet::Expansion e = Emmet::expandHtml(QStringLiteral("ul>li.item$*2"), QStringLiteral("  "), QString());
		QVERIFY(e.ok);
		QVERIFY2(e.text.contains(QLatin1String("<li class=\"item1\"></li>")), qPrintable(e.text));
		QVERIFY(e.text.contains(QLatin1String("<li class=\"item2\"></li>")));
		QVERIFY(e.text.startsWith(QLatin1String("<ul>")));
		QVERIFY(e.cursor >= 0 && e.cursor <= e.text.size());
	}

	void emmetHtmlIdTextAttributes()
	{
		const Emmet::Expansion e = Emmet::expandHtml(QStringLiteral("div#main>a[href=#]{Go}"), QStringLiteral("\t"), QString());
		QVERIFY(e.ok);
		QVERIFY2(e.text.contains(QLatin1String("<div id=\"main\">")), qPrintable(e.text));
		QVERIFY(e.text.contains(QLatin1String("<a href=\"#\">Go</a>")));
	}

	void emmetCss()
	{
		QCOMPARE(Emmet::expandCss(QStringLiteral("m10")).text, QStringLiteral("margin: 10px;"));
		QCOMPARE(Emmet::expandCss(QStringLiteral("p10-20")).text, QStringLiteral("padding: 10px 20px;"));
		QCOMPARE(Emmet::expandCss(QStringLiteral("d:f")).text, QStringLiteral("display: flex;"));
	}

	void emmetAbbreviationBefore()
	{
		QCOMPARE(Emmet::abbreviationBefore(QStringLiteral("    div.box"), false), QStringLiteral("div.box"));
		QCOMPARE(Emmet::abbreviationBefore(QStringLiteral("  m10"), true), QStringLiteral("m10"));
	}

	// ---- CSS colors ------------------------------------------------------------------------

	void cssColorParse()
	{
		QCOMPARE(CssColor::parse(QStringLiteral("#ff0000")), QColor(255, 0, 0));
		QCOMPARE(CssColor::parse(QStringLiteral("#0f0")), QColor(0, 255, 0));
		QCOMPARE(CssColor::parse(QStringLiteral("#00000080")).alpha(), 0x80); // alpha last
		QCOMPARE(CssColor::parse(QStringLiteral("rgb(1, 2, 3)")), QColor(1, 2, 3));
		QCOMPARE(CssColor::parse(QStringLiteral("hsl(0, 100%, 50%)")).rgba(), QColor(255, 0, 0).rgba());
		QVERIFY(!CssColor::parse(QStringLiteral("#12")).isValid());
	}

	void cssColorFormatKeepsNotation()
	{
		QVERIFY(CssColor::format(QColor(1, 2, 3), QStringLiteral("#ffffff")).startsWith(QLatin1Char('#')));
		QVERIFY(CssColor::format(QColor(1, 2, 3), QStringLiteral("rgb(0, 0, 0)")).startsWith(QLatin1String("rgb(")));
		QVERIFY(CssColor::format(QColor(1, 2, 3), QStringLiteral("hsl(0, 0%, 0%)")).startsWith(QLatin1String("hsl(")));
		const QString hex = CssColor::format(QColor(18, 52, 86), QStringLiteral("#000000"));
		QCOMPARE(CssColor::parse(hex), QColor(18, 52, 86));
	}

	// ---- Encodings -------------------------------------------------------------------------

	void codecDetect()
	{
		QCOMPARE(TextCodec::detect(QByteArray("\xEF\xBB\xBFhi"), false), QStringLiteral("utf8bom"));
		QCOMPARE(TextCodec::detect(QStringLiteral("한글 UTF-8").toUtf8(), true), QStringLiteral("utf8"));
	}

	void codecKoreanRoundTrip()
	{
		const QString text = QStringLiteral("안녕하세요, 한국어 문서입니다. 파일을 열고 저장합니다.");
		const QByteArray cp949 = TextCodec::encode(text, QStringLiteral("cp949"));
		QVERIFY(!cp949.isEmpty());
		QVERIFY(cp949 != text.toUtf8());
		QCOMPARE(TextCodec::decode(cp949, QStringLiteral("cp949")), text);
		QCOMPARE(TextCodec::detect(cp949, true), QStringLiteral("cp949"));
	}

	void codecUtf16()
	{
		const QString text = QStringLiteral("abc 가");
		const QByteArray bytes = TextCodec::encode(text, QStringLiteral("utf16le"));
		QCOMPARE(TextCodec::detect(bytes, false), QStringLiteral("utf16le"));
		QCOMPARE(TextCodec::decode(bytes, QStringLiteral("utf16le")), text);
	}

	void codecCanEncode()
	{
		QVERIFY(TextCodec::canEncode(QStringLiteral("한글"), QStringLiteral("cp949")));
		QVERIFY(!TextCodec::canEncode(QStringLiteral("한글"), QStringLiteral("windows1252")));
	}

	// ---- JSON to code ----------------------------------------------------------------------

	void jsonToTypeScript()
	{
		const QString json = QStringLiteral("{\"id\": 1, \"name\": \"x\", \"tags\": [\"a\"], \"owner\": {\"admin\": true}}");
		QVERIFY(JsonToCode::looksLikeJson(json));
		const QString ts = JsonToCode::convert(json, QStringLiteral("typescript"));
		QVERIFY2(ts.contains(QLatin1String("interface Root")), qPrintable(ts));
		QVERIFY(ts.contains(QLatin1String("id: number")));
		QVERIFY(ts.contains(QLatin1String("tags: string[]")));
		QVERIFY(ts.contains(QLatin1String("interface Owner")));
	}

	void jsonToCodeRejectsNonJson()
	{
		QVERIFY(!JsonToCode::looksLikeJson(QStringLiteral("hello")));
		QVERIFY(JsonToCode::convert(QStringLiteral("[1, 2"), QStringLiteral("python")).isEmpty());
		QVERIFY(!JsonToCode::supports(QStringLiteral("plaintext")));
	}
};

QTEST_GUILESS_MAIN(TestText)
#include "tst_text.moc"
