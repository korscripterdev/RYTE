// A folder on an SSH host opened as the workspace through a local mirror (see RemoteSync).

#include "ui/MainWindow.h"

#include "core/Env.h"
#include "core/Settings.h"
#include "remote/Remote.h"
#include "remote/RemoteSync.h"
#include "remote/ExecTarget.h"
#include "terminal/TerminalPanel.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QComboBox>
#include <QProcess>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>

void MainWindow::openRemoteFolder()
{
	if (Env::isWindows()) {
		// shortcut: the ssh wrapper rsync runs is a sh script; Windows needs a .cmd one (and an rsync build) first.
		notify(tr("Remote folders need rsync and a POSIX shell, which Windows doesn't have; use WSL or the file browser in Remote: SSH, SFTP and FTP Hosts…"), Toast::Warning);
		return;
	}
	QList<Remote::Host> hosts;
	for (const Remote::Host &h : Remote::loadHosts()) {
		if (h.isSsh()) {
			hosts << h;
		}
	}
	if (hosts.isEmpty()) {
		notify(tr("Add an SSH host first with Remote: SSH, SFTP and FTP Hosts…"), Toast::Warning);
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Open Remote Folder over SSH"));
	auto *form = new QFormLayout(&dialog);
	auto *host = new QComboBox(&dialog);
	for (const Remote::Host &h : std::as_const(hosts)) {
		host->addItem(h.name.isEmpty() ? Remote::target(h) : QStringLiteral("%1 (%2)").arg(h.name, Remote::target(h)));
	}
	auto *folder = new QLineEdit(&dialog);
	folder->setPlaceholderText(QStringLiteral("~/project"));
	const auto fillFolder = [&] {
		const Remote::Host &h = hosts.at(qMax(0, host->currentIndex()));
		folder->setText(h.remoteDir.isEmpty() ? QStringLiteral("~") : h.remoteDir);
	};
	fillFolder();
	connect(host, &QComboBox::currentIndexChanged, &dialog, fillFolder);
	form->addRow(tr("Host"), host);
	form->addRow(tr("Folder"), folder);
	auto *note = new QLabel(tr("A copy of the folder is kept on this computer and opened; changes are synced both ways with rsync. "
							   ".git, node_modules and virtual environments stay on the server: run git in a remote terminal. "
							   "rsync must be installed on the server too."),
		&dialog);
	note->setObjectName(QStringLiteral("Muted"));
	note->setWordWrap(true);
	form->addRow(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, &dialog);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted || folder->text().trimmed().isEmpty()) {
		return;
	}
	const Remote::Host h = hosts.at(host->currentIndex());
	QString dir = folder->text().trimmed();
	while (dir.size() > 1 && dir.endsWith(QLatin1Char('/'))) {
		dir.chop(1);
	}
	auto *first = new RemoteSync(h, dir, RemoteSync::mirrorFor(h, dir), this);
	if (!first->writeInfo()) {
		notify(tr("Could not create the local copy in %1").arg(first->localDir()), Toast::Error);
		first->deleteLater();
		return;
	}
	notify(tr("Downloading %1…").arg(first->label()));
	connect(first, &RemoteSync::finished, this, [this, first](bool push, bool ok, const QString &error) {
		if (push && ok) {
			return; // the pull comes next
		}
		first->deleteLater();
		if (!ok) {
			notify(tr("Could not reach %1: %2\nIf the server asks for a password, sign in once with Remote: SSH, SFTP and FTP Hosts… › Terminal, or use an SSH key.")
					   .arg(first->label(), error),
				Toast::Error);
			return;
		}
		openFolder(first->localDir()); // applyWorkspace → updateRemoteSync takes over
	});
	first->sync(); // push first: a mirror opened before keeps changes not sent yet
}

void MainWindow::updateRemoteSync()
{
	Remote::Host host;
	QString remoteDir;
	const bool remote = RemoteSync::find(m_root, &host, &remoteDir);
	if (m_remoteSync && (!remote || QDir::cleanPath(m_remoteSync->localDir()) != QDir::cleanPath(m_root))) {
		m_remoteSync->sync(); // the last local changes go up before the folder is left
		RemoteSync *old = m_remoteSync;
		m_remoteSync = nullptr;
		connect(old, &RemoteSync::finished, old, [old] {
			QTimer::singleShot(0, old, [old] { // after the finished push has started the pull
				if (old->isIdle()) {
					old->deleteLater();
				}
			});
		});
	}
	if (!remote || m_remoteSync) {
		if (m_remoteTimer && !m_remoteSync) {
			m_remoteTimer->stop();
		}
		return;
	}
	m_remoteSync = new RemoteSync(host, remoteDir, m_root, this);
	m_remoteError.clear();
	findRemoteRoot(host, remoteDir);
	connect(m_remoteSync, &RemoteSync::finished, this, [this](bool, bool ok, const QString &error) {
		if (!ok) {
			if (error != m_remoteError) {
				m_remoteError = error;
				notify(tr("Sync with %1 failed: %2").arg(m_remoteSync ? m_remoteSync->label() : QString(), error), Toast::Error);
			}
			return;
		}
		m_remoteError.clear(); // the explorer and open editors pick up pulled files through their own file watches
	});
	if (!m_remoteTimer) {
		m_remoteTimer = new QTimer(this);
		m_remoteTimer->setInterval(3000);
		int ticks = 0;
		connect(m_remoteTimer, &QTimer::timeout, this, [this, ticks]() mutable {
			if (!m_remoteSync || !m_remoteSync->isIdle()) {
				return;
			}
			// shortcut: changes are found by walking the mirror every 3 s (cheap without node_modules / .git);
			// a file-system watcher would be lighter on very large trees.
			if (++ticks % 5 == 0) {
				m_remoteSync->sync(); // every 15 s: the server's changes too
			} else {
				m_remoteSync->push(); // does nothing when nothing changed here
			}
		});
	}
	m_remoteTimer->start();
	syncRemoteNow(false);
}

void MainWindow::syncRemoteNow(bool announce)
{
	if (!m_remoteSync) {
		if (announce) {
			notify(tr("The open folder is not a remote folder. Open one with Remote: Open Remote Folder over SSH…"), Toast::Warning);
		}
		return;
	}
	if (announce) {
		m_remoteError.clear(); // show the error again if it still fails
		QMetaObject::Connection *once = new QMetaObject::Connection;
		*once = connect(m_remoteSync, &RemoteSync::finished, this, [this, once](bool push, bool ok, const QString &, int changed) {
			if (!push || !ok) {
				disconnect(*once);
				delete once;
				if (ok) {
					notify(tr("Synced with %1 (%n change(s) from the server)", nullptr, changed).arg(m_remoteSync ? m_remoteSync->label() : QString()));
				}
			}
		});
	}
	m_remoteSync->sync();
}

void MainWindow::findRemoteRoot(const Remote::Host &host, const QString &remoteDir)
{
	// Language servers on the host need the folder's real path there ("~/app" → "/home/me/app").
	if (ExecTarget::forFolder(m_root).kind != ExecTarget::Target::Ssh || !ExecTarget::forFolder(m_root).remoteRoot.isEmpty()) {
		return;
	}
	QStringList args = Remote::sshArgs(host);
	args.insert(args.size() - 1, QStringLiteral("-T"));
	args << QStringLiteral("cd %1 && pwd").arg(RemoteSync::shellPath(remoteDir));
	auto *process = new QProcess(this);
	const QString root = m_root;
	connect(process, &QProcess::finished, this, [this, process, root](int code, QProcess::ExitStatus status) {
		process->deleteLater();
		const QString path = QString::fromUtf8(process->readAllStandardOutput()).trimmed().section(QLatin1Char('\n'), -1);
		if (status != QProcess::NormalExit || code != 0 || !path.startsWith(QLatin1Char('/'))) {
			appendOutput(tr("Could not find the remote folder's path, so language servers run on this computer: %1")
				.arg(QString::fromUtf8(process->readAllStandardError()).trimmed()));
			ExecTarget::setSshRoot(root, QString());
			if (QDir::cleanPath(root) == QDir::cleanPath(m_root)) {
				restartLanguageServersForTarget();
			}
			return;
		}
		ExecTarget::setSshRoot(root, path);
		if (QDir::cleanPath(root) == QDir::cleanPath(m_root)) {
			restartLanguageServersForTarget();
		}
	});
	connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) process->deleteLater(); });
	process->start(QStringLiteral("ssh"), args);
}
