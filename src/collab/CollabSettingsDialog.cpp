#include "collab/CollabSettingsDialog.h"
#include "collab/Collab.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

CollabSettingsDialog::CollabSettingsDialog(const Options &o, QWidget *parent) : QDialog(parent)
{
	setObjectName("CollabSettingsDialog");
	setWindowTitle(tr("Collaboration Settings"));
	setAttribute(Qt::WA_DeleteOnClose);
	resize(920, 780);
	auto *layout = new QVBoxLayout(this);
	m_tabs = new QTabWidget(this);
	m_connection = new QWidget(this);
	auto *connection = new QVBoxLayout(m_connection);
	m_form = new QWidget(this);
	auto *form = new QFormLayout(m_form);
	m_engine = new QComboBox(this);
	m_engine->setObjectName("CollabEngine");
	m_engine->addItems({tr("General Code"), QStringLiteral("Unity"), QStringLiteral("Unreal Engine"), QStringLiteral("Godot")});
	m_engine->setCurrentIndex(o.engine);
	m_role = new QComboBox(this);
	m_role->addItems({tr("Host"), tr("Join")});
	m_role->setCurrentIndex(o.hosting ? 0 : 1);
	m_transport = new QComboBox(this);
	m_transport->addItems({tr("Local Network (TCP)"), QStringLiteral("WebRTC")});
	m_transport->setCurrentIndex(o.rtc ? 1 : 0);
	m_name = new QLineEdit(o.name, this);
	m_folder = new QLineEdit(o.folder, this);
	m_folder->setObjectName("CollabProjectFolder");
	auto *folderRow = new QWidget(this);
	auto *row = new QHBoxLayout(folderRow);
	row->setContentsMargins(0, 0, 0, 0);
	row->addWidget(m_folder);
	auto *browse = new QPushButton(tr("Choose Folder…"), this);
	row->addWidget(browse);
	connect(browse, &QPushButton::clicked, this, [this] {
		const auto folder = QFileDialog::getExistingDirectory(this, tr("Project Folder"), m_folder->text());
		if (!folder.isEmpty())
			m_folder->setText(folder);
	});
	m_address = new QLineEdit(o.address, this);
	m_address->setPlaceholderText("192.168.0.12:47711");
	m_code = new QLineEdit(o.code, this);
	m_port = new QSpinBox(this);
	m_port->setRange(1024, 65535);
	m_port->setValue(o.port);
	form->addRow(tr("Project Type"), m_engine);
	form->addRow(tr("Role"), m_role);
	form->addRow(tr("Connection"), m_transport);
	form->addRow(tr("Your name"), m_name);
	form->addRow(tr("Project Folder"), folderRow);
	form->addRow(tr("Address"), m_address);
	form->addRow(tr("Code"), m_code);
	form->addRow(tr("Port"), m_port);
	connection->addWidget(m_form);
	auto *note = new QLabel(tr("Hosts share the selected folder. Engine projects synchronize saved files; "
							   "reserve scenes and binary assets before editing. TCP is unencrypted; use "
							   "WebRTC or a VPN outside a trusted network."),
							this);
	note->setWordWrap(true);
	connection->addWidget(note);
	m_status = new QLabel(this);
	m_status->setObjectName("CollabConnectionStatus");
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	connection->addWidget(m_status);
	auto *actions = new QHBoxLayout;
	m_start = new QPushButton(this);
	m_start->setObjectName("CollabStart");
	m_copy = new QPushButton(tr("Copy Invitation"), this);
	m_leave = new QPushButton(tr("Leave Session"), this);
	m_leave->setObjectName("CollabLeaveSession");
	actions->addWidget(m_start);
	actions->addWidget(m_copy);
	actions->addWidget(m_leave);
	actions->addStretch();
	connection->addLayout(actions);
	connection->addStretch();
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(m_connection);
	m_tabs->addTab(scroll, tr("Connection"));
	for (const auto &title : {tr("Project Sync"), tr("AI Debate")}) {
		auto *page = new QWidget(this);
		auto *pageLayout = new QVBoxLayout(page);
		auto *label = new QLabel(tr("Connect a session to use this tab."), page);
		label->setWordWrap(true);
		pageLayout->addWidget(label);
		pageLayout->addStretch();
		m_tabs->addTab(page, title);
	}
	layout->addWidget(m_tabs);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
	layout->addWidget(buttons);
	connect(m_start, &QPushButton::clicked, this, &CollabSettingsDialog::startRequested);
	connect(m_leave, &QPushButton::clicked, this, &CollabSettingsDialog::leaveRequested);
	connect(m_copy, &QPushButton::clicked, this, [this] {
		if (m_session && m_session->isHost())
			QApplication::clipboard()->setText(m_status->text());
	});
	for (auto *combo : {m_role, m_transport, m_engine})
		connect(combo, &QComboBox::currentIndexChanged, this, &CollabSettingsDialog::refresh);
	refresh();
}
CollabSettingsDialog::Options CollabSettingsDialog::options() const
{
	return {m_engine->currentIndex(), m_role->currentIndex() == 0, m_transport->currentIndex() == 1,
			m_name->text().trimmed(), m_folder->text().trimmed(),  m_address->text().trimmed(),
			m_code->text().trimmed(), quint16(m_port->value())};
}
void CollabSettingsDialog::setSession(CollabSession *session)
{
	if (m_session != session) {
		if (m_session)
			disconnect(m_session, nullptr, this, nullptr);
		m_session = session;
		if (session) {
			connect(session, &CollabSession::joined, this, [this] {
				m_pending = false;
				refresh();
			});
			connect(session, &CollabSession::sessionClosed, this, [this] {
				m_pending = false;
				refresh();
			});
			connect(session, &CollabSession::failed, this, [this](const QString &error) {
				m_pending = false;
				refresh();
				showError(error);
			});
			connect(session, &CollabSession::peersChanged, this, &CollabSettingsDialog::refresh);
		}
	}
	refresh();
}
void CollabSettingsDialog::refresh()
{
	const bool active = m_session && m_session->isActive();
	if (!active && !m_pending && m_rtcPage) {
		m_rtcPage->hide();
		m_rtcPage->deleteLater();
		m_rtcPage = nullptr;
	}
	m_form->setVisible(!m_rtcPage);
	m_form->setEnabled(!active && !m_pending);
	m_tabs->setTabEnabled(1, m_engine->currentIndex() != 0);
	const bool host = m_role->currentIndex() == 0, rtc = m_transport->currentIndex() == 1;
	m_address->setEnabled(!host && !rtc);
	m_code->setEnabled(!host && !rtc);
	m_port->setEnabled(host && !rtc);
	m_start->setText(host ? tr("Start Hosting") : tr("Join"));
	m_start->setEnabled(!active && !m_pending);
	m_leave->setEnabled(active || m_pending);
	m_copy->setEnabled(active && m_session->isHost() && !rtc);
	if (active && m_session->isHost() && !rtc) {
		QStringList addresses;
		for (const auto &a : QNetworkInterface::allAddresses())
			if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal())
				addresses << a.toString();
		if (addresses.isEmpty())
			addresses << "127.0.0.1";
		m_status->setText(tr("Address: %1\nPort: %2\nCode: %3")
							  .arg(addresses.join(", "))
							  .arg(m_session->port())
							  .arg(m_session->code()));
	} else
		m_status->setText(active
							  ? (m_session->myId().isEmpty() ? tr("Awaiting host approval") : tr("Connected"))
						  : m_pending ? tr("Connecting…")
									  : tr("Ready"));
}
void CollabSettingsDialog::setPending(bool pending)
{
	m_pending = pending;
	refresh();
}
void CollabSettingsDialog::showError(const QString &message) { m_status->setText(message); }
void CollabSettingsDialog::selectTab(int index)
{
	m_tabs->setCurrentIndex(m_tabs->isTabEnabled(index) ? index : 0);
}
void CollabSettingsDialog::setPanel(int tab, QWidget *panel)
{
	auto *page = m_tabs->widget(tab);
	while (auto *item = page->layout()->takeAt(0)) {
		if (auto *widget = item->widget()) {
			widget->hide();
			widget->deleteLater();
		}
		delete item;
	}
	panel->setParent(page);
	panel->setWindowFlags(Qt::Widget);
	page->layout()->addWidget(panel);
	panel->show();
	refresh();
}
void CollabSettingsDialog::setConnectionPage(QWidget *page)
{
	if (m_rtcPage) {
		m_rtcPage->hide();
		m_rtcPage->deleteLater();
	}
	m_rtcPage = page;
	page->setParent(m_connection);
	page->setWindowFlags(Qt::Widget);
	static_cast<QVBoxLayout *>(m_connection->layout())->insertWidget(1, page);
	page->show();
	m_form->hide();
}
void CollabSettingsDialog::done(int result)
{
	emit closing();
	QDialog::done(result);
}
