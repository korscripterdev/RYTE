#include "remote/ExecTarget.h"
#include "remote/RemoteSync.h"
#include "ui/MainWindow.h"
#include "log/Log.h"

#include "core/Diagnostics.h"
#include "core/ProblemExplain.h"
#include "debug/DebugConsole.h"
#include "debug/DebugManager.h"
#include "debug/DebugPanel.h"
#include "debug/LaunchConfig.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalPanel.h"
#include "ui/CommandPalette.h"
#include "ui/Toast.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QProcess>
#include <QSettings>
#include <climits>
#include <QtConcurrent>

#include "ai/AiCli.h"
#include "core/Env.h"
#include "core/Settings.h"
#include "core/Tasks.h"
#include "python/PythonEnv.h"
#include <QTextBlock>

#include <algorithm>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

#include "ui/MainWindowPanels.h"

// Running and debugging: project actions, tasks, the current file, debugger wiring,
// problem matchers, Python environments and the REPL.

void MainWindow::runProject(int action)
{
	const auto act = static_cast<ProjectTools::Action>(action);
	if (m_root.isEmpty()) {
		if (act == ProjectTools::Action::Run) {
			runCurrentFile();
		}
		return;
	}
	QString cwd;
	const QString command = ProjectTools::commandFor(m_root, act, &cwd);
	if (command.isEmpty()) {
		if (act == ProjectTools::Action::Run) {
			runCurrentFile();
		} else {
			notify(tr("No build system detected in this folder"), Toast::Warning);
		}
		return;
	}
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveProjectFiles();
	}
	const bool cmake = QFileInfo::exists(m_root + QStringLiteral("/CMakeLists.txt"));
	m_runAfterBuild = cmake && act == ProjectTools::Action::Run;
	static const char *const kActions[] = { "build", "run", "test", "clean" };
	const QString what = QString::fromLatin1(kActions[qBound(0, action, 3)]);
	Log::setActivity(what + QStringLiteral(": ") + command);
	RYTE_LOG_INFO("Build").field(QStringLiteral("action"), what).field(QStringLiteral("systems"), QJsonArray::fromStringList(ProjectTools::detectSystems(m_root)))
		<< "Project " << what << ": " << command;
	runInTerminal(command, cwd);
}

namespace {

// Where the last launch.json configuration picked in a folder is remembered.
QString debugConfigurationKey(const QString &root)
{
	return QStringLiteral("debug/configuration/") + QString::fromLatin1(QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha1).toHex());
}

Tasks::Context taskContext(const QString &root, CodeEditorTab *tab)
{
	Tasks::Context c;
	c.root = root;
	if (tab) {
		c.file = tab->filePath();
		c.line = tab->editor()->textCursor().blockNumber();
		c.selectedText = tab->editor()->textCursor().selectedText();
	}
	return c;
}

} // namespace

bool MainWindow::runTask(const QString &label)
{
	QString error;
	const QList<Tasks::Task> tasks = Tasks::load(m_root, &error);
	if (!error.isEmpty()) {
		notify(tr("tasks.json has an error: %1").arg(error), Toast::Error);
		return false;
	}
	const Tasks::Task *task = Tasks::find(tasks, label);
	if (!task) {
		return false;
	}
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveAll();
	}
	QString cwd;
	const QString command = Tasks::commandLine(tasks, *task, taskContext(m_root, currentCodeTab()), &cwd);
	if (command.isEmpty()) {
		return false;
	}
	appendOutput(tr("Task: %1").arg(task->label));
	// Problems from the task's output (its problemMatcher, or the built-in ones).
	PendingMatch pending;
	QString matcherError;
	for (const QJsonValue &value : Tasks::problemMatchers(tasks, *task)) {
		pending.matchers += ProblemMatchers::parse(value, m_root, &matcherError);
	}
	if (!matcherError.isEmpty()) {
		appendOutput(tr("Problem matcher: %1").arg(matcherError));
	}
	if (pending.matchers.isEmpty() && Settings::boolValue("problems.detectInOutput")) {
		pending.matchers = ProblemMatchers::autoDetect();
	}
	pending.cwd = cwd.isEmpty() ? m_root : cwd;
	pending.owner = QStringLiteral("task:") + task->label;
	pending.label = task->label;
	Diagnostics::instance().clearOwner(pending.owner);
	m_pendingMatchers.insert(command, pending);
	runInTerminal(command, cwd);
	return true;
}

bool MainWindow::runDefaultTask(const QString &group)
{
	const QList<Tasks::Task> tasks = Tasks::load(m_root);
	const Tasks::Task *task = Tasks::defaultTask(tasks, group);
	return task && runTask(task->label);
}

void MainWindow::taskPicker()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to run its tasks"), Toast::Warning);
		return;
	}
	QList<PaletteItem> items;
	for (const Tasks::Task &t : Tasks::load(m_root)) {
		const QString label = t.label;
		const QString detail = t.detail.isEmpty() ? (t.group.isEmpty() ? QString() : t.group) : t.detail;
		items << PaletteItem { label, detail, t.group == QLatin1String("test") ? QStringLiteral("check") : QStringLiteral("build"), [this, label] { runTask(label); } };
	}
	// Without tasks.json, offer the detected build system's actions.
	if (items.isEmpty()) {
		items << PaletteItem { tr("Build Project"), QString(), QStringLiteral("build"), [this] { runProject(int(ProjectTools::Action::Build)); } };
		items << PaletteItem { tr("Run Tests"), QString(), QStringLiteral("check"), [this] { runProject(int(ProjectTools::Action::Test)); } };
		items << PaletteItem { tr("Clean"), QString(), QStringLiteral("trash"), [this] { runProject(int(ProjectTools::Action::Clean)); } };
	}
	items << PaletteItem { tr("Configure Tasks…"), Tasks::filePath(m_root), QStringLiteral("settings"), [this] { configureTasks(); } };
	m_palette->open(items, tr("Select the task to run"));
}

void MainWindow::configureTasks()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to run its tasks"), Toast::Warning);
		return;
	}
	const QString path = Tasks::filePath(m_root);
	if (!QFileInfo::exists(path)) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile f(path);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(Tasks::templateJson());
		}
	}
	openFile(path);
}

void MainWindow::runCurrentFile()
{
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		notify(tr("Open a source file to run it"), Toast::Warning);
		return;
	}
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveTab(tab);
	}
	// Web pages and Markdown "run" as the live preview beside the editor.
	const QString suffix = QFileInfo(tab->filePath()).suffix().toLower();
	if (QStringList { QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("xhtml"), QStringLiteral("md"), QStringLiteral("markdown") }.contains(suffix)) {
		openMarkdownPreview();
		return;
	}
	// Shaders "run" as the live preview too.
	if (QStringList { QStringLiteral("frag"), QStringLiteral("fs"), QStringLiteral("glsl"), QStringLiteral("fsh"), QStringLiteral("hlsl"), QStringLiteral("fx"),
			QStringLiteral("shader") }.contains(suffix)) {
		openShaderPreview();
		return;
	}
	QString cwd;
	QString command = ProjectTools::runFileCommand(tab->filePath(), m_root, &cwd);
	if (command.isEmpty()) {
		notify(tr("Don't know how to run %1 files").arg(QFileInfo(tab->filePath()).suffix()), Toast::Warning);
		return;
	}
	command = applyRunFileOptions(tab->filePath(), command);
	runInTerminal(command, cwd);
}

void MainWindow::startDebugging()
{
	auto &debug = DebugManager::instance();
	if (debug.isActive()) {
		debug.continueExecution();
		return;
	}
	// The launch.json configuration picked last in this folder, when it still exists.
	const QString remembered = QSettings().value(debugConfigurationKey(m_root)).toString();
	if (!m_root.isEmpty() && !remembered.isEmpty() && LaunchConfig::find(LaunchConfig::load(m_root), remembered)) {
		startDebugConfiguration(remembered);
		return;
	}
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		showSidePanel(DebugPanelIndex);
		notify(tr("Open a source file to debug it"), Toast::Warning);
		return;
	}
	if (!debug.canDebug(tab->filePath())) {
		notify(tr("Debugging isn't available for %1 files yet").arg(tab->editor()->language().name), Toast::Warning);
		return;
	}
	prepareDebugView();
	debug.start(tab->filePath(), m_root);
}

void MainWindow::prepareDebugView()
{
	if (Settings::boolValue("debug.saveBeforeStart")) {
		saveAll();
	}
	m_debugConsole->clear();
	if (Settings::boolValue("debug.openDebugView")) {
		showSidePanel(DebugPanelIndex);
	}
	if (Settings::boolValue("debug.openDebugConsole")) {
		showBottomTab(DebugConsoleTab);
	}
}

void MainWindow::startDebugConfiguration(const QString &name)
{
	QString error;
	const QList<LaunchConfig::Configuration> configurations = LaunchConfig::load(m_root, &error);
	if (!error.isEmpty()) {
		notify(tr("launch.json has an error: %1").arg(error), Toast::Error);
		return;
	}
	const LaunchConfig::Configuration *config = LaunchConfig::find(configurations, name);
	if (!config) {
		notify(tr("There is no debug configuration named \"%1\" in launch.json").arg(name), Toast::Warning);
		return;
	}
	QSettings().setValue(debugConfigurationKey(m_root), name);
	const QString preLaunchTask = config->raw.value(QStringLiteral("preLaunchTask")).toString();
	if (!preLaunchTask.isEmpty()) {
		// Debugging starts when the task's command finishes without an error (publishProblems).
		if (!runTask(preLaunchTask)) {
			notify(tr("preLaunchTask \"%1\" was not found in tasks.json").arg(preLaunchTask), Toast::Error);
			return;
		}
		m_debugAfterTask = { preLaunchTask, name };
		notify(tr("Running \"%1\" before debugging…").arg(preLaunchTask));
		return;
	}
	prepareDebugView();
	DebugManager::instance().startConfiguration(LaunchConfig::substitute(config->raw, taskContext(m_root, currentCodeTab())), m_root);
}

void MainWindow::debugConfigurationPicker()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to use its launch.json"), Toast::Warning);
		return;
	}
	QList<PaletteItem> items;
	const QString remembered = QSettings().value(debugConfigurationKey(m_root)).toString();
	for (const LaunchConfig::Configuration &c : LaunchConfig::load(m_root)) {
		const QString name = c.name;
		const QString detail = c.type + (c.request == QLatin1String("attach") ? tr(" · attach") : QString()) + (name == remembered ? tr(" · last used") : QString());
		items << PaletteItem { name, detail, QStringLiteral("bug"), [this, name] { startDebugConfiguration(name); } };
	}
	if (auto *tab = currentCodeTab(); tab && !tab->filePath().isEmpty()) {
		items << PaletteItem { tr("Current File"), QFileInfo(tab->filePath()).fileName(), QStringLiteral("play"), [this] {
			QSettings().remove(debugConfigurationKey(m_root));
			startDebugging();
		} };
	}
	items << PaletteItem { tr("Add Configuration…"), LaunchConfig::filePath(m_root), QStringLiteral("settings"), [this] { openLaunchJson(); } };
	m_palette->open(items, tr("Select the debug configuration to start"));
}

void MainWindow::openLaunchJson()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to use its launch.json"), Toast::Warning);
		return;
	}
	const QString path = LaunchConfig::filePath(m_root);
	if (!QFileInfo::exists(path)) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly)) {
			notify(tr("Could not create %1").arg(path), Toast::Error);
			return;
		}
		auto *tab = currentCodeTab();
		f.write(LaunchConfig::templateJson(tab ? tab->editor()->language().id : QString()));
	}
	openFile(path);
}

void MainWindow::wireDebugger()
{
	auto &debug = DebugManager::instance();
	connect(m_debugPanel, &DebugPanel::startRequested, this, &MainWindow::startDebugging);
	connect(m_debugPanel, &DebugPanel::openLocation, this, [this](const QString &path, int line) { openFile(path, line); });
	connect(&debug, &DebugManager::notify, this, [this](const QString &message, bool error) { notify(message, error ? Toast::Error : Toast::Info); });
	connect(&debug, &DebugManager::stopped, this, [this](const QString &path, int line, const QString &) {
		for (EditorTab *t : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
				code->editor()->setExecutionLine(-1);
			}
		}
		if (auto *code = qobject_cast<CodeEditorTab *>(openFile(path))) {
			code->editor()->setExecutionLine(line);
		}
		if (Settings::boolValue("debug.focusWindowOnBreak")) {
			raise();
			activateWindow();
		}
	});
	connect(&debug, &DebugManager::executionCleared, this, [this] {
		for (EditorTab *t : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
				code->editor()->setExecutionLine(-1);
			}
		}
	});
	connect(&debug, &DebugManager::stateChanged, this, [this](DebugManager::State state) {
		if (!m_debugStatus) {
			return;
		}
		const auto &d = DebugManager::instance();
		m_debugStatus->setVisible(state != DebugManager::State::Idle && Settings::boolValue("debug.showInStatusBar"));
		const QString what = state == DebugManager::State::Preparing ? tr("preparing") : state == DebugManager::State::Stopped ? tr("paused") : tr("running");
		m_debugStatus->setText(tr("Debugging %1 (%2)").arg(d.sessionName(), what));
	});
}

void MainWindow::publishProblems(const QString &command, int exitCode, const QString &output)
{
	const auto it = m_pendingMatchers.constFind(command);
	if (it == m_pendingMatchers.constEnd()) {
		return;
	}
	const PendingMatch pending = it.value();
	m_pendingMatchers.erase(it);
	if (!m_debugAfterTask.first.isEmpty() && pending.label == m_debugAfterTask.first) {
		const QString name = m_debugAfterTask.second;
		m_debugAfterTask = {};
		if (exitCode == 0) {
			QTimer::singleShot(0, this, [this, name] {
				const LaunchConfig::Configuration *config = nullptr;
				const QList<LaunchConfig::Configuration> configurations = LaunchConfig::load(m_root);
				config = LaunchConfig::find(configurations, name);
				if (config) {
					prepareDebugView();
					DebugManager::instance().startConfiguration(LaunchConfig::substitute(config->raw, taskContext(m_root, currentCodeTab())), m_root);
				}
			});
		} else {
			notify(tr("preLaunchTask \"%1\" failed (exit code %2); debugging was not started").arg(pending.label).arg(exitCode), Toast::Error);
		}
	}
	// Paths printed on an SSH host or in a container point at the folder there.
	QList<ProblemMatchers::Problem> problems = ProblemMatchers::match(pending.matchers, ExecTarget::forFolder(m_root).mapOutput(output), pending.cwd);
	// Which package, where, and the line to fix; errors raised inside libraries move to your code.
	ProblemExplain::enrich(problems, output, m_root.isEmpty() ? pending.cwd : m_root);
	QHash<QString, QList<LspDiagnostic>> byPath;
	int errors = 0;
	int warnings = 0;
	for (const ProblemMatchers::Problem &p : problems) {
		byPath[p.path] << p.diagnostic;
		errors += p.diagnostic.severity == 1;
		warnings += p.diagnostic.severity == 2;
	}
	for (auto p = byPath.constBegin(); p != byPath.constEnd(); ++p) {
		Diagnostics::instance().set(pending.owner, p.key(), p.value());
	}
	if (errors + warnings > 0) {
		const QString what = pending.label.isEmpty() ? tr("Output") : pending.label;
		notify(tr("%1: %2 errors, %3 warnings").arg(what).arg(errors).arg(warnings), errors > 0 ? Toast::Error : Toast::Warning);
		if (errors > 0 && Settings::boolValue("problems.autoReveal")) {
			showBottomTab(ProblemsTab);
		}
	}
}

void MainWindow::runInTerminal(const QString &command, const QString &cwd)
{
	if (!m_pendingMatchers.contains(command) && Settings::boolValue("problems.detectInOutput")) {
		PendingMatch pending;
		pending.matchers = ProblemMatchers::autoDetect();
		pending.cwd = cwd.isEmpty() ? m_root : cwd;
		pending.owner = QStringLiteral("run");
		Diagnostics::instance().clearOwner(pending.owner);
		m_pendingMatchers.insert(command, pending);
	}
	if (Settings::boolValue("run.focusTerminal")) {
		showBottomTab(TerminalTab);
	}
	recordRun(command, cwd.isEmpty() ? m_root : cwd);
	const ExecTarget::Target target = ExecTarget::forFolder(m_root);
	if (!target.active()) {
		m_terminal->runCommand(command, cwd.isEmpty() ? m_root : cwd, Settings::boolValue("run.clearTerminal"));
		return;
	}
	// On the SSH host or in the container. The problems found in the output are kept under the
	// line the terminal really runs, and their paths are mapped back (publishProblems).
	QString program;
	QStringList args;
	target.command(command, cwd, true, &program, &args);
	const QString line = AiCli::shellCommand(program, args, Env::isWindows());
	if (m_pendingMatchers.contains(command)) {
		m_pendingMatchers.insert(line, m_pendingMatchers.take(command));
	}
	const QString dir = cwd.isEmpty() ? m_root : cwd;
	const auto run = [this, line, dir] { m_terminal->runCommand(line, dir, Settings::boolValue("run.clearTerminal")); };
	if (target.kind != ExecTarget::Target::Ssh || !m_remoteSync) {
		run(); // a container sees the folder itself
		return;
	}
	// The host must have the files just saved: push first, then run.
	// shortcut: waits for the next push to finish; a push that scanned before the save could finish first, rare with 3 s pushes.
	auto *once = new QMetaObject::Connection;
	*once = connect(m_remoteSync, &RemoteSync::finished, this, [this, once, run](bool push, bool ok, const QString &error) {
		if (!push) {
			return;
		}
		disconnect(*once);
		delete once;
		if (!ok) {
			notify(tr("Could not send the changes to the server before running: %1").arg(error), Toast::Error);
			return;
		}
		run();
	});
	m_remoteSync->push();
}

// ---------------------------------------------------------------------------
// Python
// ---------------------------------------------------------------------------

void MainWindow::pythonInterpreterPicker()
{
	const QString root = m_root;
	const QString current = PythonEnv::interpreter(root);
	notify(tr("Looking for Python interpreters…"));
	QPointer<MainWindow> self(this);
	(void)QtConcurrent::run([self, root, current] {
		const QList<PythonEnv::Interpreter> found = PythonEnv::discover(root, true);
		QMetaObject::invokeMethod(qApp, [self, root, current, found] {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			for (const PythonEnv::Interpreter &i : found) {
				QString label = QStringLiteral("Python ") + i.version;
				if (!i.name.isEmpty()) {
					label += QStringLiteral(" ('%1')").arg(i.name);
				}
				QString detail = i.kind + QStringLiteral("  ·  ") + QDir::toNativeSeparators(i.path);
				if (CodeEditorTab::samePath(i.path, current)) {
					detail = MainWindow::tr("current") + QStringLiteral("  ·  ") + detail;
				}
				const QString path = i.path;
				items << PaletteItem { label, detail, QStringLiteral("file-code"), [root, path] { PythonEnv::select(root, path); } };
			}
			items << PaletteItem { MainWindow::tr("Enter interpreter path…"), QString(), QStringLiteral("folder"), [self, root] {
				if (!self) {
					return;
				}
				const QString path = QFileDialog::getOpenFileName(self, MainWindow::tr("Select Python Interpreter"), root,
					Env::isWindows() ? QStringLiteral("python*.exe") : QString());
				if (!path.isEmpty()) {
					PythonEnv::select(root, path);
				}
			} };
			if (!root.isEmpty()) {
				items << PaletteItem { MainWindow::tr("Create Virtual Environment (.venv)…"), QString(), QStringLiteral("plus"), [self] {
					if (self) {
						self->createPythonEnvironment();
					}
				} };
			}
			self->m_palette->open(items, MainWindow::tr("Select Python interpreter (%n found)", nullptr, int(found.size())));
		}, Qt::QueuedConnection);
	});
}

void MainWindow::createPythonEnvironment()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first"), Toast::Warning);
		return;
	}
	const QString base = PythonEnv::interpreter(m_root);
	if (base.isEmpty()) {
		notify(tr("Python was not found on PATH"), Toast::Error);
		return;
	}
	const QString venv = QDir(m_root).filePath(QStringLiteral(".venv"));
	QString command = ProjectTools::quote(QDir::toNativeSeparators(base)) + QStringLiteral(" -m venv .venv");
	if (QFileInfo::exists(QDir(m_root).filePath(QStringLiteral("requirements.txt")))) {
		const QString venvPython = venv + (Env::isWindows() ? QStringLiteral("/Scripts/python.exe") : QStringLiteral("/bin/python"));
		command += QStringLiteral(" && ") + ProjectTools::quote(QDir::toNativeSeparators(venvPython)) + QStringLiteral(" -m pip install -r requirements.txt");
	}
	m_pendingVenv = venv;
	runInTerminal(command, m_root);
}

void MainWindow::startPythonRepl(const QString &thenSend)
{
	const QString python = PythonEnv::interpreter(m_root);
	if (python.isEmpty()) {
		notify(tr("Python was not found on PATH"), Toast::Error);
		return;
	}
	QString command = ProjectTools::quote(QDir::toNativeSeparators(python)) + QStringLiteral(" -i -u");
	const QString startup = Settings::stringValue("python.repl.startupCommand").trimmed();
	if (!startup.isEmpty()) {
		QString escaped = startup;
		escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
		command += QStringLiteral(" -c \"%1\"").arg(escaped);
	}
	m_replCommand = command;
	showBottomTab(TerminalTab);
	m_terminal->runCommand(command, m_root.isEmpty() ? QString() : m_root);
	m_terminal->focusInput();
	if (!thenSend.isEmpty()) {
		m_terminal->sendInput(thenSend);
	}
}

void MainWindow::runSelectionInPythonRepl()
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	CodeEditor *editor = tab->editor();
	QTextCursor c = editor->textCursor();
	QString code;
	if (c.hasSelection()) {
		code = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	} else {
		// The current line; a line opening a block ("def f():", "for ...:") takes the whole block.
		QTextBlock block = c.block();
		code = block.text();
		const auto indentOf = [](const QString &s) {
			int n = 0;
			while (n < s.size() && s[n].isSpace()) {
				++n;
			}
			return n;
		};
		const int baseIndent = indentOf(code);
		if (code.trimmed().endsWith(QLatin1Char(':'))) {
			QTextBlock next = block.next();
			while (next.isValid() && (next.text().trimmed().isEmpty() || indentOf(next.text()) > baseIndent)) {
				code += QLatin1Char('\n') + next.text();
				block = next;
				next = next.next();
			}
		}
		// Like VS Code: move past what was sent so Shift+Enter walks through the file.
		c.setPosition(block.position());
		c.movePosition(QTextCursor::NextBlock);
		editor->setTextCursor(c);
	}
	// Strip the common indentation so a nested block can be sent on its own.
	QStringList lines = code.split(QLatin1Char('\n'));
	int common = INT_MAX;
	for (const QString &l : lines) {
		if (!l.trimmed().isEmpty()) {
			int n = 0;
			while (n < l.size() && l[n].isSpace()) {
				++n;
			}
			common = qMin(common, n);
		}
	}
	if (common != INT_MAX && common > 0) {
		for (QString &l : lines) {
			l = l.mid(qMin(common, int(l.size())));
		}
	}
	lines.erase(std::remove_if(lines.begin(), lines.end(), [](const QString &l) { return l.trimmed().isEmpty(); }), lines.end());
	if (lines.isEmpty()) {
		return;
	}
	QString payload = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
	if (lines.size() > 1) {
		payload += QLatin1Char('\n'); // end the compound statement
	}
	showBottomTab(TerminalTab);
	if (!m_replCommand.isEmpty() && m_terminal->currentCommand() == m_replCommand) {
		m_terminal->sendInput(payload);
	} else {
		startPythonRepl(payload);
	}
}

void MainWindow::gradleOrMavenTasks()
{
	const QStringList systems = ProjectTools::detectSystems(m_root);
	const bool gradle = systems.join(QLatin1Char(' ')).contains(QLatin1String("Gradle"));
	const bool maven = systems.join(QLatin1Char(' ')).contains(QLatin1String("Maven"));
	if (m_root.isEmpty() || (!gradle && !maven)) {
		notify(tr("Open a Gradle or Maven project first"), Toast::Warning);
		return;
	}
	if (maven && !gradle) {
		QList<PaletteItem> items;
		for (const ProjectTools::BuildTask &t : ProjectTools::mavenGoals()) {
			const QString goal = t.name;
			items << PaletteItem { goal, t.description.isEmpty() ? t.group : t.group + QStringLiteral(" · ") + t.description, QStringLiteral("build"),
				[this, goal] { runInTerminal(QStringLiteral("mvn ") + goal, m_root); } };
		}
		m_palette->open(items, tr("Maven goal to run"));
		return;
	}
	// Gradle lists its own tasks (plugins add many); this can take a while the first time.
	const QString command = ProjectTools::gradleCommand(m_root);
	const QString program = command.startsWith(QLatin1String("./")) ? QDir(m_root).filePath(command.mid(2)) : command;
	auto *p = new QProcess(this);
	p->setWorkingDirectory(m_root);
	p->setProcessEnvironment(Env::programEnvironment());
	notify(tr("Asking Gradle for its tasks…"));
	connect(p, &QProcess::finished, this, [this, p, command](int code) {
		p->deleteLater();
		const QList<ProjectTools::BuildTask> tasks = ProjectTools::parseGradleTasks(QString::fromUtf8(p->readAllStandardOutput()));
		if (code != 0 || tasks.isEmpty()) {
			notify(tr("Gradle did not list its tasks: %1").arg(QString::fromUtf8(p->readAllStandardError()).trimmed().right(300)), Toast::Warning);
			return;
		}
		QList<PaletteItem> items;
		for (const ProjectTools::BuildTask &t : tasks) {
			const QString name = t.name;
			items << PaletteItem { name, t.description.isEmpty() ? t.group : t.group + QStringLiteral(" · ") + t.description, QStringLiteral("build"),
				[this, command, name] { runInTerminal(command + QLatin1Char(' ') + name, m_root); } };
		}
		m_palette->open(items, tr("Gradle task to run"));
	});
	p->start(program, { QStringLiteral("tasks"), QStringLiteral("--all"), QStringLiteral("--console=plain"), QStringLiteral("-q") });
}

