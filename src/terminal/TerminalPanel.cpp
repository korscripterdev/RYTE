#include "terminal/TerminalPanel.h"

#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"

#include <QEvent>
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
	buttons->addWidget(add);
	buttons->addWidget(split);
	buttons->addWidget(kill);
	buttons->addStretch();
	side->addLayout(buttons);
	m_list = new QListWidget(m_side);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	side->addWidget(m_list, 1);
	side->addStretch(); // keeps the buttons at the top while the list is hidden
	m_side->setFixedWidth(104);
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
	connect(terminal, &TerminalWidget::titleChanged, this, &TerminalPanel::rebuildList);
	connect(terminal, &TerminalWidget::openFileRequested, this, &TerminalPanel::openFileRequested);
	connect(terminal, &TerminalWidget::openUrlRequested, this, &TerminalPanel::openUrlRequested);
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
}

void TerminalPanel::rebuildList()
{
	const QSignalBlocker block(m_list);
	m_list->clear();
	for (const Entry &e : std::as_const(m_entries)) {
		const int groupSize = e.group ? e.group->count() : 1;
		const QString command = e.terminal ? e.terminal->currentCommand() : QString();
		QString label = e.name;
		if (!command.isEmpty()) {
			label += QStringLiteral(": ") + command.left(24);
		}
		// Split terminals are indented under their group, like VS Code's tree.
		auto *item = new QListWidgetItem((groupSize > 1 && e.group->indexOf(e.terminal) > 0 ? QStringLiteral("  ┗ ") : QString()) + label, m_list);
		item->setIcon(RYTE_THEME.icon(QStringLiteral("terminal")));
		item->setToolTip(e.terminal ? e.terminal->workingDirectory() : QString());
	}
	m_list->setCurrentRow(indexOf(m_active));
	m_list->setVisible(m_entries.size() > 1);
	m_side->setFixedWidth(m_entries.size() > 1 ? 190 : 104);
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
