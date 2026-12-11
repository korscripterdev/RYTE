// What the AI chat may do without asking: Studio editor modes and the "auto" risk rules.
#include "ai/AiPermissions.h"

#include <QTest>

using namespace AiPermissions;

class TestAiPermissions : public QObject
{
	Q_OBJECT

private slots:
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
