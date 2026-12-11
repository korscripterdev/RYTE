#include "core/Diff.h"
#include "core/Hangul.h"
#include "core/TextCodec.h"
#include "editor/CssColor.h"
#include "editor/Emmet.h"
#include "editor/Fuzzy.h"
#include "editor/JsonToCode.h"
#include "editor/ListNumbering.h"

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

	void diffRevertHunk()
	{
		// Each case has one hunk; reverting it must give the left text back.
		const QList<QPair<QString, QString>> cases {
			{ "a\nb\nc", "a\nX\nY\nc" },	// replaced
			{ "a\nc", "a\nb\nc" },			// added in the middle
			{ "a\nb", "a\nb\nc\nd" },		// added at the end
			{ "", "x\ny" },					// whole file added
			{ "a\nb\nc", "a\nc" },			// removed in the middle
			{ "a\nb\nc", "a" },				// removed at the end
			{ "x\ny", "" },					// whole file removed
		};
		for (const auto &[left, right] : cases) {
			const auto hunks = Diff::lines(left.split('\n'), right.split('\n'));
			QCOMPARE(hunks.size(), 1);
			const Diff::Edit e = Diff::revert(left, right, hunks.first());
			QCOMPARE(QString(right).replace(e.from, e.to - e.from, e.text), left);
		}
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

	// ---- Numbered items --------------------------------------------------------------------

	static QString renum(const QString &text, ListNumbering::Mode mode = ListNumbering::Mode::Prose, bool fromOne = true)
	{
		return ListNumbering::renumber(text.split(QLatin1Char('\n')), mode, fromOne).lines.join(QLatin1Char('\n'));
	}

	void numberingAfterDelete()
	{
		QCOMPARE(renum(QStringLiteral("1. a\n3. b\n4. c")), QStringLiteral("1. a\n2. b\n3. c"));
		// A list that starts at 123 with nothing before it.
		QCOMPARE(renum(QStringLiteral("123. x\n124. y\n125. z")), QStringLiteral("1. x\n2. y\n3. z"));
		QCOMPARE(renum(QStringLiteral("5. x\n7. y"), ListNumbering::Mode::Prose, false), QStringLiteral("5. x\n6. y"));
		// Nested lists count on their own; the outer list goes on after them.
		QCOMPARE(renum(QStringLiteral("1. a\n   1. x\n   3. y\n4. b")), QStringLiteral("1. a\n   1. x\n   2. y\n2. b"));
		// Text under an item, and one blank line, keep the list together; two blank lines end it.
		QCOMPARE(renum(QStringLiteral("1. a\n   more\n\n3. b\n\n\n7. c\n9. d")), QStringLiteral("1. a\n   more\n\n2. b\n\n\n1. c\n2. d"));
		// Quotes and 1) markers.
		QCOMPARE(renum(QStringLiteral("> 2) a\n> 5) b")), QStringLiteral("> 1) a\n> 2) b"));
	}

	void numberingLeavesOtherTextAlone()
	{
		// Dates, decimals, a lone item, headings and fenced code are not lists.
		const QString text = QStringLiteral("2024. 3. 15. meeting\n3.14 is pi\n\n7. only one\n\n## 3. Heading\n## 5. Next\n```\n4. code\n9. code\n```");
		QCOMPARE(renum(text), text);
		// A word with a dot is not a marker.
		QCOMPARE(renum(QStringLiteral("ab. x\ncd. y")), QStringLiteral("ab. x\ncd. y"));
	}

	void numberingInCode()
	{
		const QString code = QStringLiteral("# 1. first\n# 3. second\nx = 1\nprint(\"1. apple\")\nprint(\"5. banana\")\ny = 3. + 2\nz = (2) + (4)");
		QCOMPARE(renum(code, ListNumbering::Mode::Code),
			QStringLiteral("# 1. first\n# 2. second\nx = 1\nprint(\"1. apple\")\nprint(\"2. banana\")\ny = 3. + 2\nz = (2) + (4)"));
		QCOMPARE(renum(QStringLiteral("// 2) a\n// 9) b"), ListNumbering::Mode::Code), QStringLiteral("// 1) a\n// 2) b"));
		QCOMPARE(ListNumbering::modeFor(QStringLiteral("markdown")), ListNumbering::Mode::Prose);
		QCOMPARE(ListNumbering::modeFor(QStringLiteral("python")), ListNumbering::Mode::Code);
	}

	void numberingKinds()
	{
		QCOMPARE(renum(QStringLiteral("a) x\nc) y\nf) z")), QStringLiteral("a) x\nb) y\nc) z"));
		QCOMPARE(renum(QStringLiteral("i. x\niii. y\niv. z")), QStringLiteral("i. x\nii. y\niii. z"));
		QCOMPARE(renum(QStringLiteral("h. x\ni. y\nk. z")), QStringLiteral("a. x\nb. y\nc. z")); // letters, not Roman
		QCOMPARE(renum(QStringLiteral("(A) x\n(C) y")), QStringLiteral("(A) x\n(B) y"));
		QCOMPARE(renum(QStringLiteral("가. x\n다. y\n마. z")), QStringLiteral("가. x\n나. y\n다. z"));
		QCOMPARE(renum(QStringLiteral("① x\n③ y\n④ z")), QStringLiteral("① x\n② y\n③ z"));
		QCOMPARE(renum(QStringLiteral("1번 x\n3번 y")), QStringLiteral("1번 x\n2번 y"));
	}

	void numberingStyleReverseCheck()
	{
		const QStringList lines = QStringLiteral("1. a\n2. b\n3. c").split(QLatin1Char('\n'));
		QCOMPARE(ListNumbering::restyle(lines, ListNumbering::Mode::Prose, { ListNumbering::Kind::Decimal, ListNumbering::Punct::BothParens }).lines.join(QLatin1Char('\n')),
			QStringLiteral("(1) a\n(2) b\n(3) c"));
		QCOMPARE(ListNumbering::restyle(lines, ListNumbering::Mode::Prose, { ListNumbering::Kind::Korean, ListNumbering::Punct::Dot }).lines.join(QLatin1Char('\n')),
			QStringLiteral("가. a\n나. b\n다. c"));
		QCOMPARE(ListNumbering::restyle(lines, ListNumbering::Mode::Prose, { ListNumbering::Kind::UpperRoman, ListNumbering::Punct::Paren }).lines.join(QLatin1Char('\n')),
			QStringLiteral("I) a\nII) b\nIII) c"));
		QCOMPARE(ListNumbering::reverse(QStringLiteral("1. a\n   under a\n2. b\n3. c").split(QLatin1Char('\n')), ListNumbering::Mode::Prose).lines.join(QLatin1Char('\n')),
			QStringLiteral("1. c\n2. b\n3. a\n   under a"));
		const QList<ListNumbering::Problem> problems = ListNumbering::check(QStringLiteral("3. a\n4. b\n4. c\n9. d").split(QLatin1Char('\n')), ListNumbering::Mode::Prose);
		QCOMPARE(problems.size(), 3); // starts at 3; the second 4; 9 where 6 belongs
		QVERIFY(problems.at(0).start);
		QCOMPARE(problems.at(1).line, 2);
		QCOMPARE(problems.at(1).expected, QStringLiteral("5."));
		QCOMPARE(problems.at(2).found, QStringLiteral("9."));
		QCOMPARE(ListNumbering::marker(28, { ListNumbering::Kind::LowerAlpha, ListNumbering::Punct::Dot }), QStringLiteral("ab."));
		QCOMPARE(ListNumbering::marker(24, { ListNumbering::Kind::Circled, ListNumbering::Punct::None }), QStringLiteral("㉔"));
	}
};

QTEST_GUILESS_MAIN(TestText)
#include "tst_text.moc"
