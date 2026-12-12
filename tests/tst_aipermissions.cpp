// What the AI chat may do without asking: Studio editor modes and the "auto" risk rules.
#include "ai/AiPermissions.h"

#include "core/Settings.h"

#include <QStandardPaths>
#include <QTest>

using namespace AiPermissions;

class TestAiPermissions : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase()
	{
		QStandardPaths::setTestModeEnabled(true); // settings go to Qt's test folder, never the user's
	}

	void fullAccess()
	{
		QVERIFY(kinds().contains(Kind::Record));
		setEveryMode(Mode::Allow);
		for (Kind k : kinds()) QCOMPARE(mode(k), Mode::Allow);
		QCOMPARE(studioMode(), StudioMode::Allow);
		Request r;
		r.kind = Kind::Record;
		QCOMPARE(decide(r), Decision::Run);
		setEveryMode(Mode::Ask);
		for (Kind k : kinds()) QCOMPARE(mode(k), Mode::Ask);
		QCOMPARE(studioMode(), StudioMode::Ask);
		setMode(Kind::Record, Mode::Auto); // "let RYTE judge" still asks: a recording shows the screen
		QCOMPARE(decide(r), Decision::Ask);
		setMode(Kind::Record, Mode::Ask);
	}

	void studioModes()
	{
		QCOMPARE(studioModeFromName(QStringLiteral("readOnly")), StudioMode::ReadOnly);
		QCOMPARE(studioModeFromName(QStringLiteral("allow")), StudioMode::Allow);
		QCOMPARE(studioModeFromName(QStringLiteral("ask")), StudioMode::Ask);
		QCOMPARE(studioModeFromName(QStringLiteral("nonsense")), StudioMode::Ask); // unknown values ask
		for (const char *tool : { "ui_apply", "studio_apply", "studio_create" }) {
			QVERIFY(!studioToolAllowed(StudioMode::ReadOnly, QString::fromLatin1(tool)));
			QVERIFY(studioToolAllowed(StudioMode::Ask, QString::fromLatin1(tool)));
			QVERIFY(studioToolAllowed(StudioMode::Allow, QString::fromLatin1(tool)));
		}
		QVERIFY(studioToolAllowed(StudioMode::ReadOnly, QStringLiteral("studio_state")));
		QVERIFY(studioAsks(StudioMode::Ask));
		QVERIFY(!studioAsks(StudioMode::Allow));
	}

	void autoRules()
	{
		QVERIFY(sensitivePath(QStringLiteral("/home/a/project/.env")));
		QVERIFY(sensitivePath(QStringLiteral("/home/a/project/.git/config")));
		QVERIFY(!sensitivePath(QStringLiteral("/home/a/project/src/main.cpp")));
		QVERIFY(safeCommand(QStringLiteral("git status")));
		QVERIFY(dangerousCommand(QStringLiteral("rm -rf /")));
		QVERIFY(!safeCommand(QStringLiteral("rm -rf build")));
	}
};

QTEST_GUILESS_MAIN(TestAiPermissions)
#include "tst_aipermissions.moc"
