#include "lsp/LanguageServers.h"
#include "core/Workspace.h"

#include "core/Env.h"
#include "editor/Languages.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QSettings>

#include "core/Settings.h"
#include "remote/ExecTarget.h"
#include "python/PythonEnv.h"
#include <QStandardPaths>
#include <QSysInfo>

namespace {

QString exe(const QString &name)
{
	return Env::isWindows() ? name + QStringLiteral(".exe") : name;
}

QString findFileRecursive(const QString &root, const QString &fileName)
{
	QDirIterator it(root, { fileName }, QDir::Files, QDirIterator::Subdirectories);
	return it.hasNext() ? it.next() : QString();
}

QString findCompileCommandsDir(const QString &root)
{
	if (QFileInfo::exists(root + QStringLiteral("/compile_commands.json"))) {
		return {};
	}
	// Several builds (debug, release, a preset per platform) each write one. The first one found was
	// arbitrary, and a build without tests left the test files with no flags: clangd then guessed
	// and reported missing Qt headers. Take the most complete one, then the newest.
	QString best;
	qsizetype bestCount = -1;
	QDateTime bestTime;
	QDirIterator it(root + QStringLiteral("/build"), { QStringLiteral("compile_commands.json") }, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		if (path.contains(QLatin1String("/_deps/"))) {
			continue;
		}
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const qsizetype count = f.read(256LL * 1024 * 1024).count("\"file\"");
		const QDateTime time = QFileInfo(path).lastModified();
		if (count > bestCount || (count == bestCount && time > bestTime)) {
			best = QFileInfo(path).absolutePath();
			bestCount = count;
			bestTime = time;
		}
	}
	return best;
}

QString platformTag()
{
	if (Env::isWindows()) {
		return QStringLiteral("windows");
	}
	if (Env::isMac()) {
		return QStringLiteral("mac");
	}
	return QStringLiteral("linux");
}

// Servers that need nothing special: found on PATH, or installed with npm / go,
// or downloaded from a GitHub release.
struct GenericServer
{
	const char *id;
	const char *name;
	const char *requirement;
	QStringList commands;  // executable names to look for
	QStringList arguments;
	QStringList npm;       // packages for "npm install"
	QString goPackage;     // for "go install"
	QString release;       // "rust-analyzer" / "lua-language-server": GitHub release download
	QString installDir;    // shared install folder (several servers from one npm package)
};

const QList<GenericServer> &genericServers()
{
	static const QList<GenericServer> servers = {
		{ "typescript", "typescript-language-server (JavaScript / TypeScript)", "Node.js 18+", { QStringLiteral("typescript-language-server") },
			{ QStringLiteral("--stdio") }, { QStringLiteral("typescript-language-server"), QStringLiteral("typescript") }, {}, {}, {} },
		{ "html", "vscode-html-language-server (HTML)", "Node.js 18+", { QStringLiteral("vscode-html-language-server") }, { QStringLiteral("--stdio") },
			{ QStringLiteral("vscode-langservers-extracted") }, {}, {}, QStringLiteral("web") },
		{ "css", "vscode-css-language-server (CSS / SCSS)", "Node.js 18+", { QStringLiteral("vscode-css-language-server") }, { QStringLiteral("--stdio") },
			{ QStringLiteral("vscode-langservers-extracted") }, {}, {}, QStringLiteral("web") },
		{ "json", "vscode-json-language-server (JSON)", "Node.js 18+", { QStringLiteral("vscode-json-language-server") }, { QStringLiteral("--stdio") },
			{ QStringLiteral("vscode-langservers-extracted") }, {}, {}, QStringLiteral("web") },
		{ "bash", "bash-language-server (Bash / Zsh)", "Node.js 18+", { QStringLiteral("bash-language-server") }, { QStringLiteral("start") },
			{ QStringLiteral("bash-language-server") }, {}, {}, {} },
		{ "yaml", "yaml-language-server (YAML)", "Node.js 18+", { QStringLiteral("yaml-language-server") }, { QStringLiteral("--stdio") },
			{ QStringLiteral("yaml-language-server") }, {}, {}, {} },
		{ "php", "Intelephense (PHP)", "Node.js 18+", { QStringLiteral("intelephense") }, { QStringLiteral("--stdio") }, { QStringLiteral("intelephense") }, {}, {}, {} },
		{ "dockerfile", "dockerfile-language-server (Dockerfile)", "Node.js 18+", { QStringLiteral("docker-langserver") }, { QStringLiteral("--stdio") },
			{ QStringLiteral("dockerfile-language-server-nodejs") }, {}, {}, {} },
		{ "go", "gopls (Go)", "Go 1.21+", { QStringLiteral("gopls") }, {}, {}, QStringLiteral("golang.org/x/tools/gopls@latest"), {}, {} },
		{ "rust", "rust-analyzer (Rust)", "Rust (rustup / cargo)", { QStringLiteral("rust-analyzer") }, {}, {}, {}, QStringLiteral("rust-analyzer"), {} },
		{ "lua", "lua-language-server (Lua)", "", { QStringLiteral("lua-language-server") }, {}, {}, {}, QStringLiteral("lua-language-server"), {} },
		{ "swift", "SourceKit-LSP (Swift)", "Xcode or the Swift toolchain", { QStringLiteral("sourcekit-lsp") }, {}, {}, {}, {}, {} },
		{ "dart", "Dart Analysis Server (Dart / Flutter)", "Dart or Flutter SDK", { QStringLiteral("dart") },
			{ QStringLiteral("language-server"), QStringLiteral("--protocol=lsp") }, {}, {}, {}, {} },
		{ "zig", "ZLS (Zig)", "zls on PATH", { QStringLiteral("zls") }, {}, {}, {}, {}, {} },
	};
	return servers;
}

const GenericServer *genericServer(const QString &id)
{
	for (const GenericServer &g : genericServers()) {
		if (id == QLatin1String(g.id)) {
			return &g;
		}
	}
	return nullptr;
}

// Where a generic server's files are (or will be) installed.
QString genericDir(const GenericServer &g)
{
	return LanguageServers::installRoot() + QLatin1Char('/') + (g.installDir.isEmpty() ? QString::fromLatin1(g.id) : g.installDir);
}

QString rustTarget()
{
	const QString arch = QSysInfo::currentCpuArchitecture().contains(QLatin1String("arm")) ? QStringLiteral("aarch64") : QStringLiteral("x86_64");
	if (Env::isWindows()) {
		return arch + QStringLiteral("-pc-windows-msvc");
	}
	if (Env::isMac()) {
		return arch + QStringLiteral("-apple-darwin");
	}
	return arch + QStringLiteral("-unknown-linux-gnu");
}

} // namespace

LanguageServers &LanguageServers::instance()
{
	static LanguageServers servers;
	return servers;
}

LanguageServers::LanguageServers()
{
	connectSettings();
}

namespace {
QHash<QString, ExtensionServer> &extensionServers()
{
	static QHash<QString, ExtensionServer> servers;
	return servers;
}
}

void LanguageServers::setExtensionServers(const QList<ExtensionServer> &servers)
{
	QHash<QString, ExtensionServer> &all = extensionServers();
	QStringList changed;
	for (const ExtensionServer &s : servers) {
		if (!all.contains(s.id) || all.value(s.id).program != s.program || all.value(s.id).arguments != s.arguments) {
			changed << s.id;
		}
	}
	all.clear();
	for (const ExtensionServer &s : servers) {
		all.insert(s.id, s);
	}
	for (const QString &id : changed) {
		if (instance().m_clients.value(id)) {
			instance().restart(id);
		}
	}
}

QList<ServerSpec> LanguageServers::specs()
{
	QList<ServerSpec> specs {
		{ "clangd", "clangd (C / C++ / Objective-C)", "" },
		{ "python", "basedpyright (Python)", "Python 3.8+" },
		{ "csharp", "csharp-ls (C#)", ".NET SDK 8+" },
		{ "java", "Eclipse JDT Language Server (Java / Gradle / Maven)", "Java 21+" },
		{ "kotlin", "Kotlin Language Server (Kotlin / Gradle KTS)", "Java 11+" },
	};
	for (const GenericServer &g : genericServers()) {
		specs << ServerSpec { QString::fromLatin1(g.id), QString::fromLatin1(g.name), QString::fromLatin1(g.requirement) };
	}
	for (const ExtensionServer &s : std::as_const(extensionServers())) {
		specs << ServerSpec { s.id, s.name, QString() };
	}
	return specs;
}

QString LanguageServers::serverForLanguage(const QString &languageId)
{
	for (const ExtensionServer &s : std::as_const(extensionServers())) {
		if (s.languages.contains(languageId)) {
			return s.id;
		}
	}
	return Languages::byId(languageId).server;
}

QString LanguageServers::installRoot()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/servers");
	QDir().mkpath(dir);
	return dir;
}

bool LanguageServers::autoInstall() const
{
	return Settings::boolValue("languageServers.autoInstall");
}

void LanguageServers::setAutoInstall(bool enabled)
{
	Settings::setValue(QStringLiteral("languageServers.autoInstall"), enabled);
}

void LanguageServers::setWorkspace(const QString &rootPath)
{
	if (QDir::cleanPath(rootPath) == QDir::cleanPath(m_root)) {
		return;
	}
	stopAll();
	m_root = rootPath;
	m_failed.clear();
}

void LanguageServers::restartAll()
{
	stopAll();
	m_failed.clear();
}

void LanguageServers::stopAll()
{
	for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
		if (it.value()) {
			it.value()->shutdown();
			it.value()->deleteLater();
		}
	}
	m_clients.clear();
}

QString LanguageServers::statusFor(const QString &serverId) const
{
	return m_status.value(serverId, QStringLiteral("idle"));
}

QString LanguageServers::statusText(const QString &serverId) const
{
	const QString state = statusFor(serverId);
	const QString detail = m_statusDetail.value(serverId);
	if (state == QLatin1String("ready")) {
		return tr("ready");
	}
	if (state == QLatin1String("starting")) {
		return tr("starting");
	}
	if (state == QLatin1String("installing")) {
		return tr("installing…");
	}
	if (state == QLatin1String("not-installed")) {
		return tr("not installed");
	}
	if (state == QLatin1String("stopped")) {
		return tr("stopped: %1").arg(detail);
	}
	if (state == QLatin1String("install-failed")) {
		return tr("install failed: %1").arg(detail);
	}
	return tr("idle");
}

void LanguageServers::setStatus(const QString &serverId, const QString &status, const QString &detail)
{
	m_status[serverId] = status;
	m_statusDetail[serverId] = detail;
	emit statusChanged(serverId, status);
}

bool LanguageServers::remoteCommand(const QString &serverId, QStringList *commands, QStringList *arguments) const
{
	if (extensionServers().contains(serverId)) {
		const ExtensionServer &s = extensionServers()[serverId];
		*commands = { QFileInfo(s.program).fileName() };
		*arguments = s.arguments;
		return true;
	}
	if (const GenericServer *g = genericServer(serverId)) {
		*commands = g->commands;
		*arguments = g->arguments;
		return true;
	}
	if (serverId == QLatin1String("clangd")) {
		*commands = { QStringLiteral("clangd") };
		*arguments = { QStringLiteral("--header-insertion-decorators=false"), QStringLiteral("--completion-style=") + Settings::stringValue("clangd.completionStyle"),
			QStringLiteral("--header-insertion=") + Settings::stringValue("clangd.headerInsertion") };
		if (Settings::boolValue("clangd.backgroundIndex")) *arguments << QStringLiteral("--background-index");
		if (Settings::boolValue("clangd.clangTidy")) *arguments << QStringLiteral("--clang-tidy");
		return true;
	}
	if (serverId == QLatin1String("python")) {
		*commands = { QStringLiteral("basedpyright-langserver"), QStringLiteral("pyright-langserver") };
		*arguments = { QStringLiteral("--stdio") };
		return true;
	}
	if (serverId == QLatin1String("csharp")) {
		*commands = { QStringLiteral("csharp-ls") };
		arguments->clear();
		return true;
	}
	return false; // Java (JDT LS) is a folder of jars set up here; it runs on this computer only
}

bool LanguageServers::resolve(const QString &serverId, QString *program, QStringList *arguments) const
{
	if (extensionServers().contains(serverId)) {
		const ExtensionServer &s = extensionServers()[serverId];
		*program = QFileInfo(s.program).isAbsolute() ? s.program : Env::findTool(s.program);
		*arguments = s.arguments;
		return !program->isEmpty() && QFileInfo::exists(*program);
	}
	const QString dir = installRoot() + QLatin1Char('/') + serverId;
	const QString custom = Settings::stringValue(QStringLiteral("languageServers.%1.path").arg(serverId).toUtf8().constData());

	if (const GenericServer *g = genericServer(serverId)) {
		QString path = custom;
		if (path.isEmpty()) {
			path = Env::findFirstTool(g->commands);
		}
		const QString gdir = genericDir(*g);
		if (path.isEmpty() && !g->npm.isEmpty()) {
			const QString bin = gdir + QStringLiteral("/node_modules/.bin/") + g->commands.first() + (Env::isWindows() ? QStringLiteral(".cmd") : QString());
			if (QFileInfo::exists(bin)) {
				path = bin;
			}
		}
		if (path.isEmpty() && (!g->goPackage.isEmpty() || g->release == QLatin1String("rust-analyzer"))) {
			const QString bin = gdir + QLatin1Char('/') + exe(g->commands.first());
			if (QFileInfo::exists(bin)) {
				path = bin;
			}
		}
		if (path.isEmpty() && g->release == QLatin1String("lua-language-server")) {
			const QString bin = gdir + QStringLiteral("/bin/") + exe(g->commands.first());
			if (QFileInfo::exists(bin)) {
				path = bin;
			}
		}
		if (path.isEmpty()) {
			return false;
		}
		if (path.endsWith(QLatin1String(".cmd"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".bat"), Qt::CaseInsensitive)) {
			*program = QStringLiteral("cmd.exe");
			*arguments = QStringList { QStringLiteral("/c"), QDir::toNativeSeparators(path) } + g->arguments;
		} else {
			*program = path;
			*arguments = g->arguments;
		}
		return true;
	}

	if (serverId == QLatin1String("clangd")) {
		QString path = custom;
		if (path.isEmpty()) {
			path = Env::findTool(QStringLiteral("clangd"));
		}
		if (path.isEmpty() && QDir(dir).exists()) {
			path = findFileRecursive(dir, exe(QStringLiteral("clangd")));
		}
		if (path.isEmpty()) {
			return false;
		}
		*program = path;
		*arguments = { QStringLiteral("--header-insertion-decorators=false"),
			QStringLiteral("--completion-style=") + Settings::stringValue("clangd.completionStyle"),
			QStringLiteral("--header-insertion=") + Settings::stringValue("clangd.headerInsertion") };
		if (Settings::boolValue("clangd.backgroundIndex")) {
			*arguments << QStringLiteral("--background-index");
		}
		if (Settings::boolValue("clangd.clangTidy")) {
			*arguments << QStringLiteral("--clang-tidy");
		}
		const QString configuredDir = Settings::stringValue("clangd.compileCommandsDir");
		const QString ccDir = configuredDir.isEmpty() ? findCompileCommandsDir(m_root) : QDir(m_root).absoluteFilePath(configuredDir);
		if (!ccDir.isEmpty()) {
			*arguments << QStringLiteral("--compile-commands-dir=") + ccDir;
		}
		return true;
	}

	if (serverId == QLatin1String("python")) {
		QString path = custom;
		if (path.isEmpty()) {
			path = Env::findFirstTool({ QStringLiteral("basedpyright-langserver"), QStringLiteral("pyright-langserver") });
		}
		if (path.isEmpty()) {
			const QString venvBin = dir + (Env::isWindows() ? QStringLiteral("/venv/Scripts/") : QStringLiteral("/venv/bin/"));
			const QString candidate = venvBin + exe(QStringLiteral("basedpyright-langserver"));
			if (QFileInfo::exists(candidate)) {
				path = candidate;
			}
		}
		if (path.isEmpty()) {
			return false;
		}
		*program = path;
		*arguments = { QStringLiteral("--stdio") };
		return true;
	}

	if (serverId == QLatin1String("csharp")) {
		QString path = custom;
		if (path.isEmpty()) {
			path = Env::findTool(QStringLiteral("csharp-ls"));
		}
		if (path.isEmpty() && QFileInfo::exists(dir + QLatin1Char('/') + exe(QStringLiteral("csharp-ls")))) {
			path = dir + QLatin1Char('/') + exe(QStringLiteral("csharp-ls"));
		}
		if (path.isEmpty()) {
			return false;
		}
		*program = path;
		arguments->clear();
		return true;
	}

	if (serverId == QLatin1String("java")) {
		const QString javaHome = Settings::stringValue("java.home");
		const QString homeJava = javaHome + (Env::isWindows() ? QStringLiteral("/bin/java.exe") : QStringLiteral("/bin/java"));
		const QString java = !javaHome.isEmpty() && QFileInfo::exists(homeJava) ? homeJava : Env::findTool(QStringLiteral("java"));
		if (java.isEmpty()) {
			return false;
		}
		const QStringList launchers = QDir(dir + QStringLiteral("/plugins")).entryList({ QStringLiteral("org.eclipse.equinox.launcher_*.jar") }, QDir::Files);
		if (launchers.isEmpty()) {
			return false;
		}
		QString config = dir + QStringLiteral("/config_") + (Env::isWindows() ? QStringLiteral("win") : platformTag());
		if (QSysInfo::currentCpuArchitecture().contains(QLatin1String("arm")) && QFileInfo::exists(config + QStringLiteral("_arm"))) {
			config += QStringLiteral("_arm");
		}
		const QString data = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/jdtls/")
			+ QString::number(qHash(m_root), 16);
		QDir().mkpath(data);
		*program = java;
		*arguments = {
			QStringLiteral("-Declipse.application=org.eclipse.jdt.ls.core.id1"),
			QStringLiteral("-Dosgi.bundles.defaultStartLevel=4"),
			QStringLiteral("-Declipse.product=org.eclipse.jdt.ls.core.product"),
			QStringLiteral("-Dlog.level=ALL"),
			QStringLiteral("-Xmx%1m").arg(qMax(256, Settings::intValue("java.memory"))),
			QStringLiteral("--add-modules=ALL-SYSTEM"),
			QStringLiteral("--add-opens"), QStringLiteral("java.base/java.util=ALL-UNNAMED"),
			QStringLiteral("--add-opens"), QStringLiteral("java.base/java.lang=ALL-UNNAMED"),
			QStringLiteral("-jar"), dir + QStringLiteral("/plugins/") + launchers.last(),
			QStringLiteral("-configuration"), config,
			QStringLiteral("-data"), data,
		};
		return true;
	}

	if (serverId == QLatin1String("kotlin")) {
		QString path = custom;
		if (path.isEmpty()) {
			path = Env::findTool(QStringLiteral("kotlin-language-server"));
		}
		if (path.isEmpty()) {
			const QString candidate = dir + QStringLiteral("/server/bin/kotlin-language-server") + (Env::isWindows() ? QStringLiteral(".bat") : QString());
			if (QFileInfo::exists(candidate)) {
				path = candidate;
			}
		}
		if (path.isEmpty()) {
			return false;
		}
		if (path.endsWith(QLatin1String(".bat"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".cmd"), Qt::CaseInsensitive)) {
			*program = QStringLiteral("cmd.exe");
			*arguments = { QStringLiteral("/c"), QDir::toNativeSeparators(path) };
		} else {
			*program = path;
			arguments->clear();
		}
		return true;
	}
	return false;
}

void LanguageServers::connectSettings()
{
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		for (const QString &id : m_clients.keys()) {
			const QString prefix = QStringLiteral("languageServers.%1.").arg(id);
			const bool restartNeeded = key.startsWith(prefix) || (id == QLatin1String("clangd") && key.startsWith(QLatin1String("clangd.")))
				|| (id == QLatin1String("java") && (key == QLatin1String("java.memory") || key == QLatin1String("java.home")));
			if (restartNeeded) {
				restart(id);
			} else if ((id == QLatin1String("python") && (key.startsWith(QLatin1String("python.analysis.")) || key == QLatin1String("python.defaultInterpreterPath")))
				|| (id == QLatin1String("java") && key.startsWith(QLatin1String("java.")))) {
				if (auto client = m_clients.value(id)) {
					client->notifyConfigurationChanged();
				}
			}
		}
	});
	connect(PythonEnv::notifier(), &PythonEnv::Notifier::interpreterChanged, this, [this] {
		if (auto client = m_clients.value(QStringLiteral("python"))) {
			client->notifyConfigurationChanged();
		}
	});
}

LspClient *LanguageServers::clientFor(const QString &languageId)
{
	const QString serverId = serverForLanguage(languageId);
	if (serverId.isEmpty() || m_root.isEmpty()) {
		return nullptr;
	}
	if (!Settings::boolValue(QStringLiteral("languageServers.%1.enabled").arg(serverId).toUtf8().constData())) {
		return nullptr;
	}
	if (auto client = m_clients.value(serverId)) {
		return client->isReady() ? client.data() : nullptr;
	}
	if (m_installing.contains(serverId) || m_failed.contains(serverId)) {
		return nullptr;
	}
	if (const auto target = ExecTarget::forFolder(m_root); target.kind != ExecTarget::Target::Local) {
		// The server runs on the host or in the container: nothing is resolved or installed here.
		if (target.active()) {
			startServer(serverId);
		}
		return nullptr;
	}
	QString program;
	QStringList args;
	if (resolve(serverId, &program, &args)) {
		startServer(serverId);
	} else if (autoInstall()) {
		install(serverId);
	} else {
		setStatus(serverId, QStringLiteral("not-installed"));
	}
	return nullptr;
}

void LanguageServers::startServer(const QString &serverId)
{
	QString program;
	QStringList args;
	const ExecTarget::Target target = ExecTarget::forFolder(m_root);
	if (target.active()) {
		QStringList commands;
		if (!remoteCommand(serverId, &commands, &args)) {
			setStatus(serverId, QStringLiteral("not-installed"), tr("not available on %1").arg(target.label));
			return;
		}
		args << Settings::listValue(QStringLiteral("languageServers.%1.args").arg(serverId).toUtf8().constData());
		// The first of the server's commands installed there; exit 127 (and say so) when none is.
		QStringList quoted;
		for (const QString &a : args) quoted << ExecTarget::shellQuote(a);
		QStringList tries;
		for (const QString &c : commands) {
			tries << QStringLiteral("command -v %1 >/dev/null 2>&1 && exec %1 %2").arg(ExecTarget::shellQuote(c), quoted.join(QLatin1Char(' ')));
		}
		tries << QStringLiteral("echo %1 >&2; exit 127").arg(ExecTarget::shellQuote(tr("%1 is not installed on %2").arg(commands.join(QStringLiteral(" / ")), target.label)));
		target.command(tries.join(QStringLiteral("; ")), m_root, false, &program, &args);
	} else {
		if (!resolve(serverId, &program, &args)) {
			setStatus(serverId, QStringLiteral("not-installed"));
			return;
		}
		args << Settings::listValue(QStringLiteral("languageServers.%1.args").arg(serverId).toUtf8().constData());
	}
	auto *client = new LspClient(serverId, program, args, m_root, this);
	client->setTarget(target);
	client->setConfigurationProvider([this, serverId](const QString &section) { return configurationFor(serverId, section); });
	if (serverId == QLatin1String("java")) {
		client->setInitializationOptions(QJsonObject { { "settings", configurationFor(serverId, QString()) } });
	}
	if (serverId == QLatin1String("java")) {
		// Load the java-debug plug-in (downloaded on first debug) into JDT LS.
		const QString debugDir = installRoot() + QStringLiteral("/java-debug");
		QJsonArray bundles;
		for (const QString &jar : QDir(debugDir).entryList({ QStringLiteral("com.microsoft.java.debug.plugin-*.jar") }, QDir::Files)) {
			bundles.append(QDir::toNativeSeparators(debugDir + QLatin1Char('/') + jar));
		}
		if (!bundles.isEmpty()) {
			client->setInitializationOptions(QJsonObject { { "bundles", bundles }, { "settings", configurationFor(serverId, QString()) } });
		}
	}
	client->setWorkspaceFolders(Workspace::paths());
	m_clients.insert(serverId, client);
	setStatus(serverId, QStringLiteral("starting"));
	emit logMessage(tr("Starting %1: %2 %3").arg(serverId, program, args.join(QLatin1Char(' '))));

	connect(client, &LspClient::ready, this, [this, serverId, client] {
		setStatus(serverId, QStringLiteral("ready"));
		emit clientReady(serverId, client);
	});
	connect(client, &LspClient::diagnosticsPublished, this, &LanguageServers::diagnosticsChanged);
	connect(client, &LspClient::logMessage, this, &LanguageServers::logMessage);
	connect(client, &LspClient::stopped, this, [this, serverId, client](const QString &reason) {
		setStatus(serverId, QStringLiteral("stopped"), reason);
		emit logMessage(tr("[%1] stopped: %2").arg(serverId, reason));
		m_failed.insert(serverId);
		if (m_clients.value(serverId) == client) {
			m_clients.remove(serverId);
		}
		client->deleteLater();
	});
	client->start();
}

void LanguageServers::restart(const QString &serverId)
{
	if (auto client = m_clients.take(serverId)) {
		client->shutdown();
		client->deleteLater();
	}
	m_failed.remove(serverId);
	startServer(serverId);
}

// ---------------------------------------------------------------------------
// Installation
// ---------------------------------------------------------------------------

void LanguageServers::fetchJson(const QUrl &url, std::function<void(QJsonDocument)> done)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/" RYTE_VERSION));
	request.setRawHeader("Accept", "application/vnd.github+json");
	QNetworkReply *reply = m_network.get(request);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		done(QJsonDocument::fromJson(reply->readAll()));
	});
}

void LanguageServers::download(const QUrl &url, const QString &destination, std::function<void(bool, QString)> done)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/" RYTE_VERSION));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	auto *file = new QFile(destination);
	if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		const QString err = file->errorString();
		delete file;
		done(false, err);
		return;
	}
	QNetworkReply *reply = m_network.get(request);
	emit logMessage(tr("Downloading %1").arg(url.toString()));
	connect(reply, &QNetworkReply::readyRead, this, [reply, file] { file->write(reply->readAll()); });
	connect(reply, &QNetworkReply::downloadProgress, this, [this, url](qint64 received, qint64 total) {
		emit downloadProgress(received, total);
		if (total > 0 && received == total) {
			emit logMessage(tr("Downloaded %1 MB").arg(total / 1048576.0, 0, 'f', 1));
		}
	});
	connect(reply, &QNetworkReply::finished, this, [reply, file, done] {
		file->write(reply->readAll());
		file->close();
		delete file;
		reply->deleteLater();
		const bool ok = reply->error() == QNetworkReply::NoError;
		done(ok, reply->errorString());
	});
}

void LanguageServers::runStep(const QString &program, const QStringList &args, const QString &cwd, std::function<void(bool, QString)> done)
{
	runStepWith(program, args, cwd, {}, std::move(done));
}

void LanguageServers::runStepWith(const QString &program, const QStringList &args, const QString &cwd, const QHash<QString, QString> &extraEnv,
	std::function<void(bool, QString)> done)
{
	auto *proc = new QProcess(this);
	QProcessEnvironment env = Env::environment();
	for (auto it = extraEnv.constBegin(); it != extraEnv.constEnd(); ++it) {
		env.insert(it.key(), it.value());
	}
	proc->setProcessEnvironment(env);
	proc->setWorkingDirectory(cwd);
	proc->setProcessChannelMode(QProcess::MergedChannels);
	emit logMessage(QStringLiteral("> %1 %2").arg(program, args.join(QLatin1Char(' '))));
	connect(proc, &QProcess::readyRead, this, [this, proc] {
		const QString out = QString::fromLocal8Bit(proc->readAll()).trimmed();
		if (!out.isEmpty()) {
			emit logMessage(out);
		}
	});
	connect(proc, &QProcess::finished, this, [proc, done](int code, QProcess::ExitStatus status) {
		proc->deleteLater();
		done(code == 0 && status == QProcess::NormalExit, QStringLiteral("exit code %1").arg(code));
	});
	connect(proc, &QProcess::errorOccurred, this, [proc, done](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			proc->deleteLater();
			done(false, proc->errorString());
		}
	});
	proc->start(program, args);
}

void LanguageServers::extract(const QString &archive, const QString &destination, std::function<void(bool, QString)> done)
{
	QDir().mkpath(destination);
	// bsdtar ships with Windows 10+ and macOS and handles .zip as well as .tar.gz.
	const QString tar = Env::isWindows() ? QStringLiteral("C:/Windows/System32/tar.exe") : QStringLiteral("tar");
	runStep(tar, { QStringLiteral("-xf"), archive, QStringLiteral("-C"), destination }, destination, [archive, done](bool ok, QString err) {
		QFile::remove(archive);
		done(ok, err);
	});
}

void LanguageServers::installFinished(const QString &serverId, bool ok, const QString &error)
{
	m_installing.remove(serverId);
	if (!ok) {
		m_failed.insert(serverId);
		setStatus(serverId, QStringLiteral("install-failed"), error);
		emit notify(tr("Could not install %1: %2").arg(serverId, error));
		return;
	}
	m_failed.remove(serverId);
	emit notify(tr("%1 language server installed").arg(serverId));
	startServer(serverId);
}

void LanguageServers::install(const QString &serverId)
{
	if (m_installing.contains(serverId)) {
		return;
	}
	const QString dir = installRoot() + QLatin1Char('/') + serverId;
	QDir().mkpath(dir);
	m_installing.insert(serverId);
	setStatus(serverId, QStringLiteral("installing"));
	emit notify(tr("Installing %1 language server…").arg(serverId));
	auto finish = [this, serverId](bool ok, QString err) { installFinished(serverId, ok, err); };

	if (const GenericServer *g = genericServer(serverId)) {
		const QString gdir = genericDir(*g);
		QDir().mkpath(gdir);
		if (!g->npm.isEmpty()) {
			const QString npm = Env::findFirstTool({ QStringLiteral("npm") });
			if (npm.isEmpty()) {
				finish(false, tr("Node.js (npm) was not found on PATH"));
				return;
			}
			QString program = npm;
			QStringList args = QStringList { QStringLiteral("install"), QStringLiteral("--prefix"), gdir, QStringLiteral("--no-audit"), QStringLiteral("--no-fund") } + g->npm;
			if (npm.endsWith(QLatin1String(".cmd"), Qt::CaseInsensitive)) {
				program = QStringLiteral("cmd.exe");
				args.prepend(QDir::toNativeSeparators(npm));
				args.prepend(QStringLiteral("/c"));
			}
			runStep(program, args, gdir, finish);
			return;
		}
		if (!g->goPackage.isEmpty()) {
			const QString go = Env::findTool(QStringLiteral("go"));
			if (go.isEmpty()) {
				finish(false, tr("Go was not found on PATH"));
				return;
			}
			runStepWith(go, { QStringLiteral("install"), g->goPackage }, gdir, { { QStringLiteral("GOBIN"), gdir } }, finish);
			return;
		}
		if (g->release == QLatin1String("rust-analyzer")) {
			const QString asset = QStringLiteral("rust-analyzer-") + rustTarget() + (Env::isWindows() ? QStringLiteral(".zip") : QStringLiteral(".gz"));
			const QString archive = gdir + QLatin1Char('/') + asset;
			download(QUrl(QStringLiteral("https://github.com/rust-lang/rust-analyzer/releases/latest/download/") + asset), archive,
				[this, archive, gdir, finish](bool ok, QString err) {
					if (!ok) {
						finish(false, err);
						return;
					}
					if (Env::isWindows()) {
						extract(archive, gdir, finish);
						return;
					}
					runStep(QStringLiteral("gunzip"), { QStringLiteral("-f"), archive }, gdir, [gdir, finish](bool ok, QString err) {
						const QString bin = gdir + QStringLiteral("/rust-analyzer-") + rustTarget();
						if (ok && QFile::exists(bin)) {
							QFile::remove(gdir + QStringLiteral("/rust-analyzer"));
							QFile::rename(bin, gdir + QStringLiteral("/rust-analyzer"));
							QFile::setPermissions(gdir + QStringLiteral("/rust-analyzer"), QFile::permissions(gdir + QStringLiteral("/rust-analyzer")) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
						}
						finish(ok, err);
					});
				});
			return;
		}
		if (g->release == QLatin1String("lua-language-server")) {
			fetchJson(QUrl(QStringLiteral("https://api.github.com/repos/LuaLS/lua-language-server/releases/latest")), [this, gdir, finish](QJsonDocument doc) {
				const bool arm = QSysInfo::currentCpuArchitecture().contains(QLatin1String("arm"));
				const QString platform = Env::isWindows() ? QStringLiteral("win32-x64.zip")
					: Env::isMac() ? (arm ? QStringLiteral("darwin-arm64.tar.gz") : QStringLiteral("darwin-x64.tar.gz"))
								   : (arm ? QStringLiteral("linux-arm64.tar.gz") : QStringLiteral("linux-x64.tar.gz"));
				QString url;
				for (const QJsonValue &v : doc.object().value("assets").toArray()) {
					if (v.toObject().value("name").toString().endsWith(platform)) {
						url = v.toObject().value("browser_download_url").toString();
						break;
					}
				}
				if (url.isEmpty()) {
					finish(false, tr("no release found for this platform"));
					return;
				}
				const QString archive = gdir + QStringLiteral("/lua-language-server.") + (platform.endsWith(QLatin1String(".zip")) ? QStringLiteral("zip") : QStringLiteral("tar.gz"));
				download(QUrl(url), archive, [this, archive, gdir, finish](bool ok, QString err) {
					if (!ok) {
						finish(false, err);
						return;
					}
					extract(archive, gdir, finish);
				});
			});
			return;
		}
		finish(false, tr("install %1 and make sure it is on PATH").arg(QString::fromLatin1(g->requirement)));
		return;
	}

	if (serverId == QLatin1String("clangd")) {
		fetchJson(QUrl(QStringLiteral("https://api.github.com/repos/clangd/clangd/releases/latest")), [this, dir, finish](QJsonDocument doc) {
			QString url;
			for (const QJsonValue &v : doc.object().value("assets").toArray()) {
				const QString name = v.toObject().value("name").toString();
				if (name.startsWith(QStringLiteral("clangd-") + platformTag()) && name.endsWith(QLatin1String(".zip"))) {
					url = v.toObject().value("browser_download_url").toString();
					break;
				}
			}
			if (url.isEmpty()) {
				finish(false, tr("no clangd release found for this platform"));
				return;
			}
			const QString archive = dir + QStringLiteral("/clangd.zip");
			download(QUrl(url), archive, [this, archive, dir, finish](bool ok, QString err) {
				if (!ok) {
					finish(false, err);
					return;
				}
				extract(archive, dir, finish);
			});
		});
		return;
	}

	if (serverId == QLatin1String("python")) {
		const QString python = Env::findFirstTool({ QStringLiteral("python3"), QStringLiteral("python"), QStringLiteral("py") });
		if (python.isEmpty()) {
			finish(false, tr("Python was not found on PATH"));
			return;
		}
		const QString venv = dir + QStringLiteral("/venv");
		runStep(python, { QStringLiteral("-m"), QStringLiteral("venv"), venv }, dir, [this, venv, dir, finish](bool ok, QString err) {
			if (!ok) {
				finish(false, err);
				return;
			}
			const QString venvPython = venv + (Env::isWindows() ? QStringLiteral("/Scripts/python.exe") : QStringLiteral("/bin/python"));
			runStep(venvPython, { QStringLiteral("-m"), QStringLiteral("pip"), QStringLiteral("install"), QStringLiteral("--upgrade"), QStringLiteral("basedpyright") }, dir, finish);
		});
		return;
	}

	if (serverId == QLatin1String("csharp")) {
		const QString dotnet = Env::findTool(QStringLiteral("dotnet"));
		if (dotnet.isEmpty()) {
			finish(false, tr("the .NET SDK (dotnet) was not found on PATH"));
			return;
		}
		runStep(dotnet, { QStringLiteral("tool"), QStringLiteral("install"), QStringLiteral("csharp-ls"), QStringLiteral("--tool-path"), dir }, dir,
			[this, dotnet, dir, finish](bool ok, QString err) {
				if (ok) {
					finish(true, {});
					return;
				}
				runStep(dotnet, { QStringLiteral("tool"), QStringLiteral("update"), QStringLiteral("csharp-ls"), QStringLiteral("--tool-path"), dir }, dir, finish);
			});
		return;
	}

	if (serverId == QLatin1String("java") || serverId == QLatin1String("kotlin")) {
		if (Env::findTool(QStringLiteral("java")).isEmpty()) {
			finish(false, tr("Java was not found on PATH (install a JDK and set JAVA_HOME)"));
			return;
		}
		const bool isJava = serverId == QLatin1String("java");
		const QUrl url = isJava
			? QUrl(QStringLiteral("https://download.eclipse.org/jdtls/snapshots/jdt-language-server-latest.tar.gz"))
			: QUrl(QStringLiteral("https://github.com/fwcd/kotlin-language-server/releases/latest/download/server.zip"));
		const QString archive = dir + (isJava ? QStringLiteral("/jdtls.tar.gz") : QStringLiteral("/server.zip"));
		download(url, archive, [this, archive, dir, finish](bool ok, QString err) {
			if (!ok) {
				finish(false, err);
				return;
			}
			extract(archive, dir, finish);
		});
		return;
	}

	finish(false, tr("unknown server"));
}

QJsonValue LanguageServers::configurationFor(const QString &serverId, const QString &section) const
{
	if (serverId == QLatin1String("python")) {
		QJsonArray extraPaths;
		for (const QString &path : Settings::listValue("python.analysis.extraPaths")) {
			extraPaths.append(path);
		}
		const QJsonObject analysis {
			{ "typeCheckingMode", Settings::stringValue("python.analysis.typeCheckingMode") },
			{ "diagnosticMode", Settings::stringValue("python.analysis.diagnosticMode") },
			{ "autoImportCompletions", Settings::boolValue("python.analysis.autoImportCompletions") },
			{ "extraPaths", extraPaths },
			{ "autoSearchPaths", true },
			{ "inlayHints", QJsonObject {
				{ "variableTypes", Settings::boolValue("python.analysis.inlayHints") },
				{ "functionReturnTypes", Settings::boolValue("python.analysis.inlayHints") },
			} },
		};
		const QString interpreter = PythonEnv::interpreter(m_root);
		const QJsonObject python {
			{ "pythonPath", QDir::toNativeSeparators(interpreter) },
			{ "defaultInterpreterPath", QDir::toNativeSeparators(interpreter) },
			{ "analysis", analysis },
		};
		if (section == QLatin1String("python")) {
			return python;
		}
		if (section == QLatin1String("python.analysis") || section == QLatin1String("basedpyright.analysis")) {
			return analysis;
		}
		if (section == QLatin1String("basedpyright")) {
			return QJsonObject { { "analysis", analysis } };
		}
		if (section.isEmpty()) {
			return QJsonObject { { "python", python }, { "basedpyright", QJsonObject { { "analysis", analysis } } } };
		}
		return QJsonValue();
	}
	if (serverId == QLatin1String("java")) {
		const QJsonObject java {
			{ "format", QJsonObject { { "enabled", Settings::boolValue("java.format.enabled") } } },
			{ "import", QJsonObject {
				{ "gradle", QJsonObject { { "enabled", Settings::boolValue("java.import.gradle.enabled") } } },
				{ "maven", QJsonObject { { "enabled", Settings::boolValue("java.import.maven.enabled") } } },
			} },
		};
		if (section == QLatin1String("java")) {
			return java;
		}
		return section.isEmpty() ? QJsonValue(QJsonObject { { "java", java } }) : QJsonValue();
	}
	return QJsonValue();
}

QList<LspClient *> LanguageServers::symbolClients()
{
	QList<LspClient *> clients;
	for (const auto &client : std::as_const(m_clients)) if (client && client->isReady() && client->hasCapability(QStringLiteral("workspaceSymbolProvider"))) {client->setWorkspaceFolders(Workspace::paths());clients<<client;}
	return clients;
}
