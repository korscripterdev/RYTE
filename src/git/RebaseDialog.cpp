#include "git/RebaseDialog.h"

#include "git/GitService.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {

const QStringList &rebaseActions()
{
	static const QStringList list = { QStringLiteral("pick"), QStringLiteral("reword"), QStringLiteral("squash"), QStringLiteral("fixup"), QStringLiteral("drop") };
	return list;
}

// A drop-down for the action column.
class ActionDelegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;
	QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const override
	{
		if (index.column() != 0) {
			return nullptr;
		}
		auto *combo = new QComboBox(parent);
		combo->addItems(rebaseActions());
		return combo;
	}
	void setEditorData(QWidget *editor, const QModelIndex &index) const override
	{
		static_cast<QComboBox *>(editor)->setCurrentText(index.data().toString());
	}
	void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
	{
		model->setData(index, static_cast<QComboBox *>(editor)->currentText());
	}
};

// Keys while the list has the focus: p, r, s, f, d set the action; Alt+↑/↓ move the commit.
class RebaseList : public QTreeWidget
{
public:
	using QTreeWidget::QTreeWidget;

protected:
	void keyPressEvent(QKeyEvent *event) override
	{
		QTreeWidgetItem *item = currentItem();
		if (item && (event->modifiers() & Qt::AltModifier) && (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)) {
			const int row = indexOfTopLevelItem(item);
			const int to = row + (event->key() == Qt::Key_Up ? -1 : 1);
			if (to >= 0 && to < topLevelItemCount()) {
				takeTopLevelItem(row);
				insertTopLevelItem(to, item);
				setCurrentItem(item);
			}
			return;
		}
		static const QString keys = QStringLiteral("prsfd");
		const int k = item && event->modifiers() == Qt::NoModifier ? int(keys.indexOf(event->text().toLower())) : -1;
		if (k >= 0 && !event->text().isEmpty()) {
			item->setText(0, rebaseActions().at(k));
			return;
		}
		QTreeWidget::keyPressEvent(event);
	}
};

QString shQuoted(const QString &path)
{
	return QLatin1Char('\'') + QDir::fromNativeSeparators(path).replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

} // namespace

RebaseDialog::RebaseDialog(const QString &base, QWidget *parent)
	: QDialog(parent)
	, m_base(base)
{
	setWindowTitle(tr("Interactive Rebase"));
	resize(760, 480);
	auto *layout = new QVBoxLayout(this);
	auto *help = new QLabel(tr("Commits after %1 on %2, oldest first. Drag (or Alt+↑/↓) to reorder; click an action or press p, r, s, f, d. "
							   "For reword, edit the message. Squash and fixup join a commit into the one above it.")
								.arg(base.left(7), GitService::instance().branch()),
		this);
	help->setWordWrap(true);
	layout->addWidget(help);
	m_list = new RebaseList(this);
	m_list->setColumnCount(3);
	m_list->setHeaderLabels({ tr("Action"), tr("Commit"), tr("Message") });
	m_list->setRootIsDecorated(false);
	m_list->setItemDelegate(new ActionDelegate(m_list));
	m_list->setEditTriggers(QAbstractItemView::SelectedClicked | QAbstractItemView::DoubleClicked);
	m_list->setDragDropMode(QAbstractItemView::InternalMove);
	m_list->setDefaultDropAction(Qt::MoveAction);
	m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	layout->addWidget(m_list, 1);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	layout->addWidget(m_info);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Start Rebase"));
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		if (m_list->topLevelItemCount() == 0) {
			return;
		}
		const QString first = m_list->topLevelItem(0)->text(0);
		if (first == QLatin1String("squash") || first == QLatin1String("fixup")) {
			QMessageBox::warning(this, windowTitle(), tr("The first commit can't be squashed or fixed up: there is nothing above it to join."));
			return;
		}
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	load();
}

void RebaseDialog::load()
{
	QPointer<RebaseDialog> self(this);
	GitService::instance().run({ QStringLiteral("log"), QStringLiteral("--reverse"), QStringLiteral("--format=%H%x1f%P%x1f%s"), m_base + QStringLiteral("..HEAD") },
		[self](bool ok, const QString &out) {
			if (!self) {
				return;
			}
			int merges = 0;
			for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				const QStringList f = line.split(QChar(0x1f));
				if (f.size() < 3) {
					continue;
				}
				if (f.at(1).split(QLatin1Char(' '), Qt::SkipEmptyParts).size() > 1) {
					++merges;
				}
				auto *item = new QTreeWidgetItem(self->m_list);
				item->setText(0, QStringLiteral("pick"));
				item->setText(1, f.at(0).left(8));
				item->setData(1, Qt::UserRole, f.at(0));
				item->setText(2, f.at(2));
				item->setData(2, Qt::UserRole, f.at(2));
				item->setFlags((item->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
			}
			if (!ok || self->m_list->topLevelItemCount() == 0) {
				self->m_info->setText(tr("There are no commits after %1 on this branch.").arg(self->m_base.left(7)));
			} else if (merges > 0) {
				self->m_info->setText(tr("%n merge commit(s) in this range will be left out (the history becomes a straight line).", nullptr, merges));
			} else {
				self->m_info->setText(tr("Uncommitted changes are put aside during the rebase and brought back afterwards."));
			}
		}, true);
}

void RebaseDialog::start(std::function<void(bool, const QString &)> finished)
{
	const QString stamp = QUuid::createUuid().toString(QUuid::Id128).left(12);
	const QString todoPath = QDir::temp().filePath(QStringLiteral("ryte-rebase-%1.txt").arg(stamp));
	QString todo;
	QStringList messageFiles;
	for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_list->topLevelItem(i);
		const QString action = item->text(0);
		const QString hash = item->data(1, Qt::UserRole).toString();
		const QString message = item->text(2);
		if (action == QLatin1String("reword")) {
			// The new message is written by an exec line: no editor has to open.
			todo += QStringLiteral("pick %1\n").arg(hash);
			if (message != item->data(2, Qt::UserRole).toString()) {
				const QString path = QDir::temp().filePath(QStringLiteral("ryte-rebase-%1-%2.txt").arg(stamp).arg(i));
				QFile f(path);
				if (f.open(QIODevice::WriteOnly)) {
					f.write(message.toUtf8() + '\n');
				}
				messageFiles << path;
				todo += QStringLiteral("exec git commit --amend --only -q -F %1\n").arg(shQuoted(path));
			}
		} else {
			todo += QStringLiteral("%1 %2\n").arg(action, hash);
		}
	}
	QFile f(todoPath);
	if (!f.open(QIODevice::WriteOnly) || f.write(todo.toUtf8()) < 0) {
		finished(false, tr("Could not write the rebase plan"));
		return;
	}
	f.close();
	// git calls the sequence editor with its own todo file: copy ours over it. GIT_EDITOR=true
	// keeps the joined messages of squash as they are.
	const QHash<QString, QString> env {
		{ QStringLiteral("GIT_SEQUENCE_EDITOR"), QStringLiteral("cp %1").arg(shQuoted(todoPath)) },
		{ QStringLiteral("GIT_EDITOR"), QStringLiteral("true") },
	};
	GitService::instance().run({ QStringLiteral("rebase"), QStringLiteral("-i"), QStringLiteral("--autostash"), m_base },
		[finished, todoPath, messageFiles](bool ok, const QString &out) {
			QFile::remove(todoPath);
			// A rebase that stopped (conflict) still needs the messages when it continues.
			if (ok) {
				for (const QString &path : messageFiles) {
					QFile::remove(path);
				}
			}
			GitService::instance().refresh();
			finished(ok, out);
		},
		false, env);
}
