#include "core/EditorConfig.h"
#include "debug/LaunchConfig.h"
#include "project/ProjectScripts.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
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
};

QTEST_GUILESS_MAIN(TestProject)
#include "tst_project.moc"
