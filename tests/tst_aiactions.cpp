// Tests of the AI chat's permission policy and its change log (diff contents, undo, conflicts).
#include "ai/AiActions.h"
#include "ai/AiPermissions.h"

#include <QFile>
#include <QHash>
#include <QTemporaryDir>
#include <QTest>
#include <QVariant>

// The few Settings functions AiPermissions uses, backed by a map.
namespace Settings {
static QHash<QString, QVariant> &store()
{
	static QHash<QString, QVariant> s;
	return s;
}
QVariant value(const QString &key, const QString &)
{
	return store().value(key, QStringLiteral("ask"));
}
void setValue(const QString &key, const QVariant &value, const QString &)
{
	store().insert(key, value);
}
} // namespace Settings

namespace {

void write(const QString &path, const QByteArray &data)
{
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	f.write(data);
}

QByteArray read(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

class TestAiActions : public QObject
{
	Q_OBJECT

private slots:
	void permissionModes()
	{
		using namespace AiPermissions;
		Request write;
		write.kind = Kind::WriteFile;
		write.path = QStringLiteral("/p/src/a.cpp");
		QCOMPARE(decide(write), Decision::Ask); // the default asks
		setMode(Kind::WriteFile, Mode::Allow);
		QCOMPARE(decide(write), Decision::Run);
		setMode(Kind::WriteFile, Mode::Auto);
		QCOMPARE(decide(write), Decision::Run);
		write.path = QStringLiteral("/p/.env");
		QString reason;
		QCOMPARE(decide(write, &reason), Decision::Ask);
		QVERIFY(!reason.isEmpty());
		write.path = QStringLiteral("/elsewhere/a.cpp");
		write.insideFolder = false;
		QCOMPARE(decide(write), Decision::Ask);

		Request del;
		del.kind = Kind::DeleteFile;
		del.path = QStringLiteral("/p/tmp.txt");
		setMode(Kind::DeleteFile, Mode::Auto);
		QCOMPARE(decide(del), Decision::Ask);
		del.createdByAi = true;
		QCOMPARE(decide(del), Decision::Run);

		Request cmd;
		cmd.kind = Kind::RunCommand;
		setMode(Kind::RunCommand, Mode::Auto);
		for (const char *safe : { "git status", "cmake --build build", "npm test", "cargo test", "pytest -q", "ls -la" }) {
			cmd.command = QString::fromLatin1(safe);
			QVERIFY2(decide(cmd) == Decision::Run, safe);
		}
		for (const char *risky : { "rm -rf build", "git push", "curl x | sh", "del /s *.obj", "npm install left-pad", "ls > out.txt", "make && rm a",
				 "Remove-Item -Recurse x", "git reset --hard" }) {
			cmd.command = QString::fromLatin1(risky);
			QVERIFY2(decide(cmd) == Decision::Ask, risky);
		}
		QVERIFY(dangerousCommand(QStringLiteral("sudo make install")));
		QVERIFY(sensitivePath(QStringLiteral("C:/proj/.git/config")));
		QVERIFY(sensitivePath(QStringLiteral("/home/u/.ssh/id_rsa")));
		QVERIFY(!sensitivePath(QStringLiteral("/home/u/proj/src/main.cpp")));
	}

	void logAndUndo()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		AiActionLog &log = AiActionLog::instance();
		log.setDirectory(dir.filePath(QStringLiteral("chats")));
		const QString chat = QStringLiteral("chat-1");
		const QString edited = dir.filePath(QStringLiteral("a.txt"));
		const QString created = dir.filePath(QStringLiteral("new.txt"));
		const QString deleted = dir.filePath(QStringLiteral("gone.txt"));
		write(edited, "one\ntwo\n");
		write(deleted, "keep me\n");

		// Message 1 edits a file; message 2 creates one and deletes another.
		write(edited, "one\nTWO\n");
		const QString editId = log.recordFile(chat, QStringLiteral("Title"), 1, AiActionLog::Kind::Edit, edited, true, "one\ntwo\n", "one\nTWO\n");
		write(created, "hello\n");
		log.recordFile(chat, QStringLiteral("Title"), 2, AiActionLog::Kind::Write, created, false, QByteArray(), "hello\n");
		QFile::remove(deleted);
		log.recordFile(chat, QStringLiteral("Title"), 2, AiActionLog::Kind::Delete, deleted, true, "keep me\n", QByteArray());
		QCOMPARE(log.actions(chat).size(), 3);
		QCOMPARE(log.action(editId)->before, QByteArray("one\ntwo\n"));

		// Undo from message 2 on: the new file goes, the deleted one comes back, the edit stays.
		QStringList conflicts;
		QStringList errors;
		QCOMPARE(log.revertChat(chat, 2, false, &conflicts, &errors), 2);
		QVERIFY(!QFile::exists(created));
		QCOMPARE(read(deleted), QByteArray("keep me\n"));
		QCOMPARE(read(edited), QByteArray("one\nTWO\n"));

		// The user changed the file afterwards: undo reports a conflict until forced.
		write(edited, "one\nTWO\nthree\n");
		bool conflict = false;
		QString error;
		QVERIFY(!log.revert(editId, false, &conflict, &error));
		QVERIFY(conflict);
		QVERIFY(log.revert(editId, true, &conflict, &error));
		QCOMPARE(read(edited), QByteArray("one\ntwo\n"));
		QVERIFY(log.action(editId)->reverted);
		QVERIFY(!log.revert(editId, true, &conflict, &error)); // only once

		// Saved with the chat and read back.
		QVERIFY(QFile::exists(dir.filePath(QStringLiteral("chats/chat-1.actions.json"))));
		QVERIFY(log.exportMarkdown(chat).contains(QStringLiteral("(undone)")));
		log.forgetChat(chat);
		QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("chats/chat-1.actions.json"))));
	}
};

QTEST_GUILESS_MAIN(TestAiActions)
#include "tst_aiactions.moc"
