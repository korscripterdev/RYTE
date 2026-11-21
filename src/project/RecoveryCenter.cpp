#include "project/RecoveryCenter.h"

#include "core/Settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

Snapshots::Limits limits()
{
	Snapshots::Limits l;
	l.maxFileBytes = qint64(qMax(1, Settings::intValue("snapshots.maxFileMB"))) * 1024 * 1024;
	l.maxTotalBytes = qint64(qMax(1, Settings::intValue("snapshots.maxProjectMB"))) * 1024 * 1024;
	return l;
}

// Runs `work` on a pool thread and `done` back on the UI thread, if the page still exists.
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

} // namespace

RecoveryCenter::RecoveryCenter(const QString &root, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 10, 12, 8);
	auto *intro = new QLabel(tr("Snapshots of %1. Restoring saves the current state first, and never deletes files that came later.")
								 .arg(QDir::toNativeSeparators(root)),
		this);
	intro->setObjectName(QStringLiteral("Muted"));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *bar = new QHBoxLayout;
	const auto button = [&](const QString &text) {
		auto *b = new QPushButton(text, this);
		bar->addWidget(b);
		m_buttons << b;
		return b;
	};
	QPushButton *create = button(tr("Create Checkpoint…"));
	QPushButton *restoreFiles = button(tr("Restore Selected Files"));
	QPushButton *restoreAll = button(tr("Restore Whole Project"));
	QPushButton *remove = button(tr("Delete Snapshot"));
	QPushButton *check = button(tr("Check for Damage"));
	bar->addStretch(1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_snapshots = new QListWidget(split);
	m_changes = new QTreeWidget(split);
	m_changes->setHeaderLabels({ tr("File"), tr("Change since the snapshot") });
	m_changes->setRootIsDecorated(false);
	m_changes->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_changes->header()->setStretchLastSection(true);
	split->setSizes({ 320, 700 });
	layout->addWidget(split, 1);

	connect(m_snapshots, &QListWidget::currentRowChanged, this, &RecoveryCenter::showChanges);
	connect(create, &QPushButton::clicked, this, &RecoveryCenter::createCheckpoint);
	connect(restoreFiles, &QPushButton::clicked, this, [this] { restoreSelected(false); });
	connect(restoreAll, &QPushButton::clicked, this, [this] { restoreSelected(true); });
	connect(remove, &QPushButton::clicked, this, &RecoveryCenter::deleteSnapshot);
	connect(check, &QPushButton::clicked, this, &RecoveryCenter::runVerify);
	connect(m_changes, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		Snapshots::Snapshot s;
		if (!Snapshots::load(m_root, selectedId(), &s)) {
			return;
		}
		const QString rel = item->text(0);
		QString before;
		for (const Snapshots::FileEntry &f : s.files) {
			if (f.path == rel) {
				before = QString::fromUtf8(Snapshots::content(m_root, f.hash));
			}
		}
		QFile now(QDir(m_root).filePath(rel));
		const QString after = now.open(QIODevice::ReadOnly) ? QString::fromUtf8(now.readAll()) : QString();
		emit diffRequested(tr("%1 (snapshot ↔ now)").arg(QFileInfo(rel).fileName()), s.name, before, QDir(m_root).filePath(rel), tr("Now"), after);
	});
	refresh();
}

QString RecoveryCenter::selectedId() const
{
	QListWidgetItem *item = m_snapshots->currentItem();
	return item ? item->data(Qt::UserRole).toString() : QString();
}

void RecoveryCenter::setBusy(bool busy, const QString &text)
{
	for (QPushButton *b : std::as_const(m_buttons)) {
		b->setEnabled(!busy);
	}
	m_status->setText(text);
}

void RecoveryCenter::refresh()
{
	const QString keep = selectedId();
	m_snapshots->clear();
	const QLocale locale;
	for (const Snapshots::Snapshot &s : Snapshots::list(m_root)) {
		auto *item = new QListWidgetItem(QStringLiteral("%1\n%2 · %3 · %4")
											 .arg(s.name, locale.toString(s.time, QLocale::ShortFormat))
											 .arg(s.automatic ? tr("automatic") : tr("checkpoint"))
											 .arg(tr("%n file(s)", nullptr, int(s.files.size())) + QStringLiteral(", ") + locale.formattedDataSize(s.totalSize())),
			m_snapshots);
		item->setData(Qt::UserRole, s.id);
		if (s.id == keep) {
			m_snapshots->setCurrentItem(item);
		}
	}
	if (m_snapshots->count() == 0) {
		m_changes->clear();
		m_status->setText(tr("No snapshots yet: Create Checkpoint saves the project as it is now."));
	} else if (!m_snapshots->currentItem()) {
		m_snapshots->setCurrentRow(0);
	}
	// What the project looks like now, hashed off the UI thread.
	const QString root = m_root;
	setBusy(true, tr("Reading the project…"));
	QPointer<RecoveryCenter> self(this);
	runAsync<Snapshots::Snapshot>(this, [root] { return Snapshots::current(root, limits()); }, [self](const Snapshots::Snapshot &now) {
		if (self) {
			self->m_current = now;
			self->setBusy(false);
			self->showChanges();
		}
	});
}

void RecoveryCenter::showChanges()
{
	m_changes->clear();
	Snapshots::Snapshot s;
	if (!Snapshots::load(m_root, selectedId(), &s)) {
		m_status->setText(tr("No snapshots yet: Create Checkpoint saves the project as it is now."));
		return;
	}
	const Snapshots::Difference d = Snapshots::compare(s, m_current);
	const auto add = [this](const QStringList &paths, const QString &what, bool restorable) {
		for (const QString &p : paths) {
			auto *item = new QTreeWidgetItem(m_changes, { p, what });
			item->setData(0, Qt::UserRole, restorable);
		}
	};
	add(d.changed, tr("changed"), true);
	add(d.removed, tr("deleted since (can be restored)"), true);
	add(d.added, tr("new since (kept when restoring)"), false);
	m_changes->resizeColumnToContents(0);
	m_status->setText(d.changed.isEmpty() && d.removed.isEmpty() && d.added.isEmpty() ? tr("The project is the same as this snapshot.")
																					   : tr("%1 changed, %2 deleted, %3 new").arg(d.changed.size()).arg(d.removed.size()).arg(d.added.size()));
}

void RecoveryCenter::createCheckpoint()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Create Checkpoint"), tr("Name:"), QLineEdit::Normal, tr("Checkpoint"), &ok);
	if (!ok) {
		return;
	}
	const QString root = m_root;
	setBusy(true, tr("Saving a snapshot…"));
	QPointer<RecoveryCenter> self(this);
	struct Result {
		Snapshots::Snapshot snapshot;
		QString error;
		QStringList skipped;
	};
	runAsync<Result>(this, [root, name] {
		Result r;
		r.snapshot = Snapshots::create(root, name, false, limits(), &r.error, &r.skipped);
		return r;
	}, [self](const Result &r) {
		if (!self) {
			return;
		}
		self->setBusy(false);
		if (r.snapshot.id.isEmpty()) {
			emit self->message(tr("No snapshot was taken: %1").arg(r.error), true);
		} else {
			emit self->message(r.skipped.isEmpty() ? tr("Saved \"%1\"").arg(r.snapshot.name)
												   : tr("Saved \"%1\"; %n file(s) too large were left out.", nullptr, int(r.skipped.size())).arg(r.snapshot.name),
				false);
		}
		self->refresh();
	});
}

void RecoveryCenter::restoreSelected(bool all)
{
	Snapshots::Snapshot s;
	if (!Snapshots::load(m_root, selectedId(), &s)) {
		return;
	}
	QStringList paths;
	if (!all) {
		for (QTreeWidgetItem *item : m_changes->selectedItems()) {
			if (item->data(0, Qt::UserRole).toBool()) {
				paths << item->text(0);
			}
		}
		if (paths.isEmpty()) {
			emit message(tr("Select changed or deleted files in the list first."), true);
			return;
		}
	}
	const QString question = all ? tr("Put every file of \"%1\" back? The current state is saved as a snapshot first; files added since are kept.").arg(s.name)
								 : tr("Put %n file(s) back as they were in \"%1\"? The current state is saved as a snapshot first.", nullptr, int(paths.size())).arg(s.name);
	if (QMessageBox::question(this, tr("Restore"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
		return;
	}
	const QString root = m_root;
	const QString id = s.id;
	setBusy(true, tr("Restoring…"));
	QPointer<RecoveryCenter> self(this);
	runAsync<Snapshots::RestoreResult>(this, [root, id, paths] { return Snapshots::restore(root, id, paths, limits()); },
		[self](const Snapshots::RestoreResult &r) {
			if (!self) {
				return;
			}
			self->setBusy(false);
			if (r.ok) {
				emit self->message(tr("Restored %n file(s). The state before is kept as a snapshot.", nullptr, int(r.restored.size())), false);
			} else {
				emit self->message(r.error + (r.failed.isEmpty() ? QString() : QStringLiteral(" ") + r.failed.mid(0, 5).join(QStringLiteral(", "))), true);
			}
			self->refresh();
		});
}

void RecoveryCenter::deleteSnapshot()
{
	Snapshots::Snapshot s;
	if (!Snapshots::load(m_root, selectedId(), &s)) {
		return;
	}
	if (QMessageBox::question(this, tr("Delete Snapshot"), tr("Delete the snapshot \"%1\"? It can't be restored afterwards; your project files are not touched.").arg(s.name),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
		!= QMessageBox::Yes) {
		return;
	}
	if (!Snapshots::remove(m_root, s.id)) {
		emit message(tr("Could not delete the snapshot."), true);
	}
	refresh();
}

void RecoveryCenter::runVerify()
{
	const QString root = m_root;
	setBusy(true, tr("Checking…"));
	QPointer<RecoveryCenter> self(this);
	runAsync<QStringList>(this, [root] { return Snapshots::verify(root); }, [self](const QStringList &damaged) {
		if (!self) {
			return;
		}
		self->setBusy(false);
		emit self->message(damaged.isEmpty() ? tr("All snapshot data is intact.")
											 : tr("%n stored file(s) are damaged; restoring them will be refused.", nullptr, int(damaged.size())),
			!damaged.isEmpty());
	});
}
