#include "ai/AiChatPanel.h"
#include "ai/AgentWorkspaceData.h"
#include "ai/AiCli.h"
#include "ai/AiChangesView.h"
#include "core/Env.h"
#include "core/Settings.h"
#include "ui/ReadableBrowser.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolButton>
#include <QUuid>

namespace {
QString stateRoot()
{
	if (qEnvironmentVariableIsSet("RYTE_TEST_SCRIPT") && !qEnvironmentVariableIsEmpty("RYTE_TEST_DATA_DIR")) return qEnvironmentVariable("RYTE_TEST_DATA_DIR");
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}
QString digest(const QString &value) { return QString::fromLatin1(QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex()); }
}

AiChatPanel::~AiChatPanel()
{
	if (m_agentRunner) {
		disconnect(m_agentRunner, nullptr, this, nullptr);
		m_agentRunner->stop();
	}
	if (!m_selectedAgentId.isEmpty()) saveAgentSession();
}

void AiChatPanel::setupAgentSwitch()
{
	m_agentRunner = new AgentWork::Runner(this);
	connect(m_agentSwitch, &QComboBox::activated, this, [this] {
		const QString id = m_agentSwitch->currentData().toString();
		if (id == QLatin1String("__manage")) {
			{ QSignalBlocker block(m_agentSwitch); m_agentSwitch->setCurrentIndex(qMax(0, m_agentSwitch->findData(m_selectedAgentId))); }
			emit workspaceRequested(); return;
		}
		switchAgent(id);
	});
	connect(m_agentRunner, &AgentWork::Runner::delta, this, [this](const QString &text) { m_stream += text; scheduleRender(); });
	connect(m_agentRunner, &AgentWork::Runner::activity, this, [this](const QString &text) { m_status->setText(tr("Using %1…").arg(text)); });
	connect(m_agentRunner, &AgentWork::Runner::finished, this, [this](bool ok, bool, const QString &text, const QString &error) {
		if (!text.isEmpty()) m_messages.append({ QStringLiteral("assistant"), text });
		m_stream.clear();
		if (!ok) m_messages.append({ QStringLiteral("note"), error });
		setBusy(false); render(); saveAgentSession();
	});
	refreshAgentChoices();
}

void AiChatPanel::refreshAgentChoices()
{
	if (m_busy) return;
	const auto context = m_context ? m_context() : Context();
	const QString root = context.folders.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(context.folders.first()).absoluteFilePath());
	if (root != m_agentRoot && !m_selectedAgentId.isEmpty()) switchAgent(QString());
	m_agentRoot = root;
	m_availableAgents = {};
	QFile file(stateRoot() + QStringLiteral("/agent-workspaces/") + digest(root.isEmpty() ? QStringLiteral("unassigned") : root) + QStringLiteral(".json"));
	if (file.open(QIODevice::ReadOnly) && file.size() <= 24 * 1024 * 1024) {
		const auto data = QJsonDocument::fromJson(file.readAll()).object();
		if (data.value("version").toInt() == 1) for (const auto &value : data.value("agents").toArray()) {
			const auto agent = AgentWork::Agent::fromJson(value.toObject());
			if (!agent.id.isEmpty() && AgentWork::supported(agent.backend) && m_availableAgents.size() < 24) m_availableAgents.append(agent.toJson());
		}
	}
	if (m_availableAgents.isEmpty()) for (const QString &backend : { QStringLiteral("claude"), QStringLiteral("gemini"), QStringLiteral("codex") }) {
		AgentWork::Agent a; a.id = QStringLiteral("cli-") + backend; a.backend = backend; a.name = AiCli::find(backend)->name;
		m_availableAgents.append(a.toJson());
	}
	bool found = m_selectedAgentId.isEmpty();
	for (const auto &value : m_availableAgents) found |= value.toObject().value("id").toString() == m_selectedAgentId;
	if (!found) switchAgent(QString());
	QSignalBlocker block(m_agentSwitch);
	m_agentSwitch->clear();
	m_agentSwitch->addItem(tr("Default AI Chat"), QString());
	for (const auto &value : m_availableAgents) {
		const auto a = AgentWork::Agent::fromJson(value.toObject());
		m_agentSwitch->addItem(a.name, a.id);
		m_agentSwitch->setItemData(m_agentSwitch->count() - 1, a.role + QLatin1Char('\n') + a.task, Qt::ToolTipRole);
	}
	m_agentSwitch->insertSeparator(m_agentSwitch->count());
	m_agentSwitch->addItem(tr("Manage Agents…"), QStringLiteral("__manage"));
	m_agentSwitch->setCurrentIndex(qMax(0, m_agentSwitch->findData(m_selectedAgentId)));
}

QJsonObject AiChatPanel::selectedAgentProfile() const
{
	for (const auto &value : m_availableAgents) if (value.toObject().value("id").toString() == m_selectedAgentId) return value.toObject();
	return {};
}

QJsonObject AiChatPanel::chatSnapshot() const
{
	QJsonArray messages;
	for (const auto &message : m_messages) messages.append(Ai::messageToJson(message));
	return { { "chatId", m_chatId }, { "messages", messages }, { "draft", m_input->toPlainText() } };
}

void AiChatPanel::restoreChatSnapshot(const QJsonObject &snapshot)
{
	dropQuestion();
	m_messages.clear(); m_stream.clear(); m_connectedStudios.clear(); m_toolRounds = 0;
	m_chatId = snapshot.value("chatId").toString();
	if (m_chatId.isEmpty()) m_chatId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	for (const auto &value : snapshot.value("messages").toArray()) m_messages.append(Ai::messageFromJson(value.toObject()));
	m_input->setPlainText(snapshot.value("draft").toString());
	m_changes->setCurrentChat(m_chatId); m_terminals->setCurrentChat(m_chatId);
	m_stack->setCurrentWidget(m_view);
}

QString AiChatPanel::agentSessionPath() const
{
	return chatsDir() + QStringLiteral("/agents/") + digest(m_agentRoot + QLatin1Char('\n') + m_selectedAgentId) + QStringLiteral(".json");
}

void AiChatPanel::saveAgentSession()
{
	if (m_selectedAgentId.isEmpty()) return;
	QJsonObject snapshot = chatSnapshot();
	QJsonArray recent;
	qsizetype size = 0;
	const auto messages = snapshot.value("messages").toArray();
	for (qsizetype i = messages.size(); i > 0 && recent.size() < 80; --i) {
		const auto object = messages.at(i - 1).toObject();
		size += object.value("text").toString().size();
		if (size > 2000000) break;
		recent.prepend(object);
	}
	snapshot.insert("messages", recent);
	snapshot.insert("version", 1);
	const QString path = agentSessionPath();
	m_agentSessions[path] = snapshot;
	if (!Settings::boolValue("ai.chat.saveHistory")) return;
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile file(path);
	if (file.open(QIODevice::WriteOnly)) {
		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
		const QByteArray bytes = QJsonDocument(snapshot).toJson(QJsonDocument::Compact);
		if (file.write(bytes) == bytes.size()) file.commit();
	}
}

void AiChatPanel::switchAgent(const QString &id)
{
	if (m_busy || id == m_selectedAgentId) return;
	if (m_selectedAgentId.isEmpty()) { m_defaultSession = chatSnapshot(); save(); }
	else saveAgentSession();
	m_selectedAgentId = id;
	if (id.isEmpty()) restoreChatSnapshot(m_defaultSession);
	else {
		const QString path = agentSessionPath();
		QJsonObject snapshot = m_agentSessions.value(path);
		if (snapshot.isEmpty() && Settings::boolValue("ai.chat.saveHistory")) {
			QFile file(path);
			if (file.open(QIODevice::ReadOnly) && file.size() <= 24 * 1024 * 1024) {
				const auto data = QJsonDocument::fromJson(file.readAll()).object();
				if (data.value("version").toInt() == 1) snapshot = data;
			}
		}
		restoreChatSnapshot(snapshot);
	}
	const bool agent = !id.isEmpty();
	m_provider->setVisible(!agent); m_model->setVisible(!agent); m_listModels->setVisible(!agent);
	m_agentInfo->setVisible(agent);
	if (agent) {
		const auto a = AgentWork::Agent::fromJson(selectedAgentProfile());
		m_agentInfo->setText(AiCli::find(a.backend)->name + QStringLiteral(" · ") + (a.model.isEmpty() ? tr("CLI default model") : a.model)
			+ QStringLiteral(" · ") + (a.allowEdits ? tr("File edits enabled") : tr("Analyze and plan")));
		m_agentInfo->setToolTip(a.role + QLatin1Char('\n') + a.task);
	}
	{ QSignalBlocker block(m_agentSwitch); m_agentSwitch->setCurrentIndex(qMax(0, m_agentSwitch->findData(id))); }
	m_status->clear(); m_slash->hide(); render(); m_input->setFocus();
}

void AiChatPanel::sendToAgent(const QString &text)
{
	if (m_busy || !m_agentRunner || m_agentRunner->busy()) return;
	const auto context = m_context ? m_context() : Context();
	const QString root = context.folders.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(context.folders.first()).absoluteFilePath());
	if (root.isEmpty() || root != m_agentRoot) {
		note(tr("Choose an agent again after opening the project folder.")); return;
	}
	const auto a = AgentWork::Agent::fromJson(selectedAgentProfile());
	const auto *cli = AiCli::find(a.backend);
	const QString program = cli ? AiCli::executable(*cli) : QString();
	if (program.isEmpty() || !AgentWork::validModel(a.model)) {
		note(tr("Connect this agent and choose its model in AI Workspace first.")); return;
	}
	QList<AgentWork::Entry> history;
	for (const auto &message : m_messages) history.append({ a.id, message.role == QLatin1String("note") ? QStringLiteral("system") : message.role, message.text, {} });
	m_messages.append({ QStringLiteral("user"), text });
	m_input->clear(); m_slash->hide(); m_stack->setCurrentWidget(m_view); m_stream.clear();
	setBusy(true); render();
	m_agentRunner->start(program, AgentWork::arguments(a), AgentWork::prompt(a, {}, history, text), root, Env::environment());
}
