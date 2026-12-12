#include "collab/RtcTunnel.h"
#include "collab/Collab.h"
#include <QApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>

class TestRtc : public QObject
{
	Q_OBJECT
private slots:
	void invalidTokens()
	{
		RtcTunnel guest;
		QSignalSpy errors(&guest, &RtcTunnel::failed);
		guest.answer(QStringLiteral("not an invitation"));
		QCOMPARE(errors.size(), 1);
	}
	void cancelWhileStarting()
	{
		RtcTunnel tunnel;
		QSignalSpy stopped(&tunnel, &RtcTunnel::closed);
		QSignalSpy errors(&tunnel, &RtcTunnel::failed);
		tunnel.offer(1, "cancelled");
		tunnel.close();
		QTest::qWait(100);
		QCOMPARE(stopped.size(), 1);
		QCOMPARE(errors.size(), 0);
	}
	void editOverEncryptedChannel()
	{
		QTemporaryDir folder;
		CollabSession host, guest;
		QString error;
		QVERIFY2(host.host(folder.path(), 0, "Host", &error, true), qPrintable(error));
		QTextDocument source, copy;
		source.documentLayout(); copy.documentLayout();
		source.setPlainText(QStringLiteral("hello 한글 🌏\n"));
		host.share("test.txt", &source);
		RtcTunnel offer, answer;
		QStringList failures;
		connect(&offer, &RtcTunnel::failed, this, [&](const QString &e) { failures << e; });
		connect(&answer, &RtcTunnel::failed, this, [&](const QString &e) { failures << e; });
		connect(&offer, &RtcTunnel::description, &answer, [&](const QString &token) { answer.answer(token); });
		connect(&answer, &RtcTunnel::description, &offer, &RtcTunnel::acceptAnswer);
		connect(&answer, &RtcTunnel::ready, &guest, [&](quint16 port) { guest.join("127.0.0.1", port, answer.code(), "Guest"); });
		connect(&host, &CollabSession::joinRequested, &host, [&](const QString &id, const QString &, const QString &) { host.admit(id, true); });
		connect(&guest, &CollabSession::joined, &guest, [&](const QStringList &) { guest.requestFile("test.txt"); });
		connect(&guest, &CollabSession::fileArrived, &guest, [&](const QString &path, const QString &text) { copy.setPlainText(text); guest.attach(path, &copy); });
		offer.offer(host.port(), host.code());
		QTRY_VERIFY_WITH_TIMEOUT(!copy.toPlainText().isEmpty() || !failures.isEmpty(), 45000);
		QVERIFY2(failures.isEmpty(), qPrintable(failures.join('\n')));
		QCOMPARE(copy.toPlainText(), source.toPlainText());
		QTextCursor a(&source), b(&copy);
		a.insertText(QStringLiteral("host "));
		b.movePosition(QTextCursor::End); b.insertText(QStringLiteral(" guest"));
		QTRY_COMPARE_WITH_TIMEOUT(copy.toPlainText(), source.toPlainText(), 10000);
		// Larger than one data-channel frame; bytes and UTF-8 must survive fragmentation.
		a.movePosition(QTextCursor::End); a.insertText(QStringLiteral("가나다🌏").repeated(12000));
		QTRY_COMPARE_WITH_TIMEOUT(copy.toPlainText(), source.toPlainText(), 15000);
		QSignalSpy closed(&answer, &RtcTunnel::closed);
		offer.close();
		QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, 10000);
	}
};
QTEST_MAIN(TestRtc)
#include "tst_rtc.moc"
