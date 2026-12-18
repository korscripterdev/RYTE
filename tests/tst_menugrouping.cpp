#include "ui/MenuGrouping.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QTest>

class TestMenuGrouping : public QObject
{
	Q_OBJECT

private:
	static QStringList texts(const QMenu *menu)
	{
		QStringList out;
		for (const QAction *a : menu->actions()) {
			out << (a->isSeparator() ? QStringLiteral("---") : a->text());
		}
		return out;
	}
	static QMenu *submenu(const QMenu *menu, const QString &title)
	{
		for (const QAction *a : menu->actions()) {
			if (a->menu() && a->text() == title) {
				return a->menu();
			}
		}
		return nullptr;
	}

private slots:
	void groupsSharedPrefixes()
	{
		QMenu tools(QStringLiteral("T&ools"));
		tools.addAction(QStringLiteral("Database: Open Database Client"));
		tools.addAction(QStringLiteral("Docker: Open Containers"));
		tools.addAction(QStringLiteral("Code Map: Open"));
		QAction *prune = tools.addAction(QStringLiteral("Docker: Prune…\tCtrl+Alt+D"));
		prune->setProperty("commandId", QStringLiteral("Docker: Prune…"));
		MenuGrouping::groupByPrefix(&tools);

		// The submenu takes the place of the first Docker item; single prefixes stay.
		QCOMPARE(texts(&tools), (QStringList { QStringLiteral("Database: Open Database Client"), QStringLiteral("Docker"),
									QStringLiteral("Code Map: Open") }));
		QMenu *docker = submenu(&tools, QStringLiteral("Docker"));
		QVERIFY(docker);
		QCOMPARE(texts(docker), (QStringList { QStringLiteral("Open Containers"), QStringLiteral("Prune…\tCtrl+Alt+D") }));
		// The full name and the id are kept for the palette, help and keybindings.json.
		QCOMPARE(MenuGrouping::title(prune), QStringLiteral("Docker: Prune…\tCtrl+Alt+D"));
		QCOMPARE(prune->property("commandId").toString(), QStringLiteral("Docker: Prune…"));
		QCOMPARE(MenuGrouping::title(tools.actions().first()), QStringLiteral("Database: Open Database Client"));
	}

	void dropsTheMenusOwnName()
	{
		QMenu help(QStringLiteral("도움말(&H)"));
		help.addAction(QStringLiteral("도움말: 새로운 기능"));
		help.addAction(QStringLiteral("도움말: 문제 보고…"));
		MenuGrouping::groupByPrefix(&help);
		QCOMPARE(texts(&help), (QStringList { QStringLiteral("새로운 기능"), QStringLiteral("문제 보고…") }));
		QCOMPARE(MenuGrouping::title(help.actions().first()), QStringLiteral("도움말: 새로운 기능"));
	}

	void joinsAnExistingSubmenuAndRecurses()
	{
		QMenu tools(QStringLiteral("Tools"));
		QMenu *osDev = tools.addMenu(QStringLiteral("OS Dev"));
		osDev->addAction(QStringLiteral("Boot"));
		QMenu *remote = tools.addMenu(QStringLiteral("Remote"));
		remote->addAction(QStringLiteral("SSH: Connect"));
		remote->addAction(QStringLiteral("SSH: Copy Key"));
		tools.addAction(QStringLiteral("OS Dev: Run in QEMU"));
		tools.addAction(QStringLiteral("OS Dev: Check Multiboot Header"));
		MenuGrouping::groupByPrefix(&tools);

		QCOMPARE(texts(&tools), (QStringList { QStringLiteral("OS Dev"), QStringLiteral("Remote") }));
		QCOMPARE(texts(osDev), (QStringList { QStringLiteral("Boot"), QStringLiteral("Run in QEMU"), QStringLiteral("Check Multiboot Header") }));
		QCOMPARE(texts(remote), (QStringList { QStringLiteral("SSH") }));
	}

	void leavesSentencesSeparatorsAndRepeatsAlone()
	{
		QMenu view(QStringLiteral("View"));
		view.addAction(QStringLiteral("Zoom In"));
		view.addSeparator();
		view.addAction(QStringLiteral("A very long sentence that only happens to have: a colon"));
		view.addAction(QStringLiteral("A very long sentence that only happens to have: another"));
		view.addAction(QStringLiteral("Trailing: "));
		MenuGrouping::groupByPrefix(&view);
		const QStringList before = texts(&view);
		QCOMPARE(before.size(), 5);
		QCOMPARE(before.at(1), QStringLiteral("---"));
		QCOMPARE(before.at(2), QStringLiteral("A very long sentence that only happens to have: a colon"));
		// Grouping again changes nothing.
		MenuGrouping::groupByPrefix(&view);
		QCOMPARE(texts(&view), before);
	}
};

QTEST_MAIN(TestMenuGrouping)
#include "tst_menugrouping.moc"
