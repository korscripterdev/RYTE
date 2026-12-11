#include "ai/AgentChanges.h"

#include "project/RecoveryCenter.h"

#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

// Runs `work` on a pool thread and `done` back on the UI thread, while `owner` exists.
template<typename T>
void runAsync(QObject *owner, std::function<T()> work, std::function<void(const T &)> done)
{
	auto *watcher = new QFutureWatcher<T>(owner);
	QObject::connect(watcher, &QFutureWatcher<T>::finished, owner, [watcher, done] {
		done(watcher->result());
		watcher->deleteLater();
	});
	watcher->setFuture(QtConcurrent::run(std::move(work)));
}

enum Kind { Added, Changed, Removed };

} // namespace

AgentChanges::AgentChanges(const QString &root, QWidget *parent)
	: QWidget(parent)
	, m_root(root)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 10, 10, 10);
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_list = new QTreeWidget(this);
	m_list->setRootIsDecorated(false);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setHeaderLabels({ tr("File"), tr("Change") });
	m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_review = new QPushButton(tr("Review"), this);
	m_revert = new QPushButton(tr("Revert File"), this);
	m_revertAll = new QPushButton(tr("Revert All"), this);
	m_keepAll = new QPushButton(tr("Keep All"), this);
	m_refresh = new QPushButton(tr("Refresh"), this);
	m_review->setToolTip(tr("Open the change in the diff editor, where single changes can be reverted"));
	m_keepAll->setToolTip(tr("Accept the changes and stop tracking them"));
	auto *buttons = new QHBoxLayout;
	for (auto *b : { m_review, m_revert, m_revertAll }) buttons->addWidget(b);
	buttons->addStretch();
	buttons->addWidget(m_refresh);
	buttons->addWidget(m_keepAll);
	layout->addWidget(m_status);
	layout->addWidget(m_list, 1);
	layout->addLayout(buttons);

	connect(m_list, &QTreeWidget::itemDoubleClicked, this, &AgentChanges::openSelected);
	connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] { setBusy(m_busy); });
	connect(m_review, &QPushButton::clicked, this, &AgentChanges::openSelected);
	connect(m_revert, &QPushButton::clicked, this, [this] {
		QStringList paths;
		for (auto *item : m_list->selectedItems()) paths << item->data(0, Qt::UserRole).toString();
		revert(paths);
	});
	connect(m_revertAll, &QPushButton::clicked, this, [this] { revert(m_difference.added + m_difference.changed + m_difference.removed); });
	connect(m_keepAll, &QPushButton::clicked, this, &AgentChanges::keepAll);
	connect(m_refresh, &QPushButton::clicked, this, &AgentChanges::refresh);
	setBusy(false, tr("Before an agent that may edit files starts, RYTE saves a snapshot of the project. Files that differ from it afterwards are listed here."));
}

void AgentChanges::setBusy(bool busy, const QString &status)
{
	m_busy = busy;
	if (!status.isNull()) m_status->setText(status);
	const bool any = m_list->topLevelItemCount() > 0;
	const bool picked = !m_list->selectedItems().isEmpty();
	m_review->setEnabled(!busy && m_list->selectedItems().size() == 1);
	m_revert->setEnabled(!busy && picked);
	m_revertAll->setEnabled(!busy && any);
	m_keepAll->setEnabled(!busy && !m_baseline.isEmpty());
	m_refresh->setEnabled(!busy && !m_baseline.isEmpty());
}

void AgentChanges::setBaseline(const QString &id)
{
	m_baseline = id;
	if (!id.isEmpty()) refresh();
}

void AgentChanges::begin(const std::function<void()> &then)
{
	if (!m_baseline.isEmpty() || m_root.isEmpty() || m_busy) { then(); return; }
	setBusy(true, tr("Saving a snapshot of the project before the agents start…"));
	const QString root = m_root;
	const QString name = tr("Before AI agents");
	struct Result { Snapshots::Snapshot snapshot; QString error; };
	QPointer<AgentChanges> self(this);
	runAsync<Result>(this, [root, name] {
		Result r;
		r.snapshot = Snapshots::create(root, name, true, snapshotLimits(), &r.error);
		return r;
	}, [self, then](const Result &r) {
		if (!self) return;
		if (r.snapshot.id.isEmpty()) {
			self->setBusy(false, tr("Changes made by the agents cannot be listed: %1").arg(r.error));
		} else {
			self->m_baseline = r.snapshot.id;
			self->setBusy(false, tr("Snapshot saved. Changes appear here when the agents finish."));
			emit self->baselineChanged();
		}
		then();
	});
}

void AgentChanges::refresh()
{
	if (m_baseline.isEmpty() || m_busy) return;
	setBusy(true, tr("Looking for changed files…"));
	const QString root = m_root, id = m_baseline;
	struct Result { bool loaded = false; Snapshots::Snapshot before; Snapshots::Difference difference; };
	QPointer<AgentChanges> self(this);
	runAsync<Result>(this, [root, id] {
		Result r;
		r.loaded = Snapshots::load(root, id, &r.before);
		if (r.loaded) r.difference = Snapshots::compare(r.before, Snapshots::current(root, snapshotLimits()));
		return r;
	}, [self](const Result &r) {
		if (!self) return;
		if (!r.loaded) {
			// The Recovery Center may have pruned the automatic snapshot.
			self->m_baseline.clear(); self->m_list->clear(); self->m_difference = {};
			self->setBusy(false, tr("The snapshot taken before the agents is gone (removed in the Recovery Center), so changes can no longer be listed."));
			emit self->baselineChanged();
			return;
		}
		self->m_before = r.before;
		self->fill(r.difference);
	});
}

void AgentChanges::fill(const Snapshots::Difference &difference)
{
	m_difference = difference;
	m_list->clear();
	const auto add = [this](const QStringList &paths, Kind kind) {
		static const char *labels[] = { QT_TR_NOOP("Added"), QT_TR_NOOP("Modified"), QT_TR_NOOP("Deleted") };
		for (const QString &path : paths) {
			auto *item = new QTreeWidgetItem(m_list, { path, tr(labels[kind]) });
			item->setData(0, Qt::UserRole, path);
			item->setData(1, Qt::UserRole, int(kind));
		}
	};
	add(difference.changed, Changed);
	add(difference.added, Added);
	add(difference.removed, Removed);
	const int count = m_list->topLevelItemCount();
	setBusy(false, count == 0 ? tr("No files differ from the snapshot taken before the agents.")
		: tr("%1 file(s) differ from the snapshot taken before the agents (your own edits in this folder are included). Review them, revert what you do not want, then Keep All.").arg(count));
	emit changesFound(count);
}

void AgentChanges::openSelected()
{
	const auto items = m_list->selectedItems();
	if (items.size() != 1) return;
	const QString path = items.first()->data(0, Qt::UserRole).toString();
	const int kind = items.first()->data(1, Qt::UserRole).toInt();
	QString before;
	for (const auto &f : m_before.files) if (f.path == path) { before = QString::fromUtf8(Snapshots::content(m_root, f.hash)); break; }
	emit diffRequested(tr("%1 (agent changes)").arg(QFileInfo(path).fileName()), tr("%1 · before the agents").arg(path), before,
		QDir(m_root).filePath(path), kind != Removed);
}

void AgentChanges::revert(const QStringList &paths)
{
	if (paths.isEmpty() || m_busy) return;
	QStringList restore, trash;
	for (const QString &p : paths) (m_difference.added.contains(p) ? trash : restore) << p;
	QString text = tr("Put %n file(s) back as they were before the agents?", nullptr, int(paths.size()));
	if (!trash.isEmpty()) text += QLatin1Char('\n') + tr("%n file(s) the agents created will be moved to the trash.", nullptr, int(trash.size()));
	if (QMessageBox::question(this, tr("Revert Changes"), text) != QMessageBox::Yes) return;
	setBusy(true, tr("Reverting…"));
	const QString root = m_root, id = m_baseline;
	struct Result { QStringList failed; QString error; };
	QPointer<AgentChanges> self(this);
	runAsync<Result>(this, [root, id, restore, trash] {
		Result r;
		if (!restore.isEmpty()) {
			// restore() first saves the current state, so a revert can itself be undone from the Recovery Center.
			const auto result = Snapshots::restore(root, id, restore, snapshotLimits());
			r.failed = result.failed;
			if (!result.ok) r.error = result.error;
		}
		for (const QString &p : trash) if (!QFile::moveToTrash(QDir(root).filePath(p))) r.failed << p;
		return r;
	}, [self](const Result &r) {
		if (!self) return;
		self->setBusy(false);
		if (!r.error.isEmpty() || !r.failed.isEmpty())
			QMessageBox::warning(self, tr("Revert Changes"), (r.error.isEmpty() ? QString() : r.error + QLatin1Char('\n')) + tr("Could not revert: %1").arg(r.failed.join(QStringLiteral(", "))));
		self->refresh();
	});
}

void AgentChanges::keepAll()
{
	m_baseline.clear();
	m_before = {};
	m_difference = {};
	m_list->clear();
	setBusy(false, tr("Changes kept. The next agent run that may edit files takes a new snapshot."));
	emit baselineChanged();
	emit changesFound(0);
}
