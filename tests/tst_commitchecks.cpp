// Leftovers in staged lines: TODO notes and debug output, by file type.
#include "git/CommitChecks.h"

#include <QTest>

class TestCommitChecks : public QObject
{
	Q_OBJECT

private slots:
	void leftovers()
	{
		const QString diff = QStringLiteral(
			"diff --git a/app.js b/app.js\n+++ b/app.js\n@@ -0,0 +10,3 @@\n+console.log(user)\n+const ok = 1\n+  debugger;\n"
			"+++ b/tool.py\n@@ -1 +5,2 @@\n+print(\"hi\")\n+# TODO: remove\n"
			"+++ b/notes.md\n@@ -0,0 +1 @@\n+print( is fine in markdown\n"
			"+++ b/main.rs\n@@ -0,0 +3 @@\n+    dbg!(x);\n"
			"-console.log(removed)\n");
		const QStringList l = CommitChecks::leftovers(diff);
		QCOMPARE(l.size(), 5);
		QVERIFY(l[0].startsWith(QStringLiteral("app.js:10  console.log")));
		QVERIFY(l[1].startsWith(QStringLiteral("app.js:12  debugger")));
		QVERIFY(l[2].startsWith(QStringLiteral("tool.py:5  print(")));
		QVERIFY(l[3].startsWith(QStringLiteral("tool.py:6  TODO")));
		QVERIFY(l[4].startsWith(QStringLiteral("main.rs:3  dbg!")));
		QVERIFY(CommitChecks::leftovers(QStringLiteral("+++ b/a.js\n@@ -0,0 +1 @@\n+const todoList = []\n")).isEmpty()); // "todo" in a name is not a note
	}
};

QTEST_GUILESS_MAIN(TestCommitChecks)
#include "tst_commitchecks.moc"
