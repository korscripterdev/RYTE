#include "git/GitPanel.h"

#include "core/Settings.h"

#include "git/GitService.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Roles { PathRole = Qt::UserRole + 1, StagedRole };

QColor statusColor(QChar s)
{
	const Theme &t = RYTE_THEME.theme();
	switch (s.unicode()) {
	case 'A': return t.color("gitAdded");
	case 'D': return t.color("gitDeleted");
	case '?': return t.color("gitUntracked");
	case 'U': return t.color("error");
	default: return t.color("gitModified");
	}
}

QToolButton *iconButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setToolTip(tip);
	b->setIconSize(QSize(16, 16));
	return b;
}

} // namespace

GitPanel::GitPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(10, 8, 10, 10);
	root->setSpacing(8);

	auto *title = new QLabel(tr("SOURCE CONTROL"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	root->addWidget(title);

	m_stack = new QStackedWidget(this);
	root->addWidget(m_stack, 1);

	// Page 0: not a repository.
	auto *empty = new QWidget(m_stack);
	auto *emptyLayout = new QVBoxLayout(empty);
	emptyLayout->setContentsMargins(0, 8, 0, 0);
	auto *emptyText = new QLabel(tr("The open folder is not a Git repository."), empty);
	emptyText->setWordWrap(true);
	emptyText->setObjectName(QStringLiteral("Muted"));
	auto *initButton = new QPushButton(tr("Initialize Repository"), empty);
	initButton->setObjectName(QStringLiteral("Primary"));
	auto *cloneButton = new QPushButton(tr("Clone Repository…"), empty);
	emptyLayout->addWidget(emptyText);
	emptyLayout->addWidget(initButton);
	emptyLayout->addWidget(cloneButton);
	emptyLayout->addStretch();
	m_stack->addWidget(empty);

	// Page 1: repository.
	auto *repo = new QWidget(m_stack);
	auto *repoLayout = new QVBoxLayout(repo);
	repoLayout->setContentsMargins(0, 0, 0, 0);
	repoLayout->setSpacing(8);

	auto *header = new QHBoxLayout;
	m_branchButton = new QToolButton(repo);
	m_branchButton->setIcon(RYTE_THEME.icon(QStringLiteral("branch")));
	m_branchButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_branchButton->setToolTip(tr("Switch branch"));
	m_branch = nullptr;
	m_sync = new QLabel(repo);
	m_sync->setObjectName(QStringLiteral("Muted"));
	auto *fetch = iconButton(QStringLiteral("refresh"), tr("Fetch"), repo);
	auto *pull = iconButton(QStringLiteral("download"), tr("Pull"), repo);
	auto *push = iconButton(QStringLiteral("upload"), tr("Push"), repo);
	auto *more = iconButton(QStringLiteral("settings"), tr("Remotes"), repo);
	header->addWidget(m_branchButton);
	header->addWidget(m_sync);
	header->addStretch();
	header->addWidget(fetch);
	header->addWidget(pull);
	header->addWidget(push);
	header->addWidget(more);
	repoLayout->addLayout(header);

	m_message = new QPlainTextEdit(repo);
	m_message->setObjectName(QStringLiteral("Input"));
	m_message->setPlaceholderText(tr("Message (Ctrl+Enter to commit)"));
	m_message->setFixedHeight(72);
	m_message->installEventFilter(this);
	repoLayout->addWidget(m_message);

	m_commit = new QPushButton(RYTE_THEME.icon(QStringLiteral("check"), RYTE_THEME.theme().color("accentText")), tr("Commit"), repo);
	m_commit->setObjectName(QStringLiteral("Primary"));
	repoLayout->addWidget(m_commit);

	auto *bulk = new QHBoxLayout;
	auto *stageAll = new QPushButton(tr("Stage all"), repo);
	auto *unstageAll = new QPushButton(tr("Unstage all"), repo);
	bulk->addWidget(stageAll);
	bulk->addWidget(unstageAll);
	repoLayout->addLayout(bulk);

	m_tree = new QTreeWidget(repo);
	m_tree->setColumnCount(2);
	m_tree->setHeaderHidden(true);
	m_tree->setRootIsDecorated(true);
	m_tree->setIndentation(12);
	m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	repoLayout->addWidget(m_tree, 1);
	m_stack->addWidget(repo);

	auto &git = GitService::instance();
	connect(&git, &GitService::statusChanged, this, &GitPanel::rebuild);
	connect(initButton, &QPushButton::clicked, &git, &GitService::init);
	connect(cloneButton, &QPushButton::clicked, this, &GitPanel::cloneRequested);
	connect(fetch, &QToolButton::clicked, &git, &GitService::fetch);
	connect(pull, &QToolButton::clicked, &git, &GitService::pull);
	connect(push, &QToolButton::clicked, &git, &GitService::push);
	connect(more, &QToolButton::clicked, this, &GitPanel::showRemoteDialog);
	connect(m_branchButton, &QToolButton::clicked, this, &GitPanel::showBranchMenu);
	connect(m_commit, &QPushButton::clicked, this, &GitPanel::commit);
	connect(stageAll, &QPushButton::clicked, this, [] { GitService::instance().stage({ QStringLiteral(".") }); });
	connect(unstageAll, &QPushButton::clicked, this, [] { GitService::instance().unstage({ QStringLiteral(".") }); });
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &GitPanel::showItemMenu);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString path = item->data(0, PathRole).toString();
		if (path.isEmpty()) {
			return;
		}
		const bool staged = item->data(0, StagedRole).toBool();
		GitService::instance().diff(path, staged, [this, path](QString diff) {
			emit openDiff(QFileInfo(path).fileName() + tr(" (diff)"), diff);
		});
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &GitPanel::rebuild);

	rebuild();
}

bool GitPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_message && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ControlModifier)) {
			commit();
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void GitPanel::rebuild()
{
	auto &git = GitService::instance();
	m_stack->setCurrentIndex(git.isRepository() ? 1 : 0);
	if (!git.isRepository()) {
		return;
	}
	m_branchButton->setText(git.branch().isEmpty() ? tr("(no branch)") : git.branch());
	QStringList sync;
	if (git.ahead()) {
		sync << QStringLiteral("↑%1").arg(git.ahead());
	}
	if (git.behind()) {
		sync << QStringLiteral("↓%1").arg(git.behind());
	}
	if (git.upstream().isEmpty()) {
		sync << tr("no upstream");
	}
	m_sync->setText(sync.join(QLatin1Char(' ')));

	const QString selectedPath = m_tree->currentItem() ? m_tree->currentItem()->data(0, PathRole).toString() : QString();
	m_tree->clear();
	m_stagedRoot = new QTreeWidgetItem(m_tree);
	m_changesRoot = new QTreeWidgetItem(m_tree);
	int staged = 0;
	int changes = 0;
	const Theme &t = RYTE_THEME.theme();

	auto addItem = [&](QTreeWidgetItem *parent, const GitFileStatus &st, QChar status, bool isStaged) {
		auto *item = new QTreeWidgetItem(parent);
		const QFileInfo fi(st.path);
		item->setText(0, fi.fileName());
		item->setToolTip(0, st.path);
		item->setText(1, QString(status == QLatin1Char('?') ? QLatin1Char('U') : status));
		item->setForeground(1, statusColor(status));
		item->setForeground(0, status == QLatin1Char('D') ? t.color("textMuted") : t.color("text"));
		item->setIcon(0, RYTE_THEME.icon(QStringLiteral("file")));
		item->setData(0, PathRole, st.path);
		item->setData(0, StagedRole, isStaged);
		if (st.path == selectedPath) {
			m_tree->setCurrentItem(item);
		}
	};

	for (const GitFileStatus &st : git.files()) {
		if (st.isStaged()) {
			addItem(m_stagedRoot, st, st.index, true);
			++staged;
		}
		if (st.isUnstaged()) {
			addItem(m_changesRoot, st, st.isUntracked() ? QLatin1Char('?') : st.worktree, false);
			++changes;
		}
	}
	m_stagedRoot->setText(0, tr("Staged Changes  %1").arg(staged));
	m_changesRoot->setText(0, tr("Changes  %1").arg(changes));
	for (QTreeWidgetItem *r : { m_stagedRoot, m_changesRoot }) {
		QFont f = r->font(0);
		f.setBold(true);
		r->setFont(0, f);
		r->setForeground(0, t.color("textMuted"));
		r->setExpanded(true);
		r->setFlags(Qt::ItemIsEnabled);
	}
	m_stagedRoot->setHidden(staged == 0);
	m_commit->setText(staged == 0 && changes > 0 ? tr("Commit All") : tr("Commit"));
	m_commit->setEnabled(staged + changes > 0);
}

QStringList GitPanel::selectedPaths(bool staged) const
{
	QStringList paths;
	for (QTreeWidgetItem *item : m_tree->selectedItems()) {
		const QString p = item->data(0, PathRole).toString();
		if (!p.isEmpty() && item->data(0, StagedRole).toBool() == staged) {
			paths << p;
		}
	}
	return paths;
}

void GitPanel::commit()
{
	const QString message = m_message->toPlainText().trimmed();
	if (message.isEmpty()) {
		m_message->setFocus();
		m_message->setPlaceholderText(tr("A commit message is required"));
		return;
	}
	auto &git = GitService::instance();
	bool anyStaged = false;
	for (const GitFileStatus &st : git.files()) {
		anyStaged |= st.isStaged();
	}
	if (!anyStaged && !Settings::boolValue("git.enableSmartCommit")) {
		m_message->setPlaceholderText(tr("Stage changes first (smart commit is off)"));
		return;
	}
	if (!anyStaged && Settings::boolValue("git.confirmSmartCommit")
		&& QMessageBox::question(this, tr("Commit All"), tr("There are no staged changes. Stage all changes and commit them?")) != QMessageBox::Yes) {
		return;
	}
	const int limit = Settings::intValue("git.inputValidationLength");
	if (limit > 0 && message.section(QLatin1Char('\n'), 0, 0).size() > limit) {
		emit GitService::instance().operationFinished(tr("Commit"), true, tr("Note: the subject line is longer than %1 characters").arg(limit));
	}
	m_message->clear();
	if (!anyStaged) {
		git.run({ QStringLiteral("add"), QStringLiteral("-A") }, [message](bool ok, const QString &) {
			if (ok) {
				GitService::instance().commit(message);
			}
		});
		return;
	}
	git.commit(message);
}

void GitPanel::showBranchMenu()
{
	GitService::instance().branches([this](QStringList branches, QString current) {
		QMenu menu(this);
		for (const QString &b : branches) {
			QAction *a = menu.addAction(b);
			a->setCheckable(true);
			a->setChecked(b == current);
			connect(a, &QAction::triggered, this, [b] { GitService::instance().checkout(b); });
		}
		menu.addSeparator();
		menu.addAction(tr("Create new branch…"), this, [this] {
			bool ok = false;
			const QString name = QInputDialog::getText(this, tr("New Branch"), tr("Branch name"), QLineEdit::Normal, QString(), &ok).trimmed();
			if (ok && !name.isEmpty()) {
				GitService::instance().checkout(name, true);
			}
		});
		menu.exec(m_branchButton->mapToGlobal(QPoint(0, m_branchButton->height())));
	});
}

void GitPanel::showRemoteDialog()
{
	GitService::instance().remotes([this](QString remotes) {
		QMenu menu(this);
		const QStringList lines = remotes.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		if (lines.isEmpty()) {
			menu.addAction(tr("No remotes configured"))->setEnabled(false);
		}
		QStringList shown;
		for (const QString &l : lines) {
			const QString shortLine = l.section(QLatin1Char(' '), 0, 0);
			if (!shown.contains(shortLine)) {
				menu.addAction(shortLine)->setEnabled(false);
				shown << shortLine;
			}
		}
		menu.addSeparator();
		menu.addAction(tr("Add or change remote…"), this, [this] {
			bool ok = false;
			const QString url = QInputDialog::getText(this, tr("Remote"), tr("Remote URL for 'origin'"), QLineEdit::Normal,
				QStringLiteral("https://github.com/"), &ok).trimmed();
			if (ok && !url.isEmpty()) {
				GitService::instance().addRemote(QStringLiteral("origin"), url);
			}
		});
		menu.exec(QCursor::pos());
	});
}

void GitPanel::showItemMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = m_tree->itemAt(pos);
	if (!item) {
		return;
	}
	auto &git = GitService::instance();
	QMenu menu(this);
	const QString path = item->data(0, PathRole).toString();
	if (path.isEmpty()) {
		if (item == m_changesRoot) {
			menu.addAction(tr("Stage All"), this, [] { GitService::instance().stage({ QStringLiteral(".") }); });
		} else {
			menu.addAction(tr("Unstage All"), this, [] { GitService::instance().unstage({ QStringLiteral(".") }); });
		}
		menu.exec(m_tree->viewport()->mapToGlobal(pos));
		return;
	}
	const bool staged = item->data(0, StagedRole).toBool();
	if (!item->isSelected()) {
		m_tree->clearSelection();
		item->setSelected(true);
	}
	const QStringList paths = selectedPaths(staged);
	if (staged) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("minus")), tr("Unstage"), this, [paths] { GitService::instance().unstage(paths); });
	} else {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("Stage"), this, [paths] { GitService::instance().stage(paths); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("undo")), tr("Discard Changes…"), this, [this, paths, &git] {
			if (!Settings::boolValue("git.confirmDiscard") || QMessageBox::question(this, tr("Discard changes"),
					tr("Discard changes in %n file(s)? This cannot be undone.", nullptr, paths.size())) == QMessageBox::Yes) {
				git.discard(paths);
			}
		});
	}
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("file")), tr("Open File"), this, [this, path, &git] {
		emit openFile(QDir(git.root()).absoluteFilePath(path));
	});
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}
