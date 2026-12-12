#include "collab/Collab.h"
#include "collab/TextOperation.h"

#include <QSignalSpy>
#include <QTextCursor>
#include <QTextDocument>

#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

namespace {

TextOperation randomOp(const QString &text, QRandomGenerator &rng)
{
	TextOperation op;
	int left = int(text.size());
	while (left > 0) {
		const int n = 1 + int(rng.bounded(qMax(1, qMin(left, 6))));
		switch (rng.bounded(4)) {
		case 0:
			op.insert(QString(QChar(u'a' + rng.bounded(26))).repeated(1 + rng.bounded(3)));
			break;
		case 1:
			op.remove(n);
			left -= n;
			break;
		default:
			op.retain(n);
			left -= n;
		}
	}
	if (rng.bounded(3) == 0) {
		op.insert(QStringLiteral("\n€"));
	}
	return op;
}

struct Message {
	int revision;
	TextOperation op;
};

} // namespace

class TestCollab : public QObject
{
	Q_OBJECT

private slots:
	void leaveAndRehost()
	{
		QTemporaryDir root;
		CollabSession host, guest;
		QString error;
		QVERIFY2(host.host(root.path(), 0, "Host", &error, true), qPrintable(error));
		auto *oldDocument = new QTextDocument;
		oldDocument->setPlainText("old session");
		host.share("file.cpp", oldDocument);
		host.setCursor("file.cpp", 2, 2);
		host.leave();
		QVERIFY(!host.isActive());
		QVERIFY(host.code().isEmpty());
		QVERIFY(host.peers().isEmpty());
		QVERIFY2(host.host(root.path(), 0, "Host", &error, true), qPrintable(error));
		QTextDocument current;
		current.setPlainText("new session");
		host.share("file.cpp", &current);
		delete oldDocument; // closing an old copy must not remove the newly shared file
		connect(&host, &CollabSession::joinRequested, &host, [&host](const QString &id) { host.admit(id, true); });
		QSignalSpy joined(&guest, &CollabSession::joined), arrived(&guest, &CollabSession::fileArrived);
		guest.join("127.0.0.1", host.port(), host.code(), "Guest");
		QVERIFY(joined.wait(5000));
		QCOMPARE(joined[0][0].toStringList(), QStringList{"file.cpp"});
		guest.requestFile("file.cpp");
		QTRY_COMPARE(arrived.size(), 1);
		QCOMPARE(arrived[0][1].toString(), QStringLiteral("new session"));
		guest.leave();
		QVERIFY(!guest.isActive());
		QTRY_VERIFY(host.peers().isEmpty());
	}
	void sharedViewsRequireAdmission()
	{
		QTemporaryDir root;CollabSession host,guest;QString error;
		QVERIFY2(host.host(root.path(),0,"Host",&error,true),qPrintable(error));
		QSignalSpy requests(&host,&CollabSession::joinRequested),joined(&guest,&CollabSession::joined),frames(&guest,&CollabSession::viewFrame),controls(&host,&CollabSession::viewControl);
		guest.join("127.0.0.1",host.port(),host.code(),"Guest");QTRY_COMPARE(requests.size(),1);
		host.publishView({{"image","example"}});QTest::qWait(20);QCOMPARE(frames.size(),0);
		host.admit(requests[0][0].toString(),true);QTRY_COMPARE(joined.size(),1);
		host.publishView({{"image","example"},{"controller",guest.myId()}});QTRY_COMPARE(frames.size(),1);
		guest.requestViewControl({{"action","request"}});QTRY_COMPARE(controls.size(),1);
		guest.requestViewControl({{"action","request"}});QTest::qWait(20);QCOMPARE(controls.size(),1);
		host.publishView({{"image",QString(1024*1024+1,QLatin1Char('x'))}});QTest::qWait(20);QCOMPARE(frames.size(),1);
	}
	void applyComposeJson()
	{
		TextOperation op;
		op.retain(2).insert("XY").remove(1).retain(2);
		QCOMPARE(*op.apply("abcde"), QStringLiteral("abXYde"));
		QVERIFY(!op.apply("abcd")); // wrong length
		QCOMPARE(op.toJson(), QJsonArray({ 2, "XY", -1, 2 }));
		QCOMPARE(*TextOperation::fromJson(op.toJson()), op);
		QVERIFY(!TextOperation::fromJson(QJsonArray({ 1.5 })));
		TextOperation b;
		b.retain(1).remove(3).retain(2);
		const auto ab = TextOperation::compose(op, b);
		QVERIFY(ab);
		QCOMPARE(*ab->apply("abcde"), QStringLiteral("ade"));
		QCOMPARE(op.transformIndex(1), 1);
		QCOMPARE(op.transformIndex(2), 4); // text inserted at the cursor pushes it on
		QCOMPARE(op.transformIndex(5), 6);
	}

	void transformConverges()
	{
		QRandomGenerator rng(42);
		for (int i = 0; i < 2000; ++i) {
			const QString s = QStringLiteral("hello world, shared text").left(int(rng.bounded(25)));
			const TextOperation a = randomOp(s, rng);
			const TextOperation b = randomOp(s, rng);
			const auto t = TextOperation::transform(a, b);
			QVERIFY(t);
			const QString viaA = *t->second.apply(*a.apply(s));
			const QString viaB = *t->first.apply(*b.apply(s));
			QCOMPARE(viaA, viaB);
			const auto c = TextOperation::compose(a, t->second);
			QVERIFY(c);
			QCOMPARE(*c->apply(s), viaA);
		}
	}

	// A server and three clients editing at random, with messages delivered late and in
	// interleaved order: every copy must end with the same text.
	void sessionConverges()
	{
		for (quint32 seed = 1; seed <= 60; ++seed) {
			QRandomGenerator rng(seed);
			QString server = QStringLiteral("shared document\nline two\n");
			QList<TextOperation> history;
			const int clients = 3;
			QList<QString> text(clients, server);
			QList<OtClient> state(clients, OtClient(0));
			QList<QList<Message>> toServer(clients);
			QList<QList<std::pair<int, TextOperation>>> toClient(clients); // (author, op); author == me: an ack
			for (int step = 0; step < 300; ++step) {
				const int c = int(rng.bounded(clients));
				switch (rng.bounded(3)) {
				case 0: { // c edits
					const TextOperation op = randomOp(text[c], rng);
					text[c] = *op.apply(text[c]);
					if (auto send = state[c].local(op)) {
						toServer[c].append({ state[c].revision(), *send });
					}
					break;
				}
				case 1: // the server takes c's oldest message
					if (!toServer[c].isEmpty()) {
						Message m = toServer[c].takeFirst();
						TextOperation op = m.op;
						for (int r = m.revision; r < history.size(); ++r) {
							op = TextOperation::transform(op, history[r])->first;
						}
						server = *op.apply(server);
						history.append(op);
						for (int k = 0; k < clients; ++k) {
							toClient[k].append({ c, op });
						}
					}
					break;
				default: // c receives its oldest message from the server
					if (!toClient[c].isEmpty()) {
						const auto [author, op] = toClient[c].takeFirst();
						if (author == c) {
							if (auto next = state[c].ack()) {
								toServer[c].append({ state[c].revision(), *next });
							}
						} else {
							const auto apply = state[c].remote(op);
							QVERIFY(apply);
							text[c] = *apply->apply(text[c]);
						}
					}
				}
			}
			// Deliver everything left.
			bool moved = true;
			while (moved) {
				moved = false;
				for (int c = 0; c < clients; ++c) {
					while (!toServer[c].isEmpty()) {
						moved = true;
						Message m = toServer[c].takeFirst();
						TextOperation op = m.op;
						for (int r = m.revision; r < history.size(); ++r) {
							op = TextOperation::transform(op, history[r])->first;
						}
						server = *op.apply(server);
						history.append(op);
						for (int k = 0; k < clients; ++k) {
							toClient[k].append({ c, op });
						}
					}
					while (!toClient[c].isEmpty()) {
						moved = true;
						const auto [author, op] = toClient[c].takeFirst();
						if (author == c) {
							if (auto next = state[c].ack()) {
								toServer[c].append({ state[c].revision(), *next });
							}
						} else {
							text[c] = *state[c].remote(op)->apply(text[c]);
						}
					}
				}
			}
			for (int c = 0; c < clients; ++c) {
				QCOMPARE(text[c], server);
			}
		}
	}

	void safePaths()
	{
		QVERIFY(CollabSession::safeRelativePath("src/main.cpp"));
		QVERIFY(!CollabSession::safeRelativePath("../secret"));
		QVERIFY(!CollabSession::safeRelativePath("a/../../b"));
		QVERIFY(!CollabSession::safeRelativePath("/etc/passwd"));
		QVERIFY(!CollabSession::safeRelativePath("a\\..\\b"));
		QVERIFY(!CollabSession::safeRelativePath(""));
	}

	// A host and two guests over TCP edit one document at the same time.
	void liveSession()
	{
		QTemporaryDir root;
		CollabSession host;
		QString error;
		QVERIFY2(host.host(root.path(), 0, "Host", &error), qPrintable(error));
		QTextDocument hostDoc;
		hostDoc.documentLayout(); // an editor's document always has one; contentsChange needs it
		hostDoc.setPlainText("fn main() {\n}\n");
		host.share("src/main.rs", &hostDoc);
		connect(&host, &CollabSession::joinRequested, &host, [&host](const QString &id, const QString &name) { host.admit(id, name != "Mallory"); });

		CollabSession a, b, wrong, refused;
		QTextDocument docA, docB;
		docA.documentLayout();
		docB.documentLayout();
		const auto join = [&](CollabSession &g, QTextDocument &doc, const QString &name) {
			QSignalSpy joined(&g, &CollabSession::joined);
			connect(&g, &CollabSession::fileArrived, &g, [&g, &doc](const QString &path, const QString &text) {
				doc.setPlainText(text);
				g.attach(path, &doc);
			});
			g.join("127.0.0.1", host.port(), host.code().toLower(), name); // the code is not case-sensitive
			QVERIFY(joined.wait(5000));
			QCOMPARE(joined.first().first().toStringList(), QStringList { "src/main.rs" });
			g.requestFile("src/main.rs");
			QTRY_COMPARE_WITH_TIMEOUT(doc.toPlainText(), hostDoc.toPlainText(), 5000);
		};
		join(a, docA, "Ann");
		join(b, docB, "Bo");
		QTRY_COMPARE(host.peers().size(), 2);

		// Everyone types at once, without waiting for the others.
		for (int i = 0; i < 20; ++i) {
			QTextCursor(&hostDoc).insertText("h");
			QTextCursor ca(&docA);
			ca.movePosition(QTextCursor::End);
			ca.insertText(QString::number(i % 10));
			QTextCursor cb(&docB);
			cb.setPosition(qMin(5, docB.characterCount() - 1));
			cb.insertText("b");
			if (i % 4 == 0) {
				QTextCursor del(&docB);
				del.setPosition(0);
				del.setPosition(1, QTextCursor::KeepAnchor);
				del.removeSelectedText();
			}
			QCoreApplication::processEvents();
		}
		QTRY_COMPARE_WITH_TIMEOUT(docA.toPlainText(), hostDoc.toPlainText(), 5000);
		QTRY_COMPARE_WITH_TIMEOUT(docB.toPlainText(), hostDoc.toPlainText(), 5000);
		QVERIFY(hostDoc.toPlainText().count('h') >= 1);

		// Cursors reach the others.
		a.setCursor("src/main.rs", 3, 3);
		const auto annAt3 = [&b] {
			const QList<CollabPeer> peers = b.peers();
			return std::any_of(peers.cbegin(), peers.cend(), [](const CollabPeer &p) { return p.name == QLatin1String("Ann") && p.position == 3; });
		};
		QTRY_VERIFY_WITH_TIMEOUT(annAt3(), 3000);

		// A wrong code and a refused guest stay out; a path outside the folder is ignored.
		QSignalSpy wrongFailed(&wrong, &CollabSession::failed);
		wrong.join("127.0.0.1", host.port(), "AAAAA-AAAAA", "Eve");
		QVERIFY(wrongFailed.wait(5000));
		QSignalSpy refusedFailed(&refused, &CollabSession::failed);
		refused.join("127.0.0.1", host.port(), host.code(), "Mallory");
		QVERIFY(refusedFailed.wait(5000));
		QSignalSpy openOnHost(&host, &CollabSession::openOnHost);
		a.requestFile("../outside.txt");
		a.requestFile("README.md");
		QVERIFY(openOnHost.wait(3000));
		QCOMPARE(openOnHost.size(), 1);
		QCOMPARE(openOnHost.first().first().toString(), QStringLiteral("README.md"));

		// The host leaving ends the guests' session.
		QSignalSpy ended(&a, &CollabSession::ended);
		host.leave();
		QVERIFY(ended.wait(5000));
	}
};

QTEST_MAIN(TestCollab)
#include "tst_collab.moc"
