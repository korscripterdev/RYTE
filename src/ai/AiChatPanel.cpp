#include "ai/AiChatPanel.h"
#include "ai/AiPermissions.h"
#include "log/Log.h"
#include "ai/AgentWorkspaceData.h"
#include "remote/Remote.h"

#include "ai/AiActions.h"
#include "ai/AiChangesView.h"
#include "ai/AiSuggestModel.h"
#include "ai/McpClient.h"
#include "core/Secrets.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/FlowLayout.h"
#include "ui/ReadableBrowser.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSaveFile>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

static QString studioReference(const QString &kind);

namespace {

constexpr int kMaxToolRounds = 25;
constexpr qint64 kMaxReadBytes = 400 * 1024;

QJsonObject schema(const QJsonObject &properties, const QStringList &required)
{
	return QJsonObject { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), properties },
		{ QStringLiteral("required"), QJsonArray::fromStringList(required) } };
}

QJsonObject prop(const char *type, const QString &description)
{
	return QJsonObject { { QStringLiteral("type"), QString::fromLatin1(type) }, { QStringLiteral("description"), description } };
}

QString dataDir()
{
	if (qEnvironmentVariableIsSet("RYTE_TEST_SCRIPT") && !qEnvironmentVariableIsEmpty("RYTE_TEST_DATA_DIR")) return qEnvironmentVariable("RYTE_TEST_DATA_DIR");
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

} // namespace

AiChatPanel::AiChatPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);

	// Shown instead of everything when AI is turned off.
	m_off = new QWidget(this);
	auto *offLayout = new QVBoxLayout(m_off);
	auto *offText = new QLabel(tr("AI features are turned off."), m_off);
	offText->setObjectName(QStringLiteral("Muted"));
	auto *offButton = new QPushButton(tr("Open AI Settings"), m_off);
	offLayout->addWidget(offText);
	offLayout->addWidget(offButton);
	offLayout->addStretch();
	connect(offButton, &QPushButton::clicked, this, [this] { emit openSettingsRequested(QStringLiteral("ai.")); });
	outer->addWidget(m_off);

	m_main = new QWidget(this);
	auto *layout = new QVBoxLayout(m_main);
	layout->setContentsMargins(8, 6, 8, 8);
	layout->setSpacing(6);
	outer->addWidget(m_main, 1);

	auto *header = new QHBoxLayout;
	auto *title = new QLabel(tr("AI CHAT"), m_main);
	title->setObjectName(QStringLiteral("PanelTitle"));
	m_title = title;
	const auto button = [this](const char *icon, const QString &tip) {
		auto *b = new QToolButton(m_main);
		b->setIcon(RYTE_THEME.icon(QString::fromLatin1(icon)));
		b->setToolTip(tip);
		return b;
	};
	auto *newButton = button("plus", tr("New Chat"));
	m_newChatButton = newButton;
	auto *workspaceButton = button("project", tr("Open AI Workspace"));
	connect(workspaceButton, &QToolButton::clicked, this, &AiChatPanel::workspaceRequested);
	auto *historyButton = button("clock", tr("Chat History"));
	auto *changesButton = button("split", tr("What the AI Changed"));
	auto *terminalsButton = button("terminal", tr("AI Terminals"));
	auto *moreButton = button("more", tr("Export, permissions and settings"));
	header->addWidget(title, 1);
	header->addWidget(workspaceButton);
	header->addWidget(newButton);
	header->addWidget(historyButton);
	header->addWidget(changesButton);
	header->addWidget(terminalsButton);
	header->addWidget(moreButton);
	layout->addLayout(header);

	m_agentSwitch = new QComboBox(m_main);
	m_agentSwitch->setObjectName(QStringLiteral("ChatAgentSwitch"));
	m_agentSwitch->setAccessibleName(tr("Switch Agent"));
	m_agentSwitch->setToolTip(tr("Switch Agent"));
	m_agentSwitch->installEventFilter(this);
	layout->addWidget(m_agentSwitch);
	m_agentInfo = new QLabel(m_main);
	m_agentInfo->setWordWrap(true);
	m_agentInfo->setObjectName(QStringLiteral("Muted"));
	m_agentInfo->hide();
	layout->addWidget(m_agentInfo);

	auto *pick = new QHBoxLayout;
	m_provider = new QComboBox(m_main);
	m_model = new QComboBox(m_main);
	m_model->setEditable(true);
	m_model->lineEdit()->setPlaceholderText(tr("Model (type or list)"));
	m_model->setInsertPolicy(QComboBox::NoInsert);
	auto *listModels = button("refresh", tr("List the provider's models"));
	m_listModels = listModels;
	pick->addWidget(m_provider, 2);
	pick->addWidget(m_model, 3);
	pick->addWidget(listModels);
	layout->addLayout(pick);

	m_stack = new QStackedWidget(m_main);
	m_view = new ReadableBrowser(m_stack);
	m_view->setMaxContentWidth(2000);
	m_view->document()->setDocumentMargin(4);
	m_view->setOpenExternalLinks(true);
	m_history = new QListWidget(m_stack);
	m_history->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
	m_changes = new AiChangesView(m_stack);
	m_terminals = new AiTerminalsView(m_stack);
	m_stack->addWidget(m_view);
	m_stack->addWidget(m_history);
	m_stack->addWidget(m_changes);
	m_stack->addWidget(m_terminals);
	m_historyFilter = new QLineEdit(m_main);
	m_historyFilter->setPlaceholderText(tr("Search chats"));
	m_historyFilter->setClearButtonEnabled(true);
	m_historyFilter->hide();
	connect(m_historyFilter, &QLineEdit::textChanged, this, &AiChatPanel::showHistory);
	connect(m_stack, &QStackedWidget::currentChanged, this, [this] { m_historyFilter->setVisible(m_stack->currentWidget() == m_history); });
	layout->addWidget(m_historyFilter);
	layout->addWidget(m_stack, 1);

	m_slash = new QListWidget(m_main);
	m_slash->setMaximumHeight(170);
	m_slash->hide();
	layout->addWidget(m_slash);

	m_choices = new QWidget(m_main);
	m_choices->setObjectName(QStringLiteral("AiChoices"));
	m_choices->hide();
	layout->addWidget(m_choices);

	m_input = new QPlainTextEdit(m_main);
	m_input->setObjectName(QStringLiteral("Input"));
	m_input->setPlaceholderText(tr("Ask anything · / for commands and skills · Enter sends, Shift+Enter new line"));
	m_input->setFixedHeight(m_input->fontMetrics().lineSpacing() * 4 + 14);
	m_input->installEventFilter(this);
	layout->addWidget(m_input);

	auto *footer = new QHBoxLayout;
	m_includeFile = button("file", tr("Tell the AI about the open file and selection"));
	m_includeFile->setCheckable(true);
	m_status = new QLabel(m_main);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_send = new QPushButton(tr("Send"), m_main);
	m_send->setObjectName(QStringLiteral("Primary"));
	footer->addWidget(m_includeFile);
	footer->addWidget(m_status, 1);
	footer->addWidget(m_send);
	layout->addLayout(footer);

	m_renderTimer.setSingleShot(true);
	m_renderTimer.setInterval(60);
	connect(&m_renderTimer, &QTimer::timeout, this, &AiChatPanel::render);

	connect(newButton, &QToolButton::clicked, this, &AiChatPanel::newChat);
	connect(historyButton, &QToolButton::clicked, this, [this] {
		if (m_stack->currentWidget() == m_history) {
			m_stack->setCurrentWidget(m_view);
		} else {
			showHistory();
		}
	});
	connect(changesButton, &QToolButton::clicked, this, [this] {
		if (m_stack->currentWidget() == m_changes) {
			m_stack->setCurrentWidget(m_view);
		} else {
			showChanges();
		}
	});
	connect(terminalsButton, &QToolButton::clicked, this, [this] {
		if (m_stack->currentWidget() == m_terminals) {
			m_stack->setCurrentWidget(m_view);
		} else {
			showTerminals();
		}
	});
	// Export, what the AI may do without asking, and settings share one menu: the side bar is narrow.
	auto *moreMenu = new QMenu(moreButton);
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("save")), tr("Export as Markdown…"), this, [this] { exportChat(false); });
	moreMenu->addAction(tr("Export as JSON…"), this, [this] { exportChat(true); });
	moreMenu->addSeparator();
	QMenu *permissions = moreMenu->addMenu(RYTE_THEME.icon(QStringLiteral("shield")), tr("Permissions"));
	buildPermissionsMenu(permissions);
	moreMenu->addSeparator();
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("sparkle")), tr("Inline Suggestion Model…"), this, [this] { AiSuggestModel::choose(this); });
	moreMenu->addAction(RYTE_THEME.icon(QStringLiteral("settings")), tr("AI Settings"), this, [this] { emit openSettingsRequested(QStringLiteral("ai.")); });
	moreButton->setMenu(moreMenu);
	moreButton->setPopupMode(QToolButton::InstantPopup);
	AiActionLog::instance().setDirectory(chatsDir());
	connect(m_changes, &AiChangesView::diffRequested, this, &AiChatPanel::diffRequested);
	connect(m_changes, &AiChangesView::openFileRequested, this, &AiChatPanel::openFileRequested);
	connect(m_changes, &AiChangesView::openChatRequested, this, &AiChatPanel::openChatById);
	connect(m_changes, &AiChangesView::showOutputRequested, this, [this](const QString &id) { showTerminals(id); });
	connect(m_changes, &AiChangesView::message, this, &AiChatPanel::message);
	connect(listModels, &QToolButton::clicked, this, &AiChatPanel::fetchModels);
	connect(m_provider, &QComboBox::activated, this, &AiChatPanel::providerChanged);
	connect(m_model->lineEdit(), &QLineEdit::editingFinished, this, [this] {
		Ai::Provider p = Ai::provider(m_provider->currentData().toString());
		if (rescueApiKey(m_model->currentText().trimmed())) {
			return;
		}
		if (p.model != m_model->currentText().trimmed()) {
			p.model = m_model->currentText().trimmed();
			Ai::saveProvider(p);
		}
	});
	connect(m_model, &QComboBox::activated, this, [this] { m_model->lineEdit()->editingFinished(); });
	connect(m_includeFile, &QToolButton::toggled, this, [](bool on) { Settings::setValue(QStringLiteral("ai.chat.includeActiveFile"), on); });
	connect(m_send, &QPushButton::clicked, this, [this] {
		if (m_pendingAnswer && m_input->toPlainText().trimmed().isEmpty()) {
			answerQuestion(QString()); // Stop while a question waits: the AI hears there was no answer
			return;
		}
		if (m_agentRunner && m_agentRunner->busy()) { m_agentRunner->stop(); return; }
		if (m_client.busy()) {
			m_client.abort();
			m_messages.append({ QStringLiteral("assistant"), m_stream + QStringLiteral("\n\n*") + tr("Stopped") + QLatin1Char('*') });
			m_stream.clear();
			setBusy(false);
			render();
			save();
		} else {
			send();
		}
	});
	connect(m_input, &QPlainTextEdit::textChanged, this, &AiChatPanel::updateSlashPopup);
	connect(m_slash, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		m_input->setPlainText(QLatin1Char('/') + item->data(Qt::UserRole).toString() + QLatin1Char(' '));
		m_input->moveCursor(QTextCursor::End);
		m_input->setFocus();
	});
	connect(m_history, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) { openChat(item->data(Qt::UserRole).toString()); });
	connect(&m_client, &Ai::Client::textDelta, this, [this](const QString &t) {
		m_stream += t;
		scheduleRender();
	});
	connect(&m_client, &Ai::Client::finished, this, &AiChatPanel::onFinished);
	connect(&m_client, &Ai::Client::failed, this, [this](const QString &error) {
		if (!m_stream.isEmpty()) {
			m_messages.append({ QStringLiteral("assistant"), m_stream });
			m_stream.clear();
		}
		note(QStringLiteral("⚠ ") + error);
		setBusy(false);
		if (error.contains(QLatin1String("API key"))) {
			emit setApiKeyRequested(m_provider->currentData().toString());
			return;
		}
		// The provider refused the model: offer the one it names, else point at the list.
		const bool refused = error.contains(QLatin1String("(HTTP 400)")) || error.contains(QLatin1String("(HTTP 404)"));
		if (!refused || !error.contains(QLatin1String("model"), Qt::CaseInsensitive)) {
			return;
		}
		Ai::Provider p = Ai::provider(m_provider->currentData().toString());
		const QString suggested = Ai::suggestedModel(error);
		if (!suggested.isEmpty() && suggested != p.model
			&& QMessageBox::question(this, tr("Model Not Available"), tr("%1 suggests the model %2 instead of %3. Use %2?").arg(p.name, suggested, p.model),
				   QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes) {
			p.model = suggested;
			Ai::saveProvider(p);
			m_model->setEditText(suggested);
			note(tr("Now using %1. Send your message again.").arg(suggested));
			return;
		}
		note(tr("Check the model ID: press the list button next to the model box to see the models %1 offers.").arg(p.name));
	});
	connect(&McpManager::instance(), &McpManager::changed, this, [this] {
		int ready = 0;
		for (McpServer *s : McpManager::instance().servers()) {
			ready += s->ready();
		}
		if (!m_selectedAgentId.isEmpty()) return;
		m_status->setText(McpManager::instance().servers().isEmpty() ? QString() : tr("MCP: %1/%2 ready").arg(ready).arg(McpManager::instance().servers().size()));
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("ai.permissions."))) {
			confirmAllowAll(key);
		}
		if (key.startsWith(QLatin1String("ai."))) {
			applySettings();
		}
	});
	setupAgentSwitch();
	applySettings();
	newChat();
}

void AiChatPanel::applySettings()
{
	const bool on = Settings::boolValue("ai.enabled");
	if (!on && m_agentRunner) m_agentRunner->stop();
	m_off->setVisible(!on);
	m_main->setVisible(on);
	m_includeFile->blockSignals(true);
	m_includeFile->setChecked(Settings::boolValue("ai.chat.includeActiveFile"));
	m_includeFile->blockSignals(false);
	refreshProviders();
}

void AiChatPanel::refreshProviders()
{
	const QString current = Settings::stringValue("ai.chat.provider");
	m_provider->blockSignals(true);
	m_provider->clear();
	for (const Ai::Provider &p : Ai::providers()) {
		m_provider->addItem(p.name, p.id);
	}
	m_provider->setCurrentIndex(qMax(0, m_provider->findData(current)));
	m_provider->blockSignals(false);
	const Ai::Provider p = Ai::provider(m_provider->currentData().toString());
	if (m_model->currentText() != p.model) {
		m_model->setEditText(p.model);
	}
}

void AiChatPanel::providerChanged()
{
	Settings::setValue(QStringLiteral("ai.chat.provider"), m_provider->currentData().toString());
	m_model->clear();
	m_model->setEditText(Ai::provider(m_provider->currentData().toString()).model);
}

void AiChatPanel::fetchModels()
{
	// A key in the model box: move it to the keychain first, then the list can be fetched with it.
	const QString typed = m_model->currentText().trimmed();
	if (Ai::looksLikeApiKey(typed)) {
		rescueApiKey(typed);
	}
	const Ai::Provider p = Ai::provider(m_provider->currentData().toString());
	// Without a key the provider only answers with an authentication error; say what is missing.
	if (p.needsKey && Ai::apiKey(p).isEmpty()) {
		m_status->setText(tr("No API key for %1").arg(p.name));
		note(QStringLiteral("⚠ ") + QCoreApplication::translate("Ai", "No API key for %1. Use AI: Set API Key… or set %2.").arg(p.name, p.keyEnv));
		emit setApiKeyRequested(p.id);
		return;
	}
	m_status->setText(tr("Asking %1 for its models…").arg(p.name));
	m_client.listModels(p, [this, id = p.id](const QStringList &models, const QString &error) {
		if (!m_selectedAgentId.isEmpty() || m_provider->currentData().toString() != id) {
			return;
		}
		if (!error.isEmpty()) {
			// The status line is short: the whole answer goes into the chat, where it can be read.
			m_status->setText(tr("Could not list models: %1").arg(error.left(120)));
			m_status->setToolTip(error);
			note(QStringLiteral("⚠ ") + tr("Could not list models: %1").arg(error));
			return;
		}
		const QString typed = m_model->currentText();
		m_model->clear();
		m_model->addItems(models);
		m_model->setEditText(typed);
		m_status->setText(tr("%n model(s)", nullptr, int(models.size())));
		m_status->setToolTip(QString());
		m_model->showPopup();
	});
}

void AiChatPanel::focusInput()
{
	refreshAgentChoices();
	m_stack->setCurrentWidget(m_view);
	m_input->setFocus();
}

void AiChatPanel::newChat()
{
	m_screenAllowed = false; // a new chat asks again before driving a RYTE copy
	m_windowAllowed = false;
	if (m_agentRunner && m_agentRunner->busy()) return;
	dropQuestion();
	if (m_client.busy()) {
		m_client.abort();
		setBusy(false);
	}
	m_messages.clear();
	m_stream.clear();
	m_chatId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	m_changes->setCurrentChat(m_chatId);
	m_terminals->setCurrentChat(m_chatId);
	m_stack->setCurrentWidget(m_view);
	render();
}

void AiChatPanel::ask(const QString &text)
{
	m_input->setPlainText(text);
	send();
}

QString AiChatPanel::chatsDir() const
{
	return dataDir() + QStringLiteral("/ai/chats");
}

void AiChatPanel::reloadSkills()
{
	const Context c = m_context ? m_context() : Context();
	m_skills = AiSkills::loadSkills(AiSkills::skillFolders(dataDir(), QDir::homePath(), c.folders, Settings::listValue("ai.skills.folders")));
	m_commands = AiSkills::loadCommands(AiSkills::commandFolders(dataDir(), QDir::homePath(), c.folders));
}

QList<AiChatPanel::SlashItem> AiChatPanel::slashItems() const
{
	QList<SlashItem> items {
		{ QStringLiteral("new"), tr("Start a new chat") },
		{ QStringLiteral("history"), tr("Earlier chats") },
		{ QStringLiteral("model"), tr("Use a model: /model <name>") },
		{ QStringLiteral("provider"), tr("Use a provider: /provider <id>") },
		{ QStringLiteral("system"), tr("Edit the system prompt") },
		{ QStringLiteral("skills"), tr("List the skills") },
		{ QStringLiteral("mcp"), tr("MCP servers and their tools") },
		{ QStringLiteral("key"), tr("Set the API key of this provider") },
		{ QStringLiteral("export"), tr("Save this chat as Markdown") },
		{ QStringLiteral("help"), tr("What the chat can do") },
	};
	for (const AiSkills::Command &c : m_commands) {
		items.append({ c.name, c.description });
	}
	for (const AiSkills::Skill &s : m_skills) {
		items.append({ s.name, tr("Skill: %1").arg(s.description) });
	}
	return items;
}

void AiChatPanel::updateSlashPopup()
{
	const QString text = m_input->toPlainText();
	if (!text.startsWith(QLatin1Char('/')) || text.contains(QLatin1Char(' ')) || text.contains(QLatin1Char('\n'))) {
		m_slash->hide();
		return;
	}
	if (text == QLatin1String("/")) {
		reloadSkills();
	}
	const QString typed = text.mid(1);
	m_slash->clear();
	for (const SlashItem &item : slashItems()) {
		if (item.name.startsWith(typed, Qt::CaseInsensitive)) {
			auto *row = new QListWidgetItem(QStringLiteral("/%1   %2").arg(item.name, item.description.left(90)), m_slash);
			row->setData(Qt::UserRole, item.name);
		}
	}
	m_slash->setVisible(m_slash->count() > 0);
	m_slash->setCurrentRow(0);
}

bool AiChatPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_agentSwitch && !m_busy && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::KeyPress)) refreshAgentChoices();
	if (watched == m_input && event->type() == QEvent::KeyPress) {
		auto *k = static_cast<QKeyEvent *>(event);
		if (m_slash->isVisible() && (k->key() == Qt::Key_Up || k->key() == Qt::Key_Down)) {
			const int n = m_slash->count();
			m_slash->setCurrentRow((m_slash->currentRow() + (k->key() == Qt::Key_Up ? n - 1 : 1)) % n);
			return true;
		}
		if (m_slash->isVisible() && (k->key() == Qt::Key_Tab || ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && m_slash->currentItem()
										&& m_slash->currentItem()->data(Qt::UserRole).toString() != m_input->toPlainText().mid(1)))) {
			emit m_slash->itemClicked(m_slash->currentItem());
			return true;
		}
		if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && !(k->modifiers() & Qt::ShiftModifier)) {
			send();
			return true;
		}
		if (k->key() == Qt::Key_Escape && (m_client.busy() || (m_agentRunner && m_agentRunner->busy()))) {
			m_send->click();
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void AiChatPanel::send()
{
	const QString text = m_input->toPlainText().trimmed();
	if (text.isEmpty() || m_client.busy()) {
		return;
	}
	if (m_pendingAnswer) {
		m_input->clear();
		answerQuestion(text);
		return;
	}
	if (!Settings::boolValue("ai.enabled")) {
		emit message(tr("AI features are turned off in Settings › AI."), true);
		return;
	}
	if (!m_selectedAgentId.isEmpty()) { sendToAgent(text); return; }
	m_input->clear();
	m_slash->hide();
	m_stack->setCurrentWidget(m_view);
	if (text.startsWith(QLatin1Char('/')) && runSlash(text)) {
		return;
	}
	m_messages.append({ QStringLiteral("user"), text });
	m_toolRounds = 0;
	startRequest();
}

bool AiChatPanel::runSlash(const QString &text)
{
	const QString name = text.mid(1).section(QLatin1Char(' '), 0, 0);
	const QString args = text.mid(1).section(QLatin1Char(' '), 1).trimmed();
	if (name == QLatin1String("new") || name == QLatin1String("clear")) {
		newChat();
	} else if (name == QLatin1String("history")) {
		showHistory();
	} else if (name == QLatin1String("model")) {
		if (args.isEmpty()) {
			fetchModels();
		} else {
			m_model->setEditText(args);
			emit m_model->lineEdit()->editingFinished();
			note(tr("Model: %1").arg(args));
		}
	} else if (name == QLatin1String("provider")) {
		const int i = m_provider->findData(args);
		if (i < 0) {
			QStringList ids;
			for (const Ai::Provider &p : Ai::providers()) {
				ids << p.id;
			}
			note(tr("Providers: %1").arg(ids.join(QStringLiteral(", "))));
		} else {
			m_provider->setCurrentIndex(i);
			providerChanged();
			note(tr("Provider: %1").arg(m_provider->currentText()));
		}
	} else if (name == QLatin1String("system")) {
		emit openSettingsRequested(QStringLiteral("ai.chat.systemPrompt"));
	} else if (name == QLatin1String("key")) {
		emit setApiKeyRequested(m_provider->currentData().toString());
	} else if (name == QLatin1String("skills")) {
		reloadSkills();
		QStringList lines;
		for (const AiSkills::Skill &s : m_skills) {
			lines << QStringLiteral("- **%1**: %2  \n  `%3`").arg(s.name, s.description, QDir::toNativeSeparators(s.folder));
		}
		note(lines.isEmpty() ? tr("No skills yet. Put a folder with a SKILL.md in %1 or ~/.claude/skills.").arg(QDir::toNativeSeparators(dataDir() + QStringLiteral("/skills")))
							 : lines.join(QLatin1Char('\n')));
	} else if (name == QLatin1String("mcp")) {
		QStringList lines;
		for (McpServer *s : McpManager::instance().servers()) {
			QStringList tools;
			for (const Ai::Tool &t : s->tools()) {
				tools << t.name;
			}
			lines << QStringLiteral("- **%1**: %2").arg(s->name(), s->ready() ? tools.join(QStringLiteral(", ")) : tr("not running (%1)").arg(s->error()));
		}
		note(lines.isEmpty() ? tr("No MCP servers. Add them in Settings › AI › MCP Servers.") : lines.join(QLatin1Char('\n')));
	} else if (name == QLatin1String("export")) {
		exportChat(args == QLatin1String("json"));
	} else if (name == QLatin1String("help")) {
		note(tr("Type a question and press Enter. The AI can read files in the open folder, search them, load skills and use MCP tools; "
				"what it may write, edit, delete or run without asking is set under Permissions in the ⋯ menu. / lists commands: your own go in .claude/commands or %1, skills in "
				".claude/skills or %2 (the same layout as Claude Code). Esc stops an answer.")
				 .arg(QDir::toNativeSeparators(dataDir() + QStringLiteral("/commands")), QDir::toNativeSeparators(dataDir() + QStringLiteral("/skills"))));
	} else {
		reloadSkills();
		for (const AiSkills::Command &c : m_commands) {
			if (c.name == name) {
				m_messages.append({ QStringLiteral("user"), AiSkills::expandArguments(c.body, args) });
				m_toolRounds = 0;
				startRequest();
				return true;
			}
		}
		for (const AiSkills::Skill &s : m_skills) {
			if (s.name == name) {
				m_messages.append({ QStringLiteral("user"), QStringLiteral("Use the skill \"%1\" (its files are in %2).\n\n<skill>\n%3\n</skill>\n\n%4")
																.arg(s.name, s.folder, s.body, args.isEmpty() ? QStringLiteral("Apply it to the current work.") : args) });
				m_toolRounds = 0;
				startRequest();
				return true;
			}
		}
		return false; // not a command: send it as text
	}
	return true;
}

QString AiChatPanel::systemPrompt() const
{
	QString s = Settings::stringValue("ai.chat.systemPrompt");
	const Context c = m_context ? m_context() : Context();
	s += QStringLiteral("\n\nToday is %1. The user's operating system is %2.").arg(QDate::currentDate().toString(Qt::ISODate), QSysInfo::prettyProductName());
	if (!c.folders.isEmpty()) {
		s += QStringLiteral("\nOpen folder(s): %1. Relative paths in tools are relative to the first.").arg(c.folders.join(QStringLiteral(", ")));
	}
	if (Settings::boolValue("ai.chat.includeActiveFile") && !c.file.isEmpty()) {
		s += QStringLiteral("\nThe file open in the editor: %1 (%2).").arg(c.file, c.language);
		if (!c.selection.isEmpty()) {
			s += QStringLiteral("\nSelected in it:\n```\n%1\n```").arg(c.selection.left(20000));
		}
	}
	if (c.studio == QLatin1String("dev")) {
		s += QStringLiteral("\n\nThe user is in RYTE's Dev Studio (UI Designer: a screen of positioned elements: text, button, box, input, image).");
		if (c.applyUi) {
			s += QStringLiteral(" To change the screen, call ui_apply with a change set; the user sees the list of changes before it is applied, and can undo it."
								" Element properties: kind, name, x, y, width, height, text, color, background, gradientTo, gradientAngle (CSS degrees),"
								" borderColor, borderWidth, radius, fontSize, fontWeight, fontFamily, opacity, rotation, align (left/center/right), shadowBlur,"
								" shadowColor, shadowY, anchorX (left/right/center/stretch), anchorY (top/bottom/center/stretch: what the element keeps when"
								" the screen size changes). Colours are #RRGGBB or #AARRGGBB.");
		} else {
			s += QStringLiteral(" No UI design is open, so you cannot change one; suggest opening or creating one.");
		}
	} else if (c.studio == QLatin1String("designer") && !c.studioApply) {
		s += QStringLiteral("\n\nThe user is in RYTE's Designer Studio. No editor you can change is open: suggest opening one, or create one with studio_create.");
	}
	if (c.studioApply && Settings::boolValue("ai.chat.tools")) {
		s += QStringLiteral("\n\nThe open Studio editor is \"%1\" (kind %2). Read it with studio_state and change it with studio_apply: one operation or an array"
							" of them, as the reference below describes. The user sees the operations before they are applied, and one apply is one undo step"
							" (all or nothing). Work in small, checked steps: read the state, apply, read again. For pixel art, plan the palette and draw with setPixels"
							" (rows of the picture) or fillRect; never claim a change you did not apply.\n\n%3")
				 .arg(c.studioTitle, c.studioKind, studioReference(c.studioKind));
		if (AiPermissions::studioMode() == AiPermissions::StudioMode::ReadOnly) {
			s += QStringLiteral("\n\nThe user set Studio editors to read only: you can read with studio_state but not change anything; describe changes instead.");
		}
	}
	if (c.studioCreate && Settings::boolValue("ai.chat.tools")) {
		s += QStringLiteral("\n\nstudio_create makes a new document (.docx), sheet (.xlsx), slides (.pptx), drawing (.dxf), model3d (.ryscene3d), video (.ryvideo),"
							" scene (.ryscene) or a new picture (kind image, width and height) and opens it, so studio_state and studio_apply work on it next.");
	}
	if (!c.studioContext.isEmpty()) {
		s += QStringLiteral("\nWhat is open in the Studio:\n```json\n%1\n```").arg(c.studioContext.left(30000));
	}
	if (!m_skills.isEmpty() && Settings::boolValue("ai.chat.tools")) {
		s += QStringLiteral("\n\nSkills you can load with the load_skill tool when a task matches:");
		for (const AiSkills::Skill &sk : m_skills) {
			s += QStringLiteral("\n- %1: %2").arg(sk.name, sk.description);
		}
	}
	return s;
}

// The Studio API reference (docs/EXTENSION-STUDIO-API.md, built into RYTE): the general calls and
// the section of one kind, so the model knows that editor's state and operations.
static QString studioReference(const QString &kind)
{
	QFile f(QStringLiteral(":/docs/EXTENSION-STUDIO-API.md"));
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	const QString doc = QString::fromUtf8(f.readAll());
	const qsizetype start = doc.indexOf(QStringLiteral("### `%1`").arg(kind));
	if (start < 0) {
		return QString();
	}
	qsizetype end = doc.indexOf(QStringLiteral("\n### "), start + 4);
	const qsizetype nextSection = doc.indexOf(QStringLiteral("\n## "), start + 4);
	if (end < 0 || (nextSection >= 0 && nextSection < end)) {
		end = nextSection;
	}
	return doc.mid(start, end < 0 ? -1 : end - start).trimmed();
}

QList<Ai::Tool> AiChatPanel::tools() const
{
	if (!Settings::boolValue("ai.chat.tools")) {
		return {};
	}
	QList<Ai::Tool> t {
		{ QStringLiteral("read_file"), QStringLiteral("Read a text file. Returns numbered lines."),
			schema({ { QStringLiteral("path"), prop("string", QStringLiteral("File path, relative to the open folder or absolute")) },
					   { QStringLiteral("start_line"), prop("integer", QStringLiteral("First line, 1-based (optional)")) },
					   { QStringLiteral("end_line"), prop("integer", QStringLiteral("Last line (optional)")) } },
				{ QStringLiteral("path") }) },
		{ QStringLiteral("list_files"), QStringLiteral("List a folder's files and subfolders."),
			schema({ { QStringLiteral("path"), prop("string", QStringLiteral("Folder, relative to the open folder; empty for the folder itself")) } }, {}) },
		{ QStringLiteral("search_files"), QStringLiteral("Search the text of files in the open folder with a regular expression."),
			schema({ { QStringLiteral("pattern"), prop("string", QStringLiteral("Regular expression")) },
					   { QStringLiteral("path"), prop("string", QStringLiteral("Folder to search (optional)")) } },
				{ QStringLiteral("pattern") }) },
		{ QStringLiteral("edit_file"),
			QStringLiteral("Replace one exact piece of text in a file with new text. old_text must appear exactly once in the file; include enough "
						   "surrounding lines to make it unique. Prefer this to write_file for changes to existing files."),
			schema({ { QStringLiteral("path"), prop("string", QStringLiteral("File path")) },
					   { QStringLiteral("old_text"), prop("string", QStringLiteral("The exact text to replace (once in the file)")) },
					   { QStringLiteral("new_text"), prop("string", QStringLiteral("The replacement")) } },
				{ QStringLiteral("path"), QStringLiteral("old_text"), QStringLiteral("new_text") }) },
		{ QStringLiteral("delete_file"), QStringLiteral("Delete a file. The user may be asked first."),
			schema({ { QStringLiteral("path"), prop("string", QStringLiteral("File path")) } }, { QStringLiteral("path") }) },
		{ QStringLiteral("write_file"), QStringLiteral("Create or overwrite a file with the given content. The user may be asked first."),
			schema({ { QStringLiteral("path"), prop("string", QStringLiteral("File path")) }, { QStringLiteral("content"), prop("string", QStringLiteral("The whole new content")) } },
				{ QStringLiteral("path"), QStringLiteral("content") }) },
		{ QStringLiteral("run_command"), QStringLiteral("Run a shell command in the open folder and return its output. The user may be asked first."),
			schema({ { QStringLiteral("command"), prop("string", QStringLiteral("The command line")) } }, { QStringLiteral("command") }) },
	};
	if (!m_skills.isEmpty()) {
		t.append({ QStringLiteral("load_skill"), QStringLiteral("Load a skill's instructions (SKILL.md) and the list of its files."),
			schema({ { QStringLiteral("name"), prop("string", QStringLiteral("The skill's name")) } }, { QStringLiteral("name") }) });
	}
	const bool studioReadOnly = !AiPermissions::studioToolAllowed(AiPermissions::studioMode(), QStringLiteral("studio_apply"));
	if (m_context && m_context().applyUi && !studioReadOnly) {
		t.append({ QStringLiteral("ui_apply"),
			QStringLiteral("Change the open UI design in Dev Studio. The user approves the listed changes; they can be undone in one step."),
			schema({ { QStringLiteral("add"), QJsonObject { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("description"), QStringLiteral("New elements (objects with kind and properties)") },
												 { QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("object") } } } } },
					   { QStringLiteral("update"), QJsonObject { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("description"), QStringLiteral("Changes: objects with the element's id (or name) and the properties to set") },
													{ QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("object") } } } } },
					   { QStringLiteral("remove"), QJsonObject { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("description"), QStringLiteral("Ids or names of elements to delete") },
													{ QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("string") } } } } },
					   { QStringLiteral("screen"), QJsonObject { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("description"), QStringLiteral("width, height, background of the screen") } } } },
				{}) });
	}
	if (m_context) {
		const Context c = m_context();
		const QJsonObject anyObject { { QStringLiteral("type"), QStringLiteral("object") } };
		if (c.studioApply) {
			t.append({ QStringLiteral("studio_state"), QStringLiteral("Read the open Studio editor's content as JSON. `query` narrows it (see the reference for this kind)."),
				schema({ { QStringLiteral("query"), QJsonObject { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("description"), QStringLiteral("Optional query") } } } }, {}) });
			if (!studioReadOnly) {
				t.append({ QStringLiteral("studio_apply"),
					QStringLiteral("Change the open Studio editor with operations ({\"op\": …}). The user approves them; one apply is one undo step."),
					schema({ { QStringLiteral("operations"), QJsonObject { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("description"), QStringLiteral("Operations, each an object with op and its fields") },
														 { QStringLiteral("items"), anyObject } } } },
						{ QStringLiteral("operations") }) });
			}
		}
		if (c.studioCreate && !studioReadOnly) {
			t.append({ QStringLiteral("studio_create"), QStringLiteral("Create and open a new Studio file, or a new picture (kind image)."),
				schema({ { QStringLiteral("kind"), prop("string", QStringLiteral("document, sheet, slides, drawing, model3d, video, scene or image")) },
						   { QStringLiteral("path"), prop("string", QStringLiteral("New file path, relative to the open folder (not for image)")) },
						   { QStringLiteral("width"), prop("integer", QStringLiteral("image only: width in pixels")) },
						   { QStringLiteral("height"), prop("integer", QStringLiteral("image only: height in pixels")) } },
					{ QStringLiteral("kind") }) });
		}
	}
	t.append(ryteTools());
	t.append({ QStringLiteral("ask_user"),
		QStringLiteral("Ask the user a question with answers to pick (2 to 6 short options); they may also type their own. Use it when a choice is the user's to make; the answer comes back as the result."),
		schema({ { QStringLiteral("question"), prop("string", QStringLiteral("The question, one or two sentences")) },
				   { QStringLiteral("options"), QJsonObject { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("description"), QStringLiteral("The answers to offer, most likely first") },
													{ QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("string") } } } } } },
			{ QStringLiteral("question"), QStringLiteral("options") }) });
	bool sshHosts = false;
	for (const Remote::Host &h : Remote::loadHosts()) {
		sshHosts = sshHosts || h.isSsh();
	}
	if (sshHosts) {
		t.append({ QStringLiteral("ssh_run"),
			QStringLiteral("Run a shell command on one of the user's saved SSH hosts and return its output. The user may be asked first; it uses the login of the user's SSH session (keys, agent)."),
			schema({ { QStringLiteral("host"), prop("string", QStringLiteral("The host's name as saved in RYTE")) }, { QStringLiteral("command"), prop("string", QStringLiteral("The command line")) } },
				{ QStringLiteral("host"), QStringLiteral("command") }) });
	}
	t += McpManager::instance().tools();
	return t;
}

bool AiChatPanel::rescueApiKey(const QString &text)
{
	if (!Ai::looksLikeApiKey(text)) {
		return false;
	}
	Ai::Provider p = Ai::provider(m_provider->currentData().toString());
	// A key typed into the model box would be sent as the model name, and kept in settings.json.
	const auto answer = QMessageBox::question(this, tr("API Key in the Model Box"),
		tr("This looks like an API key, not a model name. Move it to the %1 as the key of %2, and clear the model box?")
			.arg(Secrets::storeName(), p.name),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
	if (answer != QMessageBox::Yes) {
		return false;
	}
	if (!Secrets::set(Ai::keychainName(p), text)) {
		note(QStringLiteral("⚠ ") + tr("Could not save the key in the %1.").arg(Secrets::storeName()));
		return true;
	}
	p.model.clear();
	Ai::saveProvider(p); // the key leaves settings.json
	m_model->setEditText(QString());
	note(tr("Saved the API key for %1. Now choose a model: type its name or press the list button.").arg(p.name));
	return true;
}

void AiChatPanel::startRequest()
{
	reloadSkills();
	Ai::Provider p = Ai::provider(m_provider->currentData().toString());
	p.model = m_model->currentText().trimmed();
	if (rescueApiKey(p.model)) {
		setBusy(false);
		return;
	}
	QList<Ai::Message> sent;
	for (const Ai::Message &m : std::as_const(m_messages)) {
		if (m.role != QLatin1String("note")) {
			sent.append(m);
		}
	}
	Ai::Options o;
	o.system = systemPrompt();
	o.temperature = Settings::doubleValue("ai.chat.temperature");
	o.maxTokens = Settings::intValue("ai.chat.maxTokens");
	m_stream.clear();
	setBusy(true);
	render();
	m_client.send(p, Ai::requestBody(p, sent, tools(), o));
}

void AiChatPanel::onFinished(const QList<Ai::ToolCall> &calls, const QString &stopReason)
{
	Ai::Message answer { QStringLiteral("assistant"), m_stream };
	answer.toolCalls = calls;
	m_stream.clear();
	m_messages.append(answer);
	if (stopReason == QLatin1String("max_tokens") || stopReason == QLatin1String("length")) {
		note(tr("The answer stopped at the length limit (Settings › AI › Maximum Answer Length)."));
	}
	render();
	if (calls.isEmpty()) {
		setBusy(false);
		save();
		return;
	}
	if (++m_toolRounds > kMaxToolRounds) {
		note(tr("Stopped after %1 rounds of tool use.").arg(kMaxToolRounds));
		setBusy(false);
		save();
		return;
	}
	runTools(calls);
}

void AiChatPanel::runTools(QList<Ai::ToolCall> calls)
{
	if (calls.isEmpty()) {
		save();
		startRequest(); // the model continues with the results
		return;
	}
	const Ai::ToolCall call = calls.takeFirst();
	m_status->setText(tr("Using %1…").arg(call.name));
	runTool(call, [this, call, calls](const QString &result, bool isError) {
		Ai::Message m { QStringLiteral("tool"), result.left(100000) };
		m.toolCallId = call.id;
		m.toolName = call.name;
		m.isError = isError;
		m.imagePath = std::exchange(m_toolImage, QString());
		m_messages.append(m);
		render();
		runTools(calls);
	});
}

void AiChatPanel::askUser(const QString &question, const QStringList &options, std::function<void(QString, bool)> done)
{
	dropQuestion();
	m_pendingAnswer = std::move(done);
	m_messages.append({ QStringLiteral("note"), QStringLiteral("**%1**").arg(question) });
	render();
	auto *box = new QVBoxLayout(m_choices);
	box->setContentsMargins(0, 4, 0, 4);
	auto *row = new QWidget(m_choices);
	auto *flow = new FlowLayout(row, 6, 6);
	for (const QString &o : options) {
		auto *b = new QPushButton(o, row);
		b->setAutoDefault(false);
		connect(b, &QPushButton::clicked, this, [this, o] { answerQuestion(o); });
		flow->addWidget(b);
	}
	box->addWidget(row);
	auto *hint = new QLabel(tr("Or type your own answer below."), m_choices);
	hint->setObjectName(QStringLiteral("Muted"));
	box->addWidget(hint);
	m_choices->show();
	m_status->setText(tr("Waiting for your answer"));
	m_input->setFocus();
}

void AiChatPanel::answerQuestion(const QString &answer)
{
	if (!m_pendingAnswer) {
		return;
	}
	auto done = std::move(m_pendingAnswer);
	dropQuestion();
	m_messages.append({ QStringLiteral("note"), answer.isEmpty() ? tr("No answer") : QStringLiteral("> ") + answer });
	m_status->setText(tr("Thinking…"));
	done(answer.isEmpty() ? QStringLiteral("The user did not answer and stopped the question.") : QStringLiteral("The user answered: ") + answer, false);
}

void AiChatPanel::dropQuestion()
{
	m_pendingAnswer = nullptr;
	if (QLayout *old = m_choices->layout()) {
		// Later: this may run inside one of these buttons' clicked signal.
		for (QWidget *w : m_choices->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
			w->hide();
			w->deleteLater();
		}
		delete old;
	}
	m_choices->hide();
}

QString AiChatPanel::resolvePath(const QString &path, bool *inside) const
{
	const Context c = m_context ? m_context() : Context();
	const QString base = c.folders.value(0, QDir::homePath());
	const QString abs = QDir::cleanPath(QDir::isAbsolutePath(path) ? path : QDir(base).filePath(path));
	bool ok = false;
	QStringList allowed = c.folders;
	for (const AiSkills::Skill &s : m_skills) {
		allowed << s.folder;
	}
	for (const QString &root : std::as_const(allowed)) {
		const QString r = QDir::cleanPath(root);
		ok |= abs == r || abs.startsWith(r + QLatin1Char('/'));
	}
	*inside = ok;
	return abs;
}

void AiChatPanel::runTool(const Ai::ToolCall &call, std::function<void(QString, bool)> done)
{
	const QJsonObject a = call.arguments;
	if (McpManager::instance().owns(call.name)) {
		McpManager::instance().call(call.name, a, std::move(done));
		return;
	}
	const auto ask = [this](const QString &title, const QString &text) {
		return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
	};
	if (call.name == QLatin1String("ask_user")) {
		QStringList options;
		for (const QJsonValue &v : a.value(QStringLiteral("options")).toArray()) {
			const QString o = v.toString().simplified();
			if (!o.isEmpty() && !options.contains(o) && options.size() < 6) {
				options << o.left(120);
			}
		}
		const QString question = a.value(QStringLiteral("question")).toString().trimmed();
		if (question.isEmpty() || options.isEmpty()) {
			done(QStringLiteral("ask_user needs a question and at least one option."), true);
			return;
		}
		askUser(question, options, std::move(done));
		return;
	}
	const AiPermissions::StudioMode studioMode = AiPermissions::studioMode();
	if ((call.name == QLatin1String("ui_apply") || call.name.startsWith(QLatin1String("studio_"))) && !AiPermissions::studioToolAllowed(studioMode, call.name)) {
		done(QStringLiteral("Studio editors are read only for the AI (Permissions)."), true);
		return;
	}
	if (call.name == QLatin1String("ui_apply")) {
		const Context c = m_context ? m_context() : Context();
		QStringList summary;
		QString error;
		if (!c.applyUi || !c.applyUi(a, true, &summary, &error)) {
			done(c.applyUi ? QStringLiteral("Not applied: %1").arg(error) : QStringLiteral("No UI design is open."), true);
			return;
		}
		if (AiPermissions::studioAsks(studioMode) && !ask(tr("AI wants to change the screen"), tr("Apply these changes?\n\n• %1").arg(summary.join(QStringLiteral("\n• "))))) {
			done(QStringLiteral("The user declined these changes."), true);
			return;
		}
		if (!c.applyUi(a, false, &summary, &error)) {
			done(QStringLiteral("Not applied: %1").arg(error), true);
			return;
		}
		Log::info(QStringLiteral("AI"), QStringLiteral("AI changed the UI design"), { { QStringLiteral("changes"), QJsonArray::fromStringList(summary) } });
		note(tr("%1: applied %n change(s)", nullptr, int(summary.size())).arg(c.studioTitle.isEmpty() ? tr("UI design") : c.studioTitle));
		done(QStringLiteral("Applied:\n- %1").arg(summary.join(QStringLiteral("\n- "))), false);
		return;
	}
	if (call.name == QLatin1String("studio_state") || call.name == QLatin1String("studio_apply") || call.name == QLatin1String("studio_create")) {
		const Context c = m_context ? m_context() : Context();
		if (call.name == QLatin1String("studio_create")) {
			if (!c.studioCreate) {
				done(QStringLiteral("Studio files cannot be created here."), true);
				return;
			}
			const QString kind = a.value(QStringLiteral("kind")).toString();
			QString path;
			if (kind != QLatin1String("image")) {
				bool inside = false;
				path = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
				if (!permitted(int(AiPermissions::Kind::WriteFile), path, inside, false, QString(), tr("AI wants to create a file"), tr("Create %1?").arg(QDir::toNativeSeparators(path)))) {
					done(QStringLiteral("The user did not allow creating this file."), true);
					return;
				}
			}
			QString error;
			if (!c.studioCreate(kind, path, a.value(QStringLiteral("width")).toInt(32), a.value(QStringLiteral("height")).toInt(32), &error)) {
				done(QStringLiteral("Not created: %1").arg(error), true);
				return;
			}
			note(tr("Connected to a new %1").arg(kind));
			done(QStringLiteral("Created and opened. Read it with studio_state next."), false);
			return;
		}
		if (!c.studioApply) {
			done(QStringLiteral("No Studio editor is open."), true);
			return;
		}
		if (call.name == QLatin1String("studio_state")) {
			const QByteArray json = QJsonDocument(c.studioState(a.value(QStringLiteral("query")).toObject())).toJson(QJsonDocument::Compact);
			done(json.size() > 120000 ? QString::fromUtf8(json.left(120000)) + QStringLiteral("… (cut: ask for less with a query)") : QString::fromUtf8(json), false);
			return;
		}
		const QJsonArray ops = a.value(QStringLiteral("operations")).toArray();
		if (ops.isEmpty()) {
			done(QStringLiteral("No operations given."), true);
			return;
		}
		QStringList summary;
		for (const QJsonValue &op : ops) {
			summary << QString::fromUtf8(QJsonDocument(op.toObject()).toJson(QJsonDocument::Compact)).left(160);
		}
		if (!m_connectedStudios.contains(c.studioTitle)) {
			m_connectedStudios.insert(c.studioTitle);
			note(tr("Connected to %1 (%2)").arg(c.studioTitle, c.studioKind));
		}
		// Undoable in the editor in one step.
		if (AiPermissions::studioAsks(studioMode)
			&& !ask(tr("AI wants to change %1").arg(c.studioTitle), tr("Apply %n operation(s)?", nullptr, int(ops.size())) + QStringLiteral("\n\n• ")
					+ summary.mid(0, 12).join(QStringLiteral("\n• ")) + (summary.size() > 12 ? QStringLiteral("\n…") : QString()))) {
			done(QStringLiteral("The user declined these changes."), true);
			return;
		}
		QJsonObject result;
		QString error;
		if (!c.studioApply(QJsonObject { { QStringLiteral("operations"), ops } }, &result, &error)) {
			done(QStringLiteral("Not applied (nothing changed): %1").arg(error), true);
			return;
		}
		Log::info(QStringLiteral("AI"), QStringLiteral("AI changed %1").arg(c.studioTitle),
			{ { QStringLiteral("kind"), c.studioKind }, { QStringLiteral("operations"), ops }, { QStringLiteral("result"), result } });
		note(tr("%1: applied %n operation(s)", nullptr, int(ops.size())).arg(c.studioTitle));
		done(QStringLiteral("Applied. Result: %1").arg(QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact))), false);
		return;
	}
	if (call.name == QLatin1String("ssh_run")) {
		const QString name = a.value(QStringLiteral("host")).toString();
		const QString command = a.value(QStringLiteral("command")).toString();
		Remote::Host host;
		bool found = false;
		for (const Remote::Host &h : Remote::loadHosts()) {
			if (h.isSsh() && (h.name == name || h.host == name)) {
				host = h;
				found = true;
			}
		}
		if (!found || command.trimmed().isEmpty()) {
			done(found ? QStringLiteral("No command given.") : QStringLiteral("No saved SSH host is called \"%1\".").arg(name), true);
			return;
		}
		note(tr("SSH connection to %1: %2").arg(Remote::target(host), command));
		if (!permitted(int(AiPermissions::Kind::RunRemote), QString(), true, false, command, tr("AI wants to run a command over SSH"),
				tr("Run this on %1 (%2)?\n\n%3").arg(host.name, Remote::target(host), command))) {
			done(QStringLiteral("The user did not allow this command."), true);
			return;
		}
		auto *p = new QProcess(this);
		QStringList args = Remote::sshOptions(host);
		args << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
		if (host.port != 22) {
			args << QStringLiteral("-p") << QString::number(host.port);
		}
		args << Remote::target(host) << command;
		p->setProcessChannelMode(QProcess::MergedChannels);
		connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus) {
			p->deleteLater();
			QString out = QString::fromUtf8(p->readAll());
			if (out.size() > 60000) {
				out = out.left(30000) + QStringLiteral("\n… (cut) …\n") + out.right(30000);
			}
			done(QStringLiteral("Exit code %1\n%2").arg(code).arg(out), code != 0);
		});
		connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
			if (e == QProcess::FailedToStart) {
				p->deleteLater();
				done(QStringLiteral("ssh could not start (is OpenSSH installed?)"), true);
			}
		});
		p->start(QStringLiteral("ssh"), args);
		QTimer::singleShot(Settings::intValue("ai.chat.commandTimeout") * 1000, p, [p] { p->kill(); });
		return;
	}
	if (call.name == QLatin1String("load_skill")) {
		for (const AiSkills::Skill &s : std::as_const(m_skills)) {
			if (s.name == a.value(QStringLiteral("name")).toString()) {
				QStringList files;
				QDirIterator it(s.folder, QDir::Files, QDirIterator::Subdirectories);
				while (it.hasNext() && files.size() < 200) {
					files << QDir(s.folder).relativeFilePath(it.next());
				}
				done(QStringLiteral("Folder: %1\nFiles: %2\n\n%3").arg(s.folder, files.join(QStringLiteral(", ")), s.body), false);
				return;
			}
		}
		done(QStringLiteral("No skill with that name."), true);
		return;
	}
	if (call.name == QLatin1String("read_file") || call.name == QLatin1String("list_files") || call.name == QLatin1String("search_files")) {
		bool inside = false;
		const QString path = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
		if (!inside && !ask(tr("AI wants to read outside the folder"), tr("Let the AI read %1?").arg(QDir::toNativeSeparators(path)))) {
			done(QStringLiteral("The user did not allow reading this path."), true);
			return;
		}
		if (call.name == QLatin1String("read_file")) {
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly)) {
				done(QStringLiteral("Cannot open %1: %2").arg(path, f.errorString()), true);
				return;
			}
			const QByteArray data = f.read(kMaxReadBytes);
			if (data.contains('\0')) {
				done(QStringLiteral("%1 is a binary file.").arg(path), true);
				return;
			}
			const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
			const int from = qMax(1, a.value(QStringLiteral("start_line")).toInt(1));
			const int to = qMin(int(lines.size()), a.value(QStringLiteral("end_line")).toInt(int(lines.size())));
			QString out;
			for (int i = from; i <= to; ++i) {
				out += QStringLiteral("%1\t%2\n").arg(i).arg(lines.at(i - 1));
			}
			if (f.size() > kMaxReadBytes) {
				out += QStringLiteral("… (file continues; read more with start_line)\n");
			}
			done(out, false);
		} else if (call.name == QLatin1String("list_files")) {
			QStringList out;
			for (const QFileInfo &info : QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::DirsFirst | QDir::Name)) {
				out << (info.isDir() ? info.fileName() + QLatin1Char('/') : QStringLiteral("%1 (%2 bytes)").arg(info.fileName()).arg(info.size()));
				if (out.size() >= 500) {
					out << QStringLiteral("…");
					break;
				}
			}
			done(out.isEmpty() ? QStringLiteral("(empty or not a folder)") : out.join(QLatin1Char('\n')), false);
		} else {
			const QRegularExpression re(a.value(QStringLiteral("pattern")).toString());
			if (!re.isValid()) {
				done(QStringLiteral("Bad pattern: %1").arg(re.errorString()), true);
				return;
			}
			QStringList hits;
			QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
			static const QRegularExpression skip(QStringLiteral("/(\\.git|node_modules|build|dist|target|\\.venv|__pycache__)/"));
			while (it.hasNext() && hits.size() < 200) {
				const QString file = it.next();
				if (skip.match(file).hasMatch() || it.fileInfo().size() > 2 * 1024 * 1024) {
					continue;
				}
				QFile f(file);
				if (!f.open(QIODevice::ReadOnly)) {
					continue;
				}
				const QByteArray data = f.readAll();
				if (data.contains('\0')) {
					continue;
				}
				const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
				for (int i = 0; i < lines.size() && hits.size() < 200; ++i) {
					if (re.match(lines.at(i)).hasMatch()) {
						hits << QStringLiteral("%1:%2: %3").arg(QDir(path).relativeFilePath(file)).arg(i + 1).arg(lines.at(i).trimmed().left(200));
					}
				}
			}
			done(hits.isEmpty() ? QStringLiteral("No matches.") : hits.join(QLatin1Char('\n')), false);
		}
		return;
	}
	if (call.name == QLatin1String("write_file") || call.name == QLatin1String("edit_file") || call.name == QLatin1String("delete_file")) {
		runFileTool(call, std::move(done));
		return;
	}
	if (call.name == QLatin1String("run_command")) {
		runCommandTool(call, std::move(done));
		return;
	}
	if (runRyteTool(call, done)) {
		return;
	}
	done(QStringLiteral("Unknown tool %1").arg(call.name), true);
}

void AiChatPanel::note(const QString &text)
{
	m_messages.append({ QStringLiteral("note"), text });
	render();
}

void AiChatPanel::setBusy(bool busy)
{
	const bool ended = m_busy && !busy;
	m_busy = busy;
	if (ended) QTimer::singleShot(0, this, &AiChatPanel::turnFinished); // after the caller has saved the chat
	m_agentSwitch->setEnabled(!busy);
	m_newChatButton->setEnabled(!busy || m_selectedAgentId.isEmpty());
	m_send->setText(busy ? tr("Stop") : tr("Send"));
	m_status->setText(busy ? tr("Thinking…") : QString());
	m_provider->setEnabled(!busy);
}

void AiChatPanel::scheduleRender()
{
	if (!m_renderTimer.isActive()) {
		m_renderTimer.start();
	}
}

void AiChatPanel::render()
{
	QStringList parts;
	const QString you = tr("You");
	const QString ai = m_selectedAgentId.isEmpty() ? m_provider->currentText().section(QLatin1Char(' '), 0, 0) : m_agentSwitch->currentText();
	for (const Ai::Message &m : std::as_const(m_messages)) {
		if (m.role == QLatin1String("user")) {
			parts << QStringLiteral("**%1**\n\n%2").arg(you, m.text);
		} else if (m.role == QLatin1String("assistant")) {
			QString t = QStringLiteral("**%1**\n\n%2").arg(ai, m.text);
			for (const Ai::ToolCall &c : m.toolCalls) {
				QString args = QString::fromUtf8(QJsonDocument(c.arguments).toJson(QJsonDocument::Compact));
				if (args.size() > 160) {
					args = args.left(157) + QStringLiteral("…");
				}
				t += QStringLiteral("\n\n`%1 %2`").arg(c.name, args);
			}
			parts << t;
		} else if (m.role == QLatin1String("tool")) {
			const int lines = int(m.text.count(QLatin1Char('\n'))) + 1;
			parts << QStringLiteral("> %1 %2 · %3").arg(m.isError ? QStringLiteral("✕") : QStringLiteral("✓"), m.toolName, tr("%n line(s)", nullptr, lines));
		} else {
			parts << QStringLiteral("> %1").arg(QString(m.text).replace(QLatin1Char('\n'), QStringLiteral("\n> ")));
		}
	}
	if (!m_stream.isEmpty() || m_client.busy() || (m_agentRunner && m_agentRunner->busy())) {
		parts << QStringLiteral("**%1**\n\n%2").arg(ai, m_stream.isEmpty() ? QStringLiteral("…") : m_stream);
	}
	if (parts.isEmpty()) {
		parts << tr("Ask about your code, or type / for commands and skills.");
	}
	QScrollBar *bar = m_view->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 4;
	m_view->setMarkdown(parts.join(QStringLiteral("\n\n---\n\n")));
	m_view->applyReadableFormat();
	const Theme &t = RYTE_THEME.theme();
	ReadableBrowser::styleMarkdown(m_view->document(), t.color("surfaceAlt"), t.color("border"), t.color("textMuted"));
	if (atBottom) {
		bar->setValue(bar->maximum());
	}
}

void AiChatPanel::save()
{
	if (!m_selectedAgentId.isEmpty()) { saveAgentSession(); return; }
	if (!Settings::boolValue("ai.chat.saveHistory") || m_messages.isEmpty()) {
		return;
	}
	QString title;
	for (const Ai::Message &m : std::as_const(m_messages)) {
		if (m.role == QLatin1String("user")) {
			title = m.text.simplified().left(60);
			break;
		}
	}
	if (title.isEmpty()) {
		return;
	}
	bool renamed = false;
	{
		// A name the user gave the chat stays.
		QFile old(chatsDir() + QLatin1Char('/') + m_chatId + QStringLiteral(".json"));
		if (old.open(QIODevice::ReadOnly)) {
			const QJsonObject before = QJsonDocument::fromJson(old.readAll()).object();
			if (before.value(QStringLiteral("renamed")).toBool()) {
				title = before.value(QStringLiteral("title")).toString(title);
				renamed = true;
			}
		}
	}
	QJsonArray messages;
	for (const Ai::Message &m : std::as_const(m_messages)) {
		messages.append(Ai::messageToJson(m));
	}
	const QJsonObject o { { QStringLiteral("title"), title }, { QStringLiteral("provider"), m_provider->currentData().toString() },
		{ QStringLiteral("model"), m_model->currentText() }, { QStringLiteral("updated"), QDateTime::currentDateTime().toString(Qt::ISODate) },
		{ QStringLiteral("studio"), m_studio }, { QStringLiteral("renamed"), renamed }, { QStringLiteral("messages"), messages } };
	QDir().mkpath(chatsDir());
	QFile f(chatsDir() + QLatin1Char('/') + m_chatId + QStringLiteral(".json"));
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
	}
}

void AiChatPanel::showHistory()
{
	m_history->clear();
	// This Studio's chats (older chats have no Studio: they belong to Code), matching the search.
	const QString query = m_historyFilter->text().trimmed();
	int shown = 0;
	const QFileInfoList files = QDir(chatsDir()).entryInfoList({ QStringLiteral("*.json") }, QDir::Files, QDir::Time);
	for (const QFileInfo &info : files) {
		QFile f(info.absoluteFilePath());
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QByteArray data = f.readAll();
		const QJsonObject o = QJsonDocument::fromJson(data).object();
		const QString studio = o.value(QStringLiteral("studio")).toString(QStringLiteral("code"));
		if (studio != m_studio) {
			continue;
		}
		if (!query.isEmpty() && !QString::fromUtf8(data).contains(query, Qt::CaseInsensitive)) {
			continue;
		}
		auto *item = new QListWidgetItem(QStringLiteral("%1\n%2 · %3").arg(o.value(QStringLiteral("title")).toString(),
											 QLocale().toString(info.lastModified(), QLocale::ShortFormat), o.value(QStringLiteral("model")).toString()),
			m_history);
		item->setData(Qt::UserRole, info.absoluteFilePath());
		++shown;
	}
	if (shown == 0) {
		auto *item = new QListWidgetItem(query.isEmpty() ? tr("No saved chats yet.") : tr("No chat contains “%1”.").arg(query), m_history);
		item->setFlags(Qt::NoItemFlags);
	}
	m_history->setContextMenuPolicy(Qt::ActionsContextMenu);
	if (m_history->actions().isEmpty()) {
		auto *rename = new QAction(tr("Rename Chat…"), m_history);
		connect(rename, &QAction::triggered, this, [this] {
			QListWidgetItem *item = m_history->currentItem();
			const QString path = item ? item->data(Qt::UserRole).toString() : QString();
			QFile f(path);
			if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
				return;
			}
			QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
			f.close();
			bool ok = false;
			const QString name = QInputDialog::getText(this, tr("Rename Chat"), tr("Name:"), QLineEdit::Normal, o.value(QStringLiteral("title")).toString(), &ok).trimmed();
			if (!ok || name.isEmpty()) {
				return;
			}
			o.insert(QStringLiteral("title"), name.left(200));
			o.insert(QStringLiteral("renamed"), true);
			QSaveFile out(path);
			if (out.open(QIODevice::WriteOnly)) {
				out.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
				out.commit();
			}
			showHistory();
		});
		m_history->addAction(rename);
		auto *remove = new QAction(tr("Delete Chat"), m_history);
		connect(remove, &QAction::triggered, this, [this] {
			if (QListWidgetItem *item = m_history->currentItem(); item && !item->data(Qt::UserRole).toString().isEmpty()) {
				const QString path = item->data(Qt::UserRole).toString();
				AiActionLog::instance().forgetChat(QFileInfo(path).completeBaseName());
				QFile::remove(path);
				showHistory();
			}
		});
		m_history->addAction(remove);
	}
	m_stack->setCurrentWidget(m_history);
}

void AiChatPanel::setStudio(const QString &studio)
{
	if (studio == m_studio || m_busy) {
		return; // an answer still streaming stays with the chat that asked
	}
	if (!m_selectedAgentId.isEmpty()) switchAgent(QString());
	save();
	m_studioChats.insert(m_studio, m_chatId);
	m_studio = studio;
	m_title->setText(studio == QLatin1String("dev") ? tr("AI CHAT · DEV STUDIO") : studio == QLatin1String("designer") ? tr("AI CHAT · DESIGNER STUDIO") : studio == QLatin1String("hack") ? tr("AI CHAT · HACKABLE STUDIO") : tr("AI CHAT"));
	const QString path = chatsDir() + QLatin1Char('/') + m_studioChats.value(studio) + QStringLiteral(".json");
	if (m_studioChats.contains(studio) && QFileInfo::exists(path)) {
		openChat(path);
	} else {
		newChat();
	}
	if (m_stack->currentWidget() == m_history) {
		showHistory();
	}
}

void AiChatPanel::openChat(const QString &path)
{
	if (!m_selectedAgentId.isEmpty() && m_busy) return;
	if (!m_selectedAgentId.isEmpty()) switchAgent(QString());
	dropQuestion();
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	newChat();
	m_chatId = QFileInfo(path).completeBaseName();
	m_changes->setCurrentChat(m_chatId);
	m_terminals->setCurrentChat(m_chatId);
	for (const QJsonValue &v : o.value(QStringLiteral("messages")).toArray()) {
		m_messages.append(Ai::messageFromJson(v.toObject()));
	}
	const int i = m_provider->findData(o.value(QStringLiteral("provider")).toString());
	if (i >= 0) {
		m_provider->setCurrentIndex(i);
	}
	m_model->setEditText(o.value(QStringLiteral("model")).toString());
	m_stack->setCurrentWidget(m_view);
	render();
	m_input->setFocus();
}
