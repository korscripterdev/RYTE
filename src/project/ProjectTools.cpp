#include "project/ProjectTools.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "python/PythonEnv.h"
#include "editor/Languages.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>

namespace ProjectTools {

namespace {

bool exists(const QString &root, const QString &name)
{
	return QFileInfo::exists(root + QLatin1Char('/') + name);
}

bool hasGlob(const QString &root, const QStringList &globs)
{
	return !QDir(root).entryList(globs, QDir::Files).isEmpty();
}

QString python()
{
	// The interpreter selected with "Python: Select Interpreter" (or the best guess).
	const QString found = PythonEnv::interpreter();
	return found.isEmpty() ? QStringLiteral("python") : quote(QDir::toNativeSeparators(found));
}

bool isGradle(const QString &root)
{
	return exists(root, QStringLiteral("gradlew")) || exists(root, QStringLiteral("build.gradle")) || exists(root, QStringLiteral("build.gradle.kts"))
		|| exists(root, QStringLiteral("settings.gradle")) || exists(root, QStringLiteral("settings.gradle.kts"));
}

bool isDotNet(const QString &root)
{
	return hasGlob(root, { QStringLiteral("*.sln"), QStringLiteral("*.slnx"), QStringLiteral("*.csproj"), QStringLiteral("*.fsproj") });
}

bool isPython(const QString &root)
{
	return exists(root, QStringLiteral("pyproject.toml")) || exists(root, QStringLiteral("requirements.txt")) || exists(root, QStringLiteral("setup.py"))
		|| exists(root, QStringLiteral("main.py"));
}

bool useNinja()
{
	if (Env::findTool(QStringLiteral("ninja")).isEmpty()) {
		return false;
	}
	// On Windows, Ninja + MSVC only works from a developer prompt; otherwise let CMake pick Visual Studio.
	if (Env::isWindows() && Env::findTool(QStringLiteral("cl")).isEmpty()
		&& Env::findTool(QStringLiteral("clang++")).isEmpty() && Env::findTool(QStringLiteral("g++")).isEmpty()) {
		return false;
	}
	return true;
}

} // namespace

QString quote(const QString &path)
{
	return QLatin1Char('"') + QDir::toNativeSeparators(path) + QLatin1Char('"');
}

QStringList detectSystems(const QString &root)
{
	QStringList systems;
	if (root.isEmpty()) {
		return systems;
	}
	if (exists(root, QStringLiteral("CMakeLists.txt"))) {
		systems << QStringLiteral("CMake");
	}
	if (isGradle(root)) {
		systems << (exists(root, QStringLiteral("build.gradle.kts")) || exists(root, QStringLiteral("settings.gradle.kts"))
				? QStringLiteral("Gradle (Kotlin DSL)")
				: QStringLiteral("Gradle"));
	}
	if (exists(root, QStringLiteral("pom.xml"))) {
		systems << QStringLiteral("Maven");
	}
	if (isDotNet(root)) {
		systems << QStringLiteral(".NET");
	}
	if (isPython(root)) {
		systems << QStringLiteral("Python");
	}
	return systems;
}

QString gradleCommand(const QString &root)
{
	if (!Settings::boolValue("run.gradle.useWrapper")) {
		return QStringLiteral("gradle");
	}
	if (Env::isWindows() && exists(root, QStringLiteral("gradlew.bat"))) {
		return QStringLiteral("gradlew.bat");
	}
	if (exists(root, QStringLiteral("gradlew"))) {
		return QStringLiteral("./gradlew");
	}
	return QStringLiteral("gradle");
}

QString commandFor(const QString &root, Action action, QString *cwd)
{
	if (cwd) {
		*cwd = root;
	}
	if (root.isEmpty()) {
		return {};
	}
	if (exists(root, QStringLiteral("CMakeLists.txt"))) {
		const QString generator = Settings::stringValue("run.cmake.generator");
		const bool ninja = generator == QLatin1String("ninja") || (generator == QLatin1String("auto") && useNinja());
		const QString type = Settings::stringValue("run.cmake.buildType");
		QString dir = Settings::stringValue("run.cmake.buildDirectory").trimmed();
		if (dir.isEmpty()) {
			dir = QStringLiteral("build");
		}
		const QString qdir = quote(dir);
		QString extra;
		for (const QString &arg : Settings::listValue("run.cmake.configureArgs")) {
			extra += QLatin1Char(' ') + arg;
		}
		const QString configure = QStringLiteral("cmake -S . -B %1 %2-DCMAKE_BUILD_TYPE=%3 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON%4")
			.arg(qdir, ninja ? QStringLiteral("-G Ninja ") : QString(), type, extra);
		const QString build = QStringLiteral("cmake --build %1 --config %2").arg(qdir, type);
		switch (action) {
		case Action::Build:
		case Action::Run:
			return configure + QStringLiteral(" && ") + build;
		case Action::Test:
			return configure + QStringLiteral(" && ") + build + QStringLiteral(" && ctest --test-dir %1 -C %2 --output-on-failure").arg(qdir, type);
		case Action::Clean:
			return QStringLiteral("cmake --build %1 --target clean").arg(qdir);
		}
	}
	if (isGradle(root)) {
		QString gradle = gradleCommand(root);
		const QStringList extra = Settings::listValue("run.gradle.extraArgs");
		const QString args = extra.isEmpty() ? QString() : QLatin1Char(' ') + extra.join(QLatin1Char(' '));
		switch (action) {
		case Action::Build: return gradle + QStringLiteral(" build") + args;
		case Action::Run: return gradle + QStringLiteral(" run") + args;
		case Action::Test: return gradle + QStringLiteral(" test") + args;
		case Action::Clean: return gradle + QStringLiteral(" clean") + args;
		}
	}
	if (exists(root, QStringLiteral("pom.xml"))) {
		switch (action) {
		case Action::Build: return QStringLiteral("mvn -q package");
		case Action::Run: return QStringLiteral("mvn -q compile exec:java");
		case Action::Test: return QStringLiteral("mvn test");
		case Action::Clean: return QStringLiteral("mvn clean");
		}
	}
	if (isDotNet(root)) {
		switch (action) {
		case Action::Build: return QStringLiteral("dotnet build -c ") + Settings::stringValue("run.dotnet.configuration");
		case Action::Run: return QStringLiteral("dotnet run -c ") + Settings::stringValue("run.dotnet.configuration");
		case Action::Test: return QStringLiteral("dotnet test -c ") + Settings::stringValue("run.dotnet.configuration");
		case Action::Clean: return QStringLiteral("dotnet clean");
		}
	}
	if (isPython(root)) {
		const QString py = python();
		switch (action) {
		case Action::Build:
			if (exists(root, QStringLiteral("requirements.txt"))) {
				return py + QStringLiteral(" -m pip install -r requirements.txt");
			}
			return py + QStringLiteral(" -m pip install -e .");
		case Action::Run:
			return exists(root, QStringLiteral("main.py")) ? py + QStringLiteral(" main.py") : QString();
		case Action::Test:
			return py + QStringLiteral(" -m pytest");
		case Action::Clean:
			return {};
		}
	}
	return {};
}

QString runFileCommand(const QString &filePath, const QString &root, QString *cwd)
{
	const QFileInfo fi(filePath);
	*cwd = fi.absolutePath();
	const LanguageDef &lang = Languages::forFile(filePath);
	const QString outDir = (root.isEmpty() ? fi.absolutePath() : root) + QStringLiteral("/build/ryte-run");
	const QString platform = Env::isWindows() ? QStringLiteral("windows") : Env::isMac() ? QStringLiteral("mac") : QStringLiteral("linux");
	for (const RunRule &rule : lang.run) {
		if (!rule.platform.isEmpty() && rule.platform != platform && !(rule.platform == QLatin1String("unix") && !Env::isWindows())) {
			continue;
		}
		if (!rule.extension.isEmpty() && rule.extension.compare(fi.suffix(), Qt::CaseInsensitive) != 0) {
			continue;
		}
		if (!rule.tool.isEmpty() && Env::findTool(rule.tool).isEmpty()) {
			continue;
		}
		QDir().mkpath(outDir);
		const QString exe = outDir + QLatin1Char('/') + fi.completeBaseName() + (Env::isWindows() ? QStringLiteral(".exe") : QString());
		QString command = rule.command;
		command.replace(QStringLiteral("${file}"), quote(filePath));
		command.replace(QStringLiteral("${fileDir}"), quote(fi.absolutePath()));
		command.replace(QStringLiteral("${fileBase}"), fi.completeBaseName());
		command.replace(QStringLiteral("${outDir}"), quote(outDir));
		command.replace(QStringLiteral("${exe}"), quote(exe));
		command = applySettingsVariables(command);
		command.replace(QStringLiteral("${jar}"), quote(outDir + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".jar")));
		return command;
	}
	return {};
}


QString applySettingsVariables(QString command)
{
	if (command.contains(QLatin1String("${python}"))) {
		QString py = python();
		const QStringList launch = Settings::listValue("python.terminal.launchArgs");
		if (!launch.isEmpty()) {
			py += QLatin1Char(' ') + launch.join(QLatin1Char(' '));
		}
		command.replace(QStringLiteral("${python}"), py);
	}
	const QString std = Settings::stringValue("run.cpp.standard");
	command.replace(QStringLiteral("${cppStd}"), std);
	command.replace(QStringLiteral("${cppStdMsvc}"), std == QLatin1String("c++23") ? QStringLiteral("c++latest") : std);
	command.replace(QStringLiteral("${cflags}"), Settings::listValue("run.cpp.extraFlags").join(QLatin1Char(' ')));
	// Collapse the double spaces left by empty variables.
	static const QRegularExpression spaces(QStringLiteral("  +"));
	command.replace(spaces, QStringLiteral(" "));
	return command;
}

QString findBuiltExecutable(const QString &root)
{
	QString dirName = Settings::stringValue("run.cmake.buildDirectory").trimmed();
	const QString buildDir = QDir(root).filePath(dirName.isEmpty() ? QStringLiteral("build") : dirName);
	QString best;
	QDateTime newest;
	QDirIterator it(buildDir, QDir::Files | QDir::Executable, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		const QFileInfo fi = it.fileInfo();
		if (path.contains(QLatin1String("CMakeFiles")) || path.contains(QLatin1String("/_deps/")) || path.contains(QLatin1String("ryte-run"))) {
			continue;
		}
		if (Env::isWindows() && fi.suffix().toLower() != QLatin1String("exe")) {
			continue;
		}
		if (!Env::isWindows() && (!fi.suffix().isEmpty() && fi.suffix() != QLatin1String("app"))) {
			continue;
		}
		if (newest.isNull() || fi.lastModified() > newest) {
			newest = fi.lastModified();
			best = path;
		}
	}
	return best;
}

QList<ToolInfo> knownTools()
{
	return {
		{ "git", "Git", { "git" }, { "--version" }, {}, {} },
		{ "python", "Python", Env::isWindows() ? QStringList { "python", "py" } : QStringList { "python3", "python" }, { "--version" }, {}, {} },
		{ "java", QCoreApplication::translate("ProjectTools", "Java (JDK)"), { "java" }, { "-version" }, {}, {} },
		{ "kotlinc", QCoreApplication::translate("ProjectTools", "Kotlin compiler"), { "kotlinc" }, { "-version" }, {}, {} },
		{ "gradle", "Gradle", { "gradle" }, { "--version" }, {}, {} },
		{ "mvn", "Maven", { "mvn" }, { "--version" }, {}, {} },
		{ "dotnet", ".NET SDK (C#)", { "dotnet" }, { "--version" }, {}, {} },
		{ "cmake", "CMake", { "cmake" }, { "--version" }, {}, {} },
		{ "ninja", "Ninja", { "ninja" }, { "--version" }, {}, {} },
		{ "clang", "Clang", { "clang++", "clang" }, { "--version" }, {}, {} },
		{ "gcc", "GCC", { "g++", "gcc" }, { "--version" }, {}, {} },
		{ "cl", "MSVC (cl)", { "cl" }, {}, {}, {} },
		{ "clangd", "clangd", { "clangd" }, { "--version" }, {}, {} },
		{ "node", "Node.js", { "node" }, { "--version" }, {}, {} },
	};
}

QList<BuildTask> parseGradleTasks(const QString &output)
{
	// Build tasks
	// -----------
	// assemble - Assembles the outputs of this project.
	QList<BuildTask> out;
	QString group;
	const QStringList lines = output.split(QLatin1Char('\n'));
	static const QRegularExpression dashes(QStringLiteral("^-{3,}\\s*$"));
	static const QRegularExpression task(QStringLiteral("^([A-Za-z0-9_:.\\-]+)(?:\\s+-\\s+(.*))?$"));
	for (int i = 0; i < lines.size(); ++i) {
		const QString l = lines.at(i).trimmed();
		if (i + 1 < lines.size() && dashes.match(lines.at(i + 1)).hasMatch() && !l.isEmpty()) {
			group = l.endsWith(QLatin1String(" tasks")) ? l.chopped(6) : l;
			++i;
			continue;
		}
		if (group.isEmpty() || l.isEmpty() || group.startsWith(QLatin1String("Rules")) || l.startsWith(QLatin1String("To see"))) {
			continue;
		}
		if (const QRegularExpressionMatch m = task.match(l); m.hasMatch()) {
			out << BuildTask { m.captured(1), group, m.captured(2).trimmed() };
		}
	}
	return out;
}

QList<BuildTask> mavenGoals()
{
	return {
		{ QStringLiteral("clean"), QStringLiteral("Lifecycle"), QStringLiteral("Delete target/") },
		{ QStringLiteral("validate"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("compile"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("test"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("package"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("verify"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("install"), QStringLiteral("Lifecycle"), QStringLiteral("Into the local repository (~/.m2)") },
		{ QStringLiteral("clean package"), QStringLiteral("Lifecycle"), QString() },
		{ QStringLiteral("dependency:tree"), QStringLiteral("Plugins"), QString() },
		{ QStringLiteral("dependency:resolve"), QStringLiteral("Plugins"), QString() },
		{ QStringLiteral("versions:display-dependency-updates"), QStringLiteral("Plugins"), QString() },
		{ QStringLiteral("exec:java"), QStringLiteral("Plugins"), QString() },
		{ QStringLiteral("spring-boot:run"), QStringLiteral("Plugins"), QString() },
	};
}

}
