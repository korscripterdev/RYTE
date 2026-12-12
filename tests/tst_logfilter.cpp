// The filtered log view: show / hide words and errors-and-warnings only.
#include "logview/LogFilter.h"

#include <QTest>

class TestLogFilter : public QObject
{
	Q_OBJECT

private slots:
	void filter()
	{
		const QStringList lines { QStringLiteral("INFO start"), QStringLiteral("ERROR db timeout"), QStringLiteral("WARN slow query"),
			QStringLiteral("info healthcheck ok"), QStringLiteral("Traceback (most recent call last):"), QStringLiteral("user erroneous? no") };
		QCOMPARE(LogFilter::filter(lines, QString(), QString(), false).size(), 6);
		QCOMPARE(LogFilter::filter(lines, QString(), QString(), true), (QList<int> { 1, 2, 4 })); // "erroneous" is not an error
		QCOMPARE(LogFilter::filter(lines, QStringLiteral("db, slow"), QString(), false), (QList<int> { 1, 2 }));
		QCOMPARE(LogFilter::filter(lines, QString(), QStringLiteral("healthcheck,INFO"), false), (QList<int> { 1, 2, 4, 5 }));
		QCOMPARE(LogFilter::filter(lines, QStringLiteral("query"), QStringLiteral("slow"), false), QList<int> {});
		QCOMPARE(LogFilter::level(QStringLiteral("2026 [W] deprecated api")), LogFilter::Level::Warning);
		QCOMPARE(LogFilter::terms(QStringLiteral(" a, ,b ")), (QStringList { QStringLiteral("a"), QStringLiteral("b") }));
	}
};

QTEST_GUILESS_MAIN(TestLogFilter)
#include "tst_logfilter.moc"
