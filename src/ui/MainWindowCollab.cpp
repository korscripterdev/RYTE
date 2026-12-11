// Real-time co-editing: host a session on this computer or join someone else's (see CollabSession).

#include "ui/MainWindow.h"

#include "collab/Collab.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QHostAddress>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

constexpr quint16 kDefaultPort = 47711;

QString defaultName()
{
	QString name = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
	return name.isEmpty() ? QStringLiteral("RYTE") : name;
}

QStringList localAddresses()
{
	QStringList out;
	for (const QHostAddress &a : QNetworkInterface::allAddresses()) {
		if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal()) {
			out << a.toString();
		}
	}
	return out;
}

} // namespace

QString MainWindow::collabPath(const QString &filePath) const
{
	if (!m_collab || !m_collab->isActive() || filePath.isEmpty()) {
		return {};
	}
	const QString base = m_collab->isHost() ? m_root : m_collabCache;
	if (base.isEmpty()) {
		return {};
	}
	const QString rel = QDir(base).relativeFilePath(filePath);
	return CollabSession::safeRelativePath(rel) ? rel : QString();
}

CodeEditorTab *MainWindow::collabTab(const QString &relativePath) const
{
	for (EditorTab *t : allTabs()) {
		if (auto *code = qobject_cast<CodeEditorTab *>(t); code && collabPath(code->filePath()) == relativePath) {
			return code;
		}
	}
	return nullptr;
}

void MainWindow::collabWireTab(CodeEditorTab *code)
{
	// Where my cursor is goes to the others; a file the host opens joins the session.
	connect(code->editor(), &CodeEditor::cursorPositionChanged, code, [this, code] {
		const QString rel = collabPath(code->filePath());
		if (!rel.isEmpty()) {
			const QTextCursor c = code->editor()->textCursor();
			m_collab->setCursor(rel, c.position(), c.anchor());
		}
	});
	if (m_collab && m_collab->isHost()) {
		const QString rel = collabPath(code->filePath());
		if (!rel.isEmpty()) {
			m_collab->share(rel, code->editor()->document());
		}
	}
}

void MainWindow::collabSaved(EditorTab *tab)
{
	if (m_collab && m_collab->isActive() && !m_collab->isHost()) {
		const QString rel = collabPath(tab->filePath());
		if (!rel.isEmpty()) {
			m_collab->requestSave(rel); // the host's file is the real one
		}
	}
}

void MainWindow::clearCollabCursors()
{
	for (EditorTab *t : allTabs()) {
		if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
			code->editor()->removeExtensionDecorations(QStringLiteral("ryte.collab#"));
		}
	}
}

void MainWindow::showCollabCursors(const QString &relativePath)
{
	CodeEditorTab *code = collabTab(relativePath);
	if (!code) {
		return;
	}
	CodeEditor *editor = code->editor();
	editor->removeExtensionDecorations(QStringLiteral("ryte.collab#"));
	if (!m_collab) {
		return;
	}
	const int length = editor->document()->characterCount() - 1;
	for (const CollabPeer &p : m_collab->peers()) {
		if (p.path != relativePath || p.position < 0) {
			continue;
		}
		const int pos = qBound(0, p.position, length);
		const int anchor = qBound(0, p.anchor, length);
		const QString faint = p.color.name(QColor::HexRgb) + QStringLiteral("46"); // #RRGGBBAA, as decoration styles read it
		if (pos != anchor) {
			QTextCursor range(editor->document());
			range.setPosition(anchor);
			range.setPosition(pos, QTextCursor::KeepAnchor);
			editor->setExtensionDecorations(QStringLiteral("ryte.collab#sel-") + p.id,
				QJsonObject { { QStringLiteral("backgroundColor"), faint } }, { { range, p.name, {} } });
		}
		// Their caret: a box around the character after it (or the line end), named on hover.
		QTextCursor caret(editor->document());
		caret.setPosition(pos);
		if (pos < length && editor->document()->characterAt(pos) != QChar::ParagraphSeparator) {
			caret.setPosition(pos + 1, QTextCursor::KeepAnchor);
		}
		editor->setExtensionDecorations(QStringLiteral("ryte.collab#caret-") + p.id,
			QJsonObject { { QStringLiteral("borderColor"), p.color.name() }, { QStringLiteral("backgroundColor"), faint },
				{ QStringLiteral("after"), caret.hasSelection() ? QString() : p.name },
				{ QStringLiteral("afterColor"), p.color.name() } },
			{ { caret, p.name, {} } });
	}
}

void MainWindow::hostCollab()
{
	if (m_root.isEmpty()) {
		notify(tr("Open the folder to share first."), Toast::Warning);
		return;
	}
	if (m_collab && m_collab->isActive()) {
		notify(tr("A co-editing session is already running. Leave it first."), Toast::Warning);
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Host a Co-editing Session"));
	auto *form = new QFormLayout(&dialog);
	auto *name = new QLineEdit(defaultName(), &dialog);
	auto *port = new QSpinBox(&dialog);
	port->setRange(1024, 65535);
	port->setValue(kDefaultPort);
	form->addRow(tr("Your name"), name);
	form->addRow(tr("Port"), port);
	auto *note = new QLabel(tr("Others on your network join with this computer's address and the session code, and you let each one in. "
							   "They can open and edit any file in %1 and see your cursor. The connection is not encrypted: "
							   "over the internet, use an SSH tunnel or a VPN.").arg(QDir::toNativeSeparators(m_root)),
		&dialog);
	note->setWordWrap(true);
	note->setObjectName(QStringLiteral("Muted"));
	form->addRow(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Start Hosting"));
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	delete m_collab;
	m_collab = new CollabSession(this);
	QString error;
	if (!m_collab->host(m_root, quint16(port->value()), name->text().trimmed().isEmpty() ? defaultName() : name->text().trimmed(), &error)) {
		notify(tr("Could not start hosting: %1").arg(error), Toast::Error);
		return;
	}
	CollabSession *session = m_collab;
	connect(session, &CollabSession::joinRequested, this, [this, session](const QString &id, const QString &who, const QString &address) {
		const bool yes = QMessageBox::question(this, tr("Co-editing"), tr("%1 (%2) wants to join and edit the files in this folder. Let them in?").arg(who, address))
			== QMessageBox::Yes;
		session->admit(id, yes);
		if (yes) {
			notify(tr("%1 joined").arg(who));
		}
	});
	connect(session, &CollabSession::peerLeft, this, [this](const QString &who) { notify(tr("%1 left").arg(who)); });
	connect(session, &CollabSession::cursorsChanged, this, &MainWindow::showCollabCursors);
	connect(session, &CollabSession::openOnHost, this, [this, session](const QString &rel) {
		const QString path = QDir(m_root).filePath(rel);
		const QString canonical = QFileInfo(path).canonicalFilePath();
		const QString root = QFileInfo(m_root).canonicalFilePath();
		if (canonical.isEmpty() || !QFileInfo(canonical).isFile() || !(canonical + QLatin1Char('/')).startsWith(root + QLatin1Char('/'))) {
			return; // gone, or a link out of the folder
		}
		QWidget *focus = QApplication::focusWidget();
		openFile(path);
		if (focus) {
			focus->setFocus(); // the guest's file opens here without taking the keyboard
		}
		if (CodeEditorTab *code = collabTab(rel)) {
			session->share(rel, code->editor()->document());
		}
	});
	connect(session, &CollabSession::saveRequested, this, [this](const QString &rel) {
		if (CodeEditorTab *code = collabTab(rel)) {
			saveTab(code, false);
		}
	});
	for (EditorTab *t : allTabs()) {
		if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
			const QString rel = collabPath(code->filePath());
			if (!rel.isEmpty()) {
				session->share(rel, code->editor()->document());
			}
		}
	}
	// Who to tell, and how.
	const QStringList addresses = localAddresses();
	const QString where = addresses.isEmpty() ? QStringLiteral("127.0.0.1") : addresses.first();
	const QString invite = tr("Join my RYTE co-editing session: address %1:%2, code %3").arg(where).arg(session->port()).arg(session->code());
	QMessageBox box(this);
	box.setWindowTitle(tr("Co-editing Session Started"));
	box.setText(tr("Address: %1\nPort: %2\nCode: %3").arg(addresses.isEmpty() ? where : addresses.join(QStringLiteral(", "))).arg(session->port()).arg(session->code()));
	box.setInformativeText(tr("Send the address and the code to the people you want to edit with (Collaborate: Join a Session…)."));
	QPushButton *copy = box.addButton(tr("Copy Invitation"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Close);
	box.exec();
	if (box.clickedButton() == copy) {
		QApplication::clipboard()->setText(invite);
	}
}

void MainWindow::joinCollab()
{
	if (m_collab && m_collab->isActive()) {
		notify(tr("A co-editing session is already running. Leave it first."), Toast::Warning);
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Join a Co-editing Session"));
	auto *form = new QFormLayout(&dialog);
	auto *address = new QLineEdit(&dialog);
	address->setPlaceholderText(QStringLiteral("192.168.0.12:%1").arg(kDefaultPort));
	auto *code = new QLineEdit(&dialog);
	code->setPlaceholderText(QStringLiteral("ABCDE-FGHJK"));
	auto *name = new QLineEdit(defaultName(), &dialog);
	form->addRow(tr("Address"), address);
	form->addRow(tr("Code"), code);
	form->addRow(tr("Your name"), name);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Join"));
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted || address->text().trimmed().isEmpty()) {
		return;
	}
	QString host = address->text().trimmed();
	quint16 port = kDefaultPort;
	// "host:port", "[v6]:port" or a bare host.
	if (const int colon = int(host.lastIndexOf(QLatin1Char(':'))); colon > 0 && host.count(QLatin1Char(':')) == 1) {
		port = quint16(host.mid(colon + 1).toUInt());
		host = host.left(colon);
	} else if (host.startsWith(QLatin1Char('[')) && host.contains(QLatin1String("]:"))) {
		port = quint16(host.section(QLatin1String("]:"), 1).toUInt());
		host = host.section(QLatin1String("]:"), 0, 0).mid(1);
	}
	if (port == 0) {
		notify(tr("The address needs a port, like 192.168.0.12:%1").arg(kDefaultPort), Toast::Warning);
		return;
	}
	delete m_collab;
	m_collab = new CollabSession(this);
	CollabSession *session = m_collab;
	m_collabCache = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
						.filePath(QStringLiteral("Co-editing/%1-%2").arg(QString(host).replace(QLatin1Char(':'), QLatin1Char('_'))).arg(port));
	connect(session, &CollabSession::failed, this, [this](const QString &error) { notify(tr("Could not join: %1").arg(error), Toast::Error); });
	connect(session, &CollabSession::ended, this, [this](const QString &reason) {
		clearCollabCursors();
		notify(reason, Toast::Warning);
	});
	connect(session, &CollabSession::peerLeft, this, [this](const QString &who) { notify(tr("%1 left").arg(who)); });
	connect(session, &CollabSession::cursorsChanged, this, &MainWindow::showCollabCursors);
	connect(session, &CollabSession::joined, this, [this, session](const QStringList &files) {
		notify(tr("Joined. %n file(s) open on the host; Collaborate: Open a Shared File… opens others.", nullptr, int(files.size())));
		for (const QString &f : files) {
			session->requestFile(f);
		}
	});
	connect(session, &CollabSession::fileArrived, this, [this, session](const QString &rel, const QString &text) {
		if (CodeEditorTab *open = collabTab(rel)) {
			session->attach(rel, open->editor()->document()); // a fresh copy for a tab already open
			return;
		}
		const QString path = QDir(m_collabCache).filePath(rel);
		QDir().mkpath(QFileInfo(path).absolutePath());
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
			notify(tr("Could not write %1").arg(path), Toast::Error);
			return;
		}
		openFile(path);
		if (CodeEditorTab *code = collabTab(rel)) {
			session->attach(rel, code->editor()->document());
		}
	});
	connect(session, &CollabSession::fileList, this, [this, session](const QStringList &files) {
		bool ok = false;
		const QString pick = QInputDialog::getItem(this, tr("Open a Shared File"), tr("File on the host:"), files, 0, true, &ok);
		if (ok && files.contains(pick)) {
			session->requestFile(pick);
		}
	});
	session->join(host, port, code->text(), name->text().trimmed().isEmpty() ? defaultName() : name->text().trimmed());
	notify(tr("Connecting to %1:%2…").arg(host).arg(port));
}

void MainWindow::openCollabFile()
{
	if (!m_collab || !m_collab->isActive() || m_collab->isHost()) {
		notify(tr("Join a co-editing session first (Collaborate: Join a Session…)."), Toast::Warning);
		return;
	}
	m_collab->requestFileList();
}

void MainWindow::leaveCollab()
{
	if (!m_collab || !m_collab->isActive()) {
		notify(tr("No co-editing session is running."), Toast::Warning);
		return;
	}
	const bool host = m_collab->isHost();
	m_collab->leave();
	clearCollabCursors();
	notify(host ? tr("Stopped hosting.") : tr("Left the session. The files you had open stay as copies."));
}
