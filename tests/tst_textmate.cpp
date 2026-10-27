#include "editor/TextMate.h"

#include <QJsonDocument>
#include <QTest>

QByteArray toyGrammar();
QByteArray outerGrammar();
QByteArray badGrammar();

namespace {

QString scopeAt(const QList<TextMate::Token> &tokens, int column)
{
	QString innermost;
	for (const TextMate::Token &t : tokens) { // later tokens are more specific
		if (column >= t.start && column < t.start + t.length) {
			innermost = t.scopes.last();
		}
	}
	return innermost;
}

} // namespace

class TestTextMate : public QObject
{
	Q_OBJECT

private:
	std::shared_ptr<const TextMate::Grammar> m_toy;

private slots:
	void initTestCase()
	{
		QString error;
		const QString scope = TextMate::Registry::instance().add(QJsonDocument::fromJson(toyGrammar()).object(), &error);
		QVERIFY2(scope == QLatin1String("source.toy"), qPrintable(error));
		m_toy = TextMate::Registry::instance().grammar(scope);
		QVERIFY(m_toy);
	}

	void singleLine()
	{
		TextMate::Stack stack;
		const QString line = QStringLiteral("if x 42 \"a\\nb\" // done");
		const QList<TextMate::Token> t = m_toy->tokenizeLine(line, stack);
		QCOMPARE(scopeAt(t, 0), QStringLiteral("keyword.control.toy"));
		QCOMPARE(scopeAt(t, 3), QStringLiteral("source.toy"));
		QCOMPARE(scopeAt(t, 5), QStringLiteral("constant.numeric.toy"));
		QCOMPARE(scopeAt(t, 8), QStringLiteral("string.quoted.double.toy"));
		QCOMPARE(scopeAt(t, 10), QStringLiteral("constant.character.escape.toy"));
		QCOMPARE(scopeAt(t, line.size() - 1), QStringLiteral("comment.line.toy"));
		QVERIFY(stack.isEmpty());
		for (const TextMate::Token &tok : t) {
			QVERIFY(tok.start + tok.length <= line.size()); // the added line break is not reported
		}
	}

	void captures()
	{
		TextMate::Stack stack;
		const QList<TextMate::Token> t = m_toy->tokenizeLine(QStringLiteral("fn main"), stack);
		QCOMPARE(scopeAt(t, 0), QStringLiteral("storage.type.toy"));
		QCOMPARE(scopeAt(t, 4), QStringLiteral("entity.name.function.toy"));
	}

	void hexWithOnigurumaH()
	{
		TextMate::Stack stack;
		QCOMPARE(scopeAt(m_toy->tokenizeLine(QStringLiteral("0xFF"), stack), 2), QStringLiteral("constant.numeric.toy"));
		QCOMPARE(TextMate::translatePattern(QStringLiteral("[\\h_]+\\h")), QStringLiteral("[0-9A-Fa-f_]+[0-9A-Fa-f]"));
	}

	void stateCarriesAcrossLines()
	{
		TextMate::Stack stack;
		m_toy->tokenizeLine(QStringLiteral("x /* start"), stack);
		QCOMPARE(stack.size(), 1);
		const QList<TextMate::Token> middle = m_toy->tokenizeLine(QStringLiteral("if 42"), stack);
		QCOMPARE(scopeAt(middle, 0), QStringLiteral("comment.block.toy")); // not a keyword inside the comment
		const QList<TextMate::Token> last = m_toy->tokenizeLine(QStringLiteral("end */ if"), stack);
		QVERIFY(stack.isEmpty());
		QCOMPARE(scopeAt(last, 7), QStringLiteral("keyword.control.toy"));
	}

	void backReferenceInEnd()
	{
		TextMate::Stack stack;
		m_toy->tokenizeLine(QStringLiteral("x = <<EOT"), stack);
		QCOMPARE(stack.size(), 1);
		QCOMPARE(scopeAt(m_toy->tokenizeLine(QStringLiteral("if 1"), stack), 0), QStringLiteral("meta.embedded.toy"));
		m_toy->tokenizeLine(QStringLiteral("EOTX"), stack);
		QCOMPARE(stack.size(), 1); // only a line that is exactly EOT ends it
		m_toy->tokenizeLine(QStringLiteral("EOT"), stack);
		QVERIFY(stack.isEmpty());
	}

	void stackKeys()
	{
		TextMate::Stack a;
		TextMate::Stack b;
		m_toy->tokenizeLine(QStringLiteral("/* a"), a);
		m_toy->tokenizeLine(QStringLiteral("/* b"), b);
		QCOMPARE(TextMate::stackKey(a), TextMate::stackKey(b));
		QVERIFY(TextMate::stackKey(a) != TextMate::stackKey(TextMate::Stack()));
	}

	void cyclesAndEmptyMatchesTerminate()
	{
		TextMate::Stack stack;
		const QString line = QStringLiteral("never never ") + QString(5000, QLatin1Char('z'));
		const QList<TextMate::Token> t = m_toy->tokenizeLine(line, stack);
		QVERIFY(!t.isEmpty()); // returns despite the include loop and the empty lookahead match
	}

	void plist()
	{
		const QByteArray xml = "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict>"
							   "<key>scopeName</key><string>source.pl</string>"
							   "<key>patterns</key><array><dict><key>match</key><string>\\bdo\\b</string><key>name</key><string>keyword.pl</string></dict></array>"
							   "<key>fileTypes</key><array><string>pl</string></array><key>hidden</key><true/>"
							   "</dict></plist>";
		QString error;
		const QJsonObject json = TextMate::plistToJson(xml, &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QCOMPARE(json.value(QStringLiteral("scopeName")).toString(), QStringLiteral("source.pl"));
		QCOMPARE(json.value(QStringLiteral("hidden")).toBool(), true);
		const QString scope = TextMate::Registry::instance().add(json);
		TextMate::Stack stack;
		QCOMPARE(scopeAt(TextMate::Registry::instance().grammar(scope)->tokenizeLine(QStringLiteral("do it"), stack), 0), QStringLiteral("keyword.pl"));
	}

	void crossGrammarInclude()
	{
		const QJsonObject outer = QJsonDocument::fromJson(outerGrammar()).object();
		TextMate::Registry::instance().add(outer);
		TextMate::Stack stack;
		const QList<TextMate::Token> t = TextMate::Registry::instance().grammar(QStringLiteral("source.outer"))->tokenizeLine(QStringLiteral("{ if }"), stack);
		QCOMPARE(scopeAt(t, 2), QStringLiteral("keyword.control.toy"));
	}

	void badPatternIsLeftOut()
	{
		const QJsonObject g = QJsonDocument::fromJson(badGrammar()).object();
		TextMate::Registry::instance().add(g);
		TextMate::Stack stack;
		QCOMPARE(scopeAt(TextMate::Registry::instance().grammar(QStringLiteral("source.bad"))->tokenizeLine(QStringLiteral("ok"), stack), 0), QStringLiteral("keyword.bad"));
	}
};

QTEST_GUILESS_MAIN(TestTextMate)
#include "tst_textmate.moc"
