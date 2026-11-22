#include "core/EditorConfig.h"
#include "debug/LaunchConfig.h"
#include "core/ProblemExplain.h"
#include "core/ProblemMatchers.h"
#include "project/ProjectScripts.h"
#include "project/RyPack.h"
#include "project/RyProject.h"
#include "project/Snapshots.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QtEndian>
#include <QTemporaryDir>
#include "testing/JUnit.h"

#include <QTest>
#include <QThread>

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

	void junitDiscoveryAndReports()
	{
		const QString java = QStringLiteral(
			"package com.example;\n\nimport org.junit.jupiter.api.*;\n\nclass CalcTest {\n    @Test\n    void adds() { }\n\n"
			"    @ParameterizedTest\n    @ValueSource(ints = {1, 2})\n    public void positive(int n) { }\n\n    void helper() { }\n\n"
			"    @Nested\n    class Inner {\n        @Test void deep() { }\n    }\n}\n");
		QList<JUnit::Found> f = JUnit::scan(java, false);
		QCOMPARE(f.size(), 3);
		QCOMPARE(f.at(0).className, QStringLiteral("com.example.CalcTest"));
		QCOMPARE(f.at(0).method, QStringLiteral("adds"));
		QCOMPARE(f.at(0).line, 6);
		QCOMPARE(f.at(1).method, QStringLiteral("positive"));
		QCOMPARE(f.at(2).method, QStringLiteral("deep"));
		const QString kotlin = QStringLiteral("package demo\n\nimport kotlin.test.Test\n\nclass ShopTest {\n    @Test\n    fun `adds two items`() { }\n    @Test fun empty() { }\n}\n");
		f = JUnit::scan(kotlin, true);
		QCOMPARE(f.size(), 2);
		QCOMPARE(f.at(0).method, QStringLiteral("adds two items"));
		QCOMPARE(f.at(1).className, QStringLiteral("demo.ShopTest"));
		QVERIFY(JUnit::isTestSource(QStringLiteral("/p/src/test/java/com/example/CalcTest.java")));
		QVERIFY(!JUnit::isTestSource(QStringLiteral("/p/src/main/java/App.java")));

		QTemporaryDir dir;
		QDir().mkpath(dir.filePath(QStringLiteral("app/src/test/java")));
		const auto touch = [&](const QString &rel) {
			QFile file(dir.filePath(rel));
			QVERIFY(file.open(QIODevice::WriteOnly));
		};
		touch(QStringLiteral("gradlew"));
		touch(QStringLiteral("settings.gradle.kts"));
		touch(QStringLiteral("app/build.gradle.kts"));
		JUnit::Module m = JUnit::moduleOf(dir.filePath(QStringLiteral("app/src/test/java/CalcTest.java")), dir.path());
		QVERIFY(m.tool == JUnit::Tool::Gradle);
		QCOMPARE(QDir(m.dir).canonicalPath(), QDir(dir.filePath(QStringLiteral("app"))).canonicalPath());
		QCOMPARE(QDir(m.runDir).canonicalPath(), QDir(dir.path()).canonicalPath());
		QString program;
		QStringList args = JUnit::command(m, QStringLiteral("/w/gradlew"), { QStringLiteral("com.example.CalcTest#adds") }, &program);
		QCOMPARE(program, QStringLiteral("/w/gradlew"));
		QVERIFY(args.contains(QStringLiteral("-p")) && args.contains(QStringLiteral("com.example.CalcTest.adds")));
		JUnit::Module maven { JUnit::Tool::Maven, QStringLiteral("/m"), QStringLiteral("/m") };
		args = JUnit::command(maven, QString(), { QStringLiteral("a.B#x"), QStringLiteral("a.B#y"), QStringLiteral("a.C") }, &program);
		QCOMPARE(program, QStringLiteral("mvn"));
		QVERIFY2(args.contains(QStringLiteral("-Dtest=a.B#x+y,a.C")), qPrintable(args.join(QLatin1Char(' '))));

		// The XML Gradle and Surefire write.
		const QByteArray xml = R"x(<?xml version="1.0" encoding="UTF-8"?>
<testsuite name="com.example.CalcTest" tests="4" skipped="1" failures="1" errors="0">
  <testcase name="adds()" classname="com.example.CalcTest" time="0.01"/>
  <testcase name="[1] n=1" classname="com.example.CalcTest" time="0.0"/>
  <testcase name="positive(int)[2]" classname="com.example.CalcTest" time="0.0">
    <failure message="expected: &lt;true&gt; but was: &lt;false&gt;" type="org.opentest4j.AssertionFailedError">trace</failure>
  </testcase>
  <testcase name="positive(int)[1]" classname="com.example.CalcTest" time="0.0"/>
  <testcase name="later()" classname="com.example.CalcTest" time="0.0"><skipped/></testcase>
</testsuite>)x";
		QString failures;
		const QHash<QString, JUnit::Result> r = JUnit::parseReport(xml, &failures);
		QVERIFY(r.value(QStringLiteral("com.example.CalcTest#adds")) == JUnit::Result::Passed);
		QVERIFY(r.value(QStringLiteral("com.example.CalcTest#positive")) == JUnit::Result::Failed); // one case failed, a later one passed
		QVERIFY(r.value(QStringLiteral("com.example.CalcTest#later")) == JUnit::Result::Skipped);
		QVERIFY(failures.contains(QStringLiteral("expected: <true>")));

		// Maven's compiler errors land in Problems.
		const QString out = QStringLiteral("[INFO] Compiling 3 source files\n[ERROR] %1/src/main/java/App.java:[12,5] cannot find symbol\n"
										   "[WARNING] %1/src/main/kotlin/K.kt: (3, 9) Variable 'x' is never used\n").arg(dir.path());
		const QList<ProblemMatchers::Problem> problems = ProblemMatchers::match(ProblemMatchers::autoDetect(), out, dir.path());
		bool javaError = false;
		bool kotlinWarning = false;
		for (const ProblemMatchers::Problem &p : problems) {
			javaError = javaError || (p.path.endsWith(QLatin1String("App.java")) && p.diagnostic.line == 11 && p.diagnostic.severity == 1);
			kotlinWarning = kotlinWarning || (p.path.endsWith(QLatin1String("K.kt")) && p.diagnostic.line == 2);
		}
		QStringList seen;
		for (const ProblemMatchers::Problem &p : problems) {
			seen << QStringLiteral("%1:%2 sev %3").arg(p.path).arg(p.diagnostic.line).arg(p.diagnostic.severity);
		}
		QVERIFY2(javaError, qPrintable(seen.join(QLatin1Char('|'))));
		QVERIFY2(kotlinWarning, qPrintable(seen.join(QLatin1Char('|'))));
	}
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
	// ---- launch.json -----------------------------------------------------------------------

	void launchJsonLoads()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral(".vscode/launch.json")), R"({
	// comments and trailing commas, like VS Code writes them
	"version": "0.2.0",
	"configurations": [
		{ "name": "Py", "type": "debugpy", "request": "launch", "program": "${file}", "args": ["--x", "${workspaceFolderBasename}"], },
		{ "name": "Native", "type": "cppdbg", "request": "launch", "program": "${workspaceFolder}/app",
		  "osx": { "program": "${workspaceFolder}/app-mac" }, "linux": { "program": "${workspaceFolder}/app-linux" },
		  "windows": { "program": "${workspaceFolder}/app.exe" } },
		{ "name": "Attach", "type": "debugpy", "request": "attach", "connect": { "host": "localhost", "port": 5678 } },
		{ "type": "debugpy" },
	],
})");
		QString error;
		const QList<LaunchConfig::Configuration> configs = LaunchConfig::load(dir.path(), &error);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QCOMPARE(configs.size(), 3); // the one without a name is skipped
		QCOMPARE(configs.at(0).request, QStringLiteral("launch"));
		QCOMPARE(configs.at(2).request, QStringLiteral("attach"));
		QVERIFY(LaunchConfig::find(configs, QStringLiteral("Native")));
		QVERIFY(!LaunchConfig::find(configs, QStringLiteral("Missing")));
#if defined(Q_OS_MACOS)
		QCOMPARE(configs.at(1).raw.value(QStringLiteral("program")).toString(), QStringLiteral("${workspaceFolder}/app-mac"));
#elif defined(Q_OS_WIN)
		QCOMPARE(configs.at(1).raw.value(QStringLiteral("program")).toString(), QStringLiteral("${workspaceFolder}/app.exe"));
#endif

		Tasks::Context context;
		context.root = dir.path();
		context.file = dir.filePath(QStringLiteral("main.py"));
		const QJsonObject py = LaunchConfig::substitute(configs.at(0).raw, context);
		QCOMPARE(py.value(QStringLiteral("program")).toString(), QDir::toNativeSeparators(context.file));
		QCOMPARE(py.value(QStringLiteral("args")).toArray().at(1).toString(), QFileInfo(dir.path()).fileName());
	}

	void launchJsonBrokenFile()
	{
		QTemporaryDir dir;
		write(dir.filePath(QStringLiteral(".vscode/launch.json")), "{ \"configurations\": [ { ");
		QString error;
		QVERIFY(LaunchConfig::load(dir.path(), &error).isEmpty());
		QVERIFY(!error.isEmpty());
		QVERIFY(LaunchConfig::load(QString(), &error).isEmpty());
	}

	void launchAdapters()
	{
		QCOMPARE(LaunchConfig::adapterFor(QStringLiteral("python")), QStringLiteral("debugpy"));
		QCOMPARE(LaunchConfig::adapterFor(QStringLiteral("cppdbg")), QStringLiteral("native"));
		QCOMPARE(LaunchConfig::adapterFor(QStringLiteral("lldb-dap")), QStringLiteral("native"));
		QCOMPARE(LaunchConfig::adapterFor(QStringLiteral("coreclr")), QStringLiteral("netcoredbg"));
		QVERIFY(LaunchConfig::adapterFor(QStringLiteral("node")).isEmpty());
	}

	void launchRequestArguments()
	{
		const QJsonObject cpp {
			{ "name", "C++" }, { "type", "cppdbg" }, { "request", "launch" }, { "preLaunchTask", "build" }, { "program", "/a/app" },
			{ "MIMode", "lldb" }, { "stopAtEntry", true },
			{ "environment", QJsonArray { QJsonObject { { "name", "A" }, { "value", "1" } } } },
		};
		const QJsonObject lldb = LaunchConfig::requestArguments(cpp, QStringLiteral("lldb"));
		QVERIFY(!lldb.contains(QStringLiteral("name")) && !lldb.contains(QStringLiteral("preLaunchTask")) && !lldb.contains(QStringLiteral("MIMode")));
		QCOMPARE(lldb.value(QStringLiteral("program")).toString(), QStringLiteral("/a/app"));
		QCOMPARE(lldb.value(QStringLiteral("stopOnEntry")).toBool(), true);
		QCOMPARE(lldb.value(QStringLiteral("env")).toArray(), (QJsonArray { QStringLiteral("A=1") }));
		const QJsonObject gdb = LaunchConfig::requestArguments(cpp, QStringLiteral("gdb"));
		QCOMPARE(gdb.value(QStringLiteral("env")).toObject().value(QStringLiteral("A")).toString(), QStringLiteral("1"));
		QCOMPARE(gdb.value(QStringLiteral("stopAtBeginningOfMainSubprogram")).toBool(), true);
		QVERIFY(!gdb.contains(QStringLiteral("stopOnEntry")));
		// Other adapters get the fields as written.
		const QJsonObject py = LaunchConfig::requestArguments(QJsonObject { { "name", "x" }, { "type", "debugpy" }, { "module", "pkg" } });
		QCOMPARE(py, (QJsonObject { { "module", "pkg" } }));
	}

	void launchTemplateIsValid()
	{
		for (const QString &lang : { QStringLiteral("python"), QStringLiteral("cpp"), QStringLiteral("csharp"), QString() }) {
			QJsonParseError e;
			const QJsonDocument doc = QJsonDocument::fromJson(LaunchConfig::templateJson(lang), &e);
			QCOMPARE(e.error, QJsonParseError::NoError);
			QVERIFY(!LaunchConfig::adapterFor(doc.object().value(QStringLiteral("configurations")).toArray().at(0).toObject().value(QStringLiteral("type")).toString()).isEmpty());
		}
	}
	void ryprojRoundTrip()
	{
		QTemporaryDir dir;
		QDir(dir.path()).mkpath(QStringLiteral("src"));
		RyProject::Manifest m = RyProject::create(QStringLiteral("Demo"), QStringLiteral("game"));
		m.paths[QStringLiteral("sources")] << QStringLiteral("src");
		m.studios[QStringLiteral("dev")] = true;
		m.build.insert(QStringLiteral("android"), QJsonObject { { QStringLiteral("abi"), QStringLiteral("arm64-v8a") } });
		m.extra.insert(QStringLiteral("futureKey"), 42); // unknown keys survive a round trip
		const QString path = dir.filePath(QStringLiteral("Demo.ryproj"));
		QString error;
		QVERIFY2(RyProject::save(path, m, &error), qPrintable(error));

		RyProject::Manifest back;
		RyProject::LoadResult r = RyProject::load(path, &back);
		QVERIFY2(r.ok, qPrintable(r.error));
		QVERIFY(r.warnings.isEmpty());
		QCOMPARE(back.id, m.id);
		QCOMPARE(back.name, QStringLiteral("Demo"));
		QCOMPARE(back.type, QStringLiteral("game"));
		QVERIFY(back.studios.value(QStringLiteral("dev")));
		QCOMPARE(back.paths.value(QStringLiteral("sources")), QStringList { QStringLiteral("src") });
		QCOMPARE(back.build.value(QStringLiteral("android")).toObject().value(QStringLiteral("abi")).toString(), QStringLiteral("arm64-v8a"));
		QCOMPARE(back.extra.value(QStringLiteral("futureKey")).toInt(), 42);

		// Save again and reopen: same bytes.
		QVERIFY(RyProject::save(path, back, &error));
		RyProject::Manifest again;
		QVERIFY(RyProject::load(path, &again).ok);
		QCOMPARE(RyProject::toJson(again), RyProject::toJson(back));
		QCOMPARE(RyProject::findIn(dir.path()), path);
	}

	void ryprojMigrationAndVersions()
	{
		QTemporaryDir dir;
		RyProject::Manifest m;
		RyProject::LoadResult r = RyProject::parse(R"({"name": "Old", "folders": ["src", "lib"]})", dir.path(), &m);
		QVERIFY2(r.ok, qPrintable(r.error));
		QVERIFY(r.migrated);
		QCOMPARE(r.fromVersion, 0);
		QCOMPARE(m.paths.value(QStringLiteral("sources")), (QStringList { QStringLiteral("src"), QStringLiteral("lib") }));
		QVERIFY(!m.id.isEmpty()); // made when missing
		QVERIFY(!RyProject::toJson(m).contains("folders"));

		r = RyProject::parse(R"({"formatVersion": 99, "name": "Future"})", dir.path(), &m);
		QVERIFY(!r.ok);
		QVERIFY(r.error.contains(QLatin1String("newer")));
	}

	void ryprojRejectsHostileInput()
	{
		QTemporaryDir dir;
		RyProject::Manifest m;
		QVERIFY(!RyProject::parse("{ not json", dir.path(), &m).ok);
		QVERIFY(!RyProject::parse("[1, 2]", dir.path(), &m).ok);
		QVERIFY(!RyProject::parse(R"({"name": ""})", dir.path(), &m).ok);
		QVERIFY(!RyProject::parse(QByteArray(RyProject::kMaxBytes + 10, ' '), dir.path(), &m).ok);

		// Paths that leave the project are dropped with a warning.
		const QString outside = QDir(dir.path()).filePath(QStringLiteral("outside"));
		const QString root = QDir(dir.path()).filePath(QStringLiteral("project"));
		QDir().mkpath(outside);
		QDir().mkpath(root + QStringLiteral("/src"));
		QVERIFY(QFile::link(outside, root + QStringLiteral("/escape")));
		RyProject::LoadResult r = RyProject::parse(
			R"({"name": "P", "paths": {"sources": ["src", "../outside", "/etc", "C:/Windows", "escape", "a/../../x"]}})", root, &m);
		QVERIFY(r.ok);
		QCOMPARE(m.paths.value(QStringLiteral("sources")), QStringList { QStringLiteral("src") });
		QCOMPARE(r.warnings.filter(QStringLiteral("Ignored sources path")).size(), 5);

		// Secrets never come in, and never go out.
		r = RyProject::parse(R"({"name": "P", "apiKey": "sk-1", "build": {"android": {"keystorePassword": "x", "abi": "arm64"}}})", root, &m);
		QVERIFY(r.ok);
		QVERIFY(!r.warnings.isEmpty());
		const QByteArray json = RyProject::toJson(m);
		QVERIFY(!json.contains("sk-1") && !json.contains("keystorePassword"));
		QVERIFY(json.contains("arm64"));
		m.build.insert(QStringLiteral("token"), QStringLiteral("t"));
		QVERIFY(!RyProject::toJson(m).contains("\"token\""));
	}

	void ryprojForExistingFolder()
	{
		QTemporaryDir dir;
		QDir d(dir.path());
		d.mkpath(QStringLiteral("src"));
		d.mkpath(QStringLiteral("assets"));
		QFile keep(d.filePath(QStringLiteral("main.c")));
		QVERIFY(keep.open(QIODevice::WriteOnly));
		keep.write("int main(){}");
		keep.close();
		QString error;
		const QString path = RyProject::createForFolder(dir.path(), &error);
		QVERIFY2(!path.isEmpty(), qPrintable(error));
		RyProject::Manifest m;
		QVERIFY(RyProject::load(path, &m).ok);
		QCOMPARE(m.paths.value(QStringLiteral("sources")), QStringList { QStringLiteral("src") });
		QCOMPARE(m.paths.value(QStringLiteral("assets")), QStringList { QStringLiteral("assets") });
		// The original files are untouched, and a second manifest is refused.
		QCOMPARE(d.entryList(QDir::Files).size(), 2);
		QVERIFY(QFile::exists(d.filePath(QStringLiteral("main.c"))));
		QVERIFY(RyProject::createForFolder(dir.path(), &error).isEmpty());
	}
	void snapshots()
	{
		QTemporaryDir dir;
		const QString root = dir.path();
		const auto write = [&](const QString &rel, const QByteArray &data) {
			QDir().mkpath(QFileInfo(QDir(root).filePath(rel)).absolutePath());
			QFile f(QDir(root).filePath(rel));
			QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
			f.write(data);
		};
		const auto read = [&](const QString &rel) {
			QFile f(QDir(root).filePath(rel));
			return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
		};
		write(QStringLiteral("src/main.c"), "int main() { return 0; }\n");
		write(QStringLiteral("assets/big.bin"), QByteArray(5000, 'x'));
		write(QStringLiteral("node_modules/skip.js"), "skipped");
		Snapshots::Limits limits;
		QString error;
		const Snapshots::Snapshot first = Snapshots::create(root, QStringLiteral("first"), false, limits, &error);
		QVERIFY2(!first.id.isEmpty(), qPrintable(error));
		QCOMPARE(first.files.size(), 2); // node_modules and .ryte are not part of a snapshot

		write(QStringLiteral("src/main.c"), "int main() { return 1; }\n");
		write(QStringLiteral("notes.txt"), "new");
		QThread::msleep(5);
		const Snapshots::Snapshot second = Snapshots::create(root, QStringLiteral("second"), true, limits, &error);
		QVERIFY(!second.id.isEmpty());
		// The unchanged 5 KB file is stored once.
		QCOMPARE(QDir(Snapshots::storeDir(root) + QStringLiteral("/objects")).entryList(QDir::Files).size(), 4);

		const Snapshots::Difference d = Snapshots::compare(first, second);
		QCOMPARE(d.changed, QStringList { QStringLiteral("src/main.c") });
		QCOMPARE(d.added, QStringList { QStringLiteral("notes.txt") });
		QVERIFY(d.removed.isEmpty());
		QCOMPARE(Snapshots::list(root).first().id, second.id); // newest first

		// Restore one file, then everything; files the snapshot doesn't know are kept.
		Snapshots::RestoreResult r = Snapshots::restore(root, first.id, { QStringLiteral("src/main.c") }, limits);
		QVERIFY2(r.ok, qPrintable(r.error));
		QCOMPARE(read(QStringLiteral("src/main.c")), QByteArray("int main() { return 0; }\n"));
		QVERIFY(!r.safetySnapshot.isEmpty());
		Snapshots::Snapshot safety;
		QVERIFY(Snapshots::load(root, r.safetySnapshot, &safety)); // the state before, kept
		write(QStringLiteral("assets/big.bin"), "damaged by a user");
		r = Snapshots::restore(root, first.id, {}, limits);
		QVERIFY(r.ok);
		QCOMPARE(read(QStringLiteral("assets/big.bin")), QByteArray(5000, 'x'));
		QCOMPARE(read(QStringLiteral("notes.txt")), QByteArray("new"));
		QCOMPARE(r.keptExtra, QStringList { QStringLiteral("notes.txt") });

		// A damaged object is found, and is never restored over a file.
		const QString object = Snapshots::storeDir(root) + QStringLiteral("/objects/") + first.files.at(0).hash;
		QFile::setPermissions(object, QFile::ReadOwner | QFile::WriteOwner);
		QFile tamper(object);
		QVERIFY(tamper.open(QIODevice::WriteOnly | QIODevice::Truncate));
		tamper.write("garbage");
		tamper.close();
		QCOMPARE(Snapshots::verify(root), QStringList { first.files.at(0).hash });

		// A snapshot file that points outside the project is ignored.
		QFile evil(Snapshots::storeDir(root) + QStringLiteral("/evil.json"));
		QVERIFY(evil.open(QIODevice::WriteOnly));
		evil.write(R"({"id": "evil", "name": "x", "files": [{"path": "../outside.txt", "hash": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "size": 1}, {"path": "/etc/passwd", "hash": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "size": 1}]})");
		evil.close();
		Snapshots::Snapshot loaded;
		QVERIFY(Snapshots::load(root, QStringLiteral("evil"), &loaded));
		QVERIFY(loaded.files.isEmpty());
		QVERIFY(!Snapshots::load(root, QStringLiteral("../x"), &loaded));

		// Pruning keeps manual snapshots and the newest automatic ones.
		QCOMPARE(Snapshots::prune(root, 1), 2); // "second" and the first safety snapshot go
		QVERIFY(Snapshots::load(root, first.id, &loaded));
		QVERIFY(Snapshots::remove(root, first.id));
		QVERIFY(!Snapshots::load(root, first.id, &loaded));
	}
	void rypack()
	{
		QTemporaryDir dir;
		const QString root = dir.filePath(QStringLiteral("proj"));
		QByteArray big(3 * 1024 * 1024 + 17, Qt::Uninitialized);
		for (char &c : big) {
			c = char(QRandomGenerator::global()->bounded(256)); // incompressible: several chunks
		}
		write(root + QStringLiteral("/src/main.c"), "int main() {}\n");
		write(root + QStringLiteral("/assets/big.bin"), big);
		write(root + QStringLiteral("/empty.txt"), QByteArray());
		write(root + QStringLiteral("/.env"), "TOKEN=1");
		write(root + QStringLiteral("/.env.example"), "TOKEN=");
		write(root + QStringLiteral("/keys/server.pem"), "-----BEGIN");
		write(root + QStringLiteral("/node_modules/x.js"), "skipped");

		const RyPack::Plan plan = RyPack::plan(root);
		QCOMPARE(plan.excluded, (QStringList { QStringLiteral(".env"), QStringLiteral("keys/server.pem") }));
		QVERIFY(plan.files.contains(QStringLiteral(".env.example")));
		QVERIFY(!plan.files.contains(QStringLiteral("node_modules/x.js")));
		const QString pack = dir.filePath(QStringLiteral("p.rypack"));
		QString error;
		QVERIFY2(RyPack::write(root, plan.files, pack, QStringLiteral("Demo"), &error), qPrintable(error));

		Snapshots::Limits limits;
		RyPack::Manifest m;
		QVERIFY2(RyPack::readManifest(pack, limits, &m, &error), qPrintable(error));
		QCOMPARE(m.name, QStringLiteral("Demo"));
		QCOMPARE(m.files.size(), plan.files.size());

		const QString target = dir.filePath(QStringLiteral("imported"));
		RyPack::ImportResult r = RyPack::extract(pack, target, limits);
		QVERIFY2(r.ok, qPrintable(r.error));
		QFile f(target + QStringLiteral("/assets/big.bin"));
		QVERIFY(f.open(QIODevice::ReadOnly));
		QCOMPARE(f.readAll(), big);
		QVERIFY(QFileInfo(target + QStringLiteral("/empty.txt")).isFile());
		QVERIFY(!QFileInfo::exists(target + QStringLiteral("/.env")));
		QCOMPARE(QDir(target).entryList(QStringList { QStringLiteral(".rypack-import-*") }, QDir::Dirs | QDir::Hidden).size(), 0);
		QCOMPARE(RyPack::conflicts(m, target).size(), m.files.size());

		// Limits come from the reader, not the pack.
		Snapshots::Limits tight;
		tight.maxFileBytes = 1024;
		QVERIFY(!RyPack::readManifest(pack, tight, &m, &error));

		// A changed byte in the data: refused, and the new folder gets nothing.
		QFile raw(pack);
		QVERIFY(raw.open(QIODevice::ReadWrite));
		raw.seek(raw.size() - 3);
		const char last = raw.read(1).at(0);
		raw.seek(raw.size() - 3);
		raw.write(QByteArray(1, char(last ^ 0x5a)));
		raw.close();
		const QString second = dir.filePath(QStringLiteral("second"));
		QVERIFY(!RyPack::extract(pack, second, limits).ok);
		QCOMPARE(QDir(second).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).size(), 0);

		// Hand-made packs: an unsafe path, and a block that claims a huge size.
		const auto craft = [&](const QJsonArray &files, const QByteArray &data) {
			const QByteArray json = QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), 1 }, { QStringLiteral("files"), files } }).toJson();
			QByteArray out("RYPACK\0\1", 8);
			const quint32 be = qToBigEndian(quint32(json.size()));
			out += QByteArray(reinterpret_cast<const char *>(&be), 4) + json + data;
			const QString path = dir.filePath(QStringLiteral("crafted.rypack"));
			write(path, out);
			return path;
		};
		const QString hash(64, QLatin1Char('a'));
		for (const QString &bad : { QStringLiteral("../evil.txt"), QStringLiteral("/etc/evil"), QStringLiteral("C:/evil"), QStringLiteral("a\\..\\b"), QStringLiteral(".git/hooks/pre-commit") }) {
			const QString p = craft(QJsonArray { QJsonObject { { QStringLiteral("path"), bad }, { QStringLiteral("size"), 1 }, { QStringLiteral("sha256"), hash } } }, QByteArray());
			QVERIFY2(!RyPack::readManifest(p, limits, &m, &error), qPrintable(bad));
		}
		const QJsonObject twice { { QStringLiteral("path"), QStringLiteral("A.txt") }, { QStringLiteral("size"), 1 }, { QStringLiteral("sha256"), hash } };
		const QJsonObject twiceLower { { QStringLiteral("path"), QStringLiteral("a.txt") }, { QStringLiteral("size"), 1 }, { QStringLiteral("sha256"), hash } };
		QVERIFY(!RyPack::readManifest(craft(QJsonArray { twice, twiceLower }, QByteArray()), limits, &m, &error));
		QByteArray bomb = qCompress(QByteArray(10, 'x'));
		qToBigEndian(quint32(0x7fffffff), bomb.data()); // claims 2 GB
		const quint32 len = qToBigEndian(quint32(bomb.size()));
		const QString bombPack = craft(QJsonArray { twice }, QByteArray(reinterpret_cast<const char *>(&len), 4) + bomb);
		const QString third = dir.filePath(QStringLiteral("third"));
		QVERIFY(!RyPack::extract(bombPack, third, limits).ok);
		QVERIFY(!QFileInfo::exists(third + QStringLiteral("/A.txt")));

		// A link inside the target never leads the import outside it.
		QVERIFY(RyPack::write(root, plan.files, pack, QStringLiteral("Demo"), &error));
		const QString outside = dir.filePath(QStringLiteral("outside"));
		QDir().mkpath(outside);
		const QString fourth = dir.filePath(QStringLiteral("fourth"));
		QDir().mkpath(fourth);
		QVERIFY(QFile::link(outside, fourth + QStringLiteral("/src")));
		QVERIFY(!RyPack::extract(pack, fourth, limits).ok);
		QVERIFY(!QFileInfo::exists(outside + QStringLiteral("/main.c")));
		QVERIFY(!QFileInfo::exists(fourth + QStringLiteral("/assets/big.bin")));
	}
	void snapshotBackup()
	{
		QTemporaryDir dir;
		const QString root = dir.filePath(QStringLiteral("proj"));
		const QString cloud = dir.filePath(QStringLiteral("cloud/backup"));
		write(root + QStringLiteral("/a.txt"), "one");
		QString error;
		const Snapshots::Snapshot first = Snapshots::create(root, QStringLiteral("first"), false, Snapshots::Limits(), &error);
		QVERIFY(!first.id.isEmpty());
		Snapshots::BackupResult r = Snapshots::backup(root, cloud);
		QVERIFY2(r.ok, qPrintable(r.error));
		QCOMPARE(r.snapshots, 1);
		QCOMPARE(r.objects, 1);
		// Incremental: nothing new, nothing copied.
		r = Snapshots::backup(root, cloud);
		QCOMPARE(r.snapshots + r.objects, 0);

		// A fresh copy of the project gets the history back from the backup.
		const QString other = dir.filePath(QStringLiteral("other"));
		write(other + QStringLiteral("/a.txt"), "changed");
		r = Snapshots::importBackup(other, cloud);
		QVERIFY2(r.ok, qPrintable(r.error));
		QCOMPARE(r.snapshots, 1);
		QCOMPARE(Snapshots::list(other).size(), 1);
		QVERIFY(Snapshots::restore(other, first.id, {}, Snapshots::Limits()).ok);
		QFile f(other + QStringLiteral("/a.txt"));
		QVERIFY(f.open(QIODevice::ReadOnly));
		QCOMPARE(f.readAll(), QByteArray("one"));

		// A damaged object in the backup: that snapshot is not imported.
		const QString third = dir.filePath(QStringLiteral("third"));
		QDir().mkpath(third);
		for (const QFileInfo &fi : QDir(cloud + QStringLiteral("/objects")).entryInfoList(QDir::Files)) {
			write(fi.absoluteFilePath(), "tampered");
		}
		r = Snapshots::importBackup(third, cloud);
		QCOMPARE(r.snapshots, 0);
		QVERIFY(Snapshots::list(third).isEmpty());
	}

	void problemExplain()
	{
		QTemporaryDir dir;
		const QString root = QDir::cleanPath(dir.path());
		write(root + QStringLiteral("/CMakeLists.txt"), "cmake_minimum_required(VERSION 3.21)\nproject(Demo)\nadd_executable(app src/main.cpp)\n");
		write(root + QStringLiteral("/src/main.cpp"), "#include <QList>\n#include <QWidget>\nint main() { foo(); }\n");
		write(root + QStringLiteral("/app.py"), "import requests\nfrom PIL import Image\nrequests.get(1)\n");
		write(root + QStringLiteral("/app.js"), "const lib = require('lib');\nconst left = require('left-pad');\n\n\n\n\n\n\n\nlib.run(undefined);\n");
		write(root + QStringLiteral("/node_modules/lib/index.js"), "module.exports = {}\n");
		const QString lib = QStringLiteral("/usr/lib/python3.12/site-packages/requests/api.py");
		const auto run = [&](const QString &output) {
			QList<ProblemMatchers::Problem> problems = ProblemMatchers::match(ProblemMatchers::autoDetect(), output, root);
			ProblemExplain::enrich(problems, output, root);
			return problems;
		};
		const auto find = [](const QList<ProblemMatchers::Problem> &problems, const QString &path) {
			for (const ProblemMatchers::Problem &p : problems) {
				if (p.path == path) {
					return p;
				}
			}
			return ProblemMatchers::Problem();
		};

		// Python: raised inside requests, underlined on your line 3.
		QList<ProblemMatchers::Problem> ps = run(QStringLiteral("Traceback (most recent call last):\n  File \"%1/app.py\", line 3, in <module>\n    requests.get(1)\n"
																"  File \"%2\", line 59, in get\n    raise ValueError('bad url')\nValueError: bad url\n").arg(root, lib));
		ProblemMatchers::Problem p = find(ps, root + QStringLiteral("/app.py"));
		QCOMPARE(p.diagnostic.line, 2);
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("requests (Python package)")), qPrintable(p.diagnostic.message));
		QVERIFY(p.diagnostic.message.contains(QStringLiteral("Fix: here")));
		QCOMPARE(p.diagnostic.character, 0); // the whole statement
		QCOMPARE(p.diagnostic.endCharacter, 15);
		QVERIFY(find(ps, lib).path.isEmpty());

		// A missing module: the package to install.
		ps = run(QStringLiteral("Traceback (most recent call last):\n  File \"%1/app.py\", line 2, in <module>\n    from PIL import Image\nModuleNotFoundError: No module named 'PIL'\n").arg(root));
		p = find(ps, root + QStringLiteral("/app.py"));
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("pip install Pillow")), qPrintable(p.diagnostic.message));

		// C++: a Qt header that is not found, in target app.
		ps = run(QStringLiteral("FAILED: CMakeFiles/app.dir/src/main.cpp.o\n%1/src/main.cpp:2:10: fatal error: 'QWidget' file not found\n").arg(root));
		p = find(ps, root + QStringLiteral("/src/main.cpp"));
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("Qt (QtWidgets)")), qPrintable(p.diagnostic.message));
		QVERIFY(p.diagnostic.message.contains(QStringLiteral("target_link_libraries(app PRIVATE Qt6::Widgets)")));

		// An error inside a Qt header: underlined on the #include that brought it in.
		ps = run(QStringLiteral("In file included from %1/src/main.cpp:1:\n/opt/homebrew/lib/QtCore.framework/Headers/qlist.h:100:5: error: no matching function\n").arg(root));
		p = find(ps, root + QStringLiteral("/src/main.cpp"));
		QCOMPARE(p.diagnostic.line, 0);
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("Qt (QtCore)")), qPrintable(p.diagnostic.message));
		QVERIFY(p.diagnostic.message.contains(QStringLiteral("Demo (CMake project)")));

		// Linking: no file in the output, so the target's line in CMakeLists.txt.
		ps = run(QStringLiteral("FAILED: app\nUndefined symbols for architecture arm64:\n  \"foo()\", referenced from:\n      _main in main.cpp.o\nld: symbol(s) not found\n"));
		p = find(ps, root + QStringLiteral("/CMakeLists.txt"));
		QCOMPARE(p.diagnostic.line, 2);
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("foo()")) && p.diagnostic.message.contains(QStringLiteral("target_link_libraries(app")), qPrintable(p.diagnostic.message));

		// Node: a stack trace through node_modules, and a module that is not installed.
		ps = run(QStringLiteral("TypeError: x is not a function\n    at run (%1/node_modules/lib/index.js:1:20)\n    at Object.<anonymous> (%1/app.js:10:5)\n").arg(root));
		p = find(ps, root + QStringLiteral("/app.js"));
		QCOMPARE(p.diagnostic.line, 9);
		QVERIFY2(p.diagnostic.message.contains(QStringLiteral("lib (npm package)")), qPrintable(p.diagnostic.message));
		QCOMPARE(p.diagnostic.endCharacter, 7); // the word "run"
		ps = run(QStringLiteral("Error: Cannot find module 'left-pad'\nRequire stack:\n- %1/app.js\n").arg(root));
		p = find(ps, root + QStringLiteral("/app.js"));
		QCOMPARE(p.diagnostic.line, 1);
		QVERIFY(p.diagnostic.message.contains(QStringLiteral("npm install left-pad")));

		QCOMPARE(ProblemExplain::packageOf(QStringLiteral("/x/.cargo/registry/src/index.crates.io-6f17d22bba15001f/serde-1.0.200/src/de.rs"), root), QStringLiteral("serde (Rust crate)"));
		QCOMPARE(ProblemExplain::packageOf(root + QStringLiteral("/src/main.cpp"), root), QStringLiteral("Demo (CMake project)"));
		QCOMPARE(ProblemExplain::packageOf(QStringLiteral("/opt/homebrew/Cellar/python@3.15/3.15.2/Frameworks/Python.framework/Versions/3.15/lib/python3.15/json/decoder.py"), root),
			QStringLiteral("json (Python standard library)"));
	}
};

QTEST_GUILESS_MAIN(TestProject)
#include "tst_project.moc"
