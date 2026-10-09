#include "core/EditorConfig.h"
#include "project/ProjectScripts.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace {

void write(const QString &path, const QByteArray &text)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly));
	f.write(text);
}

QStringList names(const QList<ProjectScripts::Script> &scripts, const QString &group)
{
	QStringList out;
	for (const ProjectScripts::Script &s : scripts) {
		if (s.group == group) {
			out << s.name;
		}
	}
	return out;
}

} // namespace

class TestProject : public QObject
{
	Q_OBJECT

private slots:
	void npmScriptsUseTheLockFilesRunner()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral("package.json")), R"({"scripts": {"dev": "vite", "test": "vitest"}})");
		write(dir.filePath(QStringLiteral("pnpm-lock.yaml")), "");
		const QList<ProjectScripts::Script> scripts = ProjectScripts::find(dir.path());
		QCOMPARE(names(scripts, QStringLiteral("npm")), (QStringList { QStringLiteral("dev"), QStringLiteral("test") }));
		for (const ProjectScripts::Script &s : scripts) {
			if (s.name == QLatin1String("dev")) {
				QCOMPARE(s.command, QStringLiteral("pnpm run dev"));
				QCOMPARE(s.detail, QStringLiteral("vite"));
			}
		}
	}

	void makefileTargets()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral("Makefile")), "CC := cc\nall: build\nbuild: main.o\n\tcc main.o\n%.o: %.c\n\tcc -c $<\n.PHONY: all\nclean:\n\trm -f *.o\n");
		const QStringList make = names(ProjectScripts::find(dir.path()), QStringLiteral("make"));
		// Each target once (the folder may be case-insensitive, so "makefile" is the same file).
		QCOMPARE(make, (QStringList { QStringLiteral("all"), QStringLiteral("build"), QStringLiteral("clean") }));
	}

	void monorepoPackagesAndSkippedFolders()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral("packages/web/package.json")), R"({"scripts": {"build": "tsc"}})");
		write(dir.filePath(QStringLiteral("node_modules/dep/package.json")), R"({"scripts": {"postinstall": "x"}})");
		const QList<ProjectScripts::Script> scripts = ProjectScripts::find(dir.path());
		QCOMPARE(names(scripts, QStringLiteral("npm")), QStringList { QStringLiteral("build") });
		QVERIFY(scripts.first().detail.startsWith(QLatin1String("packages/web")));
		QCOMPARE(QDir(scripts.first().folder).canonicalPath(), QDir(dir.filePath(QStringLiteral("packages/web"))).canonicalPath());
	}

	void cargoAndGo()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral("Cargo.toml")), "[package]\nname = \"x\"\n");
		write(dir.filePath(QStringLiteral("tool/go.mod")), "module x\n");
		const QList<ProjectScripts::Script> scripts = ProjectScripts::find(dir.path());
		QVERIFY(names(scripts, QStringLiteral("cargo")).contains(QStringLiteral("test")));
		QVERIFY(!names(scripts, QStringLiteral("go")).isEmpty());
	}

	void emptyOrMissingFolder()
	{
		QTemporaryDir dir;
		QVERIFY(ProjectScripts::find(dir.path()).isEmpty());
		QVERIFY(ProjectScripts::find(dir.filePath(QStringLiteral("missing"))).isEmpty());
		QVERIFY(ProjectScripts::find(QString()).isEmpty());
	}

	// ---- EditorConfig ----------------------------------------------------------------------

	void editorConfigGlobs()
	{
		QVERIFY(EditorConfig::matches(QStringLiteral("*"), QStringLiteral("a.txt")));
		QVERIFY(EditorConfig::matches(QStringLiteral("*.py"), QStringLiteral("src/a.py")));
		QVERIFY(EditorConfig::matches(QStringLiteral("*.{js,ts}"), QStringLiteral("x.ts")));
		QVERIFY(!EditorConfig::matches(QStringLiteral("*.{js,ts}"), QStringLiteral("x.py")));
		QVERIFY(EditorConfig::matches(QStringLiteral("lib/**.js"), QStringLiteral("lib/a/b.js")));
		QVERIFY(!EditorConfig::matches(QStringLiteral("/lib/*.js"), QStringLiteral("src/lib/a.js")));
		QVERIFY(EditorConfig::matches(QStringLiteral("Makefile"), QStringLiteral("sub/Makefile")));
	}

	void editorConfigNearestWins()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral(".editorconfig")), "root = true\n\n[*]\nindent_style = space\nindent_size = 4\nend_of_line = lf\n\n[*.go]\nindent_style = tab\n");
		write(dir.filePath(QStringLiteral("web/.editorconfig")), "[*.js]\nindent_size = 2\n");
		const EditorConfig::Properties js = EditorConfig::forFile(dir.filePath(QStringLiteral("web/app.js")));
		QVERIFY(js.any);
		QCOMPARE(js.indentStyle, QStringLiteral("space"));
		QCOMPARE(js.indentSize, 2);
		QCOMPARE(js.endOfLine, QStringLiteral("lf"));
		const EditorConfig::Properties go = EditorConfig::forFile(dir.filePath(QStringLiteral("main.go")));
		QCOMPARE(go.indentStyle, QStringLiteral("tab"));
	}
};

QTEST_GUILESS_MAIN(TestProject)
#include "tst_project.moc"
