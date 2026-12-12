// The AI chat in the side bar, the AI menu, API keys, MCP servers and AI command-line tools.

#include "ui/MainWindow.h"
#include "office/common/Scriptable.h"

#include "ai/AiChatPanel.h"
#include "ai/AgentWorkspace.h"
#include "ui/EditorGroup.h"
#include "ai/AiClient.h"
#include "ai/AiSuggestModel.h"
#include "ai/McpClient.h"
#include "core/Secrets.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "studio/pixel/PixelEditor.h"
#include "studio/ui/UiDesigner.h"
#include "ui/ActivityBar.h"
#include "ui/FileActions.h"
#include "ui/Toast.h"

#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QPointer>
#include <QTimer>

void MainWindow::setupAi()
{
	m_aiPanel = new AiChatPanel(m_sideStack);
	m_aiPanelIndex = m_activityBar->addItem(QStringLiteral("sparkle"), tr("AI Chat (Ctrl+Alt+A)"));
	m_sideStack->insertWidget(m_aiPanelIndex, m_aiPanel);
	m_aiPanel->setContextProvider([this] {
		AiChatPanel::Context c;
		c.folders = Workspace::paths();
		if (c.folders.isEmpty() && !m_root.isEmpty()) {
			c.folders << m_root;
		}
		if (auto *code = currentCodeTab()) {
			c.file = code->filePath();
			c.language = code->editor()->language().name;
			c.selection = code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
		}
		EditorTab *tab = currentTab();
		c.studio = studioOf(tab);
		if (auto *ui = qobject_cast<UiDesigner *>(tab)) {
			c.studioContext = ui->aiContext();
			QPointer<UiDesigner> target(ui);
			c.applyUi = [target](const QJsonObject &changes, bool dryRun, QStringList *summary, QString *error) {
				if (!target) {
					*error = QStringLiteral("The UI design was closed.");
					return false;
				}
				return target->applyAiChanges(changes, dryRun, summary, error);
			};
		} else if (auto *pixel = qobject_cast<PixelEditor *>(tab)) {
			c.studioContext = pixel->aiContext();
		}
		if (auto *scriptable = dynamic_cast<Scriptable *>(tab)) {
			QPointer<EditorTab> target(tab);
			c.studioKind = scriptable->scriptKind();
			c.studioTitle = tab->title();
			c.studioState = [target](const QJsonObject &query) {
				auto *s = target ? dynamic_cast<Scriptable *>(target.data()) : nullptr;
				return s ? s->scriptState(query) : QJsonObject();
			};
			c.studioApply = [target](const QJsonObject &operations, QJsonObject *result, QString *error) {
				auto *s = target ? dynamic_cast<Scriptable *>(target.data()) : nullptr;
				if (!s) {
					*error = QStringLiteral("The editor was closed.");
					return false;
				}
				return s->scriptApply(operations, result, error);
			};
		}
		c.studioCreate = [this](const QString &kind, const QString &path, int width, int height, QString *error) {
			if (kind == QLatin1String("image")) {
				addTab(new PixelEditor(QString(), QSize(qBound(1, width, 4096), qBound(1, height, 4096)), m_activeGroup)); // saved where the user chooses
				return true;
			}
			bool ok = false;
			handleStudioRequest(QStringLiteral("ryte/studio/create"), QJsonObject { { QStringLiteral("kind"), kind }, { QStringLiteral("path"), path } },
				[&ok, error](const QJsonValue &, const QString &e) {
					ok = e.isEmpty();
					*error = e;
				});
			return ok;
		};
		return c;
	});
	connect(m_aiPanel, &AiChatPanel::workspaceRequested, this, &MainWindow::openAgentWorkspace);
	connect(m_aiPanel, &AiChatPanel::openSettingsRequested, this, [this](const QString &key) { openSettingsAt(key); });
	connect(m_aiPanel, &AiChatPanel::setApiKeyRequested, this, &MainWindow::setAiApiKey);
	connect(m_aiPanel, &AiChatPanel::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Error : Toast::Info); });
	connect(m_aiPanel, &AiChatPanel::diffRequested, this,
		[this](const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, const QString &rightLabel, const QString &rightText) {
			openDiff(title, leftLabel, leftText, path, rightLabel, rightText, false);
		});
	connect(m_aiPanel, &AiChatPanel::openFileRequested, this, [this](const QString &path) { openFile(path); });

	const auto applyEnabled = [this] { m_activityBar->setItemVisible(m_aiPanelIndex, Settings::boolValue("ai.enabled")); };
	applyEnabled();
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [applyEnabled](const QString &key) {
		if (key == QLatin1String("ai.enabled")) {
			applyEnabled();
		}
		if (key == QLatin1String("ai.enabled") || key == QLatin1String("ai.mcp.servers")) {
			McpManager::instance().reload();
		}
	});
	// MCP servers start once the window is up, so a slow server never delays opening RYTE.
	QTimer::singleShot(1500, this, [] { McpManager::instance().reload(); });

	// The AI menu, before Help.
	QMenuBar *bar = menuBar();
	auto *menu = new QMenu(tr("&AI"), bar);
	QAction *helpMenu = nullptr;
	for (QAction *a : bar->actions()) {
		if (a->menu() && a->text() == tr("&Help")) {
			helpMenu = a;
		}
	}
	bar->insertMenu(helpMenu, menu);
	const auto whenOn = [this](std::function<void()> fn) {
		return [this, fn] {
			if (!Settings::boolValue("ai.enabled")) {
				notify(tr("AI features are turned off in Settings › AI."), Toast::Warning);
				return;
			}
			fn();
		};
	};
	addCommand(menu, QT_TR_NOOP("AI: Open Agent Workspace"), QKeySequence(), whenOn([this] { openAgentWorkspace(); }), QStringLiteral("project"));
	addCommand(menu, QT_TR_NOOP("AI: Open Chat"), QKeySequence(tr("Ctrl+Alt+A")), whenOn([this] {
		showSidePanel(m_aiPanelIndex);
		m_aiPanel->focusInput();
	}), QStringLiteral("sparkle"));
	addCommand(menu, QT_TR_NOOP("AI: New Chat"), QKeySequence(), whenOn([this] {
		showSidePanel(m_aiPanelIndex);
		m_aiPanel->newChat();
		m_aiPanel->focusInput();
	}), QStringLiteral("plus"));
	addCommand(menu, QT_TR_NOOP("AI: Explain the Selection"), QKeySequence(), whenOn([this] {
		showSidePanel(m_aiPanelIndex);
		m_aiPanel->ask(tr("Explain the selected code: what it does, and anything that looks wrong."));
	}), QStringLiteral("info"));
	addCommand(menu, QT_TR_NOOP("AI: Fix the Selection"), QKeySequence(), whenOn([this] {
		showSidePanel(m_aiPanelIndex);
		m_aiPanel->ask(tr("Find the bugs in the selected code and show a corrected version."));
	}), QStringLiteral("bug"));
	addCommand(menu, QT_TR_NOOP("Build Agent: Build and Fix with AI"), QKeySequence(), whenOn([this] { startBuildAgent(); }), QStringLiteral("build"));
	addCommand(menu, QT_TR_NOOP("Build Agent: Stop"), QKeySequence(), [this] {
		if (m_buildAgentRound > 0) stopBuildAgent(tr("Stopped."), Toast::Info);
	}, QStringLiteral("stop"));
	menu->addSeparator();
	addCommand(menu, QT_TR_NOOP("AI: Set API Key…"), QKeySequence(), [this] { setAiApiKey(QString()); }, QStringLiteral("shield"));
	menu->addSeparator();
	setupAiCli(menu); // Claude Code, Codex, Gemini CLI… in terminals, with a worktree each
	addCommand(menu, QT_TR_NOOP("AI: Choose Inline Suggestion Model…"), QKeySequence(), [this] { AiSuggestModel::choose(this); }, QStringLiteral("sparkle"));
	addCommand(menu, QT_TR_NOOP("AI: Edit System Prompt"), QKeySequence(), [this] { openSettingsAt(QStringLiteral("ai.chat.systemPrompt")); }, QStringLiteral("settings"));
	addCommand(menu, QT_TR_NOOP("AI: Open Skills Folder"), QKeySequence(), [this] {
		const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/skills");
		QDir().mkpath(dir);
		FileActions::reveal(dir);
	}, QStringLiteral("folder-open"));
	addCommand(menu, QT_TR_NOOP("AI: Open Commands Folder"), QKeySequence(), [this] {
		const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/commands");
		QDir().mkpath(dir);
		FileActions::reveal(dir);
	}, QStringLiteral("folder-open"));
	addCommand(menu, QT_TR_NOOP("AI: Restart MCP Servers"), QKeySequence(), whenOn([this] {
		McpManager::instance().reload();
		notify(tr("Restarting %n MCP server(s)", nullptr, int(McpManager::instance().servers().size())));
	}), QStringLiteral("restart"));
	menu->addSeparator();
	addCommand(menu, QT_TR_NOOP("AI: Open Claude Code in Terminal"), QKeySequence(), whenOn([this] { runAiCli(QStringLiteral("Claude Code")); }), QStringLiteral("terminal"));
	addCommand(menu, QT_TR_NOOP("AI: Open Gemini CLI in Terminal"), QKeySequence(), whenOn([this] { runAiCli(QStringLiteral("Gemini CLI")); }), QStringLiteral("terminal"));
	addCommand(menu, QT_TR_NOOP("AI: Open Codex CLI in Terminal"), QKeySequence(), whenOn([this] { runAiCli(QStringLiteral("Codex CLI")); }), QStringLiteral("terminal"));
	addCommand(menu, QT_TR_NOOP("AI: Open an AI Tool in Terminal…"), QKeySequence(), whenOn([this] { runAiCli(QString()); }), QStringLiteral("terminal"));
	menu->addSeparator();
	addCommand(menu, QT_TR_NOOP("AI: Settings"), QKeySequence(), [this] { openSettingsAt(QStringLiteral("ai.")); }, QStringLiteral("settings"));
}

void MainWindow::setAiApiKey(const QString &providerId)
{
	QString id = providerId;
	const QList<Ai::Provider> all = Ai::providers();
	if (id.isEmpty()) {
		QStringList names;
		for (const Ai::Provider &p : all) {
			if (p.needsKey) {
				names << p.name;
			}
		}
		bool ok = false;
		const QString name = QInputDialog::getItem(this, tr("Set API Key"), tr("Provider:"), names, 0, false, &ok);
		if (!ok) {
			return;
		}
		for (const Ai::Provider &p : all) {
			if (p.name == name) {
				id = p.id;
			}
		}
	}
	const Ai::Provider p = Ai::provider(id);
	bool ok = false;
	const QString key = QInputDialog::getText(this, tr("API Key for %1").arg(p.name),
		tr("Paste the key. It is kept in the %1, not in settings.json. Leave empty to remove it%2.")
			.arg(Secrets::storeName(), p.keyEnv.isEmpty() ? QString() : tr(" (then %1 is used when set)").arg(p.keyEnv)),
		QLineEdit::Password, QString(), &ok)
							  .trimmed();
	if (!ok) {
		return;
	}
	if (!Secrets::set(Ai::keychainName(p), key)) {
		notify(tr("Could not save the key in the %1.").arg(Secrets::storeName()), Toast::Error);
		return;
	}
	notify(key.isEmpty() ? tr("Removed the API key for %1").arg(p.name) : tr("Saved the API key for %1").arg(p.name), Toast::Success);
}

void MainWindow::runAiCli(const QString &name)
{
	const QJsonArray tools = QJsonArray::fromVariantList(Settings::value(QStringLiteral("ai.cli.tools")).toList());
	QJsonObject tool;
	if (name.isEmpty()) {
		QStringList names;
		for (const QJsonValue &v : tools) {
			names << v.toObject().value(QStringLiteral("name")).toString();
		}
		bool ok = false;
		const QString picked = QInputDialog::getItem(this, tr("AI Tool"), tr("Open in the terminal:"), names, 0, false, &ok);
		if (!ok) {
			return;
		}
		return runAiCli(picked);
	}
	for (const QJsonValue &v : tools) {
		if (v.toObject().value(QStringLiteral("name")).toString() == name) {
			tool = v.toObject();
		}
	}
	const QString command = tool.value(QStringLiteral("command")).toString();
	if (command.isEmpty()) {
		notify(tr("%1 is not in Settings › AI › AI Command-Line Tools.").arg(name), Toast::Warning);
		return;
	}
	const QString cwd = m_root.isEmpty() ? QDir::homePath() : m_root;
	if (!QStandardPaths::findExecutable(command.section(QLatin1Char(' '), 0, 0)).isEmpty()) {
		runInTerminal(command, cwd);
		return;
	}
	const QString install = tool.value(QStringLiteral("install")).toString();
	if (install.isEmpty()) {
		QMessageBox::information(this, name, tr("%1 is not installed (no \"%2\" command was found).").arg(name, command));
		return;
	}
	const QString needs = install.section(QLatin1Char(' '), 0, 0); // npm, pip, brew …
	if (QStandardPaths::findExecutable(needs).isEmpty()) {
		QMessageBox::information(this, name,
			tr("%1 is not installed, and it cannot be installed automatically because \"%2\" is missing.\n\n"
			   "Install %2 first (for npm: Node.js from https://nodejs.org), then run:\n\n%3")
				.arg(name, needs, install));
		return;
	}
	if (QMessageBox::question(this, name, tr("%1 is not installed. Install it now?\n\n%2").arg(name, install), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
		!= QMessageBox::Yes) {
		return;
	}
	runInTerminal(install + QStringLiteral(" && ") + command, cwd);
}

void MainWindow::openAgentWorkspace()
{
	if (!Settings::boolValue("ai.enabled")) {
		notify(tr("AI features are turned off in Settings › AI."), Toast::Warning);
		return;
	}
	// Give the task workspace enough vertical room; terminals remain available through Toggle Panel.
	setPanelVisible(false);
	const QString folder = m_root.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(m_root).absoluteFilePath());
	for (EditorTab *tab : allTabs()) {
		if (auto *workspace = qobject_cast<AgentWorkspace *>(tab); workspace && workspace->folder() == folder) {
			setActiveGroup(groupOf(tab));
			m_activeGroup->setCurrentWidget(tab);
			return;
		}
	}
	auto *workspace = new AgentWorkspace(folder, m_activeGroup);
	connect(workspace, &AgentWorkspace::diffRequested, this, [this](const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, bool exists) {
		openDiff(title, leftLabel, leftText, path, QFileInfo(path).fileName(), QString(), exists);
	});
	addTab(workspace);
}
