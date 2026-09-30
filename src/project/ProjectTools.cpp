#include "project/ProjectTools.h"

#include "core/Env.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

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
	const QString found = Env::findFirstTool(Env::isWindows()
			? QStringList { QStringLiteral("python"), QStringLiteral("py"), QStringLiteral("python3") }
			: QStringList { QStringLiteral("python3"), QStringLiteral("python") });
	return found.isEmpty() ? QStringLiteral("python") : QFileInfo(found).completeBaseName();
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
		const QString configure = QStringLiteral("cmake -S . -B build %1-DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
			.arg(useNinja() ? QStringLiteral("-G Ninja ") : QString());
		switch (action) {
		case Action::Build:
		case Action::Run:
			return configure + QStringLiteral(" && cmake --build build --config Debug");
		case Action::Test:
			return configure + QStringLiteral(" && cmake --build build --config Debug && ctest --test-dir build -C Debug --output-on-failure");
		case Action::Clean:
			return QStringLiteral("cmake --build build --target clean");
		}
	}
	if (isGradle(root)) {
		const QString gradle = gradleCommand(root);
		switch (action) {
		case Action::Build: return gradle + QStringLiteral(" build");
		case Action::Run: return gradle + QStringLiteral(" run");
		case Action::Test: return gradle + QStringLiteral(" test");
		case Action::Clean: return gradle + QStringLiteral(" clean");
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
		case Action::Build: return QStringLiteral("dotnet build");
		case Action::Run: return QStringLiteral("dotnet run");
		case Action::Test: return QStringLiteral("dotnet test");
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
	const QString ext = fi.suffix().toLower();
	const QString file = quote(filePath);
	*cwd = fi.absolutePath();
	const QString outDir = (root.isEmpty() ? fi.absolutePath() : root) + QStringLiteral("/build/ryte-run");

	if (ext == QLatin1String("py") || ext == QLatin1String("pyw")) {
		return python() + QLatin1Char(' ') + file;
	}
	if (ext == QLatin1String("java")) {
		return QStringLiteral("java ") + file;
	}
	if (ext == QLatin1String("kts") && !fi.fileName().endsWith(QLatin1String(".gradle.kts"))) {
		return QStringLiteral("kotlinc -script ") + file;
	}
	if (ext == QLatin1String("kt")) {
		const QString jar = quote(outDir + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".jar"));
		QDir().mkpath(outDir);
		return QStringLiteral("kotlinc %1 -include-runtime -d %2 && java -jar %2").arg(file, jar);
	}
	if (ext == QLatin1String("cs")) {
		return QStringLiteral("dotnet run ") + file;
	}
	if (ext == QLatin1String("groovy") || ext == QLatin1String("gvy")) {
		return QStringLiteral("groovy ") + file;
	}
	if (ext == QLatin1String("go")) {
		return QStringLiteral("go run ") + file;
	}
	if (ext == QLatin1String("js") || ext == QLatin1String("mjs")) {
		return QStringLiteral("node ") + file;
	}
	if (ext == QLatin1String("sh")) {
		return QStringLiteral("bash ") + file;
	}
	if (ext == QLatin1String("ps1")) {
		return QStringLiteral("powershell -NoProfile -ExecutionPolicy Bypass -File ") + file;
	}
	if (ext == QLatin1String("bat") || ext == QLatin1String("cmd")) {
		return file;
	}
	if (ext == QLatin1String("c") || ext == QLatin1String("cpp") || ext == QLatin1String("cc") || ext == QLatin1String("cxx")) {
		QDir().mkpath(outDir);
		const bool isC = ext == QLatin1String("c");
		const QString exe = outDir + QLatin1Char('/') + fi.completeBaseName() + (Env::isWindows() ? QStringLiteral(".exe") : QString());
		const QString clang = Env::findTool(isC ? QStringLiteral("clang") : QStringLiteral("clang++"));
		const QString gcc = Env::findTool(isC ? QStringLiteral("gcc") : QStringLiteral("g++"));
		const QString compiler = !clang.isEmpty() ? QFileInfo(clang).completeBaseName() : (!gcc.isEmpty() ? QFileInfo(gcc).completeBaseName() : QString());
		if (!compiler.isEmpty()) {
			return QStringLiteral("%1 %2 -g -O0 %3 -o %4 && %4").arg(compiler, isC ? QStringLiteral("-std=c17") : QStringLiteral("-std=c++20"), file, quote(exe));
		}
		if (Env::isWindows() && !Env::findTool(QStringLiteral("cl")).isEmpty()) {
			return QStringLiteral("cl /nologo /EHsc /std:c++20 /Zi %1 /Fo%2\\ /Fe%3 && %3")
				.arg(file, quote(outDir), quote(exe));
		}
		return QStringLiteral("echo No C/C++ compiler found. Install clang, gcc or Visual Studio Build Tools.");
	}
	return {};
}

QString findBuiltExecutable(const QString &root)
{
	const QString buildDir = root + QStringLiteral("/build");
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
		{ "java", "Java (JDK)", { "java" }, { "-version" }, {}, {} },
		{ "kotlinc", "Kotlin compiler", { "kotlinc" }, { "-version" }, {}, {} },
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

}
