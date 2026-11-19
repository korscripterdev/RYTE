#include "ai/AiChangesView.h"

#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QString kindLabel(const AiActionLog::Action &a)
{
	switch (a.kind) {
	case AiActionLog::Kind::Write:
		return a.existed ? AiChangesView::tr("Overwrote") : AiChangesView::tr("Created");
	case AiActionLog::Kind::Edit:
		return AiChangesView::tr("Edited");
	case AiActionLog::Kind::Delete:
		return AiChangesView::tr("Deleted");
	case AiActionLog::Kind::Command:
		return AiChangesView::tr("Ran");
	}
	return QString();
}

QString statusLabel(const AiActionLog::Action &a)
{
	if (a.kind == AiActionLog::Kind::Command) {
		return a.running ? AiChangesView::tr("running") : a.stopped ? AiChangesView::tr("stopped") : AiChangesView::tr("exit %1").arg(a.exitCode);
	}
	if (a.reverted) {
		return AiChangesView::tr("undone");
	}
	return a.tooLarge ? AiChangesView::tr("too large to undo") : QString();
}

} // namespace

AiChangesView::AiChangesView(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *top = new QHBoxLayout;
	m_scope = new QComboBox(this);
	m_scope->addItem(tr("This chat"));
	m_scope->addItem(tr("All chats"));
	m_undoChat = new QPushButton(RYTE_THEME.icon(QStringLiteral("undo")), tr("Undo This Chat's Changes"), this);
	top->addWidget(m_scope, 1);
	top->addWidget(m_undoChat);
	layout->addLayout(top);
	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("Table"));
	m_tree->setHeaderLabels({ tr("Change"), tr("File or command"), tr("Time"), tr("Status") });
	m_tree->setRootIsDecorated(true);
	m_tree->setUniformRowHeights(true);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	layout->addWidget(m_tree, 1);
	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);

	connect(m_scope, &QComboBox::currentIndexChanged, this, &AiChangesView::refresh);
	connect(m_undoChat, &QPushButton::clicked, this, [this] { undoChat(m_chatId, 0); });
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &AiChangesView::contextMenu);
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString id = item->data(0, Qt::UserRole).toString();
		if (const auto a = AiActionLog::instance().action(id)) {
			if (a->isFile()) {
				showDiff(*a);
			} else {
				emit showOutputRequested(a->id);
			}
		} else if (!item->data(0, Qt::UserRole + 1).toString().isEmpty()) {
			emit openChatRequested(item->data(0, Qt::UserRole + 1).toString());
		}
	});
	connect(&AiActionLog::instance(), &AiActionLog::changed, this, [this] {
		if (isVisible()) {
			refresh();
		}
	});
}

void AiChangesView::setCurrentChat(const QString &chatId)
{
	m_chatId = chatId;
	refresh();
}

void AiChangesView::refresh()
{
	const bool all = m_scope->currentIndex() == 1;
	const QList<AiActionLog::Action> actions = all ? AiActionLog::instance().allActions() : AiActionLog::instance().actions(m_chatId);
	m_tree->clear();
	QHash<QString, QTreeWidgetItem *> chats;
	int files = 0;
	int commands = 0;
	for (const AiActionLog::Action &a : actions) {
		QTreeWidgetItem *parent = nullptr;
		if (all) {
			parent = chats.value(a.chatId);
			if (!parent) {
				parent = new QTreeWidgetItem(m_tree, { a.chatTitle.isEmpty() ? tr("(untitled chat)") : a.chatTitle });
				parent->setData(0, Qt::UserRole + 1, a.chatId);
				parent->setFirstColumnSpanned(true);
				parent->setExpanded(true);
				chats.insert(a.chatId, parent);
			}
		}
		const QString what = a.isFile() ? QDir::toNativeSeparators(a.path) : a.command;
		auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
		item->setText(0, kindLabel(a));
		item->setText(1, what);
		item->setToolTip(1, what);
		item->setText(2, QLocale().toString(a.time, QLocale::ShortFormat));
		item->setText(3, statusLabel(a));
		item->setIcon(0, RYTE_THEME.icon(a.isFile() ? QStringLiteral("file") : QStringLiteral("terminal")));
		item->setData(0, Qt::UserRole, a.id);
		(a.isFile() ? files : commands)++;
	}
	m_tree->resizeColumnToContents(0);
	m_tree->resizeColumnToContents(2);
	m_summary->setText(actions.isEmpty() ? tr("The AI has not changed files or run commands here yet.")
										 : tr("%1 file change(s), %2 command(s). Double-click a change for its diff or output; right-click for undo.").arg(files).arg(commands));
	m_undoChat->setEnabled(!all && std::any_of(actions.cbegin(), actions.cend(), [](const AiActionLog::Action &a) { return a.revertible(); }));
}

QString AiChangesView::selectedId() const
{
	const QTreeWidgetItem *item = m_tree->currentItem();
	return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void AiChangesView::showDiff(const AiActionLog::Action &a)
{
	if (a.tooLarge) {
		emit message(tr("%1 was too large to keep its contents; open the file instead.").arg(QFileInfo(a.path).fileName()), false);
		emit openFileRequested(a.path);
		return;
	}
	const QString name = QFileInfo(a.path).fileName();
	emit diffRequested(tr("%1 (AI change)").arg(name), a.existed ? tr("%1 before").arg(name) : tr("(new file)"), QString::fromUtf8(a.before), a.path,
		a.kind == AiActionLog::Kind::Delete ? tr("(deleted)") : tr("%1 after").arg(name), QString::fromUtf8(a.after));
}

void AiChangesView::undo(const QString &id)
{
	bool conflict = false;
	QString error;
	if (AiActionLog::instance().revert(id, false, &conflict, &error)) {
		emit message(tr("Undone."), false);
		return;
	}
	if (conflict) {
		const auto a = AiActionLog::instance().action(id);
		const QString name = a ? QDir::toNativeSeparators(a->path) : QString();
		if (QMessageBox::warning(this, tr("Undo AI Change"), tr("%1 changed after the AI changed it. Undo anyway? Your later edits to it are lost.").arg(name),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
			== QMessageBox::Yes) {
			if (!AiActionLog::instance().revert(id, true, &conflict, &error)) {
				emit message(error, true);
			}
		}
		return;
	}
	emit message(error, true);
}

void AiChangesView::undoChat(const QString &chatId, int fromMessage)
{
	if (chatId.isEmpty()) {
		return;
	}
	if (QMessageBox::question(this, tr("Undo AI Changes"),
			fromMessage > 0 ? tr("Undo every file change the AI made from this message on?") : tr("Undo every file change the AI made in this chat?"),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
		!= QMessageBox::Yes) {
		return;
	}
	QStringList conflicts;
	QStringList errors;
	int done = AiActionLog::instance().revertChat(chatId, fromMessage, false, &conflicts, &errors);
	if (!conflicts.isEmpty()) {
		QStringList names;
		for (const QString &c : std::as_const(conflicts)) {
			names << QDir::toNativeSeparators(c);
		}
		if (QMessageBox::warning(this, tr("Undo AI Changes"), tr("These files changed after the AI changed them:\n\n%1\n\nUndo them anyway?").arg(names.join(QLatin1Char('\n'))),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
			== QMessageBox::Yes) {
			conflicts.clear();
			done += AiActionLog::instance().revertChat(chatId, fromMessage, true, &conflicts, &errors);
		}
	}
	emit message(errors.isEmpty() ? tr("%n change(s) undone.", nullptr, done) : errors.join(QLatin1Char('\n')), !errors.isEmpty());
}

void AiChangesView::contextMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = m_tree->itemAt(pos);
	if (!item) {
		return;
	}
	QMenu menu(this);
	const auto a = AiActionLog::instance().action(item->data(0, Qt::UserRole).toString());
	const QString chatId = a ? a->chatId : item->data(0, Qt::UserRole + 1).toString();
	if (a && a->isFile()) {
		menu.addAction(tr("Show Diff"), this, [this, a] { showDiff(*a); });
		if (a->kind != AiActionLog::Kind::Delete || a->reverted) {
			menu.addAction(tr("Open File"), this, [this, a] { emit openFileRequested(a->path); });
		}
		menu.addAction(RYTE_THEME.icon(QStringLiteral("undo")), tr("Undo This Change"), this, [this, a] { undo(a->id); })->setEnabled(a->revertible());
		menu.addAction(tr("Undo From This Message On"), this, [this, a] { undoChat(a->chatId, a->message); });
	} else if (a) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Show Output"), this, [this, a] { emit showOutputRequested(a->id); });
	}
	if (!chatId.isEmpty()) {
		menu.addSeparator();
		menu.addAction(tr("Go to Chat"), this, [this, chatId] { emit openChatRequested(chatId); });
		menu.addAction(tr("Undo This Chat's Changes"), this, [this, chatId] { undoChat(chatId, 0); });
	}
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

// ---------------------------------------------------------------------------- terminals

AiTerminalsView::AiTerminalsView(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *split = new QSplitter(Qt::Vertical, this);
	m_list = new QListWidget(split);
	m_list->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
	auto *bottom = new QWidget(split);
	auto *bl = new QVBoxLayout(bottom);
	bl->setContentsMargins(0, 0, 0, 0);
	auto *bar = new QHBoxLayout;
	m_info = new QLabel(bottom);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop"), bottom);
	bar->addWidget(m_info, 1);
	bar->addWidget(m_stop);
	bl->addLayout(bar);
	m_log = new QPlainTextEdit(bottom);
	m_log->setReadOnly(true);
	m_log->setObjectName(QStringLiteral("TerminalLog"));
	m_log->setFont(RYTE_THEME.editorFont());
	m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
	bl->addWidget(m_log, 1);
	split->addWidget(m_list);
	split->addWidget(bottom);
	split->setStretchFactor(1, 3);
	layout->addWidget(split, 1);

	connect(m_list, &QListWidget::currentRowChanged, this, &AiTerminalsView::showSelected);
	connect(m_stop, &QPushButton::clicked, this, [this] {
		if (QListWidgetItem *item = m_list->currentItem()) {
			AiActionLog::instance().stopCommand(item->data(Qt::UserRole).toString());
		}
	});
	connect(&AiActionLog::instance(), &AiActionLog::changed, this, [this](const QString &chatId) {
		if (chatId == m_chatId) {
			refresh();
		}
	});
	connect(&AiActionLog::instance(), &AiActionLog::commandOutput, this, [this](const QString &id, const QString &text) {
		const QListWidgetItem *item = m_list->currentItem();
		if (item && item->data(Qt::UserRole).toString() == id) {
			QScrollBar *bar = m_log->verticalScrollBar();
			const bool atBottom = bar->value() >= bar->maximum() - 2;
			m_log->moveCursor(QTextCursor::End);
			m_log->insertPlainText(text);
			if (atBottom) {
				bar->setValue(bar->maximum());
			}
		}
	});
	refresh();
}

void AiTerminalsView::setCurrentChat(const QString &chatId)
{
	m_chatId = chatId;
	refresh();
}

void AiTerminalsView::refresh()
{
	const QString selected = m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toString() : QString();
	m_list->blockSignals(true);
	m_list->clear();
	int running = 0;
	for (const AiActionLog::Action &a : AiActionLog::instance().actions(m_chatId)) {
		if (a.kind != AiActionLog::Kind::Command) {
			continue;
		}
		running += a.running;
		const QString state = a.running ? tr("running") : a.stopped ? tr("stopped") : tr("exit %1").arg(a.exitCode);
		auto *item = new QListWidgetItem(RYTE_THEME.icon(a.running ? QStringLiteral("play") : a.exitCode == 0 ? QStringLiteral("check") : QStringLiteral("error")),
			QStringLiteral("%1  ·  %2").arg(a.command.left(120), state), m_list);
		item->setData(Qt::UserRole, a.id);
		item->setToolTip(a.command);
		if (a.id == selected) {
			m_list->setCurrentItem(item);
		}
	}
	if (!m_list->currentItem() && m_list->count() > 0) {
		m_list->setCurrentRow(m_list->count() - 1);
	}
	m_list->blockSignals(false);
	if (m_list->count() == 0) {
		m_info->setText(tr("The AI has not run commands in this chat."));
	}
	showSelected();
	Q_UNUSED(running)
}

void AiTerminalsView::select(const QString &actionId)
{
	for (int i = 0; i < m_list->count(); ++i) {
		if (m_list->item(i)->data(Qt::UserRole).toString() == actionId) {
			m_list->setCurrentRow(i);
			return;
		}
	}
}

void AiTerminalsView::showSelected()
{
	const QListWidgetItem *item = m_list->currentItem();
	const auto a = item ? AiActionLog::instance().action(item->data(Qt::UserRole).toString()) : std::nullopt;
	m_stop->setEnabled(a && a->running);
	if (!a) {
		m_log->clear();
		return;
	}
	m_info->setText(tr("%1 in %2").arg(a->command.left(80), QDir::toNativeSeparators(a->folder)));
	m_log->setPlainText(a->output);
	m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}
