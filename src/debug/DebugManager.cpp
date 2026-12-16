#include "debug/DebugManager.h"
#include "debug/MemoryResponse.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "debug/DapClient.h"
#include "debug/LaunchConfig.h"
#include "editor/Languages.h"
#include "lsp/LanguageServers.h"
#include "project/ProjectTools.h"
#include "python/PythonEnv.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

#include <memory>

namespace {

QString exeName(const QString &name)
{
	return Env::isWindows() ? name + QStringLiteral(".exe") : name;
}

QString findRecursive(const QString &root, const QString &fileName)
{
	QDirIterator it(root, { fileName }, QDir::Files, QDirIterator::Subdirectories);
	return it.hasNext() ? it.next() : QString();
}

QString platformName()
{
	return Env::isWindows() ? QStringLiteral("windows") : Env::isMac() ? QStringLiteral("mac") : QStringLiteral("linux");
}

QString userPython()
{
	return PythonEnv::interpreter();
}

} // namespace

DebugManager &DebugManager::instance()
{
	static DebugManager manager;
	return manager;
}

DebugManager::DebugManager()
{
	QSettings s;
	const QStringList watches = s.value(QStringLiteral("debug/watches")).toStringList();
	m_watches = watches;
	// Restore breakpoints saved from the last session.
	const QVariantMap saved = s.value(QStringLiteral("debug/breakpoints")).toMap();
	for (auto it = saved.constBegin(); it != saved.constEnd(); ++it) {
		QList<Breakpoint> list;
		for (const QVariant &v : it.value().toList()) {
			const QVariantMap m = v.toMap();
			Breakpoint bp;
			bp.line = m.value(QStringLiteral("line")).toInt();
			bp.condition = m.value(QStringLiteral("condition")).toString();
			bp.hitCondition = m.value(QStringLiteral("hitCondition")).toString();
			bp.logMessage = m.value(QStringLiteral("logMessage")).toString();
			bp.enabled = m.value(QStringLiteral("enabled"), true).toBool();
			list << bp;
		}
		m_breakpoints.insert(key(it.key()), list);
		m_originalPaths.insert(key(it.key()), it.key());
	}
}

QString DebugManager::key(const QString &path) const
{
	const QString clean = QDir::cleanPath(path);
	return Env::isWindows() ? clean.toLower() : clean;
}

void DebugManager::setState(State state)
{
	if (m_state != state) {
		++m_memoryGeneration;
		m_state = state;
		emit stateChanged(state);
	}
}

// ---------------------------------------------------------------------------
// Breakpoints
// ---------------------------------------------------------------------------

QList<Breakpoint> DebugManager::breakpoints(const QString &path) const
{
	return m_breakpoints.value(key(path));
}

QStringList DebugManager::breakpointFiles() const
{
	QStringList out;
	for (auto it = m_breakpoints.constBegin(); it != m_breakpoints.constEnd(); ++it) {
		if (!it.value().isEmpty()) {
			out << m_originalPaths.value(it.key(), it.key());
		}
	}
	return out;
}

static void saveBreakpoints(const QMap<QString, QList<Breakpoint>> &all, const QHash<QString, QString> &paths)
{
	QVariantMap saved;
	for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
		if (it.value().isEmpty()) {
			continue;
		}
		QVariantList list;
		for (const Breakpoint &bp : it.value()) {
			list << QVariantMap { { QStringLiteral("line"), bp.line }, { QStringLiteral("condition"), bp.condition },
				{ QStringLiteral("hitCondition"), bp.hitCondition }, { QStringLiteral("logMessage"), bp.logMessage }, { QStringLiteral("enabled"), bp.enabled } };
		}
		saved.insert(paths.value(it.key(), it.key()), list);
	}
	QSettings().setValue(QStringLiteral("debug/breakpoints"), saved);
}

void DebugManager::setBreakpointLines(const QString &path, const QList<int> &lines)
{
	const QString k = key(path);
	const QList<Breakpoint> old = m_breakpoints.value(k);
	QList<Breakpoint> updated;
	for (int line : lines) {
		Breakpoint bp;
		bp.line = line;
		// Keep conditions/enabled state of breakpoints that still exist.
		for (const Breakpoint &o : old) {
			if (o.line == line) {
				bp = o;
			}
		}
		updated << bp;
	}
	bool same = updated.size() == old.size();
	for (int i = 0; same && i < updated.size(); ++i) {
		same = updated.at(i).line == old.at(i).line;
	}
	if (same) {
		return;
	}
	m_breakpoints.insert(k, updated);
	m_originalPaths.insert(k, QDir::cleanPath(path));
	saveBreakpoints(m_breakpoints, m_originalPaths);
	sendBreakpoints(path);
	emit breakpointsChanged(path);
}

void DebugManager::toggleBreakpoint(const QString &path, int line)
{
	QList<int> lines;
	bool removed = false;
	for (const Breakpoint &bp : breakpoints(path)) {
		if (bp.line == line) {
			removed = true;
		} else {
			lines << bp.line;
		}
	}
	if (!removed) {
		lines << line;
	}
	std::sort(lines.begin(), lines.end());
	setBreakpointLines(path, lines);
}

void DebugManager::setBreakpointEnabled(const QString &path, int line, bool enabled)
{
	auto &list = m_breakpoints[key(path)];
	for (Breakpoint &bp : list) {
		if (bp.line == line) {
			bp.enabled = enabled;
		}
	}
	saveBreakpoints(m_breakpoints, m_originalPaths);
	sendBreakpoints(path);
	emit breakpointsChanged(path);
}

void DebugManager::setBreakpointCondition(const QString &path, int line, const QString &condition)
{
	auto &list = m_breakpoints[key(path)];
	for (Breakpoint &bp : list) {
		if (bp.line == line) {
			bp.condition = condition;
		}
	}
	saveBreakpoints(m_breakpoints, m_originalPaths);
	sendBreakpoints(path);
	emit breakpointsChanged(path);
}

void DebugManager::setBreakpoint(const QString &path, const Breakpoint &bp)
{
	const QString k = key(path);
	auto &list = m_breakpoints[k];
	bool found = false;
	for (Breakpoint &existing : list) {
		if (existing.line == bp.line) {
			existing.condition = bp.condition;
			existing.hitCondition = bp.hitCondition;
			existing.logMessage = bp.logMessage;
			existing.enabled = bp.enabled;
			found = true;
		}
	}
	if (!found) {
		list << bp;
		std::sort(list.begin(), list.end(), [](const Breakpoint &a, const Breakpoint &b) { return a.line < b.line; });
	}
	m_originalPaths.insert(k, QDir::cleanPath(path));
	saveBreakpoints(m_breakpoints, m_originalPaths);
	sendBreakpoints(path);
	emit breakpointsChanged(path);
}

void DebugManager::removeAllBreakpoints()
{
	const QStringList files = breakpointFiles();
	m_breakpoints.clear();
	saveBreakpoints(m_breakpoints, m_originalPaths);
	for (const QString &f : files) {
		sendBreakpoints(f);
		emit breakpointsChanged(f);
	}
}

void DebugManager::sendBreakpoints(const QString &path)
{
	if (!m_client || !m_configured) {
		return;
	}
	QJsonArray bps;
	QJsonArray lines;
	for (const Breakpoint &bp : breakpoints(path)) {
		if (!bp.enabled) {
			continue;
		}
		QJsonObject o { { "line", bp.line + 1 } };
		if (!bp.condition.isEmpty()) {
			o["condition"] = bp.condition;
		}
		if (!bp.hitCondition.isEmpty()) {
			o["hitCondition"] = bp.hitCondition;
		}
		if (!bp.logMessage.isEmpty()) {
			o["logMessage"] = bp.logMessage;
		}
		bps.append(o);
		lines.append(bp.line + 1);
	}
	const QString original = m_originalPaths.value(key(path), path);
	m_client->request(QStringLiteral("setBreakpoints"),
		QJsonObject {
			{ "source", QJsonObject { { "path", QDir::toNativeSeparators(original) }, { "name", QFileInfo(original).fileName() } } },
			{ "breakpoints", bps },
			{ "lines", lines },
		},
		[this, path](bool ok, const QJsonObject &body, const QString &) {
			if (!ok) {
				return;
			}
			const QJsonArray result = body.value("breakpoints").toArray();
			auto &list = m_breakpoints[key(path)];
			int i = 0;
			for (Breakpoint &bp : list) {
				if (!bp.enabled) {
					continue;
				}
				bp.verified = result.at(i++).toObject().value("verified").toBool();
			}
			emit breakpointsChanged(path);
		});
}

// ---------------------------------------------------------------------------
// Session start
// ---------------------------------------------------------------------------

QJsonObject DebugManager::debugConfig(const QString &filePath) const
{
	return Languages::forFile(filePath).debug;
}

bool DebugManager::canDebug(const QString &filePath) const
{
	return !debugConfig(filePath).isEmpty();
}

void DebugManager::fail(const QString &message)
{
	emit output(QStringLiteral("stderr"), message + QLatin1Char('\n'));
	emit notify(message, true);
	endSession();
}

QString DebugManager::expand(QString text, const QHash<QString, QString> &vars) const
{
	for (auto it = vars.constBegin(); it != vars.constEnd(); ++it) {
		text.replace(QStringLiteral("${%1}").arg(it.key()), it.value());
	}
	return text;
}

QJsonObject DebugManager::expandObject(const QJsonObject &obj, const QHash<QString, QString> &vars) const
{
	QJsonObject out;
	for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
		const QJsonValue v = it.value();
		if (v.isString()) {
			const QString s = v.toString();
			// A whole-value ${var} holding a JSON array (class paths) is substituted as JSON.
			if (s.startsWith(QLatin1String("${")) && s.endsWith(QLatin1Char('}'))) {
				const QString raw = vars.value(s.mid(2, s.size() - 3));
				if (raw.startsWith(QLatin1Char('['))) {
					out.insert(it.key(), QJsonDocument::fromJson(raw.toUtf8()).array());
					continue;
				}
			}
			out.insert(it.key(), expand(s, vars));
		} else if (v.isObject()) {
			out.insert(it.key(), expandObject(v.toObject(), vars));
		} else {
			out.insert(it.key(), v);
		}
	}
	return out;
}

void DebugManager::runStep(const QString &command, const QString &cwd, std::function<void(bool)> done)
{
	emit output(QStringLiteral("console"), QStringLiteral("> %1\n").arg(command));
	auto *proc = new QProcess(this);
	proc->setProcessEnvironment(Env::programEnvironment());
	proc->setWorkingDirectory(cwd);
	proc->setProcessChannelMode(QProcess::MergedChannels);
	connect(proc, &QProcess::readyRead, this, [this, proc] { emit output(QStringLiteral("console"), QString::fromLocal8Bit(proc->readAll())); });
	connect(proc, &QProcess::finished, this, [proc, done](int code, QProcess::ExitStatus status) {
		proc->deleteLater();
		done(code == 0 && status == QProcess::NormalExit);
	});
	connect(proc, &QProcess::errorOccurred, this, [proc, done](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			proc->deleteLater();
			done(false);
		}
	});
#ifdef Q_OS_WIN
	proc->setProgram(QStringLiteral("cmd.exe"));
	proc->setNativeArguments(QStringLiteral("/d /s /c \"%1\"").arg(command));
#else
	proc->setProgram(Env::defaultShell());
	proc->setArguments({ QStringLiteral("-lc"), command });
#endif
	proc->start();
}

void DebugManager::start(const QString &filePath, const QString &workspaceRoot)
{
	if (isActive()) {
		if (m_state == State::Stopped) {
			continueExecution();
		}
		return;
	}
	const QJsonObject cfg = debugConfig(filePath);
	if (cfg.isEmpty()) {
		emit notify(tr("Debugging isn't available for this file type"), true);
		return;
	}
	m_lastFile = filePath;
	m_lastRoot = workspaceRoot.isEmpty() ? QFileInfo(filePath).absolutePath() : workspaceRoot;
	m_lastConfiguration = QJsonObject();
	m_launchCommand = QStringLiteral("launch");
	m_sessionName = QFileInfo(filePath).fileName();
	m_configured = false;
	setState(State::Preparing);
	emit output(QStringLiteral("console"), tr("Starting debug session for %1\n").arg(m_sessionName));

	const QString adapter = cfg.value(QStringLiteral("adapter")).toString();
	if (adapter == QLatin1String("native")) {
		startNative(cfg, filePath, m_lastRoot);
	} else if (adapter == QLatin1String("debugpy")) {
		startPython(cfg, filePath, m_lastRoot);
	} else if (adapter == QLatin1String("netcoredbg")) {
		startDotnet(cfg, filePath, m_lastRoot);
	} else if (adapter == QLatin1String("java")) {
		startJava(cfg, filePath, m_lastRoot);
	} else if (adapter == QLatin1String("kotlin")) {
		startKotlin(cfg, filePath, m_lastRoot);
	} else {
		fail(tr("Unknown debug adapter: %1").arg(adapter));
	}
}

void DebugManager::startConfiguration(const QJsonObject &configuration, const QString &workspaceRoot)
{
	if (isActive()) {
		if (m_state == State::Stopped) {
			continueExecution();
		}
		return;
	}
	const QString type = configuration.value(QStringLiteral("type")).toString();
	const QString adapter = LaunchConfig::adapterFor(type);
	if (adapter.isEmpty()) {
		emit notify(tr("RYTE can't debug \"%1\" configurations yet (supported: python / debugpy, lldb-dap / cppdbg / gdb, coreclr)").arg(type), true);
		return;
	}
	m_lastConfiguration = configuration;
	m_lastFile.clear();
	m_lastRoot = workspaceRoot;
	m_sessionName = configuration.value(QStringLiteral("name")).toString();
	m_configured = false;
	m_launchCommand = configuration.value(QStringLiteral("request")).toString() == QLatin1String("attach") ? QStringLiteral("attach") : QStringLiteral("launch");
	setState(State::Preparing);
	emit output(QStringLiteral("console"), tr("Starting debug session for %1\n").arg(m_sessionName));
	const QString cwd = configuration.value(QStringLiteral("cwd")).toString(workspaceRoot);

	if (adapter == QLatin1String("debugpy")) {
		ensureDebugpy([=](const QString &venvPython) {
			QJsonObject args = LaunchConfig::requestArguments(configuration);
			// RYTE shows the program's output in the Debug Console.
			args.insert(QStringLiteral("console"), QStringLiteral("internalConsole"));
			if (!args.contains(QStringLiteral("python")) && m_launchCommand == QLatin1String("launch")) {
				args.insert(QStringLiteral("python"), QDir::toNativeSeparators(userPython()));
			}
			if (!args.contains(QStringLiteral("justMyCode"))) {
				args.insert(QStringLiteral("justMyCode"), Settings::boolValue("debug.justMyCode"));
			}
			launchWith(QStringLiteral("debugpy"), venvPython, { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") }, args, cwd);
		});
	} else if (adapter == QLatin1String("native")) {
		QString program;
		QStringList adapterArgs;
		const QString kind = findNativeAdapter(&program, &adapterArgs);
		if (kind.isEmpty()) {
			fail(tr("No native debugger found. Install LLVM (lldb-dap) or GDB 14 or newer and make sure it is on PATH."));
			return;
		}
		const QJsonObject args = LaunchConfig::requestArguments(configuration, kind);
		const QString target = args.value(QStringLiteral("program")).toString();
		if (m_launchCommand == QLatin1String("launch") && !QFileInfo::exists(target)) {
			fail(tr("The program to debug does not exist: %1 (build it first, or set \"preLaunchTask\")").arg(target));
			return;
		}
		launchWith(QStringLiteral("native"), program, adapterArgs, args, cwd);
	} else {
		ensureNetcoredbg([=](const QString &netcoredbg) {
			launchWith(QStringLiteral("netcoredbg"), netcoredbg, { QStringLiteral("--interpreter=vscode") }, LaunchConfig::requestArguments(configuration), cwd);
		});
	}
}

static QStringList prepareCommands(const QJsonObject &cfg, const QString &file)
{
	QStringList out;
	const QString platform = platformName();
	for (const QJsonValue &v : cfg.value(QStringLiteral("prepare")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString p = o.value(QStringLiteral("platform")).toString();
		if (!p.isEmpty() && p != platform && !(p == QLatin1String("unix") && !Env::isWindows())) {
			continue;
		}
		const QString ext = o.value(QStringLiteral("extension")).toString();
		if (!ext.isEmpty() && ext.compare(QFileInfo(file).suffix(), Qt::CaseInsensitive) != 0) {
			continue;
		}
		const QString tool = o.value(QStringLiteral("requires")).toString();
		if (!tool.isEmpty() && Env::findTool(tool).isEmpty()) {
			continue;
		}
		out << ProjectTools::applySettingsVariables(o.value(QStringLiteral("command")).toString());
		break; // first matching alternative
	}
	return out;
}

QString DebugManager::findNativeAdapter(QString *program, QStringList *args)
{
	// lldb-dap (LLVM / Xcode) or GDB 14+ in DAP mode.
	*program = Env::findFirstTool({ QStringLiteral("lldb-dap"), QStringLiteral("lldb-vscode") });
	args->clear();
	if (program->isEmpty() && Env::isMac()) {
		QProcess xcrun;
		xcrun.start(QStringLiteral("xcrun"), { QStringLiteral("-f"), QStringLiteral("lldb-dap") });
		if (xcrun.waitForFinished(3000) && xcrun.exitCode() == 0) {
			*program = QString::fromLocal8Bit(xcrun.readAllStandardOutput()).trimmed();
		}
	}
	if (!program->isEmpty()) {
		return QStringLiteral("lldb");
	}
	*program = Env::findTool(QStringLiteral("gdb"));
	*args = { QStringLiteral("-i"), QStringLiteral("dap") };
	return program->isEmpty() ? QString() : QStringLiteral("gdb");
}

void DebugManager::startNative(const QJsonObject &cfg, const QString &file, const QString &root)
{
	QString adapter;
	QStringList adapterArgs;
	if (findNativeAdapter(&adapter, &adapterArgs).isEmpty()) {
		fail(tr("No native debugger found. Install LLVM (lldb-dap) or GDB 14 or newer and make sure it is on PATH."));
		return;
	}

	const QFileInfo fi(file);
	const bool cmake = QFileInfo::exists(root + QStringLiteral("/CMakeLists.txt"));
	const QString outDir = root + QStringLiteral("/build/ryte-run");
	QDir().mkpath(outDir);
	const QString exe = outDir + QLatin1Char('/') + fi.completeBaseName() + (Env::isWindows() ? QStringLiteral(".exe") : QString());

	QString buildCommand;
	if (cmake) {
		QString cwd;
		buildCommand = ProjectTools::commandFor(root, ProjectTools::Action::Build, &cwd);
	} else {
		const QStringList cmds = prepareCommands(cfg, file);
		if (cmds.isEmpty()) {
			fail(tr("No compiler found to build %1 for debugging").arg(fi.fileName()));
			return;
		}
		buildCommand = expand(cmds.first(), {
			{ QStringLiteral("file"), ProjectTools::quote(file) },
			{ QStringLiteral("exe"), ProjectTools::quote(exe) },
			{ QStringLiteral("outDir"), ProjectTools::quote(outDir) },
		});
	}
	runStep(buildCommand, cmake ? root : fi.absolutePath(), [=](bool ok) {
		if (!ok) {
			fail(tr("Build failed; see the Debug Console"));
			return;
		}
		const QString program = cmake ? ProjectTools::findBuiltExecutable(root) : exe;
		if (program.isEmpty() || !QFileInfo::exists(program)) {
			fail(tr("Could not find the program to debug"));
			return;
		}
		const QJsonObject launch = expandObject(cfg.value(QStringLiteral("launch")).toObject(), {
			{ QStringLiteral("program"), QDir::toNativeSeparators(program) },
			{ QStringLiteral("cwd"), QDir::toNativeSeparators(cmake ? root : fi.absolutePath()) },
			{ QStringLiteral("file"), QDir::toNativeSeparators(file) },
			{ QStringLiteral("root"), QDir::toNativeSeparators(root) },
		});
		launchWith(QStringLiteral("native"), adapter, adapterArgs, launch, root);
	});
}

void DebugManager::startPython(const QJsonObject &cfg, const QString &file, const QString &root)
{
	const QString python = userPython();
	if (python.isEmpty()) {
		fail(tr("Python was not found on PATH"));
		return;
	}
	ensureDebugpy([=](const QString &venvPython) {
		const QJsonObject args = expandObject(cfg.value(QStringLiteral("launch")).toObject(), {
			{ QStringLiteral("file"), QDir::toNativeSeparators(file) },
			{ QStringLiteral("cwd"), QDir::toNativeSeparators(QFileInfo(file).absolutePath()) },
			{ QStringLiteral("root"), QDir::toNativeSeparators(root) },
			{ QStringLiteral("pythonPath"), QDir::toNativeSeparators(python) },
		});
		QJsonObject launchArgs = args;
		launchArgs.insert(QStringLiteral("justMyCode"), Settings::boolValue("debug.justMyCode"));
		launchArgs.insert(QStringLiteral("stopOnEntry"), Settings::boolValue("debug.stopOnEntry"));
		if (Settings::boolValue("python.terminal.activateEnvironment")) {
			QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
			PythonEnv::activate(env, python);
			QJsonObject envObject;
			for (const char *key : { "PATH", "Path", "VIRTUAL_ENV", "CONDA_PREFIX" }) {
				if (env.contains(QString::fromLatin1(key))) {
					envObject.insert(QString::fromLatin1(key), env.value(QString::fromLatin1(key)));
				}
			}
			launchArgs.insert(QStringLiteral("env"), envObject);
		}
		launchWith(QStringLiteral("debugpy"), venvPython, { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") }, launchArgs, root);
	});
}

void DebugManager::ensureDebugpy(std::function<void(QString venvPython)> ready)
{
	const QString python = userPython();
	if (python.isEmpty()) {
		fail(tr("Python was not found on PATH"));
		return;
	}
	// debugpy lives in RYTE's own environment so the user's interpreter stays untouched.
	const QString venv = LanguageServers::installRoot() + QStringLiteral("/python/venv");
	const QString venvPython = venv + (Env::isWindows() ? QStringLiteral("/Scripts/python.exe") : QStringLiteral("/bin/python"));
	const auto launch = [=] { ready(venvPython); };
	const auto install = [=] {
		emit notify(tr("Installing debugpy…"), false);
		runStep(ProjectTools::quote(venvPython) + QStringLiteral(" -m pip install --upgrade debugpy"), venv, [=](bool ok) {
			ok ? launch() : fail(tr("Could not install debugpy"));
		});
	};
	if (!QFileInfo::exists(venvPython)) {
		QDir().mkpath(LanguageServers::installRoot() + QStringLiteral("/python"));
		runStep(ProjectTools::quote(python) + QStringLiteral(" -m venv ") + ProjectTools::quote(venv), LanguageServers::installRoot(), [=](bool ok) {
			ok ? install() : fail(tr("Could not create a Python environment for debugpy"));
		});
		return;
	}
	QProcess check;
	check.start(venvPython, { QStringLiteral("-c"), QStringLiteral("import debugpy") });
	if (check.waitForFinished(8000) && check.exitCode() == 0) {
		launch();
	} else {
		install();
	}
}

void DebugManager::ensureGithubRelease(const QString &id, const QString &repo, const QStringList &assetHints, const QString &executable,
	std::function<void(QString path)> done)
{
	const QString dir = LanguageServers::installRoot() + QLatin1Char('/') + id;
	const QString existing = QDir(dir).exists() ? findRecursive(dir, executable) : QString();
	if (!existing.isEmpty()) {
		done(existing);
		return;
	}
	QDir().mkpath(dir);
	emit notify(tr("Downloading %1…").arg(id), false);
	QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repo)));
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/" RYTE_VERSION));
	QNetworkReply *reply = m_network.get(req);
	connect(reply, &QNetworkReply::finished, this, [=] {
		reply->deleteLater();
		QString url;
		QString assetName;
		const QJsonArray assets = QJsonDocument::fromJson(reply->readAll()).object().value("assets").toArray();
		for (const QString &hint : assetHints) {
			for (const QJsonValue &a : assets) {
				const QString name = a.toObject().value("name").toString();
				if (name.contains(hint, Qt::CaseInsensitive)) {
					url = a.toObject().value("browser_download_url").toString();
					assetName = name;
					break;
				}
			}
			if (!url.isEmpty()) {
				break;
			}
		}
		if (url.isEmpty()) {
			done(QString());
			return;
		}
		const QString archive = dir + QLatin1Char('/') + assetName;
		QNetworkRequest dl { QUrl(url) };
		dl.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/" RYTE_VERSION));
		QNetworkReply *download = m_network.get(dl);
		connect(download, &QNetworkReply::finished, this, [=] {
			download->deleteLater();
			QFile f(archive);
			if (download->error() != QNetworkReply::NoError || !f.open(QIODevice::WriteOnly)) {
				done(QString());
				return;
			}
			f.write(download->readAll());
			f.close();
			const QString tar = Env::isWindows() ? QStringLiteral("C:/Windows/System32/tar.exe") : QStringLiteral("tar");
			QProcess extract;
			extract.setWorkingDirectory(dir);
			extract.start(tar, { QStringLiteral("-xf"), archive, QStringLiteral("-C"), dir });
			extract.waitForFinished(120000);
			QFile::remove(archive);
			const QString exePath = findRecursive(dir, executable);
			if (!exePath.isEmpty() && !Env::isWindows()) {
				QFile::setPermissions(exePath, QFile::permissions(exePath) | QFileDevice::ExeUser | QFileDevice::ExeGroup | QFileDevice::ExeOther);
			}
			done(exePath);
		});
	});
}

void DebugManager::ensureNetcoredbg(std::function<void(QString adapter)> ready)
{
	const QString arch = QSysInfo::currentCpuArchitecture().contains(QLatin1String("arm")) ? QStringLiteral("arm64") : QStringLiteral("amd64");
	QStringList hints;
	if (Env::isWindows()) {
		hints = { QStringLiteral("win64") };
	} else if (Env::isMac()) {
		hints = { QStringLiteral("osx-") + arch, QStringLiteral("osx-amd64") };
	} else {
		hints = { QStringLiteral("linux-") + arch };
	}
	ensureGithubRelease(QStringLiteral("netcoredbg"), QStringLiteral("Samsung/netcoredbg"), hints, exeName(QStringLiteral("netcoredbg")), [=](QString adapter) {
		if (adapter.isEmpty()) {
			fail(tr("Could not download netcoredbg"));
			return;
		}
		ready(adapter);
	});
}

void DebugManager::startDotnet(const QJsonObject &cfg, const QString &file, const QString &root)
{
	ensureNetcoredbg([=](const QString &adapter) {
		const QStringList cmds = prepareCommands(cfg, file);
		runStep(cmds.value(0, QStringLiteral("dotnet build -c Debug")), root, [=](bool ok) {
			if (!ok) {
				fail(tr("Build failed; see the Debug Console"));
				return;
			}
			// Newest project assembly under bin/Debug.
			QString program;
			QDateTime newest;
			const QStringList projects = QDir(root).entryList({ QStringLiteral("*.csproj") }, QDir::Files);
			const QString projectName = projects.isEmpty() ? QString() : QFileInfo(projects.first()).completeBaseName();
			QDirIterator it(root, { projectName.isEmpty() ? QStringLiteral("*.dll") : projectName + QStringLiteral(".dll") }, QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext()) {
				const QString path = it.next();
				if (!path.contains(QLatin1String("/bin/Debug/")) || path.contains(QLatin1String("/ref/"))) {
					continue;
				}
				if (newest.isNull() || it.fileInfo().lastModified() > newest) {
					newest = it.fileInfo().lastModified();
					program = path;
				}
			}
			if (program.isEmpty()) {
				fail(tr("Could not find the built assembly under bin/Debug"));
				return;
			}
			const QJsonObject launch = expandObject(cfg.value(QStringLiteral("launch")).toObject(), {
				{ QStringLiteral("program"), QDir::toNativeSeparators(program) },
				{ QStringLiteral("cwd"), QDir::toNativeSeparators(root) },
				{ QStringLiteral("root"), QDir::toNativeSeparators(root) },
				{ QStringLiteral("file"), QDir::toNativeSeparators(file) },
			});
			launchWith(QStringLiteral("netcoredbg"), adapter, { QStringLiteral("--interpreter=vscode") }, launch, root);
		});
	});
}

void DebugManager::startKotlin(const QJsonObject &cfg, const QString &file, const QString &root)
{
	const QString gradle = ProjectTools::gradleCommand(root);
	if (gradle == QLatin1String("gradle") && Env::findTool(QStringLiteral("gradle")).isEmpty()) {
		fail(tr("Kotlin debugging needs a Gradle project"));
		return;
	}
	const QString launcher = Env::isWindows() ? QStringLiteral("kotlin-debug-adapter.bat") : QStringLiteral("kotlin-debug-adapter");
	ensureGithubRelease(QStringLiteral("kotlin-debug"), QStringLiteral("fwcd/kotlin-debug-adapter"), { QStringLiteral("adapter.zip") }, launcher,
		[=](QString adapter) {
			if (adapter.isEmpty()) {
				fail(tr("Could not download the Kotlin debug adapter"));
				return;
			}
			// Main class: <package>.<FileName>Kt
			QString pkg;
			QFile f(file);
			if (f.open(QIODevice::ReadOnly)) {
				static const QRegularExpression packageRe(QStringLiteral("^\\s*package\\s+([\\w.]+)"), QRegularExpression::MultilineOption);
				pkg = packageRe.match(QString::fromUtf8(f.readAll())).captured(1);
			}
			const QString base = QFileInfo(file).completeBaseName();
			const QString mainClass = (pkg.isEmpty() ? QString() : pkg + QLatin1Char('.')) + base.left(1).toUpper() + base.mid(1) + QStringLiteral("Kt");
			const QStringList cmds = prepareCommands(cfg, file);
			const QString build = expand(cmds.value(0, QStringLiteral("${gradle} classes")), { { QStringLiteral("gradle"), gradle } });
			runStep(build, root, [=](bool ok) {
				if (!ok) {
					fail(tr("Build failed; see the Debug Console"));
					return;
				}
				const QJsonObject launch = expandObject(cfg.value(QStringLiteral("launch")).toObject(), {
					{ QStringLiteral("root"), QDir::toNativeSeparators(root) },
					{ QStringLiteral("mainClass"), mainClass },
				});
				if (adapter.endsWith(QLatin1String(".bat"))) {
					launchWith(QStringLiteral("kotlin"), QStringLiteral("cmd.exe"), { QStringLiteral("/c"), QDir::toNativeSeparators(adapter) }, launch, root);
				} else {
					launchWith(QStringLiteral("kotlin"), adapter, {}, launch, root);
				}
			});
		});
}

void DebugManager::startJava(const QJsonObject &cfg, const QString &file, const QString &root)
{
	// java-debug runs inside the Eclipse JDT language server as a plug-in.
	const QString dir = LanguageServers::installRoot() + QStringLiteral("/java-debug");
	QDir().mkpath(dir);
	const QStringList jars = QDir(dir).entryList({ QStringLiteral("com.microsoft.java.debug.plugin-*.jar") }, QDir::Files);

	const auto withServer = [=] {
		auto &servers = LanguageServers::instance();
		LspClient *client = servers.clientFor(QStringLiteral("java"));
		const auto resolve = [=](LspClient *lsp) {
			lsp->executeCommandWithResult(QStringLiteral("vscode.java.resolveMainClass"), QJsonArray { QString() }, [=](const QJsonValue &mains) {
				QString mainClass;
				QString projectName;
				const QString fileKey = key(file);
				for (const QJsonValue &v : mains.toArray()) {
					const QJsonObject o = v.toObject();
					if (mainClass.isEmpty() || key(o.value("filePath").toString()) == fileKey) {
						mainClass = o.value("mainClass").toString();
						projectName = o.value("projectName").toString();
					}
				}
				if (mainClass.isEmpty()) {
					fail(tr("No main class found"));
					return;
				}
				lsp->executeCommandWithResult(QStringLiteral("vscode.java.resolveClasspath"), QJsonArray { mainClass, projectName }, [=](const QJsonValue &cp) {
					const QJsonArray paths = cp.toArray();
					lsp->executeCommandWithResult(QStringLiteral("vscode.java.startDebugSession"), QJsonArray(), [=](const QJsonValue &port) {
						if (port.toInt() <= 0) {
							fail(tr("The Java debug server did not start"));
							return;
						}
						m_launch = expandObject(cfg.value(QStringLiteral("launch")).toObject(), {
							{ QStringLiteral("mainClass"), mainClass },
							{ QStringLiteral("projectName"), projectName },
							{ QStringLiteral("modulePaths"), QString::fromUtf8(QJsonDocument(paths.at(0).toArray()).toJson(QJsonDocument::Compact)) },
							{ QStringLiteral("classPaths"), QString::fromUtf8(QJsonDocument(paths.at(1).toArray()).toJson(QJsonDocument::Compact)) },
							{ QStringLiteral("cwd"), QDir::toNativeSeparators(root) },
						});
						connectTcp(quint16(port.toInt()), m_launch);
					});
				});
			});
		};
		if (client && client->isReady()) {
			resolve(client);
			return;
		}
		emit notify(tr("Waiting for the Java language server…"), false);
		auto *conn = new QMetaObject::Connection;
		*conn = connect(&servers, &LanguageServers::clientReady, this, [=](const QString &id, LspClient *lsp) {
			if (id == QLatin1String("java")) {
				disconnect(*conn);
				delete conn;
				QTimer::singleShot(1500, this, [=] { resolve(lsp); });
			}
		});
	};

	if (!jars.isEmpty()) {
		withServer();
		return;
	}
	emit notify(tr("Downloading java-debug…"), false);
	const QString base = QStringLiteral("https://repo1.maven.org/maven2/com/microsoft/java/com.microsoft.java.debug.plugin/");
	QNetworkReply *meta = m_network.get(QNetworkRequest(QUrl(base + QStringLiteral("maven-metadata.xml"))));
	connect(meta, &QNetworkReply::finished, this, [=] {
		meta->deleteLater();
		static const QRegularExpression releaseRe(QStringLiteral("<release>([^<]+)</release>"));
		const QString version = releaseRe.match(QString::fromUtf8(meta->readAll())).captured(1);
		if (version.isEmpty()) {
			fail(tr("Could not download java-debug"));
			return;
		}
		const QString name = QStringLiteral("com.microsoft.java.debug.plugin-%1.jar").arg(version);
		QNetworkReply *jar = m_network.get(QNetworkRequest(QUrl(base + version + QLatin1Char('/') + name)));
		connect(jar, &QNetworkReply::finished, this, [=] {
			jar->deleteLater();
			QFile f(dir + QLatin1Char('/') + name);
			if (jar->error() != QNetworkReply::NoError || !f.open(QIODevice::WriteOnly)) {
				fail(tr("Could not download java-debug"));
				return;
			}
			f.write(jar->readAll());
			f.close();
			// The language server must be restarted to load the plug-in.
			LanguageServers::instance().restart(QStringLiteral("java"));
			withServer();
		});
	});
}

// ---------------------------------------------------------------------------
// Adapter protocol
// ---------------------------------------------------------------------------

void DebugManager::launchWith(const QString &adapter, const QString &program, const QStringList &args, const QJsonObject &launch, const QString &cwd)
{
	m_launch = launch;
	m_client = new DapClient(this);
	wireClient();
	connect(m_client, &DapClient::connected, this, [this, adapter] {
		m_client->request(QStringLiteral("initialize"),
			QJsonObject {
				{ "clientID", "ryte" },
				{ "clientName", "RYTE" },
				{ "adapterID", adapter },
				{ "pathFormat", "path" },
				{ "linesStartAt1", true },
				{ "columnsStartAt1", true },
				{ "supportsVariableType", true },
				{ "supportsRunInTerminalRequest", false },
				{ "locale", QLocale().name() },
			},
			[this](bool ok, const QJsonObject &capabilities, const QString &message) {
				if (!ok) {
					fail(tr("The debug adapter failed to initialize: %1").arg(message));
					return;
				}
				m_capabilities = capabilities;
				m_client->request(m_launchCommand, m_launch, [this](bool launched, const QJsonObject &, const QString &msg) {
					if (!launched) {
						fail(tr("Launch failed: %1").arg(msg));
					}
				});
			});
	});
	m_client->startProcess(program, args, cwd);
}

void DebugManager::connectTcp(quint16 port, const QJsonObject &launch)
{
	m_launch = launch;
	m_client = new DapClient(this);
	wireClient();
	connect(m_client, &DapClient::connected, this, [this] {
		m_client->request(QStringLiteral("initialize"),
			QJsonObject { { "clientID", "ryte" }, { "clientName", "RYTE" }, { "adapterID", "java" }, { "pathFormat", "path" },
				{ "linesStartAt1", true }, { "columnsStartAt1", true }, { "supportsVariableType", true } },
			[this](bool ok, const QJsonObject &capabilities, const QString &message) {
				if (!ok) {
					fail(tr("The debug adapter failed to initialize: %1").arg(message));
					return;
				}
				m_capabilities = capabilities;
				m_client->request(QStringLiteral("launch"), m_launch, [this](bool launched, const QJsonObject &, const QString &msg) {
					if (!launched) {
						fail(tr("Launch failed: %1").arg(msg));
					}
				});
			});
	});
	m_client->connectTcp(QStringLiteral("127.0.0.1"), port);
}

void DebugManager::wireClient()
{
	m_capabilities = {};
	++m_memoryGeneration;
	connect(m_client, &DapClient::log, this, [this](const QString &text) { emit output(QStringLiteral("console"), text + QLatin1Char('\n')); });
	connect(m_client, &DapClient::closed, this, [this](const QString &reason) {
		if (isActive()) {
			emit output(QStringLiteral("console"), reason + QLatin1Char('\n'));
			endSession();
		}
	});
	connect(m_client, &DapClient::reverseRequest, this, [this](int seq, const QString &command, const QJsonObject &) {
		// RYTE runs programs in the adapter's internal console.
		m_client->respond(seq, command, false);
	});
	connect(m_client, &DapClient::event, this, [this](const QString &name, const QJsonObject &body) {
		if (name == QLatin1String("capabilities")) {
			const auto update = body.value("capabilities").toObject();
			for (auto it = update.begin(); it != update.end(); ++it) m_capabilities.insert(it.key(), it.value());
		} else if (name == QLatin1String("initialized")) {
			m_configured = true;
			for (const QString &file : breakpointFiles()) {
				sendBreakpoints(file);
			}
			m_client->request(QStringLiteral("setExceptionBreakpoints"), QJsonObject { { "filters", QJsonArray() } });
			m_client->request(QStringLiteral("configurationDone"));
			setState(State::Running);
		} else if (name == QLatin1String("stopped")) {
			onStopped(body);
		} else if (name == QLatin1String("continued")) {
			setState(State::Running);
			emit executionCleared();
		} else if (name == QLatin1String("output")) {
			const QString category = body.value("category").toString(QStringLiteral("console"));
			if (category != QLatin1String("telemetry")) {
				emit output(category, body.value("output").toString());
			}
		} else if (name == QLatin1String("terminated") || name == QLatin1String("exited")) {
			if (name == QLatin1String("exited")) {
				emit output(QStringLiteral("console"), tr("Program exited with code %1\n").arg(body.value("exitCode").toInt()));
			} else {
				endSession();
			}
		} else if (name == QLatin1String("breakpoint")) {
			for (const QString &file : breakpointFiles()) {
				emit breakpointsChanged(file);
			}
		}
	});
}

void DebugManager::onStopped(const QJsonObject &body)
{
	m_threadId = body.value("threadId").toInt(m_threadId);
	setState(State::Stopped);
	const QString reason = body.value("reason").toString();
	m_client->request(QStringLiteral("threads"), QJsonObject(), [this, reason](bool ok, const QJsonObject &b, const QString &) {
		m_threads.clear();
		if (ok) {
			for (const QJsonValue &v : b.value("threads").toArray()) {
				m_threads << DebugThread { v.toObject().value("id").toInt(), v.toObject().value("name").toString() };
			}
		}
		if (m_threadId == 0 && !m_threads.isEmpty()) {
			m_threadId = m_threads.first().id;
		}
		m_client->request(QStringLiteral("stackTrace"), QJsonObject { { "threadId", m_threadId }, { "startFrame", 0 }, { "levels", qBound(1, Settings::intValue("debug.stackFrames"), 1000) } },
			[this, reason](bool okStack, const QJsonObject &sb, const QString &) {
				m_frames.clear();
				if (okStack) {
					for (const QJsonValue &v : sb.value("stackFrames").toArray()) {
						const QJsonObject o = v.toObject();
						StackFrame f;
						f.id = o.value("id").toInt();
						f.name = o.value("name").toString();
						f.path = QDir::cleanPath(QDir::fromNativeSeparators(o.value("source").toObject().value("path").toString()));
						f.line = qMax(0, o.value("line").toInt() - 1);
						f.column = qMax(0, o.value("column").toInt() - 1);
						m_frames << f;
					}
				}
				// Select the first frame that has source.
				m_frameId = 0;
				for (const StackFrame &f : m_frames) {
					if (!f.path.isEmpty() && QFileInfo::exists(f.path)) {
						m_frameId = f.id;
						emit stopped(f.path, f.line, reason);
						break;
					}
				}
				emit framesChanged();
				loadScopes();
			});
	});
}

void DebugManager::selectFrame(int frameId)
{
	m_frameId = frameId;
	for (const StackFrame &f : m_frames) {
		if (f.id == frameId && !f.path.isEmpty()) {
			emit stopped(f.path, f.line, QStringLiteral("frame"));
		}
	}
	emit framesChanged();
	loadScopes();
}

void DebugManager::loadScopes()
{
	m_scopes.clear();
	if (!m_client || m_frameId == 0) {
		emit scopesChanged();
		return;
	}
	m_client->request(QStringLiteral("scopes"), QJsonObject { { "frameId", m_frameId } }, [this](bool ok, const QJsonObject &body, const QString &) {
		m_scopes.clear();
		if (ok) {
			for (const QJsonValue &v : body.value("scopes").toArray()) {
				const QJsonObject o = v.toObject();
				m_scopes << DebugScope { o.value("name").toString(), o.value("variablesReference").toInt(), o.value("expensive").toBool() };
			}
		}
		emit scopesChanged();
		emit watchesChanged();
		loadInlineValues();
	});
}

void DebugManager::loadInlineValues()
{
	const int request = ++m_inlineRequest;
	if (!Settings::boolValue("debug.inlineValues")) {
		return;
	}
	const StackFrame *frame = nullptr;
	for (const StackFrame &f : m_frames) {
		if (f.id == m_frameId) {
			frame = &f;
		}
	}
	if (!frame || frame->path.isEmpty()) {
		return;
	}
	const QString path = frame->path;
	const int line = frame->line;
	// Locals (and arguments) of the frame: the scopes that are cheap to read, at most three.
	QList<int> references;
	for (const DebugScope &scope : std::as_const(m_scopes)) {
		if (!scope.expensive && scope.variablesReference > 0 && references.size() < 3) {
			references << scope.variablesReference;
		}
	}
	if (references.isEmpty()) {
		return;
	}
	auto values = std::make_shared<QHash<QString, QString>>();
	auto pending = std::make_shared<int>(int(references.size()));
	for (int reference : references) {
		variables(reference, [this, request, path, line, values, pending](const QList<DebugVariable> &vars) {
			for (const DebugVariable &v : vars) {
				if (!values->contains(v.name) && values->size() < 200) {
					values->insert(v.name, v.value);
				}
			}
			if (--*pending == 0 && request == m_inlineRequest && m_state == State::Stopped) {
				emit inlineValuesChanged(path, line, *values);
			}
		});
	}
}

void DebugManager::variables(int reference, std::function<void(QList<DebugVariable>)> callback)
{
	if (!m_client || reference <= 0) {
		callback({});
		return;
	}
	m_client->request(QStringLiteral("variables"), QJsonObject { { "variablesReference", reference } },
		[callback](bool ok, const QJsonObject &body, const QString &) {
			QList<DebugVariable> out;
			if (ok) {
				for (const QJsonValue &v : body.value("variables").toArray()) {
					const QJsonObject o = v.toObject();
					out << DebugVariable { o.value("name").toString(), o.value("value").toString(), o.value("type").toString(),
						o.value("variablesReference").toInt() };
				}
			}
			callback(out);
		});
}

void DebugManager::evaluate(const QString &expression, const QString &context, std::function<void(QString, int, bool)> callback)
{
	if (!m_client || m_state != State::Stopped) {
		callback(tr("not available"), 0, false);
		return;
	}
	QJsonObject args { { "expression", expression }, { "context", context } };
	if (m_frameId) {
		args["frameId"] = m_frameId;
	}
	m_client->request(QStringLiteral("evaluate"), args, [callback](bool ok, const QJsonObject &body, const QString &message) {
		callback(ok ? body.value("result").toString() : message, body.value("variablesReference").toInt(), ok);
	});
}

void DebugManager::readMemory(quint64 address, int count, std::function<void(QByteArray, bool)> callback)
{
	if (!m_client || m_state != State::Stopped || !m_capabilities.value("supportsReadMemoryRequest").toBool() || count < 1 || count > 1048576) { callback({}, false); return; }
	const auto client = m_client; const auto generation = m_memoryGeneration;
	QJsonObject args { { "memoryReference", QStringLiteral("0x%1").arg(address, 0, 16) }, { "count", count }, { "offset", 0 } };
	m_client->request(QStringLiteral("readMemory"), args, [this,client,generation,address,count,callback](bool ok, const QJsonObject &body, const QString &) {
		QByteArray data;
		ok = ok && client && m_client == client && generation == m_memoryGeneration && m_state == State::Stopped && DebugMemory::read(body,address,count,&data);
		callback(ok ? data : QByteArray(), ok);
	});
}

void DebugManager::writeMemory(quint64 address, const QByteArray &data, std::function<void(bool)> callback)
{
	if (!m_client || m_state != State::Stopped || !m_capabilities.value("supportsWriteMemoryRequest").toBool() || data.isEmpty() || data.size() > 1048576) { callback(false); return; }
	const auto client = m_client; const auto generation = m_memoryGeneration; const int count = data.size();
	QJsonObject args { { "memoryReference", QStringLiteral("0x%1").arg(address, 0, 16) }, { "offset", 0 },
		{ "data", QString::fromLatin1(data.toBase64()) }, { "allowPartial", false } };
	m_client->request(QStringLiteral("writeMemory"), args, [this,client,generation,count,callback](bool ok, const QJsonObject &body, const QString &) {
		callback(ok && client && m_client == client && generation == m_memoryGeneration && m_state == State::Stopped && DebugMemory::wrote(body,count));
	});
}

void DebugManager::addWatch(const QString &expression)
{
	if (expression.trimmed().isEmpty()) {
		return;
	}
	m_watches << expression.trimmed();
	QSettings().setValue(QStringLiteral("debug/watches"), m_watches);
	emit watchesChanged();
}

void DebugManager::removeWatch(int index)
{
	if (index >= 0 && index < m_watches.size()) {
		m_watches.removeAt(index);
		QSettings().setValue(QStringLiteral("debug/watches"), m_watches);
		emit watchesChanged();
	}
}

// ---------------------------------------------------------------------------
// Execution control
// ---------------------------------------------------------------------------

void DebugManager::continueExecution()
{
	++m_inlineRequest;
	if (m_client && m_state == State::Stopped) {
		m_client->request(QStringLiteral("continue"), QJsonObject { { "threadId", m_threadId } });
		setState(State::Running);
		emit executionCleared();
	}
}

void DebugManager::pause()
{
	if (m_client && m_state == State::Running) {
		m_client->request(QStringLiteral("pause"), QJsonObject { { "threadId", m_threadId ? m_threadId : 1 } });
	}
}

void DebugManager::stepOver()
{
	if (m_client && m_state == State::Stopped) {
		m_client->request(QStringLiteral("next"), QJsonObject { { "threadId", m_threadId } });
		setState(State::Running);
	}
}

void DebugManager::stepInto()
{
	if (m_client && m_state == State::Stopped) {
		m_client->request(QStringLiteral("stepIn"), QJsonObject { { "threadId", m_threadId } });
		setState(State::Running);
	}
}

void DebugManager::stepOut()
{
	if (m_client && m_state == State::Stopped) {
		m_client->request(QStringLiteral("stepOut"), QJsonObject { { "threadId", m_threadId } });
		setState(State::Running);
	}
}

void DebugManager::stop()
{
	if (!isActive()) {
		return;
	}
	if (m_client && m_client->isConnected()) {
		QPointer<DapClient> client = m_client;
		client->request(QStringLiteral("disconnect"), QJsonObject { { "terminateDebuggee", true } }, [this](bool, const QJsonObject &, const QString &) {
			endSession();
		});
		// Don't wait forever for adapters that never answer.
		QTimer::singleShot(2500, this, [this, client] {
			if (client && client == m_client) {
				endSession();
			}
		});
	} else {
		endSession();
	}
}

void DebugManager::restart()
{
	const QString file = m_lastFile;
	const QString root = m_lastRoot;
	const QJsonObject configuration = m_lastConfiguration;
	const auto again = [this, file, root, configuration] {
		if (!configuration.isEmpty()) {
			startConfiguration(configuration, root);
		} else if (!file.isEmpty()) {
			start(file, root);
		}
	};
	if (!isActive()) {
		again();
		return;
	}
	auto *conn = new QMetaObject::Connection;
	*conn = connect(this, &DebugManager::stateChanged, this, [=](State s) {
		if (s == State::Idle) {
			disconnect(*conn);
			delete conn;
			QTimer::singleShot(200, this, again);
		}
	});
	stop();
}

void DebugManager::endSession()
{
	++m_memoryGeneration;
	m_capabilities = {};
	if (m_client) {
		DapClient *client = m_client;
		m_client = nullptr;
		client->stop();
		client->deleteLater();
	}
	m_configured = false;
	m_threads.clear();
	m_frames.clear();
	m_scopes.clear();
	m_threadId = 0;
	m_frameId = 0;
	emit executionCleared();
	emit framesChanged();
	emit scopesChanged();
	if (m_state != State::Idle) {
		emit output(QStringLiteral("console"), tr("Debug session ended\n"));
	}
	setState(State::Idle);
}
