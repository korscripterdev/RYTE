#include "collab/UnityCollabDialog.h"
#include "collab/UnityCollab.h"
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

UnityCollabDialog::UnityCollabDialog(UnityCollab *sync, const QString &suggested, QWidget *parent,
									 bool embedded)
	: QDialog(parent), m_sync(sync)
{
	setAttribute(Qt::WA_DeleteOnClose);
	const auto kind = sync->kind();
	const bool unreal = kind == UnityProject::Kind::Unreal;
	const bool godot = kind == UnityProject::Kind::Godot;
	setWindowTitle(unreal ? tr("Unreal Collaboration") : godot ? tr("Godot Collaboration") : tr("Unity Collaboration"));
	setObjectName("UnityCollabDialog");
	resize(850, 650);
	auto *layout = new QVBoxLayout(this);
	auto *intro =
		new QLabel(tr("Use the same Unity Editor version on both computers. Share Assets, Packages and "
					  "ProjectSettings, including .meta files; generated folders stay local. Close Unity "
					  "during the initial sync. Scenes use file reservations, not live object editing."),
				   this);
	if (unreal)
		intro->setText(
			tr("Use the same Unreal Engine association on both computers. Share the .uproject file, Config, "
			   "Content, Source, Plugins, Build and Shaders. Generated caches stay local. Close Unreal "
			   "during initial sync; reserve maps and binary assets before editing."));
	else if (godot)
		intro->setText(
			tr("Use the same Godot version on both computers. Shares project.godot, scenes, scripts and "
			   "resources with their .import sidecars; the .godot cache stays local. Scenes use file "
			   "reservations, not live object editing."));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *row = new QHBoxLayout;
	m_folder = new QLineEdit(sync->root().isEmpty() ? suggested : sync->root(), this);
	m_folder->setObjectName("UnityFolder");
	auto *browse = new QPushButton(tr("Choose Folder…"), this);
	m_connect = new QPushButton(tr("Connect Project"), this);
	m_connect->setObjectName("UnityConnect");
	row->addWidget(m_folder, 1);
	row->addWidget(browse);
	row->addWidget(m_connect);
	layout->addLayout(row);
	connect(browse, &QPushButton::clicked, this, [this] {
		const auto folder = QFileDialog::getExistingDirectory(this, tr("Project Folder"), m_folder->text());
		if (!folder.isEmpty())
			m_folder->setText(folder);
	});
	connect(m_connect, &QPushButton::clicked, this, [this] {
		if (!m_sync)
			return;
		QString error;
		if (!m_sync->configure(m_folder->text(), &error))
			m_status->setText(tr("Could not connect the project: %1").arg(error));
	});
	m_status = new QLabel(this);
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	m_files = new QTreeWidget(this);
	m_files->setObjectName("UnityFiles");
	m_files->setHeaderLabels({tr("File"), tr("State"), tr("Reservation")});
	m_files->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_files->setRootIsDecorated(false);
	layout->addWidget(m_files, 1);
	auto *actions = new QHBoxLayout;
	const auto button = [&](const QString &text) {
		auto *b = new QPushButton(text, this);
		actions->addWidget(b);
		return b;
	};
	m_syncNow = button(tr("Synchronize"));
	m_syncNow->setObjectName("UnitySynchronize");
	m_publish = button(tr("Publish Selected"));
	m_remote = button(tr("Use Host Copy"));
	m_local = button(tr("Keep Local Copy"));
	m_lock = button(tr("Reserve"));
	m_unlock = button(tr("Release Reservation"));
	layout->addLayout(actions);
	connect(m_syncNow, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->synchronize();
	});
	connect(m_publish, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->publish(selected());
	});
	connect(m_remote, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->pull(selected(), true);
	});
	connect(m_local, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->publish(selected(), true);
	});
	connect(m_lock, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->reserve(selected());
	});
	connect(m_unlock, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->reserve(selected(), true);
	});
	connect(m_files, &QTreeWidget::itemSelectionChanged, this, &UnityCollabDialog::refresh);
	auto *buttons =
		new QDialogButtonBox(embedded ? QDialogButtonBox::NoButton : QDialogButtonBox::Close, this);
	auto *open = buttons->addButton(tr("Open Local Folder"), QDialogButtonBox::ActionRole);
	auto *stop = buttons->addButton(tr("Stop Sync"), QDialogButtonBox::ActionRole);
	connect(open, &QPushButton::clicked, this, [this] {
		if (m_sync && !m_sync->root().isEmpty())
			QDesktopServices::openUrl(QUrl::fromLocalFile(m_sync->root()));
	});
	connect(stop, &QPushButton::clicked, this, [this] {
		if (m_sync)
			m_sync->stop();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
	layout->addWidget(buttons);
	connect(sync, &UnityCollab::changed, this, &UnityCollabDialog::refresh);
	connect(sync, &QObject::destroyed, this, &QDialog::close);
	refresh();
}
QString UnityCollabDialog::selected() const
{
	return m_files->currentItem() ? m_files->currentItem()->text(0) : QString();
}
void UnityCollabDialog::refresh()
{
	if (!m_sync)
		return;
	const auto selection = selected();
	const auto local = m_sync->local(), remote = m_sync->remote();
	const auto locks = m_sync->reservations();
	QSet<QString> paths;
	for (const auto &path : local.keys())
		paths.insert(UnityProject::group(path, m_sync->kind()));
	for (const auto &path : remote.keys())
		paths.insert(UnityProject::group(path, m_sync->kind()));
	const auto scroll = m_files->verticalScrollBar()->value();
	const QSignalBlocker block(m_files);
	m_files->clear();
	auto ordered = paths.values();
	ordered.sort();
	for (const auto &path : ordered) {
		bool equal = true;
		for (const auto &member : UnityProject::candidates(path, m_sync->kind()))
			equal &= local.value(member).hash == remote.value(member).hash;
		const auto state = m_sync->isHost()						? tr("Shared by host")
						   : m_sync->conflicts().contains(path) ? tr("Conflict")
						   : equal								? tr("In sync")
																: tr("Changed");
		auto *item = new QTreeWidgetItem(m_files, {path, state, m_sync->ownerName(locks.value(path))});
		if (path == selection)
			m_files->setCurrentItem(item);
	}
	m_files->verticalScrollBar()->setValue(scroll);
	const bool on = m_sync->enabled(), busy = m_sync->busy(), has = !selection.isEmpty();
	m_connect->setEnabled(!busy);
	m_syncNow->setEnabled(on && !busy);
	m_folder->setEnabled(!busy);
	m_publish->setEnabled(on && !busy && has && !m_sync->isHost());
	m_remote->setEnabled(on && !busy && has && !m_sync->isHost());
	m_local->setEnabled(on && !busy && has && !m_sync->isHost() && m_sync->conflicts().contains(selection));
	m_lock->setEnabled(on && has);
	m_unlock->setEnabled(on && has && locks.contains(selection));
	QString status;
	if (!on)
		status =
			tr("Connect a Unity project to this collaboration session. Guests choose an empty folder or an "
			   "existing copy.");
	else if (busy)
		status = tr("Synchronizing Unity project…");
	else if (m_sync->status() == "waiting-for-host")
		status = tr("Waiting for the host to connect a Unity project.");
	else if (m_sync->status() == "sync-required")
		status = tr("Click Synchronize to download the host project into this folder.");
	else if (m_sync->status() == "version-mismatch")
		status = tr("Both computers must use the same Unity Editor version.");
	else if (m_sync->status() == "ready")
		status = tr("Unity %1 · Ready. Host saves are shared; guests publish selected changes.")
					 .arg(m_sync->version());
	else if (m_sync->status() == "reserve-first")
		status = tr("Reserve this asset before publishing. C# files can use live co-editing.");
	else if (m_sync->status() == "conflict")
		status =
			tr("Local and host changes overlap. Reserve the asset, then choose which copy to keep. Recovery "
			   "copies stay in .ryte-unity/recovery.");
	else
		status = tr("Unity sync: %1").arg(m_sync->status());
	if (m_sync->kind() == UnityProject::Kind::Unreal) {
		if (!on)
			status = tr("Connect an Unreal project or an empty destination folder.");
		else if (busy)
			status = tr("Synchronizing Unreal project…");
		else if (m_sync->status() == "ready")
			status = tr("Unreal %1 · Ready. Publish selected changes after saving.").arg(m_sync->version());
		else if (m_sync->status() == "version-mismatch")
			status = tr("Both computers must use the same Unreal Engine association.");
		else if (m_sync->status() == "waiting-for-host")
			status = tr("Waiting for the host project.");
		else if (m_sync->status() == "reserve-first")
			status = tr("Reserve this asset before publishing. Source files support live co-editing.");
		else if (m_sync->status() == "conflict")
			status = tr("Local and host changes overlap. Reserve the asset and choose which copy to keep. "
						"Recovery: .ryte-unreal/recovery.");
		else
			status = tr("Project sync: %1").arg(m_sync->status());
	}
	if (m_sync->status() == "engine-mismatch")
		status = tr("Project types differ. Leave and select the same engine as the host.");
	m_status->setText(status);
}
