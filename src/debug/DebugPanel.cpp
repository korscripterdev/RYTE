#include "debug/DebugPanel.h"

#include "debug/BreakpointDialog.h"
#include "debug/DebugManager.h"
#include "theme/ThemeManager.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Roles { ReferenceRole = Qt::UserRole + 1, LoadedRole, PathRole, LineRole, FrameRole, WatchRole };

QTreeWidgetItem *variableItem(const DebugVariable &v, QTreeWidgetItem *parent, QTreeWidget *tree)
{
	auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
	item->setText(0, v.name);
	item->setText(1, v.value);
	item->setToolTip(1, v.type.isEmpty() ? v.value : QStringLiteral("%1: %2").arg(v.type, v.value));
	item->setForeground(0, RYTE_THEME.theme().color("syntaxKeyword"));
	item->setData(0, ReferenceRole, v.variablesReference);
	if (v.variablesReference > 0) {
		item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
	}
	return item;
}

} // namespace

DebugPanel::DebugPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	layout->setSpacing(6);

	auto *title = new QLabel(tr("RUN AND DEBUG"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	layout->addWidget(title);

	m_start = new QPushButton(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accentText")), tr("Start Debugging"), this);
	m_start->setObjectName(QStringLiteral("Primary"));
	layout->addWidget(m_start);
	m_target = new QLabel(this);
	m_target->setObjectName(QStringLiteral("Muted"));
	m_target->setWordWrap(true);
	layout->addWidget(m_target);

	auto *split = new QSplitter(Qt::Vertical, this);
	split->setChildrenCollapsible(false);
	layout->addWidget(split, 1);

	m_variables = section(tr("VARIABLES"), split);
	auto *addWatch = new QToolButton;
	addWatch->setIcon(RYTE_THEME.icon(QStringLiteral("plus")));
	addWatch->setToolTip(tr("Add Expression"));
	m_watch = section(tr("WATCH"), split, addWatch);
	m_stack = section(tr("CALL STACK"), split);
	auto *clearBreakpoints = new QToolButton;
	clearBreakpoints->setIcon(RYTE_THEME.icon(QStringLiteral("trash")));
	clearBreakpoints->setToolTip(tr("Remove All Breakpoints"));
	m_breakpoints = section(tr("BREAKPOINTS"), split, clearBreakpoints);

	auto &debug = DebugManager::instance();
	connect(m_start, &QPushButton::clicked, this, [this] {
		auto &d = DebugManager::instance();
		if (d.isActive()) {
			d.stop();
		} else {
			emit startRequested();
		}
	});
	connect(addWatch, &QToolButton::clicked, this, [this] {
		bool ok = false;
		const QString expr = QInputDialog::getText(this, tr("Add Expression"), tr("Expression to watch"), QLineEdit::Normal, QString(), &ok);
		if (ok) {
			DebugManager::instance().addWatch(expr);
		}
	});
	connect(clearBreakpoints, &QToolButton::clicked, &debug, &DebugManager::removeAllBreakpoints);
	connect(&debug, &DebugManager::stateChanged, this, &DebugPanel::refreshState);
	connect(&debug, &DebugManager::scopesChanged, this, &DebugPanel::rebuildVariables);
	connect(&debug, &DebugManager::watchesChanged, this, &DebugPanel::rebuildWatches);
	connect(&debug, &DebugManager::framesChanged, this, &DebugPanel::rebuildStack);
	connect(&debug, &DebugManager::breakpointsChanged, this, &DebugPanel::rebuildBreakpoints);

	for (QTreeWidget *tree : { m_variables, m_watch }) {
		connect(tree, &QTreeWidget::itemExpanded, this, &DebugPanel::fillChildren);
	}
	connect(m_stack, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item) {
		const int frame = item->data(0, FrameRole).toInt();
		if (frame) {
			DebugManager::instance().selectFrame(frame);
		}
	});
	connect(m_breakpoints, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		emit openLocation(item->data(0, PathRole).toString(), item->data(0, LineRole).toInt());
	});
	connect(m_breakpoints, &QTreeWidget::itemChanged, this, [](QTreeWidgetItem *item, int column) {
		if (column == 0) {
			DebugManager::instance().setBreakpointEnabled(item->data(0, PathRole).toString(), item->data(0, LineRole).toInt(),
				item->checkState(0) == Qt::Checked);
		}
	});
	m_breakpoints->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_breakpoints, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_breakpoints->itemAt(pos);
		if (!item) {
			return;
		}
		const QString path = item->data(0, PathRole).toString();
		const int line = item->data(0, LineRole).toInt();
		QMenu menu(this);
		menu.addAction(tr("Edit Breakpoint…"), this, [this, path, line] {
			for (const Breakpoint &bp : DebugManager::instance().breakpoints(path)) {
				if (bp.line == line) {
					BreakpointDialog dialog(bp, bp.isLogpoint() ? BreakpointDialog::LogMessage : BreakpointDialog::Expression, this);
					if (dialog.exec() == QDialog::Accepted) {
						DebugManager::instance().setBreakpoint(path, dialog.breakpoint());
					}
					return;
				}
			}
		});
		menu.addAction(tr("Remove Breakpoint"), this, [path, line] { DebugManager::instance().toggleBreakpoint(path, line); });
		menu.exec(m_breakpoints->viewport()->mapToGlobal(pos));
	});
	m_watch->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_watch, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_watch->itemAt(pos);
		if (!item || item->parent()) {
			return;
		}
		const int index = item->data(0, WatchRole).toInt();
		QMenu menu(this);
		menu.addAction(tr("Remove Expression"), this, [index] { DebugManager::instance().removeWatch(index); });
		menu.exec(m_watch->viewport()->mapToGlobal(pos));
	});

	refreshState();
	rebuildWatches();
	rebuildBreakpoints();
}

QTreeWidget *DebugPanel::section(const QString &title, QWidget *parent, QWidget *extra)
{
	auto *box = new QWidget(parent);
	auto *layout = new QVBoxLayout(box);
	layout->setContentsMargins(0, 4, 0, 0);
	layout->setSpacing(2);
	auto *header = new QHBoxLayout;
	auto *label = new QLabel(title, box);
	label->setObjectName(QStringLiteral("PanelTitle"));
	header->addWidget(label, 1);
	if (extra) {
		extra->setParent(box);
		header->addWidget(extra);
	}
	layout->addLayout(header);
	auto *tree = new QTreeWidget(box);
	tree->setHeaderHidden(true);
	tree->setColumnCount(2);
	tree->setIndentation(12);
	tree->setUniformRowHeights(true);
	tree->header()->setStretchLastSection(true);
	tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	layout->addWidget(tree, 1);
	return tree;
}

void DebugPanel::setTarget(const QString &description, bool debuggable)
{
	m_target->setText(description);
	m_start->setEnabled(debuggable || DebugManager::instance().isActive());
}

void DebugPanel::refreshState()
{
	const auto &d = DebugManager::instance();
	switch (d.state()) {
	case DebugManager::State::Idle:
		m_start->setText(tr("Start Debugging"));
		m_start->setIcon(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accentText")));
		break;
	case DebugManager::State::Preparing:
		m_start->setText(tr("Preparing… (click to cancel)"));
		m_start->setIcon(RYTE_THEME.icon(QStringLiteral("stop"), RYTE_THEME.theme().color("accentText")));
		break;
	default:
		m_start->setText(tr("Stop Debugging"));
		m_start->setIcon(RYTE_THEME.icon(QStringLiteral("stop"), RYTE_THEME.theme().color("accentText")));
		break;
	}
	m_start->setEnabled(true);
	if (d.state() == DebugManager::State::Idle) {
		m_variables->clear();
		m_stack->clear();
		rebuildWatches();
	}
}

void DebugPanel::rebuildVariables()
{
	m_variables->clear();
	for (const DebugScope &scope : DebugManager::instance().scopes()) {
		auto *item = new QTreeWidgetItem(m_variables, { scope.name });
		QFont f = item->font(0);
		f.setBold(true);
		item->setFont(0, f);
		item->setData(0, ReferenceRole, scope.variablesReference);
		item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
		if (!scope.expensive) {
			item->setExpanded(true);
		}
	}
}

void DebugPanel::fillChildren(QTreeWidgetItem *item)
{
	if (item->data(0, LoadedRole).toBool()) {
		return;
	}
	item->setData(0, LoadedRole, true);
	const int reference = item->data(0, ReferenceRole).toInt();
	QPointer<QTreeWidget> tree(item->treeWidget());
	DebugManager::instance().variables(reference, [item, tree](QList<DebugVariable> vars) {
		if (!tree) {
			return;
		}
		for (const DebugVariable &v : vars) {
			variableItem(v, item, nullptr);
		}
		if (vars.isEmpty()) {
			item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
		}
	});
}

void DebugPanel::rebuildWatches()
{
	m_watch->clear();
	auto &d = DebugManager::instance();
	const QStringList watches = d.watches();
	for (int i = 0; i < watches.size(); ++i) {
		auto *item = new QTreeWidgetItem(m_watch, { watches.at(i), QString() });
		item->setData(0, WatchRole, i);
		if (d.state() != DebugManager::State::Stopped) {
			item->setText(1, tr("not available"));
			item->setForeground(1, RYTE_THEME.theme().color("textMuted"));
			continue;
		}
		QPointer<QTreeWidget> tree(m_watch);
		d.evaluate(watches.at(i), QStringLiteral("watch"), [item, tree](QString result, int reference, bool ok) {
			if (!tree) {
				return;
			}
			item->setText(1, result);
			item->setForeground(1, ok ? RYTE_THEME.theme().color("text") : RYTE_THEME.theme().color("error"));
			item->setData(0, ReferenceRole, reference);
			if (reference > 0) {
				item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
			}
		});
	}
}

void DebugPanel::rebuildStack()
{
	m_stack->clear();
	auto &d = DebugManager::instance();
	const QList<StackFrame> frames = d.frames();
	for (const DebugThread &t : d.threads()) {
		auto *thread = new QTreeWidgetItem(m_stack, { t.name.isEmpty() ? tr("Thread %1").arg(t.id) : t.name });
		thread->setForeground(0, RYTE_THEME.theme().color("textMuted"));
		if (t.id != d.currentThread()) {
			continue;
		}
		thread->setText(1, tr("paused"));
		for (const StackFrame &f : frames) {
			auto *item = new QTreeWidgetItem(thread, { f.name, f.path.isEmpty() ? QString() : QStringLiteral("%1:%2").arg(QFileInfo(f.path).fileName()).arg(f.line + 1) });
			item->setData(0, FrameRole, f.id);
			if (f.id == d.currentFrame()) {
				QFont font = item->font(0);
				font.setBold(true);
				item->setFont(0, font);
			}
			if (f.path.isEmpty()) {
				item->setForeground(0, RYTE_THEME.theme().color("textMuted"));
			}
		}
		thread->setExpanded(true);
	}
}

void DebugPanel::rebuildBreakpoints()
{
	const QSignalBlocker blocker(m_breakpoints);
	m_breakpoints->clear();
	auto &d = DebugManager::instance();
	for (const QString &path : d.breakpointFiles()) {
		for (const Breakpoint &bp : d.breakpoints(path)) {
			auto *item = new QTreeWidgetItem(m_breakpoints);
			item->setText(0, QStringLiteral("%1:%2").arg(QFileInfo(path).fileName()).arg(bp.line + 1));
			QStringList details;
			if (bp.isLogpoint()) {
				details << tr("log: %1").arg(bp.logMessage);
			}
			if (!bp.condition.isEmpty()) {
				details << tr("when %1").arg(bp.condition);
			}
			if (!bp.hitCondition.isEmpty()) {
				details << tr("hit %1").arg(bp.hitCondition);
			}
			item->setText(1, details.join(QStringLiteral(" · ")));
			item->setToolTip(0, details.isEmpty() ? path : path + QLatin1Char('\n') + details.join(QLatin1Char('\n')));
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(0, bp.enabled ? Qt::Checked : Qt::Unchecked);
			item->setIcon(0, RYTE_THEME.icon(bp.isLogpoint() ? QStringLiteral("diamond") : QStringLiteral("breakpoint"),
				bp.enabled ? RYTE_THEME.theme().color("debugBreakpoint") : RYTE_THEME.theme().color("textMuted")));
			item->setData(0, PathRole, path);
			item->setData(0, LineRole, bp.line);
		}
	}
}
