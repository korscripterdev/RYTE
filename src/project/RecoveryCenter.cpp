#include "project/RecoveryCenter.h"
#include "log/Log.h"

#include "theme/ThemeManager.h"

#include "ai/AiActions.h"
#include "core/Settings.h"

#include <QFileDialog>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

Snapshots::Limits snapshotLimits()
{
	Snapshots::Limits l;
	l.maxFileBytes = qint64(qMax(1, Settings::intValue("snapshots.maxFileMB"))) * 1024 * 1024;
	l.maxTotalBytes = qint64(qMax(1, Settings::intValue("snapshots.maxProjectMB"))) * 1024 * 1024;
	return l;
}

namespace {

Snapshots::Limits limits()
{
	return snapshotLimits();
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
	QPushButton *undoAi = button(tr("Undo AI Change"));
	QPushButton *backupButton = button(tr("Backup"));
	auto *backupMenu = new QMenu(backupButton);
	QAction *backupAction = backupMenu->addAction(tr("Back Up…"));
	QAction *importAction = backupMenu->addAction(tr("Bring Back from Backup…"));
	backupButton->setMenu(backupMenu);
	m_aiButton = undoAi;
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
	connect(undoAi, &QPushButton::clicked, this, &RecoveryCenter::undoAiChange);
	connect(backupAction, &QAction::triggered, this, [this] { backupTo(QString()); });
	connect(importAction, &QAction::triggered, this, &RecoveryCenter::importFromBackup);
	// The AI chat's own record of what it changed shows up here as it happens.
	connect(&AiActionLog::instance(), &AiActionLog::changed, this, [this] { refresh(); });
	connect(m_changes, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		if (isAiSelected()) {
			const auto a = AiActionLog::instance().action(selectedId());
			if (a) {
				emit diffRequested(tr("%1 (before ↔ after the AI)").arg(QFileInfo(a->path).fileName()), tr("Before"), QString::fromUtf8(a->before), a->path,
					tr("After"), QString::fromUtf8(a->after));
			}
			return;
		}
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
	// One timeline: snapshots and the files the AI chat changed in this project, newest first.
	struct Entry {
		QDateTime time;
		QString text;
		QString id;
		bool ai = false;
	};
	QList<Entry> entries;
	for (const Snapshots::Snapshot &s : Snapshots::list(m_root)) {
		entries << Entry { s.time, QStringLiteral("%1\n%2 · %3 · %4")
									   .arg(s.name, locale.toString(s.time, QLocale::ShortFormat))
									   .arg(s.automatic ? tr("automatic") : tr("checkpoint"))
									   .arg(tr("%n file(s)", nullptr, int(s.files.size())) + QStringLiteral(", ") + locale.formattedDataSize(s.totalSize())),
			s.id, false };
	}
	const QString prefix = QDir::cleanPath(m_root) + QLatin1Char('/');
	for (const AiActionLog::Action &a : AiActionLog::instance().allActions()) {
		if (!a.isFile() || !QDir::cleanPath(a.path).startsWith(prefix)) {
			continue;
		}
		const QString what = a.kind == AiActionLog::Kind::Write ? (a.existed ? tr("AI rewrote") : tr("AI created"))
			: a.kind == AiActionLog::Kind::Edit																	  ? tr("AI edited")
																												  : tr("AI deleted");
		entries << Entry { a.time, QStringLiteral("%1 %2\n%3 · %4%5")
									   .arg(what, QDir(m_root).relativeFilePath(a.path), locale.toString(a.time, QLocale::ShortFormat), a.chatTitle,
										   a.reverted ? QStringLiteral(" · ") + tr("undone") : QString()),
			a.id, true };
	}
	std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.time > b.time; });
	for (const Entry &e : std::as_const(entries)) {
		auto *item = new QListWidgetItem(e.text, m_snapshots);
		item->setData(Qt::UserRole, e.id);
		item->setData(Qt::UserRole + 1, e.ai);
		item->setIcon(RYTE_THEME.icon(e.ai ? QStringLiteral("sparkle") : QStringLiteral("clock"))); // AI changes and snapshots
		if (e.id == keep) {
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

bool RecoveryCenter::isAiSelected() const
{
	QListWidgetItem *item = m_snapshots->currentItem();
	return item && item->data(Qt::UserRole + 1).toBool();
}

void RecoveryCenter::showChanges()
{
	m_changes->clear();
	m_aiButton->setEnabled(isAiSelected());
	if (isAiSelected()) {
		const auto a = AiActionLog::instance().action(selectedId());
		if (a) {
			auto *item = new QTreeWidgetItem(m_changes, { QDir(m_root).relativeFilePath(a->path),
															a->reverted ? tr("undone") : a->revertible() ? tr("double-click for the change; Undo AI Change puts it back")
																										  : tr("too large to keep: cannot be undone") });
			item->setData(0, Qt::UserRole, false);
		}
		m_status->setText(a ? tr("From the AI chat \u201c%1\u201d").arg(a->chatTitle) : QString());
		return;
	}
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

void RecoveryCenter::undoAiChange()
{
	const auto a = AiActionLog::instance().action(selectedId());
	if (!a || !a->revertible()) {
		return;
	}
	if (QMessageBox::question(this, tr("Undo AI Change"), tr("Put %1 back as it was before the AI changed it?").arg(QDir(m_root).relativeFilePath(a->path)),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
		!= QMessageBox::Yes) {
		return;
	}
	bool conflict = false;
	QString error;
	if (!AiActionLog::instance().revert(a->id, false, &conflict, &error) && conflict) {
		// Changed again since: only with an explicit yes.
		if (QMessageBox::warning(this, tr("Undo AI Change"), tr("%1 was changed again after the AI. Undo anyway and lose those later changes?").arg(QFileInfo(a->path).fileName()),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
			!= QMessageBox::Yes) {
			return;
		}
		error.clear();
		AiActionLog::instance().revert(a->id, true, &conflict, &error);
	}
	emit message(error.isEmpty() ? tr("Undid the AI change to %1").arg(QFileInfo(a->path).fileName()) : error, !error.isEmpty());
	refresh();
}

void RecoveryCenter::backupTo(const QString &given)
{
	QString folder = given.isEmpty() ? Settings::stringValue("snapshots.backupFolder") : given;
	if (given.isEmpty()) {
		folder = QFileDialog::getExistingDirectory(this, tr("Back Up Snapshots To"), folder.isEmpty() ? QDir::homePath() : folder);
		if (folder.isEmpty()) {
			return;
		}
		Settings::setValue(QStringLiteral("snapshots.backupFolder"), folder);
	}
	const QString root = m_root;
	const QString target = backupFolderFor(root, folder);
	setBusy(true, tr("Backing up…"));
	QPointer<RecoveryCenter> self(this);
	runAsync<Snapshots::BackupResult>(this, [root, target] { return Snapshots::backup(root, target); }, [self, target](const Snapshots::BackupResult &r) {
		if (!self) {
			return;
		}
		self->setBusy(false);
		emit self->message(r.ok ? tr("Backed up to %1: %2 new snapshot(s), %3 new file(s).").arg(QDir::toNativeSeparators(target)).arg(r.snapshots).arg(r.objects)
								: tr("Backup failed: %1").arg(r.error),
			!r.ok);
	});
}

QString RecoveryCenter::backupFolderFor(const QString &root, const QString &folder)
{
	// One subfolder per project, so one backup folder serves them all.
	const QString name = QFileInfo(root).fileName();
	const QString tag = QString::fromLatin1(QCryptographicHash::hash(QDir::cleanPath(root).toUtf8(), QCryptographicHash::Sha256).toHex().left(8));
	return QDir(folder).filePath(QStringLiteral("RYTE Snapshots/%1-%2").arg(name, tag));
}

void RecoveryCenter::importFromBackup()
{
	const QString start = Settings::stringValue("snapshots.backupFolder");
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Bring Back Snapshots From"),
		start.isEmpty() ? QDir::homePath() : (QFileInfo::exists(backupFolderFor(m_root, start)) ? backupFolderFor(m_root, start) : start));
	if (folder.isEmpty()) {
		return;
	}
	const QString root = m_root;
	setBusy(true, tr("Checking the backup…"));
	QPointer<RecoveryCenter> self(this);
	runAsync<Snapshots::BackupResult>(this, [root, folder] { return Snapshots::importBackup(root, folder); }, [self](const Snapshots::BackupResult &r) {
		if (!self) {
			return;
		}
		self->setBusy(false);
		emit self->message(r.ok ? tr("Brought back %1 snapshot(s). Damaged or incomplete ones were left out.").arg(r.snapshots) : tr("Could not read the backup: %1").arg(r.error),
			!r.ok);
		self->refresh();
	});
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
			RYTE_LOG_WARNING("Recovery").error(QStringLiteral("SnapshotFailed")) << "No snapshot was taken: " << r.error;
			emit self->message(tr("No snapshot was taken: %1").arg(r.error), true);
		} else {
			RYTE_LOG_INFO("Recovery").field(QStringLiteral("files"), int(r.snapshot.files.size())).field(QStringLiteral("bytes"), double(r.snapshot.totalSize()))
				.field(QStringLiteral("leftOut"), int(r.skipped.size())) << "Snapshot saved: " << r.snapshot.id;
			emit self->message(r.skipped.isEmpty() ? tr("Saved \"%1\"").arg(r.snapshot.name)
												   : tr("Saved \"%1\"; %n file(s) too large were left out.", nullptr, int(r.skipped.size())).arg(r.snapshot.name),
				false);
		}
		self->refresh();
	});
}

void RecoveryCenter::restoreSelected(bool all)
{
	if (isAiSelected()) {
		undoAiChange();
		return;
	}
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
			RYTE_LOG(Notice, "Recovery").field(QStringLiteral("restored"), int(r.restored.size())).field(QStringLiteral("failed"), int(r.failed.size()))
				.field(QStringLiteral("keptExtra"), int(r.keptExtra.size())).field(QStringLiteral("safetySnapshot"), r.safetySnapshot).error(r.ok ? QString() : QStringLiteral("RestoreFailed"))
				<< (r.ok ? "Files restored from a snapshot" : "Restore failed: ") << r.error;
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
