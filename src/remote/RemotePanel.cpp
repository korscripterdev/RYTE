#include "remote/RemotePanel.h"

#include "ai/AiCli.h"
#include "core/Env.h"
#include "core/Secrets.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int NameRole = Qt::UserRole;
constexpr int DirRole = Qt::UserRole + 1;

bool windows()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}

QString secretName(const Remote::Host &h)
{
	return QStringLiteral("remote-ftp-") + h.id;
}

} // namespace

RemotePanel::RemotePanel(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	auto *split = new QSplitter(this);
	layout->addWidget(split);

	// Hosts.
	auto *left = new QWidget(split);
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(0, 0, 6, 0);
	auto *hostsTitle = new QLabel(tr("Hosts"), left);
	hostsTitle->setObjectName(QStringLiteral("SectionTitle"));
	lv->addWidget(hostsTitle);
	m_hostList = new QListWidget(left);
	lv->addWidget(m_hostList, 1);
	auto *hostButtons = new QHBoxLayout;
	const auto small = [&](const QString &icon, const QString &tip) {
		auto *b = new QToolButton(left);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tip);
		b->setAutoRaise(true);
		hostButtons->addWidget(b);
		connect(&RYTE_THEME, &ThemeManager::themeChanged, b, [b, icon] { b->setIcon(RYTE_THEME.icon(icon)); });
		return b;
	};
	connect(small(QStringLiteral("plus"), tr("Add a host")), &QToolButton::clicked, this, [this] { editHost(true); });
	connect(small(QStringLiteral("settings"), tr("Edit the host")), &QToolButton::clicked, this, [this] { editHost(false); });
	connect(small(QStringLiteral("trash"), tr("Remove the host")), &QToolButton::clicked, this, [this] {
		const Remote::Host *h = currentHost();
		if (!h || QMessageBox::question(this, tr("Remove Host"), tr("Remove %1 from the list?").arg(h->name)) != QMessageBox::Yes) {
			return;
		}
		Secrets::remove(secretName(*h));
		m_hosts.removeAt(m_hostList->currentRow());
		Remote::saveHosts(m_hosts);
		reloadHosts();
	});
	hostButtons->addStretch(1);
	auto *connectButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Terminal"), left);
	connectButton->setToolTip(tr("Open an SSH session in a terminal (log in there once; the file list then uses the same login)"));
	hostButtons->addWidget(connectButton);
	lv->addLayout(hostButtons);
	connect(connectButton, &QPushButton::clicked, this, &RemotePanel::connectTerminal);
	connect(m_hostList, &QListWidget::currentRowChanged, this, [this] {
		const Remote::Host *h = currentHost();
		m_files->clear();
		if (h) {
			browse(h->remoteDir.isEmpty() ? (h->isSsh() ? QStringLiteral(".") : QStringLiteral("/")) : h->remoteDir);
		}
	});

	// Files.
	auto *right = new QWidget(split);
	auto *rv = new QVBoxLayout(right);
	rv->setContentsMargins(6, 0, 0, 0);
	auto *pathRow = new QHBoxLayout;
	auto *up = new QToolButton(right);
	up->setIcon(RYTE_THEME.icon(QStringLiteral("arrow-up")));
	up->setToolTip(tr("Up one folder"));
	up->setAutoRaise(true);
	m_path = new QLineEdit(right);
	auto *refresh = new QToolButton(right);
	refresh->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	refresh->setToolTip(tr("Refresh"));
	refresh->setAutoRaise(true);
	pathRow->addWidget(up);
	pathRow->addWidget(m_path, 1);
	pathRow->addWidget(refresh);
	rv->addLayout(pathRow);
	m_files = new QTreeWidget(right);
	m_files->setHeaderLabels({ tr("Name"), tr("Size"), tr("Modified"), tr("Permissions") });
	m_files->setRootIsDecorated(false);
	m_files->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_files->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	rv->addWidget(m_files, 1);
	auto *actions = new QHBoxLayout;
	const auto action = [&](const QString &icon, const QString &text) {
		auto *b = new QPushButton(RYTE_THEME.icon(icon), text, right);
		actions->addWidget(b);
		return b;
	};
	connect(action(QStringLiteral("download"), tr("Download…")), &QPushButton::clicked, this, &RemotePanel::download);
	connect(action(QStringLiteral("upload"), tr("Upload…")), &QPushButton::clicked, this, &RemotePanel::upload);
	connect(action(QStringLiteral("plus"), tr("New Folder…")), &QPushButton::clicked, this, &RemotePanel::newFolder);
	connect(action(QStringLiteral("pencil"), tr("Rename…")), &QPushButton::clicked, this, &RemotePanel::renameEntry);
	connect(action(QStringLiteral("trash"), tr("Delete…")), &QPushButton::clicked, this, &RemotePanel::deleteEntries);
	actions->addStretch(1);
	rv->addLayout(actions);
	m_status = new QLabel(right);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	rv->addWidget(m_status);
	split->setStretchFactor(1, 3);
	split->setSizes({ 240, 720 });

	connect(up, &QToolButton::clicked, this, [this] { browse(Remote::parentPath(m_dir)); });
	connect(refresh, &QToolButton::clicked, this, [this] { browse(m_dir); });
	connect(m_path, &QLineEdit::returnPressed, this, [this] { browse(m_path->text().trimmed()); });
	connect(m_files, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) { // double-click or Enter
		const QString name = item->data(0, NameRole).toString();
		if (item->data(0, DirRole).toBool()) {
			browse(Remote::joinPath(m_dir, name));
		} else {
			openEntry(name);
		}
	});

	// A remote file opened in RYTE goes back up when it is saved.
	m_watcher = new QFileSystemWatcher(this);
	connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &local) {
		const auto it = m_opened.constFind(local);
		if (it == m_opened.constEnd() || !QFileInfo::exists(local)) {
			return;
		}
		m_watcher->addPath(local); // editors that save by replacing the file drop the watch
		const QString hostId = it->first;
		const QString remotePath = it->second;
		const Remote::Host *h = nullptr;
		for (const Remote::Host &x : std::as_const(m_hosts)) {
			if (x.id == hostId) {
				h = &x;
			}
		}
		if (!h) {
			return;
		}
		Op op;
		op.busyText = tr("Uploading %1…").arg(QFileInfo(remotePath).fileName());
		if (h->isSsh()) {
			op.sftp << Remote::sftpCommand(QStringLiteral("put"), { local, remotePath });
		} else {
			op.curl << QStringList { QStringLiteral("-T"), local, Remote::ftpUrl(*h, remotePath, false) };
		}
		op.done = [this, remotePath](const QString &) { m_status->setText(tr("Saved to the server: %1").arg(remotePath)); };
		// The upload uses the selected host's connection.
		for (int i = 0; i < m_hosts.size(); ++i) {
			if (m_hosts.at(i).id == hostId && m_hostList->currentRow() != i) {
				m_hostList->setCurrentRow(i);
			}
		}
		run(op);
	});

	reloadHosts();
	if (m_hosts.isEmpty()) {
		m_status->setText(tr("Add a host with +. SSH uses the system's OpenSSH: keys from ~/.ssh work, and a password is typed in the terminal, never stored."));
	}
}

QString RemotePanel::title() const
{
	return tr("Remote Hosts");
}

void RemotePanel::reloadHosts()
{
	const int row = m_hostList->currentRow();
	m_hosts = Remote::loadHosts();
	m_hostList->clear();
	for (const Remote::Host &h : std::as_const(m_hosts)) {
		auto *item = new QListWidgetItem(RYTE_THEME.icon(h.isSsh() ? QStringLiteral("terminal") : QStringLiteral("folder")), h.name, m_hostList);
		item->setToolTip(QStringLiteral("%1 · %2:%3").arg(h.isSsh() ? QStringLiteral("SSH / SFTP") : h.protocol == Remote::Protocol::Ftps ? QStringLiteral("FTPS") : QStringLiteral("FTP"),
			Remote::target(h)).arg(h.port));
	}
	if (row >= 0 && row < m_hostList->count()) {
		m_hostList->setCurrentRow(row);
	}
}

const Remote::Host *RemotePanel::currentHost() const
{
	const int row = m_hostList->currentRow();
	return row >= 0 && row < m_hosts.size() ? &m_hosts.at(row) : nullptr;
}

void RemotePanel::editHost(bool create)
{
	Remote::Host h;
	if (!create) {
		const Remote::Host *current = currentHost();
		if (!current) {
			return;
		}
		h = *current;
	} else {
		h.id = Remote::newId();
	}
	QDialog dialog(this);
	dialog.setWindowTitle(create ? tr("Add Host") : tr("Edit Host"));
	auto *form = new QFormLayout(&dialog);
	auto *name = new QLineEdit(h.name, &dialog);
	auto *protocol = new QComboBox(&dialog);
	protocol->addItem(QStringLiteral("SSH / SFTP"), int(Remote::Protocol::Ssh));
	protocol->addItem(QStringLiteral("FTP"), int(Remote::Protocol::Ftp));
	protocol->addItem(QStringLiteral("FTPS"), int(Remote::Protocol::Ftps));
	protocol->setCurrentIndex(protocol->findData(int(h.protocol)));
	auto *address = new QLineEdit(h.host.isEmpty() ? QString() : QStringLiteral("%1:%2").arg(Remote::target(h)).arg(h.port), &dialog);
	address->setPlaceholderText(QStringLiteral("user@example.com:22"));
	auto *keyRow = new QWidget(&dialog);
	auto *kh = new QHBoxLayout(keyRow);
	kh->setContentsMargins(0, 0, 0, 0);
	auto *key = new QLineEdit(h.keyFile, keyRow);
	key->setPlaceholderText(tr("Optional: ~/.ssh keys and the SSH agent are used anyway"));
	auto *browseKey = new QPushButton(tr("Choose…"), keyRow);
	kh->addWidget(key, 1);
	kh->addWidget(browseKey);
	auto *dir = new QLineEdit(h.remoteDir, &dialog);
	dir->setPlaceholderText(tr("Home folder"));
	auto *password = new QLineEdit(&dialog);
	password->setEchoMode(QLineEdit::Password);
	password->setPlaceholderText(create ? QString() : tr("Unchanged"));
	auto *remember = new QCheckBox(tr("Remember in the system keychain"), &dialog);
	form->addRow(tr("Name:"), name);
	form->addRow(tr("Protocol:"), protocol);
	form->addRow(tr("Address:"), address);
	form->addRow(tr("SSH key:"), keyRow);
	form->addRow(tr("Start folder:"), dir);
	form->addRow(tr("FTP password:"), password);
	form->addRow(remember);
	auto *note = new QLabel(&dialog);
	note->setObjectName(QStringLiteral("Muted"));
	note->setWordWrap(true);
	form->addRow(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	const auto update = [&] {
		const bool ssh = protocol->currentData().toInt() == int(Remote::Protocol::Ssh);
		key->setEnabled(ssh);
		browseKey->setEnabled(ssh);
		password->setEnabled(!ssh);
		remember->setEnabled(!ssh);
		note->setText(ssh ? tr("SSH passwords are typed in the terminal, never stored. For a login without a password: Remote: Generate SSH Key…, then Remote: Copy SSH Key to Host…")
						  : protocol->currentData().toInt() == int(Remote::Protocol::Ftp) ? tr("Plain FTP sends the password unencrypted unless the server offers TLS; prefer FTPS or SFTP.")
																						 : QString());
		Remote::Host probe = h;
		buttons->button(QDialogButtonBox::Save)->setEnabled(Remote::parseAddress(address->text(), &probe));
	};
	QObject::connect(protocol, &QComboBox::currentIndexChanged, &dialog, update);
	QObject::connect(address, &QLineEdit::textChanged, &dialog, update);
	QObject::connect(browseKey, &QPushButton::clicked, &dialog, [&] {
		const QString f = QFileDialog::getOpenFileName(&dialog, tr("SSH Key"), QDir::home().filePath(QStringLiteral(".ssh")));
		if (!f.isEmpty()) {
			key->setText(f);
		}
	});
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	update();
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const auto oldProtocol = h.protocol;
	h.protocol = Remote::Protocol(protocol->currentData().toInt());
	if (create || oldProtocol != h.protocol) {
		h.port = Remote::defaultPort(h.protocol);
	}
	Remote::parseAddress(address->text(), &h);
	h.name = name->text().trimmed().isEmpty() ? h.host : name->text().trimmed();
	h.keyFile = h.isSsh() ? key->text().trimmed() : QString();
	h.remoteDir = dir->text().trimmed();
	if (!h.isSsh() && !password->text().isEmpty()) {
		m_sessionPasswords.insert(h.id, password->text());
		if (remember->isChecked() && !Secrets::set(secretName(h), password->text())) {
			QMessageBox::warning(this, tr("Password"), tr("The keychain did not take the password; it is kept until RYTE closes."));
		}
	}
	if (create) {
		m_hosts << h;
	} else {
		m_hosts[m_hostList->currentRow()] = h;
	}
	if (!Remote::saveHosts(m_hosts)) {
		QMessageBox::warning(this, tr("Hosts"), tr("Could not save the host list."));
	}
	reloadHosts();
	m_hostList->setCurrentRow(int(create ? m_hosts.size() - 1 : m_hostList->currentRow()));
}

void RemotePanel::connectTerminal()
{
	const Remote::Host *h = currentHost();
	if (!h) {
		return;
	}
	if (!h->isSsh()) {
		m_status->setText(tr("A terminal session needs SSH; FTP hosts only have the file list."));
		return;
	}
	const QString ssh = Env::findTool(QStringLiteral("ssh"));
	if (ssh.isEmpty()) {
		m_status->setText(tr("ssh was not found: install OpenSSH."));
		return;
	}
	emit terminalRequested(AiCli::shellCommand(ssh, Remote::sshArgs(*h), windows()), QDir::homePath(), h->name);
	if (Remote::sharedLogins()) {
		m_status->setText(tr("Log in in the terminal; then Refresh here uses the same login."));
	}
}

QString RemotePanel::ftpPassword(const Remote::Host &h, bool ask)
{
	if (m_sessionPasswords.contains(h.id)) {
		return m_sessionPasswords.value(h.id);
	}
	const QString stored = Secrets::get(secretName(h));
	if (!stored.isEmpty() || !ask || h.user.isEmpty() || h.user == QLatin1String("anonymous")) {
		return stored;
	}
	bool ok = false;
	const QString pw = QInputDialog::getText(this, tr("FTP Password"), tr("Password for %1:").arg(Remote::target(h)), QLineEdit::Password, QString(), &ok);
	if (ok) {
		m_sessionPasswords.insert(h.id, pw);
	}
	return pw;
}

void RemotePanel::run(const Op &op)
{
	const Remote::Host *host = currentHost();
	if (!host || m_busy) {
		return;
	}
	const Remote::Host h = *host;
	m_busy = true;
	m_status->setText(op.busyText);
	const auto finish = [this, op](bool ok, const QString &output, const QString &error) {
		m_busy = false;
		if (!ok) {
			QString hint;
			if (error.contains(QLatin1String("Permission denied")) || error.contains(QLatin1String("Host key verification failed")) || error.contains(QLatin1String("Control socket"))) {
				hint = QStringLiteral("\n") + tr("Log in once with Terminal (or add an SSH key), then try again.");
			}
			m_status->setText(tr("Failed: %1").arg(error.trimmed().right(400)) + hint);
			return;
		}
		m_status->clear();
		if (op.done) {
			op.done(output);
		}
	};
	if (h.isSsh()) {
		const QString sftp = Env::findTool(QStringLiteral("sftp"));
		if (sftp.isEmpty()) {
			finish(false, QString(), tr("sftp was not found: install OpenSSH."));
			return;
		}
		auto *p = new QProcess(this);
		connect(p, &QProcess::finished, this, [p, finish](int code, QProcess::ExitStatus status) {
			p->deleteLater();
			const QString out = QString::fromUtf8(p->readAllStandardOutput());
			finish(status == QProcess::NormalExit && code == 0, out, QString::fromUtf8(p->readAllStandardError()));
		});
		connect(p, &QProcess::errorOccurred, this, [p, finish](QProcess::ProcessError e) {
			if (e == QProcess::FailedToStart) {
				p->deleteLater();
				finish(false, QString(), QStringLiteral("sftp could not start"));
			}
		});
		p->start(sftp, Remote::sftpArgs(h));
		p->write(op.sftp.join(QLatin1Char('\n')).toUtf8() + '\n');
		p->closeWriteChannel();
		QTimer::singleShot(120000, p, [p] { p->kill(); });
		return;
	}
	// FTP: one curl after the other, the password in a private netrc file for the duration.
	const QString curl = Env::findTool(QStringLiteral("curl"));
	if (curl.isEmpty()) {
		finish(false, QString(), tr("curl was not found."));
		return;
	}
	auto netrc = std::make_shared<QTemporaryFile>();
	netrc->setAutoRemove(true);
	if (!netrc->open()) {
		finish(false, QString(), tr("Could not write a temporary file."));
		return;
	}
	netrc->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	netrc->write(Remote::netrc(h, ftpPassword(h, true)).toUtf8());
	netrc->flush();
	auto queue = std::make_shared<QList<QStringList>>(op.curl);
	auto output = std::make_shared<QString>();
	auto step = std::make_shared<std::function<void()>>();
	*step = [this, curl, h, netrc, queue, output, finish, step] {
		if (queue->isEmpty()) {
			finish(true, *output, QString());
			*step = nullptr; // break the cycle
			return;
		}
		auto *p = new QProcess(this);
		connect(p, &QProcess::finished, this, [p, output, finish, step](int code, QProcess::ExitStatus status) {
			p->deleteLater();
			*output += QString::fromUtf8(p->readAllStandardOutput());
			if (status != QProcess::NormalExit || code != 0) {
				finish(false, QString(), QString::fromUtf8(p->readAllStandardError()));
				*step = nullptr;
				return;
			}
			(*step)();
		});
		p->start(curl, Remote::curlBase(h, netrc->fileName()) + queue->takeFirst());
	};
	(*step)();
}

void RemotePanel::browse(const QString &dir)
{
	const Remote::Host *h = currentHost();
	if (!h || dir.isEmpty()) {
		return;
	}
	Op op;
	op.busyText = tr("Reading %1…").arg(dir);
	if (h->isSsh()) {
		op.sftp << Remote::sftpCommand(QStringLiteral("cd"), { dir }) << QStringLiteral("pwd") << QStringLiteral("ls -la");
	} else {
		op.curl << QStringList { Remote::ftpUrl(*h, dir, true) };
	}
	op.done = [this, dir](const QString &out) {
		// sftp says where it is: "Remote working directory: /home/me".
		QString where = dir;
		for (const QString &line : out.split(QLatin1Char('\n'))) {
			if (line.startsWith(QLatin1String("Remote working directory: "))) {
				where = line.mid(26).trimmed();
			}
		}
		m_dir = where;
		m_path->setText(where);
		m_files->clear();
		QList<Remote::Entry> entries = Remote::parseListing(out);
		std::sort(entries.begin(), entries.end(), [](const Remote::Entry &a, const Remote::Entry &b) {
			return a.isDir != b.isDir ? a.isDir : a.name.compare(b.name, Qt::CaseInsensitive) < 0;
		});
		for (const Remote::Entry &e : std::as_const(entries)) {
			auto *item = new QTreeWidgetItem(m_files,
				{ e.name, e.size < 0 ? QString() : QLocale().formattedDataSize(e.size, 1, QLocale::DataSizeTraditionalFormat), e.modified, e.permissions });
			item->setIcon(0, RYTE_THEME.icon(e.isDir ? QStringLiteral("folder") : QStringLiteral("file")));
			item->setData(0, NameRole, e.name);
			item->setData(0, DirRole, e.isDir || e.isLink);
		}
		m_status->setText(tr("%n item(s)", nullptr, int(entries.size())));
	};
	run(op);
}

QStringList RemotePanel::selectedNames(bool *anyDir) const
{
	QStringList out;
	if (anyDir) {
		*anyDir = false;
	}
	for (QTreeWidgetItem *item : m_files->selectedItems()) {
		out << item->data(0, NameRole).toString();
		if (anyDir && item->data(0, DirRole).toBool()) {
			*anyDir = true;
		}
	}
	return out;
}

void RemotePanel::download()
{
	const Remote::Host *h = currentHost();
	bool anyDir = false;
	const QStringList names = selectedNames(&anyDir);
	if (!h || names.isEmpty()) {
		return;
	}
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Download To"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
	if (folder.isEmpty()) {
		return;
	}
	Op op;
	op.busyText = tr("Downloading %n item(s)…", nullptr, int(names.size()));
	for (const QString &n : names) {
		if (h->isSsh()) {
			op.sftp << Remote::sftpCommand(QStringLiteral("get -r"), { Remote::joinPath(m_dir, n), QDir(folder).filePath(n) });
		} else if (!anyDir) {
			op.curl << QStringList { QStringLiteral("-o"), QDir(folder).filePath(n), Remote::ftpUrl(*h, Remote::joinPath(m_dir, n), false) };
		}
	}
	if (!h->isSsh() && anyDir) {
		m_status->setText(tr("Folders download over SFTP; with FTP, choose files."));
		return;
	}
	op.done = [this, folder](const QString &) { m_status->setText(tr("Downloaded to %1").arg(QDir::toNativeSeparators(folder))); };
	run(op);
}

void RemotePanel::upload()
{
	const Remote::Host *h = currentHost();
	if (!h) {
		return;
	}
	const QStringList files = QFileDialog::getOpenFileNames(this, tr("Upload"), QDir::homePath());
	if (files.isEmpty()) {
		return;
	}
	Op op;
	op.busyText = tr("Uploading %n file(s)…", nullptr, int(files.size()));
	for (const QString &f : files) {
		const QString target = Remote::joinPath(m_dir, QFileInfo(f).fileName());
		if (h->isSsh()) {
			op.sftp << Remote::sftpCommand(QStringLiteral("put"), { f, target });
		} else {
			op.curl << QStringList { QStringLiteral("-T"), f, Remote::ftpUrl(*h, target, false) };
		}
	}
	op.done = [this](const QString &) { browse(m_dir); };
	run(op);
}

void RemotePanel::newFolder()
{
	const Remote::Host *h = currentHost();
	bool ok = false;
	const QString name = h ? QInputDialog::getText(this, tr("New Folder"), tr("Name:"), QLineEdit::Normal, QString(), &ok).trimmed() : QString();
	if (!ok || name.isEmpty() || name.contains(QLatin1Char('/'))) {
		return;
	}
	Op op;
	const QString path = Remote::joinPath(m_dir, name);
	if (h->isSsh()) {
		op.sftp << Remote::sftpCommand(QStringLiteral("mkdir"), { path });
	} else {
		op.curl << QStringList { QStringLiteral("-Q"), QStringLiteral("MKD ") + path, Remote::ftpUrl(*h, m_dir, true) };
	}
	op.done = [this](const QString &) { browse(m_dir); };
	run(op);
}

void RemotePanel::renameEntry()
{
	const Remote::Host *h = currentHost();
	const QStringList names = selectedNames();
	if (!h || names.size() != 1) {
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, names.first(), &ok).trimmed();
	if (!ok || name.isEmpty() || name == names.first() || name.contains(QLatin1Char('/'))) {
		return;
	}
	Op op;
	const QString from = Remote::joinPath(m_dir, names.first());
	const QString to = Remote::joinPath(m_dir, name);
	if (h->isSsh()) {
		op.sftp << Remote::sftpCommand(QStringLiteral("rename"), { from, to });
	} else {
		op.curl << QStringList { QStringLiteral("-Q"), QStringLiteral("RNFR ") + from, QStringLiteral("-Q"), QStringLiteral("RNTO ") + to, Remote::ftpUrl(*h, m_dir, true) };
	}
	op.done = [this](const QString &) { browse(m_dir); };
	run(op);
}

void RemotePanel::deleteEntries()
{
	const Remote::Host *h = currentHost();
	bool anyDir = false;
	const QStringList names = selectedNames(&anyDir);
	if (!h || names.isEmpty()
		|| QMessageBox::question(this, tr("Delete"), tr("Delete %n item(s) on the server? This cannot be undone.", nullptr, int(names.size())) + QStringLiteral("\n\n")
					+ names.mid(0, 10).join(QLatin1Char('\n')))
			!= QMessageBox::Yes) {
		return;
	}
	Op op;
	for (QTreeWidgetItem *item : m_files->selectedItems()) {
		const QString path = Remote::joinPath(m_dir, item->data(0, NameRole).toString());
		const bool dir = item->data(0, DirRole).toBool();
		if (h->isSsh()) {
			op.sftp << Remote::sftpCommand(dir ? QStringLiteral("rmdir") : QStringLiteral("rm"), { path });
		} else {
			op.curl << QStringList { QStringLiteral("-Q"), (dir ? QStringLiteral("RMD ") : QStringLiteral("DELE ")) + path, Remote::ftpUrl(*h, m_dir, true) };
		}
	}
	op.done = [this](const QString &) { browse(m_dir); };
	run(op);
	if (anyDir) {
		m_status->setText(m_status->text() + QStringLiteral(" ") + tr("(Folders must be empty.)"));
	}
}

void RemotePanel::openEntry(const QString &name)
{
	const Remote::Host *h = currentHost();
	if (!h) {
		return;
	}
	const QString remotePath = Remote::joinPath(m_dir, name);
	const QString hash = QString::fromLatin1(QCryptographicHash::hash((h->id + remotePath).toUtf8(), QCryptographicHash::Sha1).toHex().left(10));
	const QString folder = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("RYTE remote/") + hash);
	QDir().mkpath(folder);
	const QString local = QDir(folder).filePath(name);
	Op op;
	op.busyText = tr("Opening %1…").arg(name);
	if (h->isSsh()) {
		op.sftp << Remote::sftpCommand(QStringLiteral("get"), { remotePath, local });
	} else {
		op.curl << QStringList { QStringLiteral("-o"), local, Remote::ftpUrl(*h, remotePath, false) };
	}
	const QString hostId = h->id;
	op.done = [this, local, hostId, remotePath](const QString &) {
		m_opened.insert(local, { hostId, remotePath });
		m_watcher->addPath(local);
		emit openFileRequested(local);
		m_status->setText(tr("Editing a copy of %1: saving it uploads it.").arg(remotePath));
	};
	run(op);
}
