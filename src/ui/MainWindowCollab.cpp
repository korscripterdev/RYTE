// Real-time co-editing: host a session on this computer or join someone else's (see CollabSession).

#include "ui/MainWindow.h"

#include "ai/AiChatPanel.h"
#include "collab/CollabSettingsDialog.h"
#include "collab/CollabDebate.h"
#include "collab/CollabDebateDialog.h"
#include "collab/Collab.h"
#include "collab/UnityCollab.h"
#include "collab/UnityCollabDialog.h"
#include "collab/RtcTunnel.h"
#include "collab/SharedView.h"
#include "core/Settings.h"
#include "debug/DebugManager.h"
#include "debug/DebugPanel.h"
#include <QBuffer>
#include <QTimer>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPlainTextEdit>
#include <QJsonArray>
#include <QJsonObject>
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

void MainWindow::showCollabSettings(bool hosting, bool rtc, int tab)
{
	if (!m_collabSettings) {
		CollabSettingsDialog::Options options;
		options.hosting = m_collab && m_collab->isActive() ? m_collab->isHost() : hosting;
		options.rtc = m_rtcTunnel && m_rtcTunnel->isActive() ? true : rtc;
		options.engine = m_collabEngine;
		options.name = m_collabUser.isEmpty() ? defaultName() : m_collabUser;
		options.folder = m_collab && m_collab->isActive() ? m_collabProjectFolder : m_root;
		m_collabSettings = new CollabSettingsDialog(options, this);
		connect(m_collabSettings, &CollabSettingsDialog::leaveRequested, this, &MainWindow::leaveCollab);
		connect(m_collabSettings, &CollabSettingsDialog::closing, this, [this] {
			if (m_debateDialog)
				m_debateDialog->close();
		});
		connect(m_collabSettings, &CollabSettingsDialog::startRequested, this, [this] {
			if ((m_collab && m_collab->isActive()) || (m_rtcTunnel && m_rtcTunnel->isActive()))
				return;
			const auto o = m_collabSettings->options();
			if (o.name.isEmpty() || ((o.hosting || o.engine) && !QFileInfo(o.folder).isDir())) {
				m_collabSettings->showError(tr("Choose a project folder and enter your name."));
				return;
			}
			if (o.hosting && o.engine &&
				UnityProject::version(o.folder,
									  o.engine == 3 ? UnityProject::Kind::Godot
									: o.engine == 2 ? UnityProject::Kind::Unreal
													: UnityProject::Kind::Unity)
					.isEmpty()) {
				m_collabSettings->showError(tr("The folder does not match the selected project type."));
				return;
			}
			QString host = o.address;
			quint16 port = kDefaultPort;
			if (!o.hosting && !o.rtc) {
				QString portText;
				if (host.startsWith('[') && host.contains("]:")) {
					portText = host.section("]:", 1);
					host = host.section("]:", 0, 0).mid(1);
				} else if (host.count(':') == 1) {
					portText = host.section(':', 1);
					host = host.section(':', 0, 0);
				}
				if (!portText.isEmpty()) {
					bool ok = false;
					const auto value = portText.toUInt(&ok);
					if (!ok || !value || value > 65535)
						port = 0;
					else
						port = quint16(value);
				}
				if (host.isEmpty() || !port || o.code.isEmpty() ||
					(o.address.endsWith(':') && portText.isEmpty())) {
					m_collabSettings->showError(tr("Enter a valid host address, port and session code."));
					return;
				}
			}
			m_collabEngine = o.engine;
			m_collabProjectFolder = o.folder;
			m_collabUser = o.name;
			m_collabPort = o.port;
			if (o.hosting && QFileInfo(m_root).canonicalFilePath() != QFileInfo(o.folder).canonicalFilePath())
				openFolder(o.folder);
			if (o.hosting &&
				QFileInfo(m_root).canonicalFilePath() != QFileInfo(o.folder).canonicalFilePath()) {
				m_collabSettings->showError(tr("Could not open the workspace: %1").arg(o.folder));
				return;
			}
			if (o.hosting)
				startCollabHost(o.rtc);
			else if (o.rtc) {
				m_collabSettings->setPending(true);
				showRtcCollab(false);
			} else
				connectCollabGuest(host, port, o.code, o.name);
		});
	}
	populateCollabSettings();
	m_collabSettings->selectTab(tab);
	m_collabSettings->show();
	m_collabSettings->raise();
	m_collabSettings->activateWindow();
}
void MainWindow::populateCollabSettings()
{
	if (!m_collabSettings)
		return;
	m_collabSettings->setSession(m_collab);
	if (!m_collab || !m_collab->isActive() || m_collab->myId().isEmpty())
		return;
	ensureUnityCollab();
	ensureCollabDebate();
	if (m_collabEngine && (!m_unityDialog || m_unityDialog->controller() != m_unityCollab)) {
		m_unityDialog = new UnityCollabDialog(m_unityCollab, m_collabProjectFolder, m_collabSettings, true);
		m_collabSettings->setPanel(1, m_unityDialog);
		if (m_collabEngine && !m_unityCollab->enabled()) {
			QString error;
			if (!m_unityCollab->configure(m_collabProjectFolder, &error))
				m_collabSettings->showError(tr("Could not connect the project: %1").arg(error));
		}
	}
	if (!m_debateDialog || m_debateDialog->controller() != m_collabDebate) {
		QString context;
		if (auto *code = qobject_cast<CodeEditorTab *>(currentTab())) {
			auto selected = code->editor()->textCursor().selectedText();
			selected.replace(QChar(0x2029), QLatin1Char('\n')); // QTextCursor uses paragraph separators
			context = (selected.isEmpty() ? code->editor()->document()->toPlainText() : selected).left(6000);
		}
		m_debateDialog = new CollabDebateDialog(m_collabDebate, context, m_collabSettings, true);
		connect(m_debateDialog, &CollabDebateDialog::applyToChat, this, [this](const QString &prompt) {
			if (!Settings::boolValue("ai.enabled"))
				return;
			showSidePanel(m_aiPanelIndex);
			m_aiPanel->ask(prompt);
		});
		m_collabSettings->setPanel(2, m_debateDialog);
		m_debateDialog->setEnabled(Settings::boolValue("ai.enabled"));
		connect(Settings::notifier(), &Settings::Notifier::changed, m_debateDialog,
				[panel = m_debateDialog](const QString &key) {
					if (panel && key == QLatin1String("ai.enabled"))
						panel->setEnabled(Settings::boolValue("ai.enabled"));
				});
	}
}

void MainWindow::hostCollab(bool webRtc) { showCollabSettings(true, webRtc); }
void MainWindow::startCollabHost(bool webRtc)
{
	if (m_rtcTunnel)
		m_rtcTunnel->close();
	delete m_collab;
	m_collab = new CollabSession(this);
	QString error;
	if (!m_collab->host(m_root, webRtc ? 0 : m_collabPort, m_collabUser, &error, webRtc)) {
		notify(tr("Could not start hosting: %1").arg(error), Toast::Error);
		if (m_collabSettings)
			m_collabSettings->showError(error);
		return;
	}
	ensureCollabDebate();
	ensureUnityCollab();
	CollabSession *session = m_collab;
	connect(session, &CollabSession::viewControl, this, &MainWindow::applyCollabControl);
	connect(session, &CollabSession::viewFrame, this, [this](const QJsonObject &frame) {
		if (m_remoteView && m_collab)
			m_remoteView->receive(frame, frame.value("controller").toString() == m_collab->myId());
	});
	connect(session, &CollabSession::joinRequested, this,
			[this, session](const QString &id, const QString &who, const QString &address) {
				const bool yes =
					QMessageBox::question(
						this, tr("Co-editing"),
						tr("%1 (%2) wants to join and edit the files in this folder. Let them in?")
							.arg(who, address)) == QMessageBox::Yes;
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
	if (webRtc) { populateCollabSettings(); showRtcCollab(true); return; }
	populateCollabSettings();
}

void MainWindow::joinCollab() { showCollabSettings(false, false); }

void MainWindow::connectCollabGuest(const QString &host, quint16 port, const QString &code, const QString &name)
{
	delete m_collab;
	m_collab = new CollabSession(this);
	ensureCollabDebate();
	ensureUnityCollab();
	CollabSession *session = m_collab;
	connect(session, &CollabSession::viewControl, this, &MainWindow::applyCollabControl);
	connect(session, &CollabSession::viewFrame, this, [this](const QJsonObject &frame) { if (m_remoteView && m_collab) m_remoteView->receive(frame, frame.value("controller").toString() == m_collab->myId()); });
	m_collabCache = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
						.filePath(QStringLiteral("Co-editing/%1-%2").arg(QString(host).replace(QLatin1Char(':'), QLatin1Char('_'))).arg(port));
	connect(session, &CollabSession::failed, this, [this](const QString &error) { notify(tr("Could not join: %1").arg(error), Toast::Error); });
	connect(session, &CollabSession::ended, this, [this](const QString &reason) {
		if(m_remoteView)m_remoteView->receive({{"stopped",true}},false);
		clearCollabCursors();
		notify(reason, Toast::Warning);
	});
	connect(session, &CollabSession::peerLeft, this, [this](const QString &who) { notify(tr("%1 left").arg(who)); });
	connect(session, &CollabSession::cursorsChanged, this, &MainWindow::showCollabCursors);
	connect(session, &CollabSession::joined, this, [this, session](const QStringList &files) {
		populateCollabSettings();
		notify(tr("Joined. %n file(s) open on the host; Collaborate: Open a Shared File… opens others.", nullptr, int(files.size())));
		for (const QString &f : files) {
			session->requestFile(f);
		}
	});
	connect(session, &CollabSession::fileArrived, this, [this, session](const QString &rel, const QString &text) {
		if(m_unityCollab&&m_unityCollab->enabled()&&!m_unityCollab->canAttachText(rel,text)) {
			notify(tr("Unity sync: %1").arg(m_unityCollab->status()),Toast::Warning);return;
		}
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
	if (m_collabSettings) m_collabSettings->setSession(session);
	session->join(host, port, code, name);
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
	shareCollabView(true);
	if (m_remoteView) m_remoteView->receive({{"stopped", true}}, false);
	const bool host = m_collab && m_collab->isHost();
	const bool rtc = m_rtcTunnel && m_rtcTunnel->isActive();
	if ((!m_collab || !m_collab->isActive()) && !rtc) {
		notify(tr("No co-editing session is running."), Toast::Warning);
		return;
	}
	if (m_rtcTunnel) m_rtcTunnel->close();
	if (m_collab) m_collab->leave();
	clearCollabCursors();
	notify(host ? tr("Stopped hosting.") : tr("Left the session. The files you had open stay as copies."));
}


void MainWindow::showRtcCollab(bool hosting)
{
	if (!hosting && !m_collabSettings) { showCollabSettings(false, true); return; }
	if (!hosting && ((m_collab && m_collab->isActive()) || (m_rtcTunnel && m_rtcTunnel->isActive()))) {
		notify(tr("A co-editing session is already running. Leave it first."), Toast::Warning);
		return;
	}
	if (m_rtcTunnel) { m_rtcTunnel->close(); m_rtcTunnel->deleteLater(); }
	auto *tunnel = new RtcTunnel(this);
	m_rtcTunnel = tunnel;
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(hosting ? tr("Host WebRTC Pair Programming") : tr("Join WebRTC Pair Programming"));
	dialog->resize(680, 620);
	connect(tunnel, &QObject::destroyed, dialog, &QDialog::close);
	auto *form = new QFormLayout(dialog);
	auto *note = new QLabel(tr("Exchange these tokens privately with your partner. They contain connection addresses and access to the shared folder. For networks behind NAT, configure your STUN or TURN server before starting."), dialog);
	note->setWordWrap(true);
	form->addRow(note);
	auto *name = new QLineEdit(m_collabUser.isEmpty() ? defaultName() : m_collabUser, dialog);
	if (!hosting) form->addRow(tr("Your name"), name);
	else name->hide();
	auto *ice = new QLineEdit(dialog);
	ice->setPlaceholderText(QStringLiteral("stun:host:3478 / turn:host:3478"));
	form->addRow(tr("ICE server (optional)"), ice);
	auto *user = new QLineEdit(dialog);
	auto *password = new QLineEdit(dialog);
	password->setEchoMode(QLineEdit::Password);
	form->addRow(tr("TURN username"), user);
	form->addRow(tr("TURN password"), password);
	auto *input = new QPlainTextEdit(dialog);
	input->setAccessibleName(hosting ? tr("Partner's answer") : tr("Host's invitation"));
	form->addRow(input->accessibleName(), input);
	auto *output = new QPlainTextEdit(dialog);
	output->setReadOnly(true);
	output->setAccessibleName(hosting ? tr("Your invitation") : tr("Your answer"));
	form->addRow(output->accessibleName(), output);
	auto *status = new QLabel(tr("Ready"), dialog);
	status->setWordWrap(true);
	status->setAccessibleName(tr("Connection status"));
	form->addRow(status);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	auto *leave = buttons->addButton(tr("Leave Session"), QDialogButtonBox::DestructiveRole);
	leave->setObjectName(QStringLiteral("CollabLeaveSession"));
	connect(leave, &QPushButton::clicked, dialog, [this, tunnel, dialog] {
		if (m_rtcTunnel == tunnel) {
			if ((m_collab && m_collab->isActive()) || tunnel->isActive()) leaveCollab();
			else tunnel->close();
		}
		dialog->close();
	});
	auto *start = buttons->addButton(hosting ? tr("Create Invitation") : tr("Create Answer"), QDialogButtonBox::ActionRole);
	auto *accept = buttons->addButton(tr("Connect with Answer"), QDialogButtonBox::ActionRole);
	accept->setVisible(hosting); accept->setEnabled(false);
	auto *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
	copy->setEnabled(false);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
	connect(copy, &QPushButton::clicked, dialog, [output] { QApplication::clipboard()->setText(output->toPlainText()); });
	connect(start, &QPushButton::clicked, dialog, [=, this] {
		QJsonArray servers;
		if (!ice->text().trimmed().isEmpty()) {
			const QString url = ice->text().trimmed();
			if (!url.startsWith(QLatin1String("stun:")) && !url.startsWith(QLatin1String("turn:")) && !url.startsWith(QLatin1String("turns:"))) {
				status->setText(tr("Use a stun:, turn: or turns: server URL.")); return;
			}
			servers.append(QJsonObject{{"urls",url},{"username",user->text()},{"credential",password->text()}});
		}
		start->setEnabled(false); ice->setEnabled(false); user->setEnabled(false); password->setEnabled(false);
		status->setText(tr("Gathering connection addresses…"));
		if (hosting) tunnel->offer(m_collab->port(), m_collab->code(), servers);
		else tunnel->answer(input->toPlainText().trimmed(), servers);
	});
	connect(accept, &QPushButton::clicked, dialog, [=] { accept->setEnabled(false); tunnel->acceptAnswer(input->toPlainText().trimmed()); });
	connect(tunnel, &RtcTunnel::description, dialog, [=](const QString &token) {
		output->setPlainText(token); copy->setEnabled(true); accept->setEnabled(hosting);
		status->setText(hosting ? tr("Send your invitation, then paste your partner's answer and connect.") : tr("Send your answer to the host. Keep this window open until connected."));
	});
	connect(tunnel, &RtcTunnel::ready, dialog, [=, this](quint16 port) {
		if (!hosting) connectCollabGuest(QStringLiteral("127.0.0.1"), port, tunnel->code(), name->text().trimmed().isEmpty() ? defaultName() : name->text().trimmed());
		dialog->setProperty("connected", true);
		status->setText(tr("WebRTC connected. The host must approve the guest before editing starts."));
	});
	connect(tunnel, &RtcTunnel::failed, dialog, [=](const QString &error) { status->setText(error); });
	connect(tunnel, &RtcTunnel::closed, dialog, [=] { status->setText(tr("Stopped.")); start->setEnabled(false); accept->setEnabled(false); leave->setEnabled(false); });
	connect(tunnel, &RtcTunnel::closed, this, [this, tunnel] {
		if (m_rtcTunnel == tunnel) {
			if(m_collabSettings)m_collabSettings->setPending(false);
			shareCollabView(true);
			if (m_remoteView) m_remoteView->receive({{"stopped", true}}, false);
			if (m_collab) m_collab->leave();
			clearCollabCursors();
		}
	});
	QPointer<RtcTunnel> guarded = tunnel;
	connect(dialog, &QDialog::finished, this, [dialog, guarded](int) { if (guarded && !dialog->property("connected").toBool()) guarded->close(); });
	if (m_collabSettings) {
		buttons->button(QDialogButtonBox::Close)->hide();
		m_collabSettings->setConnectionPage(dialog);
		connect(m_collabSettings, &CollabSettingsDialog::closing, dialog, [this, dialog, guarded] {
			if (guarded && !dialog->property("connected").toBool()) { guarded->close(); if(m_collab)m_collab->leave(); }
		});
	} else dialog->show();
}

void MainWindow::openCollabView()
{
	if(!m_collab||!m_collab->isActive()||m_collab->isHost())return;
	if(m_remoteView){groupOf(m_remoteView)->setCurrentWidget(m_remoteView);return;}
	auto *view=new SharedView(m_activeGroup);m_remoteView=view;
	connect(view,&SharedView::control,this,[this](const QJsonObject &action){if(m_collab)m_collab->requestViewControl(action);});addTab(view,true);
}
void MainWindow::shareCollabView(bool stop)
{
	if(stop){if(m_sharedWidget&&m_collab&&m_collab->isHost())m_collab->publishView({{"stopped",true}});if(m_sharedViewTimer)m_sharedViewTimer->stop();m_sharedWidget.clear();m_sharedController.clear();return;}
	if(!m_collab||!m_collab->isHost()||!m_collab->isActive())return;
	bool ok=false;const auto choice=QInputDialog::getItem(this,tr("Share View"),tr("View"),{tr("Current Editor"),tr("Debugger")},0,false,&ok);if(!ok)return;
	m_sharedWidget=choice==tr("Debugger")?static_cast<QWidget*>(m_debugPanel):static_cast<QWidget*>(currentTab());m_sharedController.clear();
	ensureShareTimer();
}
void MainWindow::ensureShareTimer()
{
	if(!m_sharedViewTimer){m_sharedViewTimer=new QTimer(this);m_sharedViewTimer->setInterval(100);connect(m_sharedViewTimer,&QTimer::timeout,this,[this]{
		if(!m_sharedWidget||!m_collab||!m_collab->isHost()||!m_collab->isActive()){shareCollabView(true);return;}
		const auto image=m_sharedWidget->grab().toImage().scaled(QSize(1280,960),Qt::KeepAspectRatio,Qt::SmoothTransformation);QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);image.save(&buffer,"JPEG",65);
		if(bytes.size()<700*1024)m_collab->publishView({{"image",QString::fromLatin1(bytes.toBase64())},{"controller",m_sharedController},{"title",m_sharedWidget->windowTitle()}});
	});}
	m_sharedViewTimer->start();
}
void MainWindow::ensureUnityCollab()
{
	if(!m_collab||m_unityCollab)return;
	auto *sync=new UnityCollab(m_collab, m_collabEngine == 3 ? UnityProject::Kind::Godot : m_collabEngine == 2 ? UnityProject::Kind::Unreal : UnityProject::Kind::Unity);m_unityCollab=sync;
	sync->unsaved=[this](const QString &relative){auto *tab=collabTab(relative);return tab&&tab->isModified();};
	connect(sync,&UnityCollab::changed,this,[this,sync]{
		if(m_collab&&!m_collab->isHost()&&sync->enabled())m_collabCache=sync->root();
	});
	connect(sync,&UnityCollab::applied,this,[this](const QStringList &paths){
		for(const auto &path:paths)if(auto *tab=collabTab(path);tab&&!tab->isModified())tab->reload();
	});
}
void MainWindow::openUnityCollab() { showCollabSettings(true, false, 1); }
void MainWindow::ensureCollabDebate()
{
	if (!m_collab || m_collabDebate)
		return;
	auto *debate = new CollabDebate(m_collab);
	m_collabDebate = debate;
	connect(debate, &CollabDebate::invited, this, [this, debate] {
		if (m_collabDebate != debate)
			return;
		if (!Settings::boolValue("ai.enabled")) {
			debate->stop("ai-disabled");
			return;
		}
		startAiDebate(); // invitation UI only: the local AI does not run until its owner joins
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, debate, [debate](const QString &key) {
		if (key == QLatin1String("ai.enabled") && !Settings::boolValue("ai.enabled"))
			debate->stop("ai-disabled");
	});
}
void MainWindow::startAiDebate()
{
	if (!Settings::boolValue("ai.enabled")) {
		notify(tr("AI features are turned off in Settings."), Toast::Warning);
		return;
	}
	if (!m_collab || !m_collab->isActive() || m_collab->myId().isEmpty()) {
		notify(tr("Join a co-editing session first (Collaborate: Join a Session…)."), Toast::Warning);
		return;
	}
	showCollabSettings(true, false, 2);
}

void MainWindow::applyCollabControl(const QString &peer,const QJsonObject &action)
{
	if(!m_sharedWidget||!m_collab||!m_collab->isHost())return;
	const auto kind=action.value("action").toString();
	if(kind==QLatin1String("request")){
		QString name=peer;for(const auto &p:m_collab->peers())if(p.id==peer)name=p.name;
		if(m_shareControlPending)return;
		m_shareControlPending=true;QPointer<QWidget> target=m_sharedWidget;
		const bool allowed=QMessageBox::question(this,tr("Share View"),tr("Allow %1 to control this shared view and debugger? Stop sharing to revoke access.").arg(name))==QMessageBox::Yes;
		m_shareControlPending=false;if(allowed&&target&&target==m_sharedWidget)m_sharedController=peer;
		return;
	}
	if(peer!=m_sharedController)return;
	if(kind==QLatin1String("stepOver")){DebugManager::instance().stepOver();return;}
	if(kind==QLatin1String("stepInto")){DebugManager::instance().stepInto();return;}
	if(kind==QLatin1String("continue")){DebugManager::instance().continueExecution();return;}
	const auto x=action.value("x").toDouble(-1),y=action.value("y").toDouble(-1);if(x<0||x>1||y<0||y>1)return;
	const QPoint point(qMin(m_sharedWidget->width()-1,int(x*m_sharedWidget->width())),qMin(m_sharedWidget->height()-1,int(y*m_sharedWidget->height())));
	auto *target=m_sharedWidget->childAt(point);if(!target)target=m_sharedWidget;
	const auto local=target->mapFrom(m_sharedWidget,point),global=target->mapToGlobal(local);
	if(kind==QLatin1String("wheel")){QWheelEvent event(local,global,QPoint(),QPoint(0,qBound(-360,action.value("delta").toInt(),360)),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(target,&event);return;}
	if(kind!=QLatin1String("press")&&kind!=QLatin1String("release")&&kind!=QLatin1String("move"))return;
	const auto button=Qt::MouseButton(action.value("button").toInt() & (Qt::LeftButton|Qt::RightButton|Qt::MiddleButton));const auto buttons=Qt::MouseButtons(action.value("buttons").toInt() & (Qt::LeftButton|Qt::RightButton|Qt::MiddleButton));
	QMouseEvent event(kind==QLatin1String("press")?QEvent::MouseButtonPress:kind==QLatin1String("release")?QEvent::MouseButtonRelease:QEvent::MouseMove,local,global,button,buttons,Qt::NoModifier);QApplication::sendEvent(target,&event);
}
