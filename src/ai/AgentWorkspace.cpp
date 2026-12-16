#include "ai/AgentWorkspace.h"

#include "agent/AgentDisplay.h"

#include "ai/AgentChanges.h"

#include "ai/AiCli.h"
#include "core/Env.h"
#include "core/Settings.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeManager.h"
#include "ui/ReadableBrowser.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSet>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTextDocument>
#include <QTreeWidget>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

namespace {
QString cliName(const QString &id)
{
	const auto *cli = AiCli::find(id);
	return cli ? cli->name : id;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
}

AgentWorkspace::AgentWorkspace(const QString &folder, QWidget *parent)
	: EditorTab(parent), m_folder(folder.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(folder).absoluteFilePath())), m_runner(this)
{
	setObjectName(QStringLiteral("AgentWorkspace"));
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(16, 12, 16, 12);
	outer->setSpacing(10);
	auto *bar = new QHBoxLayout;
	auto *title = new QLabel(tr("AI Workspace"), this);
	title->setObjectName(QStringLiteral("Heading"));
	bar->addWidget(title);
	bar->addStretch();
	m_add = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("Add Agent"), this);
	m_add->setObjectName(QStringLiteral("AddWorkspaceAgent"));
	m_start = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Start Team"), this);
	m_start->setObjectName(QStringLiteral("Primary"));
	m_start->setObjectName(QStringLiteral("StartAgentTeam"));
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop"), this);
	bar->addWidget(m_add); bar->addWidget(m_start); bar->addWidget(m_stop);
	outer->addLayout(bar);
	auto *folderLabel = new QLabel(m_folder.isEmpty() ? tr("Open a project folder to run agents. Account connections can be configured here.") : QDir::toNativeSeparators(m_folder), this);
	folderLabel->setObjectName(QStringLiteral("Muted"));
	folderLabel->setWordWrap(true);
	folderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	outer->addWidget(folderLabel);
	m_objective = new QPlainTextEdit(this);
	m_objective->setObjectName(QStringLiteral("AgentTeamObjective"));
	m_objective->setPlaceholderText(tr("What should this team accomplish?"));
	m_objective->setAccessibleName(tr("Team objective"));
	m_objective->setFixedHeight(64);
	outer->addWidget(m_objective);

	auto *split = new QSplitter(Qt::Horizontal, this);
	split->setChildrenCollapsible(false);
	auto *left = new QWidget(split);
	left->setMinimumWidth(220);
	auto *leftLayout = new QVBoxLayout(left);
	leftLayout->setContentsMargins(0, 0, 8, 0);
	leftLayout->setSpacing(8);
	m_list = new QTreeWidget(left);
	m_list->setObjectName(QStringLiteral("WorkspaceAgents"));
	m_list->setRootIsDecorated(false);
	m_list->setHeaderLabels({ tr("Agent / Assignment"), tr("Status") });
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setUniformRowHeights(true);
	m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	leftLayout->addWidget(m_list, 1);
	auto *order = new QHBoxLayout;
	m_up = new QPushButton(RYTE_THEME.icon(QStringLiteral("arrow-up")), tr("Move Up"), left);
	m_down = new QPushButton(RYTE_THEME.icon(QStringLiteral("arrow-down")), tr("Move Down"), left);
	m_remove = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Remove"), left);
	for (auto *button : { m_up, m_down }) {
		button->setToolTip(button->text());
		button->setAccessibleName(button->text());
		button->setText(QString());
		button->setFixedWidth(44);
	}
	order->addWidget(m_up); order->addWidget(m_down); order->addWidget(m_remove);
	leftLayout->addLayout(order);
	auto *sequence = new QLabel(tr("The first agent coordinates: the team plans, it assigns the work and the order, the team works in that order, then it writes one final result. A failed run stops the team."), left);
	sequence->setObjectName(QStringLiteral("Muted"));
	sequence->setWordWrap(true);
	leftLayout->addWidget(sequence);

	auto *right = new QWidget(split);
	right->setMinimumWidth(300);
	auto *rightLayout = new QVBoxLayout(right);
	rightLayout->setContentsMargins(0, 0, 0, 0);
	m_tabs = new QTabWidget(right);
	m_tabs->setDocumentMode(true);
	auto *scroll = new QScrollArea(m_tabs);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	auto *settings = new QWidget(scroll);
	auto *config = new QVBoxLayout(settings);
	config->setContentsMargins(8, 12, 8, 8);
	config->setSpacing(10);
	m_empty = new QLabel(tr("Add an agent to assign a task and connect its account."), settings);
	m_empty->setWordWrap(true);
	config->addWidget(m_empty);
	auto *form = new QFormLayout;
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	m_name = new QLineEdit(settings);
	m_role = new QLineEdit(settings);
	m_backend = new QComboBox(settings);
	for (const QString &id : { QStringLiteral("claude"), QStringLiteral("gemini"), QStringLiteral("codex") }) m_backend->addItem(cliName(id), id);
	m_model = new QComboBox(settings);
	m_model->setEditable(true);
	m_model->setInsertPolicy(QComboBox::NoInsert);
	m_model->lineEdit()->setPlaceholderText(tr("Use CLI default, or type a model ID"));
	m_access = new QComboBox(settings);
	m_access->addItem(tr("Analyze and plan"), 0);
	m_access->addItem(tr("Allow file edits"), 1);
	m_access->addItem(tr("Build, run and play apps"), 2);
	m_access->setItemData(2, tr("Runs commands without asking and starts the programs it builds; it sees and clicks their windows with RYTE's win_ tools. "
								"Use it only in folders you trust."), Qt::ToolTipRole);
	form->addRow(tr("Agent name"), m_name);
	form->addRow(tr("Role"), m_role);
	form->addRow(tr("Provider"), m_backend);
	form->addRow(tr("Model"), m_model);
	form->addRow(tr("Access"), m_access);
	config->addLayout(form);
	m_connection = new QLabel(settings);
	m_connection->setWordWrap(true);
	m_connection->setTextFormat(Qt::PlainText);
	config->addWidget(m_connection);
	auto *accountBar = new QHBoxLayout;
	m_connect = new QPushButton(RYTE_THEME.icon(QStringLiteral("shield")), tr("Connect Account"), settings);
	m_connect->setObjectName(QStringLiteral("ConnectAgentAccount"));
	auto *check = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Check Connection"), settings);
	accountBar->addWidget(m_connect); accountBar->addWidget(check); accountBar->addStretch();
	config->addLayout(accountBar);
	auto *accountNote = new QLabel(tr("Sign in through the provider's official window. Agents using the same provider share that CLI's current local account."), settings);
	accountNote->setObjectName(QStringLiteral("Muted"));
	accountNote->setWordWrap(true);
	config->addWidget(accountNote);
	config->addWidget(new QLabel(tr("Assignment"), settings));
	m_task = new QPlainTextEdit(settings);
	m_task->setObjectName(QStringLiteral("AgentAssignment"));
	m_task->setPlaceholderText(tr("Describe this agent's responsibility and expected result."));
	m_task->setAccessibleName(tr("Assignment"));
	m_task->setMinimumHeight(90);
	m_task->setMaximumHeight(180);
	config->addWidget(m_task);
	m_run = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Run This Agent"), settings);
	m_run->setObjectName(QStringLiteral("RunSelectedAgent"));
	config->addWidget(m_run, 0, Qt::AlignLeft);
	config->addStretch();
	scroll->setWidget(settings);
	m_tabs->addTab(scroll, tr("Assignment & Connection"));
	m_chat = new ReadableBrowser(m_tabs);
	m_team = new ReadableBrowser(m_tabs);
	for (auto *browser : { m_chat, m_team }) {
		browser->setOpenLinks(false);
		browser->setAccessibleName(browser == m_chat ? tr("Agent conversation") : tr("Team conversation"));
		connect(browser, &QTextBrowser::anchorClicked, this, [](const QUrl &url) {
			if (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http")) QDesktopServices::openUrl(url);
		});
	}
	m_tabs->addTab(m_chat, tr("Agent Conversation"));
	m_tabs->addTab(m_team, tr("Team Conversation"));
	m_changes = new AgentChanges(m_folder, m_tabs);
	m_tabs->addTab(m_changes, tr("Changes"));
	connect(m_changes, &AgentChanges::diffRequested, this, &AgentWorkspace::diffRequested);
	connect(m_changes, &AgentChanges::baselineChanged, this, [this] { save(); });
	connect(m_changes, &AgentChanges::changesFound, this, [this](int count) {
		const int index = m_tabs->indexOf(m_changes);
		m_tabs->setTabText(index, count ? tr("Changes (%1)").arg(count) : tr("Changes"));
		if (count && !m_runner.busy() && m_queue.isEmpty()) {
			m_tabs->setCurrentIndex(index);
			m_status->setText(tr("The agents changed %n file(s). Review them in Changes.", nullptr, count));
		}
	});
	rightLayout->addWidget(m_tabs, 1);
	m_composer = new QWidget(right);
	auto *compose = new QVBoxLayout(m_composer);
	compose->setContentsMargins(0, 0, 0, 0);
	m_input = new QPlainTextEdit(m_composer);
	m_input->setPlaceholderText(tr("Send a follow-up to the selected agent, or pass a request through the team."));
	m_input->setAccessibleName(tr("Message to agents"));
	m_input->setFixedHeight(64);
	m_input->setObjectName(QStringLiteral("AgentMessage"));
	compose->addWidget(m_input);
	auto *sendBar = new QHBoxLayout;
	m_forward = new QPushButton(tr("Forward Result…"), m_composer);
	m_teamSend = new QPushButton(tr("Send to Team"), m_composer);
	m_send = new QPushButton(tr("Send to Agent"), m_composer);
	m_send->setObjectName(QStringLiteral("SendAgentMessage"));
	sendBar->addWidget(m_forward); sendBar->addStretch(); sendBar->addWidget(m_teamSend); sendBar->addWidget(m_send);
	compose->addLayout(sendBar);
	rightLayout->addWidget(m_composer);
	split->addWidget(left); split->addWidget(right);
	split->setStretchFactor(0, 1); split->setStretchFactor(1, 2);
	split->setSizes({ 300, 650 });
	outer->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	m_status->setAccessibleName(tr("Team status"));
	outer->addWidget(m_status);

	m_saveTimer.setSingleShot(true); m_saveTimer.setInterval(350);
	connect(&m_saveTimer, &QTimer::timeout, this, [this] { save(); });
	m_renderTimer.setSingleShot(true); m_renderTimer.setInterval(70);
	connect(&m_renderTimer, &QTimer::timeout, this, &AgentWorkspace::render);
	connect(m_list, &QTreeWidget::currentItemChanged, this, [this] { selectAgent(); });
	connect(m_add, &QPushButton::clicked, this, &AgentWorkspace::addAgent);
	connect(m_remove, &QPushButton::clicked, this, &AgentWorkspace::removeAgent);
	connect(m_up, &QPushButton::clicked, this, [this] { moveAgent(-1); });
	connect(m_down, &QPushButton::clicked, this, [this] { moveAgent(1); });
	connect(m_start, &QPushButton::clicked, this, [this] { enqueue(true); });
	connect(m_run, &QPushButton::clicked, this, [this] { enqueue(false); });
	connect(m_stop, &QPushButton::clicked, this, &AgentWorkspace::stop);
	connect(m_connect, &QPushButton::clicked, this, &AgentWorkspace::connectAccount);
	connect(check, &QPushButton::clicked, this, [this] { AiCli::invalidateExecutables(); if (auto *a = selected()) probe(a->backend); });
	connect(m_forward, &QPushButton::clicked, this, &AgentWorkspace::forwardResult);
	connect(m_send, &QPushButton::clicked, this, [this] { const QString text = m_input->toPlainText().trimmed(); if (!text.isEmpty()) enqueue(false, text); });
	connect(m_teamSend, &QPushButton::clicked, this, [this] { const QString text = m_input->toPlainText().trimmed(); if (!text.isEmpty()) enqueue(true, text); });
	connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) { m_composer->setVisible(index > 0); });
	connect(m_name, &QLineEdit::textEdited, this, &AgentWorkspace::updateAgent);
	connect(m_role, &QLineEdit::textEdited, this, &AgentWorkspace::updateAgent);
	connect(m_model->lineEdit(), &QLineEdit::textEdited, this, &AgentWorkspace::updateAgent);
	connect(m_model, &QComboBox::activated, this, &AgentWorkspace::updateAgent);
	connect(m_access, &QComboBox::activated, this, &AgentWorkspace::updateAgent);
	connect(m_task, &QPlainTextEdit::textChanged, this, &AgentWorkspace::updateAgent);
	connect(m_backend, &QComboBox::activated, this, [this] {
		if (m_loading) return;
		{ QSignalBlocker block(m_model); m_model->clear(); m_model->addItem(tr("CLI default model"), QString()); m_model->setCurrentIndex(0); }
		updateAgent(); selectAgent();
	});
	connect(m_objective, &QPlainTextEdit::textChanged, this, [this] { if (!m_loading) m_saveTimer.start(); });
	connect(&m_runner, &AgentWork::Runner::delta, this, [this](const QString &text) { m_live += text; if (!m_renderTimer.isActive()) m_renderTimer.start(); });
	connect(&m_runner, &AgentWork::Runner::activity, this, [this](const QString &text) { m_activity = text; refreshState(); });
	connect(&m_runner, &AgentWork::Runner::started, this, [this](qint64 pid) {
		if (m_watchedAllowRun && pid > 0) { m_watchedAgent = pid; AgentDisplay::watchAgent(pid); }
	});
	connect(&m_runner, &AgentWork::Runner::finished, this, [this](bool ok, bool stopped, const QString &text, const QString &error) {
		if (m_watchedAgent) { AgentDisplay::unwatchAgent(m_watchedAgent); m_watchedAgent = 0; }
		const QString id = m_activeId;
		m_activeId.clear(); m_live.clear(); m_activity.clear();
		m_states[id] = ok ? tr("Completed") : stopped ? tr("Stopped") : tr("Failed");
		if (!text.isEmpty()) append(id, ok ? QStringLiteral("assistant") : QStringLiteral("partial"), text);
		if (!ok) {
			static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
			static const QRegularExpression untrusted(QStringLiteral("not running in a trusted (directory|folder)"), QRegularExpression::CaseInsensitiveOption);
			QString shown = QString(error).remove(ansi);
			QString status = shown;
			if (untrusted.match(shown).hasMatch()) {
				status = tr("Gemini CLI does not trust this project folder yet, so it will not run here. Open a terminal in the folder, run gemini once and choose to trust the folder, then start again.");
				shown = status + QStringLiteral("\n\n") + shown;
			}
			append(id, QStringLiteral("system"), shown);
			for (const auto &job : m_queue) m_states[job.agent.id] = tr("Skipped");
			m_queue.clear(); showError(status);
			static const QRegularExpression needsLogin(QStringLiteral("not (logged|signed) in|authentication required|login required|please (log|sign) in|no credentials|invalid_grant"), QRegularExpression::CaseInsensitiveOption);
			if (!stopped && needsLogin.match(error).hasMatch() && !m_closing) {
				for (const auto &a : m_agents) if (a.id == id) m_needsLogin.insert(a.backend);
				QTimer::singleShot(0, this, [this, id] {
					for (int row = 0; row < m_list->topLevelItemCount(); ++row) if (m_list->topLevelItem(row)->data(0, Qt::UserRole).toString() == id) m_list->setCurrentItem(m_list->topLevelItem(row));
					connectAccount();
				});
			}
		}
		else {
			for (const auto &a : m_agents) if (a.id == id) { m_connections[a.backend] = tr("Connected — verified by the last successful run"); m_needsLogin.remove(a.backend); }
			m_status->setText(tr("%1 completed.").arg(nameFor(id)));
		}
		rebuildList(); refreshState(); render(); save(); emit modificationChanged(false);
		if (ok && m_activeStage == QLatin1String("assign")) {
			// Work starts only now, in the order the assignment chose.
			const auto ids = AgentWork::workOrder(text, m_crew);
			for (const auto &workId : ids) for (const auto &a : m_crew) if (a.id == workId) {
				m_queue.enqueue({ a, tr("Do your assigned part of the plan now. The plan and your teammates' messages are above. When you finish, say what you did and what the next teammate needs from you."),
					workId == ids.first() ? QStringLiteral("work") : QString(), true });
			}
			m_queue.enqueue({ m_crew.first(), tr("Write the team's single final result for: %1\nSummarize what each teammate did, check it against the plan, and give one answer. Do not change files in this step.").arg(m_topic),
				QStringLiteral("final"), true });
		}
		m_activeStage.clear();
		if (m_queue.isEmpty()) m_changes->refresh();
		if (ok && !m_closing) QTimer::singleShot(0, this, &AgentWorkspace::runNext);
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("ai.enabled")) {
			if (!Settings::boolValue("ai.enabled")) { stop(); if (m_login) m_login->close(); }
			refreshState();
		}
	});
	load(); rebuildList();
	if (!m_agents.isEmpty()) m_list->setCurrentItem(m_list->topLevelItem(0));
	m_composer->setVisible(false);
	refreshState(); render();
}

AgentWorkspace::~AgentWorkspace()
{
	m_closing = true;
	m_queue.clear();
	if (m_watchedAgent) { AgentDisplay::unwatchAgent(m_watchedAgent); m_watchedAgent = 0; }
	disconnect(&m_runner, nullptr, this, nullptr);
	m_runner.stop();
	if (m_login) m_login->close();
	save();
}

QString AgentWorkspace::storagePath() const
{
	const QString key = m_folder.isEmpty() ? QStringLiteral("unassigned") : m_folder;
	const QString hash = QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
	QString root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	// The existing UI test driver must not write into the user's application-data folders.
	if (qEnvironmentVariableIsSet("RYTE_TEST_SCRIPT") && !qEnvironmentVariableIsEmpty("RYTE_TEST_DATA_DIR")) {
		root = QFileInfo(qEnvironmentVariable("RYTE_TEST_DATA_DIR")).absoluteFilePath();
	}
	return root + QStringLiteral("/agent-workspaces/") + hash + QStringLiteral(".json");
}

void AgentWorkspace::load()
{
	m_loading = true;
	QFile file(storagePath());
	if (file.exists()) {
		if (!file.open(QIODevice::ReadOnly) || file.size() > 24 * 1024 * 1024) {
			showError(tr("Could not read the saved workspace. Its file has been kept unchanged."));
			setProperty("storageBlocked", true);
		} else {
			QJsonParseError error;
			const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
			if (error.error != QJsonParseError::NoError || !doc.isObject() || doc.object().value("version").toInt() != 1) {
				showError(tr("The saved workspace format could not be read. Its file has been kept unchanged."));
				setProperty("storageBlocked", true);
			} else {
				const auto o = doc.object();
				m_objective->setPlainText(o.value("objective").toString().left(16000));
				QSet<QString> ids;
				for (const auto &v : o.value("agents").toArray()) {
					auto a = AgentWork::Agent::fromJson(v.toObject());
					if (a.id.isEmpty() || ids.contains(a.id) || m_agents.size() >= 24) continue;
					ids.insert(a.id); m_agents.append(a);
				}
				for (const auto &v : o.value("history").toArray()) {
					if (m_history.size() >= 200) break;
					m_history.append(AgentWork::Entry::fromJson(v.toObject()));
				}
				m_changes->setBaseline(o.value("reviewSnapshot").toString());
			}
		}
	} else {
		const QStringList names { tr("Implementation"), tr("Review"), tr("Tests") };
		const QStringList roles { tr("Implement the assigned change and report verification."), tr("Review the previous result for correctness and regressions."), tr("Check the change and report test results and remaining gaps.") };
		for (int i = 0; i < 3; ++i) {
			AgentWork::Agent a; a.id = newId(); a.name = names[i]; a.role = roles[i]; a.backend = i == 0 ? QStringLiteral("claude") : QStringLiteral("gemini");
			m_agents.append(a);
		}
	}
	m_loading = false;
}

bool AgentWorkspace::save()
{
	if (property("storageBlocked").toBool()) return false;
	QJsonArray agents, history;
	for (const auto &a : m_agents) agents.append(a.toJson());
	const qsizetype first = qMax<qsizetype>(0, m_history.size() - 200);
	for (qsizetype i = first; i < m_history.size(); ++i) history.append(m_history[i].toJson());
	QSaveFile file(storagePath());
	if (!QDir().mkpath(QFileInfo(file.fileName()).absolutePath()) || !file.open(QIODevice::WriteOnly)) {
		if (!m_closing) showError(tr("Could not save the AI workspace."));
		return false;
	}
	file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	const QByteArray bytes = QJsonDocument(QJsonObject { { "version", 1 }, { "objective", m_objective->toPlainText().left(16000) }, { "agents", agents }, { "history", history }, { "reviewSnapshot", m_changes->baseline() } }).toJson();
	if (file.write(bytes) != bytes.size() || !file.commit()) {
		if (!m_closing) showError(tr("Could not save the AI workspace."));
		return false;
	}
	return true;
}

AgentWork::Agent *AgentWorkspace::selected()
{
	const auto *item = m_list->currentItem();
	if (!item) return nullptr;
	for (auto &a : m_agents) if (a.id == item->data(0, Qt::UserRole).toString()) return &a;
	return nullptr;
}

QString AgentWorkspace::nameFor(const QString &id) const
{
	for (const auto &a : m_agents) if (a.id == id) return a.name;
	return tr("Team");
}

void AgentWorkspace::rebuildList()
{
	const auto *a = selected();
	const QString id = a ? a->id : QString();
	QSignalBlocker block(m_list);
	m_list->clear();
	for (const auto &agent : m_agents) {
		QString status = m_states.value(agent.id, tr("Ready"));
		if (agent.id == m_activeId) status = tr("Running");
		else for (const auto &job : m_queue) if (job.agent.id == agent.id) status = tr("Queued");
		const QString detail = agent.task.isEmpty() ? cliName(agent.backend) + (agent.model.isEmpty() ? QString() : QStringLiteral(" · ") + agent.model)
			: agent.task.simplified().left(100);
		auto *item = new QTreeWidgetItem(m_list, { agent.name + QLatin1Char('\n') + detail, status });
		item->setData(0, Qt::UserRole, agent.id);
		item->setIcon(0, RYTE_THEME.icon(agent.id == m_activeId ? QStringLiteral("play") : QStringLiteral("sparkle")));
		item->setToolTip(0, agent.role + QLatin1Char('\n') + cliName(agent.backend) + QLatin1Char(' ') + agent.model + QLatin1Char('\n') + agent.task);
		if (agent.id == id) m_list->setCurrentItem(item);
	}
}

void AgentWorkspace::selectAgent()
{
	auto *a = selected();
	m_loading = true;
	m_name->setText(a ? a->name : QString());
	m_role->setText(a ? a->role : QString());
	m_backend->setCurrentIndex(a ? m_backend->findData(a->backend) : 0);
	m_model->clear(); m_model->addItem(tr("CLI default model"), QString());
	if (a && a->backend == QLatin1String("claude")) m_model->addItems({ QStringLiteral("sonnet"), QStringLiteral("opus"), QStringLiteral("haiku") });
	if (a && !a->model.isEmpty()) m_model->setCurrentText(a->model);
	else m_model->setCurrentIndex(0);
	m_task->setPlainText(a ? a->task : QString());
	m_access->setCurrentIndex(a && a->allowRun ? 2 : a && a->allowEdits ? 1 : 0);
	m_loading = false;
	refreshState(); render();
	if (a && !m_connections.contains(a->backend)) probe(a->backend);
}

void AgentWorkspace::updateAgent()
{
	if (m_loading) return;
	auto *a = selected(); if (!a || a->id == m_activeId) return;
	a->name = m_name->text().trimmed().left(200);
	a->role = m_role->text().left(2000);
	a->task = m_task->toPlainText().left(24000);
	a->backend = m_backend->currentData().toString();
	a->model = m_model->currentIndex() == 0 && m_model->currentText() == m_model->itemText(0) ? QString() : m_model->currentText().trimmed();
	a->allowEdits = m_access->currentData().toInt() >= 1;
	a->allowRun = m_access->currentData().toInt() == 2;
	m_states[a->id] = tr("Ready");
	rebuildList(); refreshState(); m_saveTimer.start();
}

void AgentWorkspace::addAgent()
{
	if (m_runner.busy() || m_agents.size() >= 24) return;
	AgentWork::Agent a; a.id = newId(); a.name = tr("Agent %1").arg(m_agents.size() + 1);
	m_agents.append(a); rebuildList();
	m_list->setCurrentItem(m_list->topLevelItem(m_agents.size() - 1));
	m_tabs->setCurrentIndex(0); m_name->setFocus(); m_name->selectAll(); save();
}

void AgentWorkspace::removeAgent()
{
	const auto *a = selected(); if (!a || m_runner.busy()) return;
	const QString id = a->id;
	if (QMessageBox::question(this, tr("Remove Agent"), tr("Remove %1 from this team? Conversation history is kept.").arg(a->name)) != QMessageBox::Yes) return;
	m_agents.removeIf([&](const auto &agent) { return agent.id == id; });
	rebuildList(); if (!m_agents.isEmpty()) m_list->setCurrentItem(m_list->topLevelItem(0)); else selectAgent(); save();
}

void AgentWorkspace::moveAgent(int direction)
{
	const int row = m_list->indexOfTopLevelItem(m_list->currentItem());
	if (m_runner.busy() || row < 0 || row + direction < 0 || row + direction >= m_agents.size()) return;
	m_agents.swapItemsAt(row, row + direction); rebuildList(); save();
}

void AgentWorkspace::append(const QString &id, const QString &speaker, const QString &text)
{
	m_history.append({ id, speaker, text.left(100000), QDateTime::currentDateTime().toString(Qt::ISODate) });
	qsizetype total = 0;
	for (const auto &entry : m_history) total += entry.text.size();
	while (m_history.size() > 200 || total > 2000000) { total -= m_history.first().text.size(); m_history.removeFirst(); }
}

void AgentWorkspace::enqueue(bool all, const QString &message)
{
	if (m_runner.busy() || !m_queue.isEmpty() || !Settings::boolValue("ai.enabled")) return;
	if (m_folder.isEmpty() || !QFileInfo(m_folder).isDir()) { showError(tr("Open a project folder before running agents.")); return; }
	if (message.isEmpty() && m_objective->toPlainText().trimmed().isEmpty() && (!selected() || selected()->task.trimmed().isEmpty())) {
		showError(tr("Enter a team objective or an assignment first.")); return;
	}
	QList<AgentWork::Agent> targets;
	if (all) targets = m_agents; else if (auto *a = selected()) targets.append(*a);
	for (const auto &a : targets) {
		if (m_probes.value(a.backend)) { showError(tr("Checking connection…")); return; }
		if (m_needsLogin.contains(a.backend)) {
			for (int row = 0; row < m_list->topLevelItemCount(); ++row) if (m_list->topLevelItem(row)->data(0, Qt::UserRole).toString() == a.id) m_list->setCurrentItem(m_list->topLevelItem(row));
			connectAccount(); return;
		}
		if (!AgentWork::validModel(a.model)) { showError(tr("Enter a valid model ID for %1, or use the CLI default.").arg(a.name)); return; }
		if (!AiCli::find(a.backend) || AiCli::executable(*AiCli::find(a.backend)).isEmpty()) {
			for (int i = 0; i < m_list->topLevelItemCount(); ++i) if (m_list->topLevelItem(i)->data(0, Qt::UserRole).toString() == a.id) m_list->setCurrentItem(m_list->topLevelItem(i));
			showError(tr("Connect or install %1 before starting this team.").arg(cliName(a.backend))); connectAccount(); return;
		}
	}
	const QString topic = message.isEmpty() ? tr("Carry out your assigned task toward the team objective.") : message;
	if (targets.size() == 1) {
		m_queue.enqueue({ targets.first(), message.isEmpty() ? tr("Carry out your assigned task toward the team objective. Use previous agents' results where relevant.") : message });
	} else {
		// The team plans first, the first agent assigns the work and its order, and only then does anyone start working.
		append({}, QStringLiteral("user"), topic);
		m_crew = targets; m_topic = topic;
		QStringList names;
		for (const auto &a : targets) names << a.name;
		for (const auto &a : targets) {
			m_queue.enqueue({ a, tr("Planning, before anyone starts working. Request: %1\nDo not do the work yet and do not change files. From your role, say what needs to be done, which teammate should do each part, and in what order (for example research or design before implementation, review after it).").arg(topic),
				a.id == targets.constFirst().id ? QStringLiteral("plan") : QString(), true });
		}
		m_queue.enqueue({ targets.first(), tr("Assign the work. Using the planning discussion, give each teammate a concrete assignment and decide the order in which they work. Do not do the work yet and do not change files. End with one line in exactly this form, listing only teammates who have work:\nORDER: name, name, ...\nTeammates: %1").arg(names.join(QStringLiteral(", "))),
			QStringLiteral("assign"), true });
	}
	m_input->clear();
	m_tabs->setCurrentIndex(all ? 2 : 1);
	save();
	// Agents that may edit files get a project snapshot first, so their changes can be reviewed and reverted.
	if (std::any_of(targets.cbegin(), targets.cend(), [](const AgentWork::Agent &a) { return a.allowEdits; })) m_changes->begin([this] { runNext(); });
	else runNext();
}

void AgentWorkspace::runNext()
{
	if (m_closing || m_runner.busy() || m_queue.isEmpty()) { refreshState(); return; }
	if (!Settings::boolValue("ai.enabled")) { m_queue.clear(); refreshState(); return; }
	const Job job = m_queue.dequeue();
	const auto *cli = AiCli::find(job.agent.backend);
	const QString exe = cli ? AiCli::executable(*cli) : QString();
	if (exe.isEmpty()) { m_queue.clear(); showError(tr("The selected CLI is no longer installed.")); refreshState(); return; }
	QHash<QString, QString> names;
	for (const auto &a : m_agents) names.insert(a.id, a.name);
	QString input = job.request;
	if (job.team) {
		// Agents talk to each other: the latest teammate message of this run is what this agent answers.
		for (auto it = m_history.crbegin(); it != m_history.crend(); ++it) {
			if (it->agentId.isEmpty() && it->speaker == QLatin1String("user")) break;
			if (it->speaker != QLatin1String("assistant") || it->agentId == job.agent.id) continue;
			input = tr("%1, your teammate, says to you:\n\n%2\n\nReply to %1 directly, as in a conversation.").arg(names.value(it->agentId), it->text.left(24000))
				+ QStringLiteral("\n\n") + job.request;
			break;
		}
	}
	const QString request = AgentWork::prompt(job.agent, m_objective->toPlainText(), m_history, input, names);
	if (!job.stage.isEmpty()) append({}, QStringLiteral("stage"), job.stage);
	m_activeStage = job.stage;
	append(job.agent.id, job.team ? QStringLiteral("team") : QStringLiteral("user"), job.request);
	m_activeId = job.agent.id; m_live.clear(); m_activity.clear();
	m_status->setText(tr("Running %1 · %2 remaining").arg(job.agent.name).arg(m_queue.size()));
	QStringList args = AgentWork::arguments(job.agent);
	QProcessEnvironment env = Env::environment();
#ifdef Q_OS_WIN
	const QString mcp = QCoreApplication::applicationDirPath() + QStringLiteral("/ryte-mcp.exe");
#else
	const QString mcp = QCoreApplication::applicationDirPath() + QStringLiteral("/ryte-mcp");
#endif
	AgentWork::addRyteTools(job.agent, QFileInfo::exists(mcp) ? mcp : QString(), &args, &env);
	m_watchedAllowRun = job.agent.allowRun; // on started(): move any window it opens off the user's screen (it sometimes ignores win_start)
	m_runner.start(exe, args, request, m_folder, env);
	rebuildList(); refreshState(); render(); save(); emit modificationChanged(true);
}

void AgentWorkspace::stop()
{
	for (const auto &job : m_queue) m_states[job.agent.id] = tr("Stopped");
	m_queue.clear();
	if (m_watchedAgent) { AgentDisplay::unwatchAgent(m_watchedAgent); m_watchedAgent = 0; }
	m_runner.stop();
	rebuildList(); refreshState();
}

void AgentWorkspace::showError(const QString &text)
{
	m_status->setText(text);
}

void AgentWorkspace::refreshState()
{
	const bool on = Settings::boolValue("ai.enabled");
	const bool busy = m_runner.busy() || !m_queue.isEmpty();
	const auto *a = selected();
	m_add->setEnabled(on && !busy && m_agents.size() < 24);
	m_start->setEnabled(on && !busy && !m_agents.isEmpty());
	m_stop->setEnabled(busy);
	m_run->setEnabled(on && !busy && a);
	m_connect->setEnabled(on && !busy && a);
	m_send->setEnabled(on && !busy && a);
	m_teamSend->setEnabled(on && !busy && !m_agents.isEmpty());
	m_forward->setEnabled(on && !busy && a);
	m_remove->setEnabled(!busy && a);
	m_up->setEnabled(!busy && a); m_down->setEnabled(!busy && a);
	for (QWidget *field : QList<QWidget *> { m_name, m_role, m_backend, m_model, m_access, m_task }) field->setEnabled(on && !busy && a);
	m_objective->setEnabled(on && !busy);
	m_empty->setVisible(!a);
	if (a) m_connection->setText(m_connections.value(a->backend, tr("Connection not checked")));
	else m_connection->clear();
	if (!on) m_status->setText(tr("AI features are turned off in Settings."));
	else if (!m_activity.isEmpty()) m_status->setText(tr("%1 is using %2").arg(nameFor(m_activeId), m_activity));
}

void AgentWorkspace::render()
{
	const QString id = selected() ? selected()->id : QString();
	// RYTE's own agent icon, tinted per agent (see avatars below), so turns are easy to tell apart.
	// The alt text is required: Qt's markdown reader drops images whose alt text is empty.
	const auto mark = [this](const QString &agentId) {
		for (qsizetype i = 0; i < m_agents.size(); ++i) if (m_agents[i].id == agentId) return QStringLiteral("![agent](ryte-avatar:%1) ").arg(i % 6);
		return QString();
	};
	const QString you = QStringLiteral("![you](ryte-avatar:you) ") + tr("You").toHtmlEscaped();
	const auto markdown = [&](bool team) {
		QString out;
		// Team view: who each message answers and whose messages it was given, so the handoff is visible.
		QString stage, last; QStringList heard;
		const auto turn = [&](const QString &agentId) {
			QString to = stage == QLatin1String("final") ? tr("Team · final result") : stage == QLatin1String("assign") ? tr("Team")
				: last == QLatin1String("you") ? tr("You") : !last.isEmpty() && last != agentId ? nameFor(last) : tr("Team");
			QString line = QStringLiteral("### %1%2 → %3\n\n").arg(mark(agentId), nameFor(agentId).toHtmlEscaped(), to.toHtmlEscaped());
			QStringList others;
			for (const auto &name : heard) if (name != nameFor(agentId) && !others.contains(name)) others << name;
			if (!others.isEmpty()) line += QStringLiteral("*%1*\n\n").arg(tr("Read messages from: %1").arg(others.join(QStringLiteral(", "))).toHtmlEscaped());
			return line;
		};
		QString topic, fromId, fromText; // the run's opening request and the latest agent message, for the agent view
		for (const auto &entry : m_history) {
			if (entry.speaker == QLatin1String("user") && entry.agentId.isEmpty()) { topic = entry.text; fromId.clear(); }
			if (entry.speaker == QLatin1String("assistant")) { fromId = entry.agentId; fromText = entry.text; }
			if (team) {
				if (entry.speaker == QLatin1String("team")) continue;
				if (entry.speaker == QLatin1String("stage")) {
					stage = entry.text;
					const QString label = stage == QLatin1String("final") ? tr("Final result") : stage == QLatin1String("plan") ? tr("Planning")
						: stage == QLatin1String("assign") ? tr("Assignments and order") : stage == QLatin1String("work") ? tr("Work, in the assigned order") : tr("Discussion round %1 of 2").arg(stage);
					out += QStringLiteral("---\n\n**── %1 ──**\n\n").arg(label.toHtmlEscaped());
					continue;
				}
				if (entry.speaker == QLatin1String("user")) {
					const QString to = entry.agentId.isEmpty() ? tr("Team") : nameFor(entry.agentId);
					out += QStringLiteral("### %1 → %2\n\n%3\n\n").arg(you, to.toHtmlEscaped(), entry.text);
					stage.clear(); heard.clear(); last = QStringLiteral("you");
					continue;
				}
				if (entry.speaker == QLatin1String("assistant") || entry.speaker == QLatin1String("partial")) {
					out += turn(entry.agentId) + entry.text + QStringLiteral("\n\n");
					last = entry.agentId; heard << nameFor(entry.agentId);
					continue;
				}
			}
			if (entry.speaker == QLatin1String("stage") || entry.agentId.isEmpty() || !team && entry.agentId != id) continue;
			if (entry.speaker == QLatin1String("team")) {
				// Show what this agent was actually answering: a teammate's message, or the request that opened the run.
				const bool mate = !fromId.isEmpty() && fromId != entry.agentId;
				out += QStringLiteral("### %1 → %2\n\n%3\n\n").arg(mate ? mark(fromId) + nameFor(fromId).toHtmlEscaped() : you,
					nameFor(entry.agentId).toHtmlEscaped(), mate ? fromText : topic);
				continue;
			}
			QString heading = entry.speaker == QLatin1String("user") ? you : entry.speaker == QLatin1String("system") ? tr("Status").toHtmlEscaped()
				: mark(entry.agentId) + nameFor(entry.agentId).toHtmlEscaped();
			if (entry.speaker != QLatin1String("assistant") && entry.speaker != QLatin1String("partial")) heading += QStringLiteral(" · ") + nameFor(entry.agentId).toHtmlEscaped();
			out += QStringLiteral("### %1\n\n%2\n\n").arg(heading, entry.text);
		}
		const QString live = m_live.isEmpty() ? tr("Working…") : m_live;
		if (!m_activeId.isEmpty() && team) out += turn(m_activeId) + live + QStringLiteral("\n");
		else if (!m_activeId.isEmpty() && m_activeId == id) out += QStringLiteral("### %1%2\n\n%3\n").arg(mark(m_activeId), nameFor(m_activeId).toHtmlEscaped(), live);
		if (out.isEmpty()) out = tr("Assign a task and start an agent. Its responses appear here; you can send follow-ups and forward results to another agent.");
		return out;
	};
	for (auto *browser : { m_chat, m_team }) {
		auto *scroll = browser->verticalScrollBar();
		const bool atEnd = scroll->maximum() - scroll->value() < 40;
		const int previous = scroll->value();
		browser->document()->setMarkdown(markdown(browser == m_team), QTextDocument::MarkdownFeatures { QTextDocument::MarkdownDialectGitHub, QTextDocument::MarkdownNoHTML });
		// setMarkdown() clears document resources, so the avatars are added after it.
		static const QColor tints[] { QColor(0x4c8df6), QColor(0x3bb273), QColor(0xf08a24), QColor(0x9b6bdf), QColor(0xe0525b), QColor(0x1fa9a5) };
		for (int i = 0; i < 6; ++i) browser->document()->addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("ryte-avatar:%1").arg(i)), RYTE_THEME.pixmap(QStringLiteral("agent"), 16, tints[i]));
		browser->document()->addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("ryte-avatar:you")), RYTE_THEME.pixmap(QStringLiteral("user"), 16));
		browser->document()->markContentsDirty(0, browser->document()->characterCount());
		browser->applyReadableFormat();
		scroll->setValue(atEnd ? scroll->maximum() : previous);
	}
}

void AgentWorkspace::probe(const QString &backend)
{
	if (m_closing || m_probes.value(backend) || !Settings::boolValue("ai.enabled")) return;
	const auto *cli = AiCli::find(backend);
	const QString exe = cli ? AiCli::executable(*cli) : QString();
	if (exe.isEmpty()) { m_connections[backend] = tr("Not installed — connect to install %1").arg(cliName(backend)); refreshState(); return; }
	const auto args = AgentWork::statusArguments(backend);
	if (args.isEmpty()) {
		if (!m_connections.value(backend).startsWith(tr("Connected"))) m_connections[backend] = tr("CLI installed. Sign in with Google; connection is verified by the first successful request.");
		refreshState(); return;
	}
	m_connections[backend] = tr("Checking connection…"); refreshState();
	auto *process = new QProcess(this);
	m_probes[backend] = process;
	process->setProcessEnvironment(Env::environment());
	process->setWorkingDirectory(m_folder.isEmpty() ? QDir::homePath() : m_folder);
	const auto finish = [this, backend, process](bool ok) {
		if (m_probes.value(backend) != process) return;
		m_probes.remove(backend);
		QString status = ok ? tr("Connected — official CLI account") : tr("Sign-in required. Use Connect Account.");
		if (ok && backend == QLatin1String("claude")) {
			const QByteArray output = process->readAllStandardOutput();
			const auto object = QJsonDocument::fromJson(output).object();
			if (!AgentWork::claudeAuthenticated(output)) status = tr("Sign-in required. Use Connect Account.");
			else {
				const QString email = object.value("email").toString().left(200);
				if (!email.isEmpty()) status += QStringLiteral(" · ") + email;
				const QString method = object.value("authMethod").toString();
				if (!method.isEmpty()) status += QStringLiteral(" · ") + method;
			}
		}
		if (status == tr("Sign-in required. Use Connect Account.")) m_needsLogin.insert(backend);
		else m_needsLogin.remove(backend);
		m_connections[backend] = status;
		process->deleteLater(); refreshState();
	};
	connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) { finish(code == 0 && status == QProcess::NormalExit); });
	connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) { if (error == QProcess::FailedToStart) finish(false); });
	QTimer::singleShot(10000, process, [process] { if (process->state() != QProcess::NotRunning) process->kill(); });
	process->start(exe, args);
}

void AgentWorkspace::connectAccount()
{
	AiCli::invalidateExecutables();
	const auto *a = selected();
	if (!a || !Settings::boolValue("ai.enabled") || m_runner.busy()) return;
	if (m_login) { m_login->raise(); m_login->activateWindow(); return; }
	const auto *cli = AiCli::find(a->backend); if (!cli) return;
	const QString backend = a->backend;
	const QString exe = AiCli::executable(*cli);
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(tr("Connect %1").arg(cli->name));
	const QRect screen = window()->screen()->availableGeometry();
	dialog->resize(qMin(820, screen.width() - 32), qMin(550, screen.height() - 64));
	const QPoint center = window()->mapToGlobal(window()->rect().center());
	dialog->move(qBound(screen.left() + 16, center.x() - dialog->width() / 2, screen.right() - dialog->width() - 15),
		qBound(screen.top() + 16, center.y() - dialog->height() / 2, screen.bottom() - dialog->height() - 15));
	m_login = dialog;
	auto *layout = new QVBoxLayout(dialog);
	auto *intro = new QLabel(exe.isEmpty() ? tr("%1 is not installed. Install the official CLI, then connect your account.").arg(cli->name)
		: tr("Complete the provider's official sign-in below. A browser may open to choose your account. RYTE does not collect passwords or session tokens."), dialog);
	intro->setWordWrap(true); layout->addWidget(intro);
	auto *terminal = new TerminalWidget(dialog);
	layout->addWidget(terminal, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
	auto *docs = buttons->addButton(tr("Official Documentation"), QDialogButtonBox::HelpRole);
	connect(docs, &QPushButton::clicked, dialog, [url = cli->docs] { QDesktopServices::openUrl(QUrl(url)); });
	if (exe.isEmpty()) {
		auto *install = buttons->addButton(tr("Install Official CLI"), QDialogButtonBox::ActionRole);
		connect(install, &QPushButton::clicked, dialog, [this, terminal, install, cli, intro, backend] {
			install->setEnabled(false);
			intro->setText(tr("Installing %1. Close this window when finished, then connect again.").arg(cli->name));
			terminal->runCommand(cli->install, QDir::homePath());
			connect(terminal, &TerminalWidget::commandFinished, this, [this, backend](const QString &, int) { AiCli::invalidateExecutables(); probe(backend); });
		});
	} else {
		auto *done = buttons->addButton(tr("Sign-in Finished · Check"), QDialogButtonBox::AcceptRole);
		connect(done, &QPushButton::clicked, dialog, [this, backend, dialog] { if (backend == QLatin1String("gemini")) m_needsLogin.remove(backend); probe(backend); dialog->close(); });
	}
	connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
	layout->addWidget(buttons);
	connect(terminal, &TerminalWidget::commandFinished, this, [this, backend](const QString &, int) { AiCli::invalidateExecutables(); probe(backend); });
	connect(terminal, &TerminalWidget::openUrlRequested, dialog, [](const QString &address) {
		const QUrl url(address); if (url.scheme() == QLatin1String("https") || (url.scheme() == QLatin1String("http") && (url.host() == QLatin1String("localhost") || url.host() == QLatin1String("127.0.0.1")))) QDesktopServices::openUrl(url);
	});
	dialog->show();
	const QString workingFolder = m_folder.isEmpty() ? QDir::homePath() : m_folder;
	if (!exe.isEmpty()) QTimer::singleShot(0, terminal, [terminal, exe, backend, workingFolder] {
		terminal->runCommand(AiCli::shellCommand(exe, AgentWork::loginArguments(backend), Env::isWindows()), workingFolder);
		terminal->focusInput();
	});
}

void AgentWorkspace::forwardResult()
{
	const auto *a = selected(); if (!a || m_runner.busy()) return;
	QString result;
	for (auto it = m_history.crbegin(); it != m_history.crend(); ++it) if (it->agentId == a->id && it->speaker == QLatin1String("assistant")) { result = it->text; break; }
	if (result.isEmpty()) { showError(tr("This agent has no result to forward yet.")); return; }
	QStringList names, ids;
	for (const auto &other : m_agents) if (other.id != a->id) { names << other.name + QStringLiteral(" · ") + other.id.left(6); ids << other.id; }
	if (ids.isEmpty()) { showError(tr("Add another agent to receive the result.")); return; }
	bool ok = false;
	const QString target = QInputDialog::getItem(this, tr("Forward Result"), tr("Send the result to:"), names, 0, false, &ok);
	if (!ok) return;
	const QString name = a->name;
	const QString id = ids.value(names.indexOf(target));
	for (int i = 0; i < m_list->topLevelItemCount(); ++i) if (m_list->topLevelItem(i)->data(0, Qt::UserRole).toString() == id) m_list->setCurrentItem(m_list->topLevelItem(i));
	enqueue(false, tr("Review this result from %1 and carry out your own assignment:\n\n%2").arg(name, result.left(24000)));
}
