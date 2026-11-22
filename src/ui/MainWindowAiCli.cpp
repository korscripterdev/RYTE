// AI coding CLIs inside RYTE: each agent runs in a terminal of its own (so all of its features work),
// optionally in a Git worktree of its own so several agents never edit the same files at once, and
// their work is reviewed, merged or dropped from one list.
#include "ui/MainWindow.h"

#include "ai/AiCli.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {

bool isWindows()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}

} // namespace

void MainWindow::setupAiCli(QMenu *menu)
{
	addCommand(menu, QT_TR_NOOP("AI CLI: Start Agent…"), QKeySequence(), [this] { startAiCliAgent(); }, QStringLiteral("terminal"));
	addCommand(menu, QT_TR_NOOP("AI CLI: Agents and Worktrees…"), QKeySequence(), [this] { showAiAgents(); }, QStringLiteral("branch"));
	addCommand(menu, QT_TR_NOOP("AI CLI: Send Selection to Agent"), QKeySequence(), [this] { sendSelectionToAgent(); }, QStringLiteral("sparkle"));
}

void MainWindow::startAiCliAgent(const QString &cliId)
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first: the agent works in it."), Toast::Warning);
		return;
	}
	m_agents.removeIf([](const AgentSession &a) { return !a.terminal; });
	QString gitError;
	const bool isRepo = !AiCli::worktrees(m_root, &gitError).isEmpty();
	bool othersHere = false;
	for (const AgentSession &a : std::as_const(m_agents)) {
		othersHere = othersHere || QDir(a.folder) == QDir(m_root);
	}

	QDialog dialog(this);
	dialog.setWindowTitle(tr("Start AI Agent"));
	dialog.resize(640, 460);
	auto *layout = new QVBoxLayout(&dialog);
	auto *intro = new QLabel(tr("The agent runs in a terminal of its own, so everything it offers works as usual: its skills, MCP servers, slash commands and settings."),
		&dialog);
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *list = new QListWidget(&dialog);
	// The known CLIs, and any the user added in Settings › AI › AI Command-Line Tools.
	auto clis = std::make_shared<QList<AiCli::Cli>>(AiCli::all());
	for (const QVariant &v : Settings::value(QStringLiteral("ai.cli.tools")).toList()) {
		const QVariantMap m = v.toMap();
		const QString program = m.value(QStringLiteral("command")).toString().section(QLatin1Char(' '), 0, 0);
		bool known = program.isEmpty();
		for (const AiCli::Cli &c : std::as_const(*clis)) {
			known = known || c.executables.contains(program);
		}
		if (!known) {
			*clis << AiCli::Cli { QStringLiteral("custom-") + program, m.value(QStringLiteral("name")).toString(), { program }, m.value(QStringLiteral("install")).toString(), QString(), {} };
		}
	}
	for (const AiCli::Cli &cli : std::as_const(*clis)) {
		const QString exe = AiCli::executable(cli);
		auto *item = new QListWidgetItem(RYTE_THEME.icon(exe.isEmpty() ? QStringLiteral("download") : QStringLiteral("sparkle")),
			exe.isEmpty() ? tr("%1 — not installed").arg(cli.name) : QStringLiteral("%1 — %2").arg(cli.name, QDir::toNativeSeparators(exe)), list);
		item->setData(Qt::UserRole, cli.id);
		item->setToolTip(exe.isEmpty() ? tr("Install: %1").arg(cli.install) : QDir::toNativeSeparators(exe));
		if (exe.isEmpty()) {
			item->setForeground(RYTE_THEME.theme().color("textMuted"));
		}
		if (cli.id == cliId || (cliId.isEmpty() && list->currentRow() < 0 && !exe.isEmpty())) {
			list->setCurrentItem(item);
		}
	}
	layout->addWidget(list, 1);
	auto *worktree = new QCheckBox(tr("Work in its own Git worktree (a separate folder and branch: agents never edit the same files)"), &dialog);
	worktree->setEnabled(isRepo);
	worktree->setChecked(isRepo && othersHere);
	worktree->setToolTip(isRepo ? tr("Review and merge its work later with AI CLI: Agents and Worktrees…") : tr("Only in a Git repository"));
	layout->addWidget(worktree);
	auto *note = new QLabel(&dialog);
	note->setObjectName(QStringLiteral("Muted"));
	note->setWordWrap(true);
	layout->addWidget(note);
	auto *buttons = new QDialogButtonBox(&dialog);
	QPushButton *start = buttons->addButton(tr("Start"), QDialogButtonBox::AcceptRole);
	start->setDefault(true);
	QPushButton *install = buttons->addButton(tr("Install in a Terminal"), QDialogButtonBox::ActionRole);
	QPushButton *docs = buttons->addButton(tr("Documentation"), QDialogButtonBox::HelpRole);
	buttons->addButton(QDialogButtonBox::Cancel);
	layout->addWidget(buttons);
	const auto selected = [list, clis]() -> const AiCli::Cli * {
		if (!list->currentItem()) {
			return nullptr;
		}
		for (const AiCli::Cli &c : std::as_const(*clis)) {
			if (c.id == list->currentItem()->data(Qt::UserRole).toString()) {
				return &c;
			}
		}
		return nullptr;
	};
	const auto update = [&] {
		const AiCli::Cli *cli = selected();
		const bool installed = cli && !AiCli::executable(*cli).isEmpty();
		start->setEnabled(installed);
		install->setVisible(cli && !installed);
		docs->setEnabled(cli != nullptr);
		note->setText(!cli ? QString()
				: installed ? (othersHere && !worktree->isChecked() ? tr("Another agent is working in this folder: a worktree keeps them from editing the same files.") : QString())
							: tr("Not installed. Install it with: %1").arg(cli->install));
	};
	QObject::connect(list, &QListWidget::currentRowChanged, &dialog, update);
	QObject::connect(worktree, &QCheckBox::toggled, &dialog, update);
	QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, [&] {
		if (start->isEnabled()) {
			dialog.accept();
		}
	});
	QObject::connect(start, &QPushButton::clicked, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QObject::connect(docs, &QPushButton::clicked, &dialog, [&] {
		if (const AiCli::Cli *cli = selected(); cli && !cli->docs.isEmpty()) {
			QDesktopServices::openUrl(QUrl(cli->docs));
		}
	});
	QObject::connect(install, &QPushButton::clicked, &dialog, [&] {
		const AiCli::Cli *cli = selected();
		if (!cli || QMessageBox::question(&dialog, tr("Install"), tr("Run this in a terminal?\n\n%1").arg(cli->install)) != QMessageBox::Yes) {
			return;
		}
		m_terminal->runInNewTerminal(cli->install, m_root, tr("Install %1").arg(cli->name));
		showBottomTab(TerminalTab);
		dialog.reject();
	});
	update();
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const AiCli::Cli *cli = selected();
	if (!cli) {
		return;
	}
	AgentSession session;
	session.cliId = cli->id;
	session.name = cli->name;
	session.folder = m_root;
	if (worktree->isChecked()) {
		AiCli::Worktree w;
		QString error;
		if (!AiCli::addAgentWorktree(m_root, cli->id, &w, &error)) {
			QMessageBox::warning(this, tr("Start AI Agent"), tr("Could not make a worktree: %1").arg(error));
			return;
		}
		session.folder = w.path;
		session.branch = w.branch;
	} else if (othersHere
		&& QMessageBox::question(this, tr("Start AI Agent"),
			   tr("Another agent is already working in this folder. Two agents changing the same files can undo each other's work. Start anyway?"))
			!= QMessageBox::Yes) {
		return;
	}
	const QString title = session.branch.isEmpty() ? cli->name : QStringLiteral("%1 · %2").arg(cli->name, session.branch.section(QLatin1Char('/'), -1));
	session.terminal = m_terminal->runInNewTerminal(AiCli::shellCommand(AiCli::executable(*cli), {}, isWindows()), session.folder, title);
	m_agents << session;
	showBottomTab(TerminalTab);
	notify(session.branch.isEmpty() ? tr("%1 started in %2").arg(cli->name, QDir::toNativeSeparators(session.folder))
									: tr("%1 started on branch %2 in %3").arg(cli->name, session.branch, QDir::toNativeSeparators(session.folder)),
		Toast::Success);
}

void MainWindow::showAiAgents()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first: the agent works in it."), Toast::Warning);
		return;
	}
	QString error;
	if (AiCli::worktrees(m_root, &error).isEmpty()) {
		notify(tr("Agents and worktrees need a Git repository."), Toast::Warning);
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("AI Agents and Worktrees"));
	dialog.resize(820, 460);
	auto *layout = new QVBoxLayout(&dialog);
	auto *tree = new QTreeWidget(&dialog);
	tree->setHeaderLabels({ tr("Branch"), tr("Changes"), tr("Agent"), tr("Folder") });
	tree->setRootIsDecorated(true);
	tree->header()->setSectionResizeMode(3, QHeaderView::Stretch);
	layout->addWidget(tree, 1);
	auto *buttons = new QHBoxLayout;
	auto *terminal = new QPushButton(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Open Terminal There"), &dialog);
	auto *merge = new QPushButton(RYTE_THEME.icon(QStringLiteral("branch")), tr("Merge into Current Branch…"), &dialog);
	auto *remove = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Remove…"), &dialog);
	auto *close = new QPushButton(tr("Close"), &dialog);
	buttons->addWidget(terminal);
	buttons->addWidget(merge);
	buttons->addWidget(remove);
	buttons->addStretch(1);
	buttons->addWidget(close);
	layout->addLayout(buttons);
	auto *hint = new QLabel(tr("Double-click a file to open the agent's version. Merging first commits what the agent left uncommitted."), &dialog);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	layout->addWidget(hint);

	QList<AiCli::Worktree> agents;
	const auto refresh = [&] {
		tree->clear();
		agents.clear();
		m_agents.removeIf([](const AgentSession &a) { return !a.terminal; });
		for (const AiCli::Worktree &w : AiCli::worktrees(m_root)) {
			if (!w.agent) {
				continue;
			}
			const QStringList files = AiCli::changedFiles(m_root, w);
			QString running;
			for (const AgentSession &a : std::as_const(m_agents)) {
				if (QDir(a.folder) == QDir(w.path)) {
					running = a.name;
				}
			}
			auto *item = new QTreeWidgetItem(tree, { w.branch, tr("%n file(s)", nullptr, int(files.size())), running.isEmpty() ? tr("not running") : running,
													   QDir::toNativeSeparators(w.path) });
			item->setIcon(0, RYTE_THEME.icon(QStringLiteral("branch")));
			item->setData(0, Qt::UserRole, int(agents.size()));
			for (const QString &f : files) {
				auto *child = new QTreeWidgetItem(item, { f });
				child->setIcon(0, RYTE_THEME.icon(QStringLiteral("file")));
				child->setData(0, Qt::UserRole, int(agents.size()));
				child->setData(0, Qt::UserRole + 1, QDir(w.path).filePath(f));
			}
			agents << w;
		}
		if (agents.isEmpty()) {
			auto *item = new QTreeWidgetItem(tree, { tr("No agent worktrees yet: start one with AI CLI: Start Agent…") });
			item->setFlags(Qt::NoItemFlags);
		}
		tree->expandAll();
		tree->resizeColumnToContents(0);
	};
	const auto current = [&]() -> const AiCli::Worktree * {
		QTreeWidgetItem *item = tree->currentItem();
		if (!item || !item->data(0, Qt::UserRole).isValid()) {
			return nullptr;
		}
		const int i = item->data(0, Qt::UserRole).toInt();
		return i >= 0 && i < agents.size() ? &agents.at(i) : nullptr;
	};
	QObject::connect(tree, &QTreeWidget::itemDoubleClicked, &dialog, [this](QTreeWidgetItem *item) {
		const QString file = item->data(0, Qt::UserRole + 1).toString();
		if (!file.isEmpty() && QFileInfo::exists(file)) {
			openFile(file);
		}
	});
	QObject::connect(terminal, &QPushButton::clicked, &dialog, [&] {
		if (const AiCli::Worktree *w = current()) {
			m_terminal->newTerminalAt(w->path);
			showBottomTab(TerminalTab);
		}
	});
	QObject::connect(merge, &QPushButton::clicked, &dialog, [&] {
		const AiCli::Worktree *w = current();
		if (!w || QMessageBox::question(&dialog, tr("Merge"), tr("Merge the work on %1 into the current branch of %2?").arg(w->branch, QFileInfo(m_root).fileName()))
				!= QMessageBox::Yes) {
			return;
		}
		QString message;
		const bool ok = AiCli::mergeAgent(m_root, *w, &message);
		notify(message, ok ? Toast::Success : Toast::Warning);
		refresh();
	});
	QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
		const AiCli::Worktree *w = current();
		if (!w) {
			return;
		}
		const QStringList files = AiCli::changedFiles(m_root, *w);
		const QString question = files.isEmpty() ? tr("Remove the folder and branch of %1?").arg(w->branch)
												 : tr("%1 has changes that were not merged (%n file(s)). Remove the folder and branch, and lose them?", nullptr, int(files.size())).arg(w->branch);
		if (QMessageBox::question(&dialog, tr("Remove"), question) != QMessageBox::Yes) {
			return;
		}
		QString removeError;
		if (!AiCli::removeAgent(m_root, *w, !files.isEmpty(), &removeError)) {
			QMessageBox::warning(&dialog, tr("Remove"), removeError);
		}
		refresh();
	});
	QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
	refresh();
	dialog.exec();
}

void MainWindow::sendSelectionToAgent()
{
	m_agents.removeIf([](const AgentSession &a) { return !a.terminal; });
	if (m_agents.isEmpty()) {
		notify(tr("No agent is running: start one with AI CLI: Start Agent…"), Toast::Warning);
		return;
	}
	auto *code = currentCodeTab();
	const QTextCursor c = code ? code->editor()->textCursor() : QTextCursor();
	if (!code || !c.hasSelection()) {
		notify(tr("Select some code first"), Toast::Warning);
		return;
	}
	int index = 0;
	if (m_agents.size() > 1) {
		QStringList names;
		for (const AgentSession &a : std::as_const(m_agents)) {
			names << (a.branch.isEmpty() ? a.name : QStringLiteral("%1 (%2)").arg(a.name, a.branch));
		}
		bool ok = false;
		const QString chosen = QInputDialog::getItem(this, tr("Send to Agent"), tr("Agent:"), names, 0, false, &ok);
		if (!ok) {
			return;
		}
		index = int(names.indexOf(chosen));
	}
	const AgentSession &agent = m_agents.at(index);
	QTextCursor start(c.document());
	start.setPosition(c.selectionStart());
	QTextCursor end(c.document());
	end.setPosition(c.selectionEnd());
	const QString where = code->filePath().isEmpty() ? code->title() : QDir(agent.folder).relativeFilePath(code->filePath());
	const QString text = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	// The selection with where it is, ready for the user's question; nothing is sent with Enter.
	const QString message = QStringLiteral("%1:%2-%3\n```\n%4\n```\n").arg(where).arg(start.blockNumber() + 1).arg(end.blockNumber() + 1).arg(text);
	if (!agent.terminal->sendInput(message)) {
		QApplication::clipboard()->setText(message);
		notify(tr("Could not type into %1: the selection is on the clipboard").arg(agent.name), Toast::Warning);
		return;
	}
	m_terminal->showTerminal(agent.terminal);
	showBottomTab(TerminalTab);
	agent.terminal->focusInput();
}
