// Terminal and run conveniences: servers announced by a toast, the terminal tab's name, a
// sound for long commands, problems shown in the terminal, running processes in the status
// bar, the environment terminals get, the Run button's menu, Run Again, and per-file run
// options (arguments, a file for standard input, expected output to compare with).
#include "ui/MainWindow.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalView.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/MainWindowPanels.h"
#include "ui/ProblemsPanel.h"
#include "ui/Toast.h"

#include "core/Tasks.h"
#include "debug/DebugManager.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>

namespace {

QString runKey(const QString &path, const char *what)
{
	return QStringLiteral("runFile/%1/%2").arg(QString::fromLatin1(QCryptographicHash::hash(QDir::cleanPath(path).toUtf8(), QCryptographicHash::Sha1).toHex().left(16)),
		QString::fromLatin1(what));
}

// Lines without trailing spaces and without empty lines at the end.
QStringList normalizedLines(const QString &text)
{
	QStringList lines = QString(text).replace(QLatin1String("\r\n"), QLatin1String("\n")).split(QLatin1Char('\n'));
	for (QString &l : lines) {
		while (!l.isEmpty() && l.back().isSpace()) {
			l.chop(1);
		}
	}
	while (!lines.isEmpty() && lines.last().isEmpty()) {
		lines.removeLast();
	}
	return lines;
}

bool isSecretName(const QString &name)
{
	static const QStringList words = { QStringLiteral("TOKEN"), QStringLiteral("SECRET"), QStringLiteral("PASSWORD"), QStringLiteral("PASSWD"),
		QStringLiteral("API_KEY"), QStringLiteral("APIKEY"), QStringLiteral("PRIVATE"), QStringLiteral("CREDENTIAL"), QStringLiteral("AUTH") };
	const QString upper = name.toUpper();
	for (const QString &w : words) {
		if (upper.contains(w)) {
			return true;
		}
	}
	return false;
}

} // namespace

void MainWindow::wireTerminalFeatures()
{
	// A dev server printed its address: offer to open it.
	connect(m_terminal, &TerminalPanel::serverDetected, this, [this](const QString &url) {
		QList<Toast::Action> actions;
		actions << Toast::Action { tr("Open in Browser"), [url] { QDesktopServices::openUrl(QUrl(url)); } };
#ifdef RYTE_HAS_WEBENGINE
		actions << Toast::Action { tr("Open in RYTE"), [this, url] { openBrowser(QUrl(url)); } };
#endif
		actions << Toast::Action { tr("Copy Address"), [url] { QApplication::clipboard()->setText(url); } };
		notify(tr("A server is running at %1").arg(QUrl(url).authority() + QUrl(url).path()), Toast::Info, actions);
	});
	connect(m_terminal, &TerminalPanel::activeNameChanged, this, [this](const QString &name) {
		const bool show = Settings::boolValue("terminal.integrated.autoNames") && !name.isEmpty();
		m_bottomTabs->setTabText(TerminalTab, show ? tr("Terminal: %1").arg(name) : tr("Terminal"));
	});
	connect(m_terminal, &TerminalPanel::commandTimed, this, &MainWindow::commandEndedInBackground);
	connect(m_terminal, &TerminalPanel::commandCompleted, this, &MainWindow::checkExpectedOutput);
	connect(m_terminal, &TerminalPanel::busyChanged, this, &MainWindow::updateRunningStatus);
	// Clicking a problem also shows where the build printed it.
	connect(m_problems, &ProblemsPanel::openLocation, this, [this](const QString &path, int line, int) {
		if (!Settings::boolValue("problems.revealInTerminal") || path.isEmpty()) {
			return;
		}
		const QString name = QFileInfo(path).fileName();
		m_terminal->revealText({ QStringLiteral("%1:%2:").arg(name).arg(line + 1), QStringLiteral("%1(%2").arg(name).arg(line + 1),
			QStringLiteral("%1:%2").arg(name).arg(line + 1), QStringLiteral("%1\", line %2").arg(name).arg(line + 1) });
	});

	// Running commands in the status bar.
	m_runningStatus = new QToolButton(m_statusBar);
	m_runningStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_runningStatus->setIconSize(QSize(13, 13));
	m_runningStatus->hide();
	if (auto *layout = qobject_cast<QHBoxLayout *>(m_statusBar->layout())) {
		layout->insertWidget(layout->indexOf(m_problemStatus) + 1, m_runningStatus);
	}
	connect(m_runningStatus, &QToolButton::clicked, this, &MainWindow::showRunningProcesses);
	m_runningTimer.setInterval(1500);
	connect(&m_runningTimer, &QTimer::timeout, this, &MainWindow::updateRunningStatus);
	m_runningTimer.start();
}

void MainWindow::openTerminalHere(const QString &path)
{
	const QFileInfo info(path);
	showBottomTab(TerminalTab);
	m_terminal->newTerminalAt(info.isDir() ? info.absoluteFilePath() : info.absolutePath())->focusInput();
}

void MainWindow::updateRunningStatus()
{
	if (!m_runningStatus) {
		return;
	}
	int busy = 0;
	QStringList lines;
	for (const auto &[name, terminal] : m_terminal->terminals()) {
		if (terminal->isBusy()) {
			++busy;
			const QString command = terminal->currentCommand();
			lines << (command.isEmpty() ? name : QStringLiteral("%1: %2").arg(name, command.left(60)));
		}
	}
	const bool show = busy > 0 && Settings::boolValue("workbench.statusBar.showRunning");
	m_runningStatus->setVisible(show);
	if (show) {
		const Theme &t = RYTE_THEME.theme();
		m_runningStatus->setIcon(RYTE_THEME.icon(QStringLiteral("play"), t.color("success")));
		m_runningStatus->setText(QString::number(busy));
		m_runningStatus->setToolTip(tr("%n command(s) running", nullptr, busy) + QLatin1Char('\n') + lines.join(QLatin1Char('\n')));
	}
}

void MainWindow::showRunningProcesses()
{
	QMenu menu(this);
	for (const auto &[name, terminal] : m_terminal->terminals()) {
		if (!terminal->isBusy()) {
			continue;
		}
		const QString command = terminal->currentCommand();
		QMenu *sub = menu.addMenu(RYTE_THEME.icon(QStringLiteral("terminal")), command.isEmpty() ? name : QStringLiteral("%1 — %2").arg(command.left(50), name));
		QPointer<TerminalWidget> target(terminal);
		sub->addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Show"), this, [this, target] {
			if (target) {
				showBottomTab(TerminalTab);
				m_terminal->showTerminal(target);
			}
		});
		sub->addAction(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop"), this, [target] {
			if (target) {
				target->stop();
			}
		});
	}
	if (menu.isEmpty()) {
		menu.addAction(tr("Nothing is running"))->setEnabled(false);
	}
	menu.exec(m_runningStatus->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
}

// What terminals and commands get: PATH in order, then every variable (secrets hidden).
void MainWindow::showTerminalEnvironment()
{
	const QProcessEnvironment env = TerminalWidget::environment();
	QString text = tr("# Environment of new terminals and run commands") + QStringLiteral("\n\n");
	const QString pathKey = env.contains(QStringLiteral("Path")) ? QStringLiteral("Path") : QStringLiteral("PATH");
	text += QStringLiteral("## %1\n").arg(pathKey);
	const QChar sep = Env::isWindows() ? QLatin1Char(';') : QLatin1Char(':');
	int n = 0;
	for (const QString &entry : env.value(pathKey).split(sep, Qt::SkipEmptyParts)) {
		text += QStringLiteral("%1. %2%3\n").arg(++n, 2).arg(entry, QFileInfo(entry).isDir() ? QString() : QStringLiteral("    ") + tr("(missing)"));
	}
	text += QStringLiteral("\n## ") + tr("Variables") + QStringLiteral("\n");
	QStringList keys = env.keys();
	std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
	for (const QString &key : keys) {
		if (key == pathKey) {
			continue;
		}
		text += QStringLiteral("%1=%2\n").arg(key, isSecretName(key) ? QStringLiteral("••••••") : env.value(key));
	}
	auto *tab = new CodeEditorTab(tr("Terminal Environment"), text, QStringLiteral("markdown"), m_activeGroup);
	wireCodeTab(tab);
	addTab(tab);
}

// ---------------------------------------------------------------------------
// Run button menu, Run Again, per-file options
// ---------------------------------------------------------------------------

void MainWindow::fillRunMenu(QMenu *menu)
{
	menu->clear();
	const auto add = [this, menu](const QString &text, const QString &icon, const QString &command, std::function<void()> fn) {
		QAction *a = menu->addAction(RYTE_THEME.icon(icon), text, this, std::move(fn));
		const QString keys = commandKeys(command);
		if (!keys.isEmpty()) {
			a->setText(QStringLiteral("%1\t%2").arg(text, keys));
		}
	};
	add(tr("Run"), QStringLiteral("play"), QStringLiteral("Run Without Debugging"), [this] { runProject(int(ProjectTools::Action::Run)); });
	add(tr("Run Current File"), QStringLiteral("play"), QStringLiteral("Run Current File"), [this] { runCurrentFile(); });
	add(tr("Run Current File with Options…"), QStringLiteral("settings"), QStringLiteral("Run Current File with Options…"), [this] { editRunOptions(); });
	add(tr("Start Debugging"), QStringLiteral("bug"), QStringLiteral("Start Debugging / Continue"), [this] { startDebugging(); });
	add(tr("Build Project"), QStringLiteral("build"), QStringLiteral("Build Project"), [this] { runCommandById(QStringLiteral("Build Project")); });
	add(tr("Run Tests"), QStringLiteral("check"), QStringLiteral("Run Tests"), [this] { runCommandById(QStringLiteral("Run Tests")); });
	if (!m_runHistory.isEmpty()) {
		menu->addSeparator();
		menu->addSection(tr("Recent"));
		for (int i = 0; i < m_runHistory.size() && i < 5; ++i) {
			const RunRecord record = m_runHistory.at(i);
			QAction *a = menu->addAction(RYTE_THEME.icon(QStringLiteral("repeat")), record.command.left(70), this, [this, record] { runInTerminal(record.command, record.cwd); });
			a->setToolTip(QDir::toNativeSeparators(record.cwd));
			if (i == 0) {
				const QString keys = commandKeys(QStringLiteral("Run Again"));
				if (!keys.isEmpty()) {
					a->setText(QStringLiteral("%1\t%2").arg(record.command.left(70), keys));
				}
			}
		}
	}
	if (!m_root.isEmpty()) {
		const QList<Tasks::Task> tasks = Tasks::load(m_root);
		if (!tasks.isEmpty()) {
			menu->addSeparator();
			menu->addSection(tr("Tasks"));
			for (int i = 0; i < tasks.size() && i < 5; ++i) {
				const QString label = tasks.at(i).label;
				menu->addAction(RYTE_THEME.icon(tasks.at(i).group == QLatin1String("test") ? QStringLiteral("check") : QStringLiteral("build")), label, this,
					[this, label] { runTask(label); });
			}
			if (tasks.size() > 5) {
				menu->addAction(tr("More Tasks…"), this, [this] { taskPicker(); });
			}
		}
	}
}

void MainWindow::recordRun(const QString &command, const QString &cwd)
{
	if (command.trimmed().isEmpty()) {
		return;
	}
	for (int i = 0; i < m_runHistory.size(); ++i) {
		if (m_runHistory.at(i).command == command && m_runHistory.at(i).cwd == cwd) {
			m_runHistory.removeAt(i);
			break;
		}
	}
	m_runHistory.prepend(RunRecord { command, cwd });
	while (m_runHistory.size() > 10) {
		m_runHistory.removeLast();
	}
}

void MainWindow::runAgain()
{
	if (DebugManager::instance().isActive()) {
		DebugManager::instance().restart();
		return;
	}
	if (m_runHistory.isEmpty()) {
		notify(tr("Nothing has been run yet"), Toast::Info);
		return;
	}
	const RunRecord record = m_runHistory.first();
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveProjectFiles();
	}
	runInTerminal(record.command, record.cwd);
}

// Saves the unsaved files of the open folder (not unrelated files from elsewhere).
void MainWindow::saveProjectFiles()
{
	for (EditorTab *tab : allTabs()) {
		if (!tab->isModified() || tab->filePath().isEmpty()) {
			continue;
		}
		if (m_root.isEmpty() || QDir::cleanPath(tab->filePath()).startsWith(QDir::cleanPath(m_root) + QLatin1Char('/'))) {
			saveTab(tab);
		}
	}
}

MainWindow::RunFileOptions MainWindow::runFileOptions(const QString &path) const
{
	QSettings s;
	RunFileOptions o;
	o.arguments = s.value(runKey(path, "args")).toString();
	o.input = s.value(runKey(path, "input")).toString();
	o.expected = s.value(runKey(path, "expected")).toString();
	return o;
}

// The options dialog: arguments, a file for standard input and a file with the expected output.
void MainWindow::editRunOptions()
{
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		notify(tr("Open a source file to run it"), Toast::Warning);
		return;
	}
	const QString path = tab->filePath();
	const QFileInfo info(path);
	const RunFileOptions current = runFileOptions(path);
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Run %1").arg(info.fileName()));
	auto *form = new QFormLayout(&dialog);
	auto *args = new QLineEdit(current.arguments, &dialog);
	args->setPlaceholderText(tr("e.g. --verbose data.csv"));
	const auto fileRow = [&dialog, &info](const QString &value, const QStringList &guesses) {
		auto *row = new QWidget(&dialog);
		auto *layout = new QHBoxLayout(row);
		layout->setContentsMargins(0, 0, 0, 0);
		auto *edit = new QLineEdit(value, row);
		edit->setClearButtonEnabled(true);
		for (const QString &g : guesses) {
			if (QFileInfo::exists(info.dir().filePath(g))) {
				edit->setPlaceholderText(g); // a file next to it that could be meant
				break;
			}
		}
		auto *browse = new QPushButton(MainWindow::tr("Browse…"), row);
		layout->addWidget(edit, 1);
		layout->addWidget(browse);
		QObject::connect(browse, &QPushButton::clicked, row, [edit, &info, row] {
			const QString file = QFileDialog::getOpenFileName(row, MainWindow::tr("Choose a File"), info.absolutePath());
			if (!file.isEmpty()) {
				edit->setText(QDir(info.absolutePath()).relativeFilePath(file));
			}
		});
		return qMakePair(row, edit);
	};
	const QString base = info.completeBaseName();
	const auto [inputRow, input] = fileRow(current.input, { base + QStringLiteral(".in"), QStringLiteral("input.txt"), QStringLiteral("in.txt") });
	const auto [expectedRow, expected] = fileRow(current.expected,
		{ base + QStringLiteral(".out"), base + QStringLiteral(".ans"), QStringLiteral("output.txt"), QStringLiteral("expected.txt"), QStringLiteral("out.txt") });
	form->addRow(tr("Arguments"), args);
	form->addRow(tr("Standard input from"), inputRow);
	form->addRow(tr("Compare output with"), expectedRow);
	auto *hint = new QLabel(tr("Files are relative to the source file. RYTE remembers these for this file and uses them every time it runs."), &dialog);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	form->addRow(hint);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
	QPushButton *runButton = buttons->addButton(tr("Run"), QDialogButtonBox::AcceptRole);
	runButton->setDefault(true);
	QPushButton *saveButton = buttons->addButton(tr("Save"), QDialogButtonBox::ApplyRole);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(runButton, &QPushButton::clicked, &dialog, &QDialog::accept);
	connect(saveButton, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(2); });
	// An empty box with a guess next to it uses the guess.
	const auto valueOf = [](QLineEdit *edit) { return edit->text().trimmed().isEmpty() ? QString() : edit->text().trimmed(); };
	const int result = dialog.exec();
	if (result == QDialog::Rejected) {
		return;
	}
	QSettings s;
	s.setValue(runKey(path, "args"), args->text().trimmed());
	s.setValue(runKey(path, "input"), valueOf(input));
	s.setValue(runKey(path, "expected"), valueOf(expected));
	if (result == QDialog::Accepted) {
		runCurrentFile();
	}
}

// Arguments, "< input" for the command, and the expected output to check afterwards.
QString MainWindow::applyRunFileOptions(const QString &path, QString command)
{
	const RunFileOptions o = runFileOptions(path);
	const QDir dir = QFileInfo(path).dir();
	if (!o.arguments.isEmpty()) {
		command += QLatin1Char(' ') + o.arguments;
	}
	if (!o.input.isEmpty()) {
		const QString input = QDir::cleanPath(dir.absoluteFilePath(o.input));
		if (QFileInfo::exists(input)) {
			command += QStringLiteral(" < ") + ProjectTools::quote(QDir::toNativeSeparators(input));
		} else {
			notify(tr("The input file %1 doesn't exist; running without it.").arg(o.input), Toast::Warning);
		}
	}
	m_expectedCheck = ExpectedCheck();
	if (!o.expected.isEmpty()) {
		m_expectedCheck.command = command;
		m_expectedCheck.expectedPath = QDir::cleanPath(dir.absoluteFilePath(o.expected));
	}
	return command;
}

void MainWindow::checkExpectedOutput(const QString &command, int exitCode, const QString &output)
{
	if (m_expectedCheck.command.isEmpty() || command != m_expectedCheck.command) {
		return;
	}
	const QString expectedPath = m_expectedCheck.expectedPath;
	m_expectedCheck = ExpectedCheck();
	QFile file(expectedPath);
	if (!file.open(QIODevice::ReadOnly)) {
		notify(tr("Could not read %1 to compare the output").arg(QFileInfo(expectedPath).fileName()), Toast::Warning);
		return;
	}
	const QStringList expected = normalizedLines(QString::fromUtf8(file.readAll()));
	QStringList actual = normalizedLines(output);
	// The program's output is at the end (a compiler may print before it).
	const QStringList tail = actual.mid(qMax(0, int(actual.size()) - int(expected.size())));
	const QString name = QFileInfo(expectedPath).fileName();
	if (tail == expected && exitCode == 0) {
		notify(tr("✓ The output matches %1").arg(name), Toast::Success);
		return;
	}
	int firstDiff = 0;
	while (firstDiff < tail.size() && firstDiff < expected.size() && tail.at(firstDiff) == expected.at(firstDiff)) {
		++firstDiff;
	}
	const QString actualText = actual.join(QLatin1Char('\n'));
	const QString expectedText = expected.join(QLatin1Char('\n'));
	notify(exitCode != 0 ? tr("The program exited with code %1; its output differs from %2").arg(exitCode).arg(name)
						 : tr("The output differs from %1 at line %2").arg(name).arg(firstDiff + 1),
		Toast::Error,
		{ { tr("Compare"), [this, expectedPath, expectedText, actualText, name] {
			 openDiff(tr("Expected ↔ Actual output"), name, expectedText, expectedPath, tr("Actual output"), actualText, false);
		 } } });
}
