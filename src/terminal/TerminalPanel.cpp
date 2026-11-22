#include "terminal/TerminalPanel.h"

#include "core/Settings.h"
#include "terminal/TerminalView.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QListWidget>
#include <QMenu>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton *sideButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(15, 15));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	return b;
}

} // namespace

TerminalPanel::TerminalPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_groups = new QStackedWidget(this);
	layout->addWidget(m_groups, 1);

	// Side column: actions, and the list of terminals once there are several.
	m_side = new QWidget(this);
	auto *side = new QVBoxLayout(m_side);
	side->setContentsMargins(4, 4, 6, 4);
	side->setSpacing(2);
	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(0);
	auto *add = sideButton(QStringLiteral("plus"), tr("New Terminal (Ctrl+Shift+`)"), m_side);
	auto *split = sideButton(QStringLiteral("split"), tr("Split Terminal (Ctrl+Shift+5)"), m_side);
	auto *kill = sideButton(QStringLiteral("trash"), tr("Kill Terminal"), m_side);
	auto *last = sideButton(QStringLiteral("chevron-up"), tr("Scroll to the Start of the Last Command"), m_side);
	connect(last, &QToolButton::clicked, this, [this] {
		if (m_active && m_active->view()) {
			const auto &marks = m_active->view()->commandMarks();
			for (int i = int(marks.size()) - 1; i >= 0; --i) {
				const int line = m_active->view()->lineOf(marks.at(i).prompt);
				if (marks.at(i).output >= 0 && line >= 0) {
					m_active->view()->scrollToLine(line, true);
					break;
				}
			}
		}
	});
	buttons->addWidget(add);
	buttons->addWidget(split);
	buttons->addWidget(kill);
	buttons->addWidget(last);
	buttons->addStretch();
	side->addLayout(buttons);
	// "cd" to the active editor's folder when the shell is somewhere else.
	m_cdButton = new QToolButton(m_side);
	m_cdButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_cdButton->setIcon(RYTE_THEME.icon(QStringLiteral("folder")));
	m_cdButton->setIconSize(QSize(13, 13));
	m_cdButton->setAutoRaise(true);
	m_cdButton->hide();
	side->addWidget(m_cdButton);
	connect(m_cdButton, &QToolButton::clicked, this, [this] {
		if (m_active && m_active->isShellIdle() && !m_suggested.isEmpty()) {
			m_active->sendInput(QStringLiteral("cd ") + TerminalView::quotePath(QDir::toNativeSeparators(m_suggested)) + QLatin1Char('\n'));
			m_active->focusInput();
		}
		m_cdButton->hide();
	});
	m_list = new QListWidget(m_side);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	side->addWidget(m_list, 1);
	side->addStretch(); // keeps the buttons at the top while the list is hidden
	m_side->setFixedWidth(130);
	layout->addWidget(m_side);

	connect(add, &QToolButton::clicked, this, [this] { newTerminal(false)->focusInput(); });
	connect(split, &QToolButton::clicked, this, [this] { newTerminal(true)->focusInput(); });
	connect(kill, &QToolButton::clicked, this, &TerminalPanel::killActive);
	connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row >= 0 && row < m_entries.size()) {
			setActive(m_entries[row].terminal);
		}
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { renameActive(); });
	connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QMenu menu(this);
		menu.addAction(tr("Rename…"), this, &TerminalPanel::renameActive);
		menu.addAction(tr("Split Terminal"), this, [this] { newTerminal(true); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Kill Terminal"), this, &TerminalPanel::killActive);
		menu.exec(m_list->viewport()->mapToGlobal(pos));
	});
	newTerminal(false);
}

TerminalWidget *TerminalPanel::active() const
{
	return m_active;
}

int TerminalPanel::indexOf(TerminalWidget *terminal) const
{
	for (int i = 0; i < m_entries.size(); ++i) {
		if (m_entries[i].terminal == terminal) {
			return i;
		}
	}
	return -1;
}

TerminalWidget *TerminalPanel::newTerminal(bool split)
{
	QSplitter *group = nullptr;
	if (split && m_active) {
		group = m_entries[indexOf(m_active)].group;
	}
	if (!group) {
		group = new QSplitter(Qt::Horizontal, m_groups);
		group->setChildrenCollapsible(false);
		m_groups->addWidget(group);
	}
	auto *terminal = new TerminalWidget(group);
	group->addWidget(terminal);
	QList<int> sizes;
	for (int i = 0; i < group->count(); ++i) {
		sizes << 1000;
	}
	group->setSizes(sizes);
	if (!m_cwd.isEmpty()) {
		terminal->setWorkingDirectory(m_cwd);
	}
	// The terminal that gets the keyboard focus becomes the active one.
	terminal->installEventFilter(this);
	for (QWidget *child : terminal->findChildren<QWidget *>()) {
		child->installEventFilter(this);
	}
	connect(terminal, &TerminalWidget::commandFinished, this, &TerminalPanel::commandFinished);
	connect(terminal, &TerminalWidget::commandFinished, this, [this, terminal](const QString &command, int code) {
		emit commandCompleted(command, code, terminal->lastCommandOutput());
	});
	connect(terminal, &TerminalWidget::commandFinished, this, &TerminalPanel::rebuildList);
	connect(terminal, &TerminalWidget::commandFinished, this, [this, terminal](const QString &command, int code) {
		emit commandTimed(command, code, terminal->lastDurationMs());
	});
	connect(terminal, &TerminalWidget::titleChanged, this, &TerminalPanel::rebuildList);
	connect(terminal, &TerminalWidget::openFileRequested, this, &TerminalPanel::openFileRequested);
	connect(terminal, &TerminalWidget::openUrlRequested, this, &TerminalPanel::openUrlRequested);
	connect(terminal, &TerminalWidget::serverDetected, this, &TerminalPanel::serverDetected);
	connect(terminal, &TerminalWidget::busyChanged, this, [this] {
		rebuildList();
		updateSuggestion();
		emit busyChanged();
	});
	if (terminal->view()) {
		connect(terminal->view(), &TerminalView::workingDirectoryChanged, this, [this] {
			rebuildList();
			updateSuggestion();
		});
	}
	m_entries << Entry { terminal, group, tr("Terminal %1").arg(++m_counter) };
	setActive(terminal);
	return terminal;
}

void TerminalPanel::setActive(TerminalWidget *terminal)
{
	if (!terminal) {
		return;
	}
	m_active = terminal;
	const int index = indexOf(terminal);
	if (index >= 0) {
		m_groups->setCurrentWidget(m_entries[index].group);
	}
	rebuildList();
	updateSuggestion();
}

void TerminalPanel::rebuildList()
{
	const QSignalBlocker block(m_list);
	m_list->clear();
	for (const Entry &e : std::as_const(m_entries)) {
		const int groupSize = e.group ? e.group->count() : 1;
		const QString command = e.terminal ? e.terminal->currentCommand() : QString();
		QString label = displayName(e);
		if (!command.isEmpty() && (e.renamed || !Settings::boolValue("terminal.integrated.autoNames"))) {
			label += QStringLiteral(": ") + command.left(24);
		}
		// Split terminals are indented under their group, like VS Code's tree.
		auto *item = new QListWidgetItem((groupSize > 1 && e.group->indexOf(e.terminal) > 0 ? QStringLiteral("  ┗ ") : QString()) + label, m_list);
		item->setIcon(RYTE_THEME.icon(QStringLiteral("terminal")));
		item->setToolTip(e.terminal ? e.terminal->workingDirectory() : QString());
	}
	m_list->setCurrentRow(indexOf(m_active));
	const int active = indexOf(m_active);
	emit activeNameChanged(active >= 0 ? displayName(m_entries.at(active)) : QString());
	m_list->setVisible(m_entries.size() > 1);
	m_side->setFixedWidth(m_entries.size() > 1 ? 190 : 130);
}

void TerminalPanel::killActive()
{
	const int index = indexOf(m_active);
	if (index < 0) {
		return;
	}
	Entry entry = m_entries.takeAt(index);
	if (entry.terminal) {
		entry.terminal->stop();
		entry.terminal->deleteLater();
		entry.terminal->setParent(nullptr);
	}
	if (entry.group && entry.group->count() == 0) {
		m_groups->removeWidget(entry.group);
		entry.group->deleteLater();
	}
	if (m_entries.isEmpty()) {
		newTerminal(false); // the panel always has a terminal
		return;
	}
	setActive(m_entries[qMin(index, int(m_entries.size()) - 1)].terminal);
	emit busyChanged();
}

void TerminalPanel::renameActive()
{
	const int index = indexOf(m_active);
	if (index < 0) {
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Rename Terminal"), tr("Name"), QLineEdit::Normal, m_entries[index].name, &ok);
	if (ok && !name.trimmed().isEmpty()) {
		m_entries[index].name = name.trimmed();
		m_entries[index].renamed = true;
		rebuildList();
	}
}

void TerminalPanel::focusNext(int step)
{
	if (m_entries.isEmpty()) {
		return;
	}
	const int index = (indexOf(m_active) + step + int(m_entries.size())) % int(m_entries.size());
	setActive(m_entries[index].terminal);
	focusInput();
}

bool TerminalPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress) {
		for (const Entry &e : std::as_const(m_entries)) {
			if (e.terminal && (watched == e.terminal || e.terminal->isAncestorOf(qobject_cast<QWidget *>(watched))) && m_active != e.terminal) {
				m_active = e.terminal;
				rebuildList();
				break;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

void TerminalPanel::setWorkingDirectory(const QString &dir)
{
	m_cwd = dir;
	for (const Entry &e : std::as_const(m_entries)) {
		if (e.terminal && !e.terminal->isBusy()) {
			e.terminal->setWorkingDirectory(dir);
		}
	}
}

QString TerminalPanel::workingDirectory() const
{
	return m_active ? m_active->workingDirectory() : m_cwd;
}

void TerminalPanel::runCommand(const QString &command, const QString &cwd, bool clearFirst)
{
	// Commands never interrupt a running program or type into an interactive shell:
	// they reuse a finished command's terminal, or get a terminal of their own.
	TerminalWidget *target = m_active && m_active->canRunCommand() ? m_active.data() : nullptr;
	if (!target) {
		for (const Entry &e : std::as_const(m_entries)) {
			if (e.terminal && e.terminal->canRunCommand()) {
				target = e.terminal;
				break;
			}
		}
		if (!target) {
			target = newTerminal(false);
		}
		setActive(target);
	}
	if (clearFirst) {
		target->clear();
	}
	target->runCommand(command, cwd);
	rebuildList();
}

TerminalWidget *TerminalPanel::runInNewTerminal(const QString &command, const QString &cwd, const QString &name)
{
	TerminalWidget *t = newTerminal(false);
	setActive(t);
	const int index = indexOf(t);
	if (index >= 0 && !name.isEmpty()) {
		m_entries[index].name = name;
		m_entries[index].renamed = true;
	}
	t->runCommand(command, cwd);
	rebuildList();
	return t;
}

bool TerminalPanel::isBusy() const
{
	return m_active && m_active->isBusy();
}

void TerminalPanel::stop()
{
	if (m_active) {
		m_active->stop();
	}
}

void TerminalPanel::clear()
{
	if (m_active) {
		m_active->clear();
	}
}

void TerminalPanel::focusInput()
{
	if (m_active) {
		m_active->focusInput();
	}
}

bool TerminalPanel::sendInput(const QString &text)
{
	return m_active && m_active->sendInput(text);
}

QString TerminalPanel::currentCommand() const
{
	return m_active ? m_active->currentCommand() : QString();
}

// "npm — web" while npm runs in ~/web, "zsh — RYTE" at the prompt; the user's own name wins.
QString TerminalPanel::displayName(const Entry &e) const
{
	if (e.renamed || !e.terminal || !Settings::boolValue("terminal.integrated.autoNames")) {
		return e.name;
	}
	const QString program = e.terminal->programName();
	if (program.isEmpty()) {
		return e.name;
	}
	const QString folder = QFileInfo(e.terminal->workingDirectory()).fileName();
	return folder.isEmpty() ? program : QStringLiteral("%1 — %2").arg(program, folder);
}

TerminalWidget *TerminalPanel::newTerminalAt(const QString &dir)
{
	const QString previous = m_cwd;
	m_cwd = dir;
	TerminalWidget *terminal = newTerminal(false);
	m_cwd = previous;
	terminal->setWorkingDirectory(dir);
	return terminal;
}

void TerminalPanel::setSuggestedFolder(const QString &dir)
{
	m_suggested = dir;
	updateSuggestion();
}

void TerminalPanel::updateSuggestion()
{
	if (!m_cdButton) {
		return;
	}
	const bool show = Settings::boolValue("terminal.integrated.suggestCd") && !m_suggested.isEmpty() && m_active && m_active->isShellIdle()
		&& QDir::cleanPath(m_active->workingDirectory()) != QDir::cleanPath(m_suggested) && QDir(m_suggested).exists();
	if (show) {
		m_cdButton->setText(QStringLiteral("cd ") + QFileInfo(m_suggested).fileName());
		m_cdButton->setToolTip(tr("Change the terminal's folder to the active file's folder:\n%1").arg(QDir::toNativeSeparators(m_suggested)));
	}
	m_cdButton->setVisible(show);
}

bool TerminalPanel::revealText(const QStringList &needles)
{
	for (TerminalWidget *t : { m_active.data() }) {
		if (!t || !t->view()) {
			continue;
		}
		const int line = t->view()->findLastLine(needles);
		if (line >= 0) {
			t->view()->scrollToLine(qMax(0, line - 2), false);
			t->view()->scrollToLine(line, true, 8000);
			return true;
		}
	}
	// Then the other terminals.
	for (const Entry &e : std::as_const(m_entries)) {
		if (e.terminal && e.terminal != m_active && e.terminal->view()) {
			const int line = e.terminal->view()->findLastLine(needles);
			if (line >= 0) {
				setActive(e.terminal);
				e.terminal->view()->scrollToLine(line, true, 8000);
				return true;
			}
		}
	}
	return false;
}

QList<QPair<QString, TerminalWidget *>> TerminalPanel::terminals() const
{
	QList<QPair<QString, TerminalWidget *>> list;
	for (const Entry &e : std::as_const(m_entries)) {
		if (e.terminal) {
			list << qMakePair(displayName(e), e.terminal.data());
		}
	}
	return list;
}

void TerminalPanel::showTerminal(TerminalWidget *terminal)
{
	setActive(terminal);
	if (terminal) {
		terminal->focusInput();
	}
}

bool TerminalPanel::scrollToCommand(int direction)
{
	return m_active && m_active->scrollToCommand(direction);
}

void TerminalPanel::copyLastCommand(bool output)
{
	if (!m_active || !m_active->view()) {
		return;
	}
	const auto &marks = m_active->view()->commandMarks();
	for (int i = int(marks.size()) - 1; i >= 0; --i) {
		if (marks.at(i).output >= 0) {
			m_active->copyCommand(i, output);
			return;
		}
	}
}

void TerminalPanel::showFind()
{
	if (TerminalWidget *t = active()) {
		t->showFind();
	}
}
