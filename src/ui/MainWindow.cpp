#include "ui/ArchiveViewer.h"
#include "ui/MainWindow.h"
#include "collab/RtcTunnel.h"
#include "log/Log.h"
#include "remote/ExecTarget.h"

#include "editor/CompletionBridge.h"

#include "extensions/ExtensionManager.h"

#include "core/Diagnostics.h"
#include "core/FileSearch.h"
#include "core/Hangul.h"
#include "core/Workspace.h"
#include "project/RyProject.h"
#include "office/viewers/Viewers.h"
#include "office/document/DocumentEditor.h"
#include "office/sheet/SheetEditor.h"
#include "office/slides/SlideEditor.h"
#include "office/model3d/ModelEditor.h"
#include "office/cad/DrawingEditor.h"
#include "media/audio/AudioEditor.h"
#include "media/video/VideoEditor.h"
#include "studio/game/SceneEditor.h"
#include "studio/shader/ShaderEditor.h"
#include "studio/flow/FlowEditor.h"
#include "studio/pixel/PixelEditor.h"
#include "studio/ui/UiDesigner.h"
#include "editor/Snippets.h"
#include "explorer/SearchEditorTab.h"
#include "debug/DebugConsole.h"
#include "debug/DebugManager.h"
#include "debug/DebugPanel.h"
#include "debug/DebugToolbar.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/ImageViewer.h"
#include "editor/Languages.h"
#include "editor/MarkdownPreview.h"
#include "explorer/ExplorerPanel.h"
#include "explorer/SearchPanel.h"
#include "fontview/FontViewer.h"
#include "git/GitPanel.h"
#include "git/GitService.h"
#include "lsp/LanguageServers.h"
#include "project/ProjectPanel.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeEditor.h"
#include "theme/FileIconTheme.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/DropOverlay.h"
#include "ui/EditorGroup.h"
#include "ui/EditorSplitter.h"
#include "ui/HierarchyPanel.h"
#include "ui/OutlinePanel.h"
#include "ui/OpenEditorsView.h"
#include "ui/TimelineView.h"
#include "ui/ProblemsPanel.h"
#include "ui/ReferencesPanel.h"
#include "ui/SettingsPage.h"
#include "ui/HelpPage.h"
#include "ui/FileActions.h"
#include "ui/KeybindingsPage.h"
#ifdef RYTE_HAS_WEBENGINE
#include "web/BrowserTab.h"
#include "web/HtmlPreview.h"
#include "web/ShaderPreview.h"
#include "web/ShaderSource.h"
#include "web/WebEngine.h"
#endif
#include "ui/FileAssociationsDialog.h"
#include "core/FileAssociations.h"
#include "editor/BinaryNotice.h"
#include "data/HexEditor.h"
#include "reverse/BinaryView.h"
#include "testing/TestingPanel.h"
#ifdef RYTE_HAS_SQL
#include "sql/SqliteViewer.h"
#include "notebook/NotebookEditor.h"
#include "pcap/PcapView.h"
#endif
#include "editor/OpenAsNotice.h"
#include "editor/DiffView.h"
#ifdef RYTE_HAS_PDF
#include "pdf/PdfViewer.h"
#endif
#ifdef RYTE_HAS_MULTIMEDIA
#include "media/player/MediaViewer.h"
#endif
#include "ui/Toast.h"
#include "ui/WelcomePage.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSaveFile>
#include <QSettings>
#include <climits>
#include <QtConcurrent>

#include "core/Env.h"
#include "core/InputSource.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "core/Tasks.h"
#include "core/TextCodec.h"
#include "python/PythonEnv.h"
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

#include "ui/MainWindowPanels.h"

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent)
{
	setObjectName(QStringLiteral("RyteMain"));
	setWindowTitle(QStringLiteral("RYTE"));
#ifndef Q_OS_MACOS
	setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));
#endif
	setAcceptDrops(true);
	qApp->installEventFilter(this);
	m_dropOverlay = new DropOverlay(this);
	// Leaving one child widget for another inside the same group sends a leave right before the
	// next enter; hiding a moment later avoids flicker.
	m_dropOverlayHide.setSingleShot(true);
	m_dropOverlayHide.setInterval(60);
	connect(&m_dropOverlayHide, &QTimer::timeout, m_dropOverlay, &QWidget::hide);
	if (const QScreen *screen = QGuiApplication::primaryScreen()) {
		const QRect avail = screen->availableGeometry();
		resize(qMin(1440, int(avail.width() * 0.88)), qMin(900, int(avail.height() * 0.88)));
		move(avail.center() - rect().center());
	}

	QSettings s;
	m_sidebarSide = Settings::stringValue("workbench.sideBar.location") == QLatin1String("right") ? Side::Right : Side::Left;
	const QString panel = Settings::stringValue("workbench.panel.defaultLocation");
	m_panelPosition = panel == QLatin1String("left") ? PanelPosition::Left : panel == QLatin1String("right") ? PanelPosition::Right : PanelPosition::Bottom;
	m_sidebarVisible = s.value(QStringLiteral("layout/sidebarVisible"), true).toBool();
	m_secondaryVisible = s.value(QStringLiteral("layout/secondaryVisible"), false).toBool();
	m_panelVisible = Settings::boolValue("workbench.panel.openOnStart") || s.value(QStringLiteral("layout/panelVisible"), true).toBool();
	m_activityVisible = Settings::boolValue("workbench.activityBar.visible");
	m_statusVisible = Settings::boolValue("workbench.statusBar.visible");
	m_sidebarWidth = s.value(QStringLiteral("layout/sidebarWidth"), 280).toInt();
	m_secondaryWidth = s.value(QStringLiteral("layout/secondaryWidth"), 260).toInt();
	m_panelSize = s.value(QStringLiteral("layout/panelSize"), 260).toInt();

	DecoratedTabBar::previewProvider() = [this](QWidget *page) { return tabPreviewHtml(page); };
	buildLayout();
	buildMenus();
	buildStatusBar();
	wireTerminalFeatures();
	wireGitFeatures();
	wireUndoToasts();
	connect(m_problems, &ProblemsPanel::searchRequested, this, &MainWindow::searchErrorOnWeb);
	connect(m_problems, &ProblemsPanel::compressRequested, this, &MainWindow::compressAsset);
	wireHelpFeatures();
	wireExtras();
	wireBig();
	QTimer::singleShot(3000, this, &MainWindow::recommendHangulFont);
	setupExtensions();
	setupAi();
	applyLayout();

	auto &servers = LanguageServers::instance();
	connect(&servers, &LanguageServers::logMessage, this, &MainWindow::appendOutput);
	connect(&servers, &LanguageServers::notify, this, [this](const QString &m) { notify(m); });
	connect(&Diagnostics::instance(), &Diagnostics::changed, m_problems, &ProblemsPanel::setDiagnostics);
	connect(&servers, &LanguageServers::statusChanged, this, &MainWindow::updateStatus);
	connect(&servers, &LanguageServers::clientReady, this, [this](const QString &, LspClient *client) {
		connect(client, &LspClient::applyEditRequested, this, &MainWindow::applyWorkspaceEdit, Qt::UniqueConnection);
	});

	auto &git = GitService::instance();
	connect(&git, &GitService::output, this, &MainWindow::appendOutput);
	connect(&git, &GitService::statusChanged, this, &MainWindow::updateStatus);
	connect(&git, &GitService::operationFinished, this, [this](const QString &op, bool ok, const QString &msg) {
		gitOperationFinished(op, ok, msg);
	});

	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		const int gap = RYTE_THEME.theme().panelGap;
		m_backdrop->layout()->setContentsMargins(gap, 0, gap, 0);
		m_backdrop->layout()->setSpacing(gap);
		m_row->setSpacing(gap);
		m_hSplit->setHandleWidth(gap);
		m_vSplit->setHandleWidth(gap);
		m_editorSplit->setHandleWidth(gap);
		for (QSplitter *nested : m_editorSplit->findChildren<QSplitter *>()) {
			if (dynamic_cast<EditorSplitter *>(nested)) {
				nested->setHandleWidth(gap);
			}
		}
		setWindowOpacity(RYTE_THEME.theme().windowOpacity);
		for (EditorTab *tab : allTabs()) {
			if (QTabWidget *g = groupOf(tab)) {
				g->setTabIcon(g->indexOf(tab), tabIcon(tab));
			}
		}
		updateLayoutButtons();
		applyWindowChrome();
		updateStatus();
	});

	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		for (QTabWidget *g : m_groups) {
			if (now && g->isAncestorOf(now)) {
				setActiveGroup(g);
				return;
			}
		}
	});

	connect(Settings::notifier(), &Settings::Notifier::changed, this, &MainWindow::applyWorkbenchSettings);
	ExecTarget::setEnabled(Settings::boolValue("run.onRemoteHost"));
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("run.onRemoteHost")) {
			ExecTarget::setEnabled(Settings::boolValue("run.onRemoteHost"));
			restartLanguageServersForTarget();
		}
	});
	connect(m_problems, &ProblemsPanel::countsChanged, this, [this] {
		const int errors = m_problems->errorCount();
		if (Settings::boolValue("problems.autoReveal") && errors > m_lastErrorCount) {
			showBottomTab(ProblemsTab);
		}
		m_lastErrorCount = errors;
	});

	m_backupTimer.setSingleShot(true);
	m_backupTimer.setInterval(1500);
	connect(&m_backupTimer, &QTimer::timeout, this, &MainWindow::writeBackups);
	m_scratchTimer.setSingleShot(true);
	m_scratchTimer.setInterval(700);
	connect(&m_scratchTimer, &QTimer::timeout, this, &MainWindow::saveScratches);

	m_autoSaveTimer.setSingleShot(true);
	m_autoSaveTimer.setInterval(1000);
	connect(&m_autoSaveTimer, &QTimer::timeout, this, [this] {
		// Not in the middle of a Korean syllable or while picking a suggestion.
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab); code && code->editor()->hasFocus()
				&& (code->editor()->isComposing() || code->editor()->isSuggestOpen())) {
				m_autoSaveTimer.start(600);
				return;
			}
		}
		for (EditorTab *tab : allTabs()) {
			if (tab->isModified() && !tab->filePath().isEmpty()) {
				tab->save();
			}
		}
	});
	connect(qApp, &QApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
		const QString autoSave = Settings::stringValue("files.autoSave");
		if (state != Qt::ApplicationActive && (autoSave == QLatin1String("onFocusChange") || autoSave == QLatin1String("onWindowChange"))) {
			m_autoSaveTimer.start(0);
		}
		if (state == Qt::ApplicationActive) {
			GitService::instance().scheduleRefresh();
			syncRemoteNow(false); // the server may have changed while RYTE was in the background
		}
	});

	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *old, QWidget *) {
		// "onFocusChange": save when an editor loses focus.
		if (qobject_cast<CodeEditor *>(old) && Settings::stringValue("files.autoSave") == QLatin1String("onFocusChange")) {
			m_autoSaveTimer.start(0);
		}
	});

	const QByteArray geometry = s.value(QStringLiteral("window/geometry")).toByteArray();
	if (!geometry.isEmpty()) {
		restoreGeometry(geometry);
	}
	if (Settings::boolValue("window.restoreFullscreen") && s.value(QStringLiteral("window/fullscreen")).toBool()) {
		QTimer::singleShot(0, this, [this] { showFullScreen(); });
	}
	setWindowOpacity(RYTE_THEME.theme().windowOpacity);
	applyWorkbenchSettings(QString());
	initLogging();
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

QAction *MainWindow::addCommand(QMenu *menu, const char *id, const QKeySequence &shortcut, std::function<void()> fn, const QString &icon)
{
	// The untranslated text is the command's id (keybindings.json, Keyboard Shortcuts).
	QAction *action = menu->addAction(tr(id));
	action->setProperty("commandId", QString::fromUtf8(id));
	action->setProperty("defaultKeys", QVariant::fromValue(shortcut.isEmpty() ? QList<QKeySequence>() : QList<QKeySequence> { shortcut }));
	action->setShortcutContext(Qt::ApplicationShortcut);
	if (!icon.isEmpty()) {
		action->setData(icon);
	}
	connect(action, &QAction::triggered, this, [this, fn, id] {
		m_recentCommands.removeAll(QString::fromUtf8(id));
		m_recentCommands.prepend(QString::fromUtf8(id));
		while (m_recentCommands.size() > 8) {
			m_recentCommands.removeLast();
		}
		fn();
		noteCommandUsed(QString::fromUtf8(id));
	});
	addAction(action);
	m_commands << action;
	Keybindings::apply(action);
	return action;
}

QAction *MainWindow::addEditorCommand(QMenu *menu, const char *id, const char *editorKeys, std::function<void()> fn, const QString &icon)
{
	// The key is handled inside the editor; the action only carries user keybindings.
	QAction *action = addCommand(menu, id, QKeySequence(), fn, icon);
	action->setProperty("editorKeys", QVariant::fromValue(QList<QKeySequence> { QKeySequence(QString::fromLatin1(editorKeys)) }));
	Keybindings::apply(action);
	return action;
}

void MainWindow::buildStatusBar()
{
	m_statusBar = new QFrame(m_backdrop);
	m_statusBar->setObjectName(QStringLiteral("StatusBar"));
	m_statusBar->setFixedHeight(26);
	auto *layout = new QHBoxLayout(m_statusBar);
	layout->setContentsMargins(6, 0, 6, 0);
	layout->setSpacing(2);

	m_branchStatus = new QToolButton(m_statusBar);
	m_branchStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_branchStatus->setIconSize(QSize(14, 14));
	m_problemStatus = new QToolButton(m_statusBar);
	m_problemStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_problemStatus->setIconSize(QSize(14, 14));
	m_cursorStatus = new QLabel(m_statusBar);
	m_indentStatus = new QToolButton(m_statusBar);
	m_indentStatus->setToolTip(tr("Select Indentation"));
	m_eolStatus = new QToolButton(m_statusBar);
	m_eolStatus->setToolTip(tr("Select End of Line Sequence"));
	m_languageStatus = new QToolButton(m_statusBar);
	m_languageStatus->setToolTip(tr("Select Language Mode"));
	m_lspStatus = new QLabel(m_statusBar);
	m_themeStatus = new QToolButton(m_statusBar);
	m_themeStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_themeStatus->setIconSize(QSize(14, 14));
	m_pythonStatus = new QToolButton(m_statusBar);
	m_pythonStatus->setToolTip(tr("Select Python Interpreter"));
	m_pythonStatus->hide();
	m_backStatus = new QToolButton(m_statusBar);
	m_backStatus->setToolTip(tr("Back to where you were before going to the definition"));
	m_backStatus->hide();
	m_backStatusTimer.setSingleShot(true);
	m_backStatusTimer.setInterval(8000);
	connect(&m_backStatusTimer, &QTimer::timeout, m_backStatus, &QWidget::hide);
	connect(m_backStatus, &QToolButton::clicked, this, [this] {
		m_backStatus->hide();
		openFile(m_backStatus->property("rytePath").toString(), m_backStatus->property("ryteLine").toInt(), 0);
	});
	m_cursorStatus->setCursor(Qt::PointingHandCursor);
	m_cursorStatus->setToolTip(tr("Go to Line (Ctrl+G)"));
	m_autoCloseStatus = new QToolButton(m_statusBar);
	m_autoCloseStatus->setCheckable(true);
	m_autoCloseStatus->setText(QStringLiteral("{ }"));
	m_encodingStatus = new QToolButton(m_statusBar);
	m_encodingStatus->setText(QStringLiteral("UTF-8"));
	m_encodingStatus->setToolTip(tr("Select Encoding"));
	auto *encoding = m_encodingStatus;

	m_debugStatus = new QLabel(m_statusBar);
	m_debugStatus->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("warning").name()));
	m_debugStatus->hide();
	layout->addWidget(m_branchStatus);
	layout->addWidget(m_problemStatus);
	layout->addWidget(m_debugStatus);
	layout->addWidget(m_backStatus);
	layout->addStretch();
	layout->addWidget(m_cursorStatus);
	layout->addWidget(m_autoCloseStatus);
	layout->addWidget(m_indentStatus);
	layout->addWidget(encoding);
	layout->addWidget(m_eolStatus);
	layout->addWidget(m_languageStatus);
	layout->addWidget(m_pythonStatus);
	layout->addWidget(m_lspStatus);
	layout->addWidget(m_themeStatus);
	buildStatusExtras(layout);
	static_cast<QVBoxLayout *>(m_backdrop->layout())->addWidget(m_statusBar);
	m_statusBar->setVisible(m_statusVisible);

	connect(m_branchStatus, &QToolButton::clicked, this, &MainWindow::checkoutPicker);
	m_branchStatus->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_branchStatus, &QToolButton::customContextMenuRequested, this, [this] { showChangesPopup(); });
	connect(m_problemStatus, &QToolButton::clicked, this, &MainWindow::problemStatusClicked);
	// Brackets and quotes closing themselves, on or off for a moment.
	const auto syncAutoClose = [this] {
		const bool on = Settings::stringValue("editor.autoClosingBrackets") != QLatin1String("never");
		m_autoCloseStatus->setChecked(on);
		m_autoCloseStatus->setToolTip(on ? tr("Auto-closing brackets and quotes: on (click to turn off)") : tr("Auto-closing brackets and quotes: off (click to turn on)"));
		m_autoCloseStatus->setVisible(Settings::boolValue("workbench.statusBar.showAutoClose"));
	};
	syncAutoClose();
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [syncAutoClose](const QString &key) {
		if (key.startsWith(QLatin1String("editor.autoClosing")) || key == QLatin1String("workbench.statusBar.showAutoClose")) {
			syncAutoClose();
		}
	});
	connect(m_autoCloseStatus, &QToolButton::clicked, this, [](bool on) {
		const QString value = on ? QStringLiteral("always") : QStringLiteral("never");
		Settings::setValue(QStringLiteral("editor.autoClosingBrackets"), value);
		Settings::setValue(QStringLiteral("editor.autoClosingQuotes"), value);
	});
	connect(m_themeStatus, &QToolButton::clicked, this, &MainWindow::themePicker);
	connect(m_languageStatus, &QToolButton::clicked, this, &MainWindow::languagePicker);
	connect(m_pythonStatus, &QToolButton::clicked, this, &MainWindow::pythonInterpreterPicker);
	connect(m_indentStatus, &QToolButton::clicked, this, &MainWindow::indentationPicker);
	connect(m_eolStatus, &QToolButton::clicked, this, &MainWindow::lineEndingPicker);
	connect(m_encodingStatus, &QToolButton::clicked, this, &MainWindow::encodingPicker);
	connect(PythonEnv::notifier(), &PythonEnv::Notifier::interpreterChanged, this, &MainWindow::updateStatus);
	updateStatus();
}

void MainWindow::applyWindowChrome()
{
#ifdef Q_OS_WIN
	const HWND hwnd = reinterpret_cast<HWND>(winId());
	const BOOL dark = RYTE_THEME.theme().dark && Settings::boolValue("window.nativeTitleBar") ? TRUE : FALSE;
	DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
	const int round = 2; /* DWMWCP_ROUND */
	DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
	const QColor bg = RYTE_THEME.theme().color("background");
	const COLORREF caption = Settings::boolValue("window.nativeTitleBar") ? RGB(bg.red(), bg.green(), bg.blue()) : 0xFFFFFFFF /* DWMWA_COLOR_DEFAULT */;
	DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
#endif
}

void MainWindow::showEvent(QShowEvent *event)
{
	QMainWindow::showEvent(event);
	applyWindowChrome();
}

void MainWindow::changeEvent(QEvent *event)
{
	QMainWindow::changeEvent(event);
	if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
		GitService::instance().scheduleRefresh();
	}
}

// ---------------------------------------------------------------------------
// Editor groups
// ---------------------------------------------------------------------------

QTabWidget *MainWindow::createGroup()
{
	auto *group = new EditorGroup(m_editorSplit);
	group->setDocumentMode(true);
	// Without this a group's tab bar asks for the width of all its tabs, so a new split
	// next to a busy group came out narrow (and up/down splits need little height).
	group->setMinimumSize(160, 110);
	applyGroupSettings(group);
	group->setElideMode(Qt::ElideMiddle);
	group->tabBar()->setExpanding(false);
	group->tabBar()->setUsesScrollButtons(true);
	group->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);

	auto *actions = new QWidget(group);
	auto *actionsLayout = new QHBoxLayout(actions);
	actionsLayout->setContentsMargins(0, 0, 4, 0);
	actionsLayout->setSpacing(0);
	auto *runButton = new QToolButton(actions);
	runButton->setIcon(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("success")));
	runButton->setToolTip(tr("Run (F5)"));
	// ▾ next to Run: other ways to run, recent runs and tasks.
	auto *runMenu = new QMenu(runButton);
	runButton->setMenu(runMenu);
	runButton->setPopupMode(QToolButton::MenuButtonPopup);
	connect(runMenu, &QMenu::aboutToShow, this, [this, runMenu, group] {
		setActiveGroup(group);
		fillRunMenu(runMenu);
	});
	auto *splitButton = new QToolButton(actions);
	splitButton->setIcon(RYTE_THEME.icon(QStringLiteral("split")));
	splitButton->setToolTip(tr("Split Editor Right (Ctrl+\\)"));
	auto *lockButton = new QToolButton(actions);
	lockButton->setObjectName(QStringLiteral("GroupLock"));
	lockButton->setIcon(RYTE_THEME.icon(QStringLiteral("lock")));
	connect(&RYTE_THEME, &ThemeManager::themeChanged, lockButton, [lockButton] { lockButton->setIcon(RYTE_THEME.icon(QStringLiteral("lock"))); });
	lockButton->setToolTip(tr("This group is locked: new editors open in another group. Click to unlock."));
	lockButton->hide();
	auto *listButton = new QToolButton(actions);
	listButton->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-down")));
	listButton->setToolTip(tr("Show Opened Editors"));
	actionsLayout->addWidget(lockButton);
	actionsLayout->addWidget(runButton);
	actionsLayout->addWidget(splitButton);
	actionsLayout->addWidget(listButton);
	group->setCornerWidget(actions, Qt::TopRightCorner);
	connect(lockButton, &QToolButton::clicked, this, [this, group] { setGroupLocked(group, false); });
	connect(listButton, &QToolButton::clicked, this, [this, group] { tabListPicker(group); });
	connect(group, &EditorGroup::newTabRequested, this, [this, group] {
		setActiveGroup(group);
		newUntitled();
	});
	connect(group, &QTabWidget::tabBarDoubleClicked, this, [this, group](int index) {
		if (auto *tab = qobject_cast<EditorTab *>(group->widget(index))) {
			keepTab(tab);
		}
	});
	connect(group, &EditorGroup::tabContextMenuRequested, this, [this, group](int index, const QPoint &global) { showTabMenu(group, index, global); });
	connect(splitButton, &QToolButton::clicked, this, [this, group] {
		setActiveGroup(group);
		splitEditor();
	});
	connect(runButton, &QToolButton::clicked, this, [this, group] {
		setActiveGroup(group);
		runProject(int(ProjectTools::Action::Run));
	});

	connect(group, &EditorGroup::tabDragRequested, this, [this](QWidget *page) {
		if (auto *tab = qobject_cast<EditorTab *>(page)) {
			dragTab(tab);
		}
	});
	connect(group, &QTabWidget::tabCloseRequested, this, [this, group](int index) { closeTab(group, index); });
	connect(group, &QTabWidget::currentChanged, this, [this, group](int index) {
		if (index >= 0) {
			Anim::fadeIn(group->widget(index), Anim::ms("animation.tabs", 170));
		}
		if (group == m_activeGroup) {
			onCurrentTabChanged();
		}
	});
	connect(group->tabBar(), &QTabBar::customContextMenuRequested, this, [this, group](const QPoint &pos) {
		showTabMenu(group, group->tabBar()->tabAt(pos), group->tabBar()->mapToGlobal(pos));
	});

	m_editorSplit->addWidget(group);
	m_groups << group;
	return group;
}

void MainWindow::setActiveGroup(QTabWidget *group)
{
	if (!group || group == m_activeGroup) {
		return;
	}
	m_activeGroup = group;
	if (Settings::boolValue("workbench.editor.enlargeActiveGroup")) {
		enlargeActiveGroup();
	}
	onCurrentTabChanged();
}

QList<EditorTab *> MainWindow::allTabs() const
{
	QList<EditorTab *> tabs;
	for (QTabWidget *g : m_groups) {
		for (int i = 0; i < g->count(); ++i) {
			if (auto *t = qobject_cast<EditorTab *>(g->widget(i))) {
				tabs << t;
			}
		}
	}
	return tabs;
}

// The editors are destroyed with the window's child widgets, after this. Anything they still send
// on the way out (an undo stack's "clean", a title) must not reach this half-destroyed window.
MainWindow::~MainWindow()
{
	if (m_rtcTunnel) { disconnect(m_rtcTunnel, nullptr, this, nullptr); m_rtcTunnel->close(); }
	for (EditorTab *tab : allTabs()) {
		disconnect(tab, nullptr, this, nullptr);
	}
	// Members are gone before QObject drops connections; focus moves while the children are deleted.
	disconnect(qApp, nullptr, this, nullptr);
}

QTabWidget *MainWindow::groupOf(EditorTab *tab) const
{
	for (QTabWidget *g : m_groups) {
		if (g->indexOf(tab) >= 0) {
			return g;
		}
	}
	return nullptr;
}

void MainWindow::showSecondView(EditorTab *tab, QTabWidget *target)
{
	EditorTab *copy = nullptr;
	auto *source = qobject_cast<CodeEditorTab *>(tab);
	if (source) {
		auto *view = new CodeEditorTab(source, target);
		wireCodeTab(view);
		copy = view;
	} else if (tab && !tab->filePath().isEmpty()) {
		if (Languages::isFontFile(tab->filePath())) {
			copy = new FontViewer(tab->filePath(), target);
		} else if (Languages::isImageFile(tab->filePath())) {
			copy = new ImageViewer(tab->filePath(), target);
		}
	}
	setActiveGroup(target);
	if (copy) {
		addTab(copy, true, target);
		if (auto *view = qobject_cast<CodeEditorTab *>(copy)) {
			view->editor()->goToLine(source->editor()->textCursor().blockNumber(), source->editor()->textCursor().positionInBlock());
		}
	}
}

void MainWindow::splitEditorTo(int zone)
{
	if (m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups"))) {
		splitEditor();
		return;
	}
	EditorTab *tab = currentTab();
	showSecondView(tab, splitGroup(m_activeGroup, zone));
}

void MainWindow::splitEditor()
{
	EditorTab *tab = currentTab();
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1) : nullptr;
	if (!target) {
		target = m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	}
	showSecondView(tab, target);
	QList<int> sizes;
	for (int i = 0; i < m_groups.size(); ++i) {
		sizes << 1000;
	}
	m_editorSplit->setSizes(sizes);
}

// ---------------------------------------------------------------------------
// Folders and files
// ---------------------------------------------------------------------------

void MainWindow::openFolder(const QString &path)
{
	if (singleFileBlocks({ path })) {
		return;
	}
	if (!path.isEmpty() && Workspace::isWorkspaceFile(path)) {
		openWorkspaceFile(path);
		return;
	}
	QList<Workspace::Folder> folders;
	if (!path.isEmpty()) {
		folders << Workspace::Folder { QFileInfo(path).absoluteFilePath(), QString() };
	}
	Workspace::setFolders(folders);
	applyWorkspace();
}

void MainWindow::openWorkspaceFile(const QString &path)
{
	QString error;
	if (!Workspace::load(path, &error)) {
		notify(tr("Could not open the workspace: %1").arg(error), Toast::Error);
		return;
	}
	applyWorkspace();
}

void MainWindow::addFolderToWorkspace(const QString &folder)
{
	const QString path = folder.isEmpty() ? QFileDialog::getExistingDirectory(this, tr("Add Folder to Workspace"), m_root) : folder;
	if (path.isEmpty()) {
		return;
	}
	if (Workspace::paths().isEmpty()) {
		openFolder(path);
		return;
	}
	if (Workspace::addFolder(path)) {
		if (!Workspace::file().isEmpty()) {
			QString error;
			Workspace::save(Workspace::file(), &error);
		}
		applyWorkspace();
	}
}

void MainWindow::removeFolderFromWorkspace(const QString &folder)
{
	if (folder.isEmpty()) {
		QList<PaletteItem> items;
		for (const Workspace::Folder &f : Workspace::folders()) {
			const QString path = f.path;
			items << PaletteItem { Workspace::displayName(path), QDir::toNativeSeparators(path), QStringLiteral("folder"),
				[this, path] { removeFolderFromWorkspace(path); } };
		}
		m_palette->open(items, tr("Select a folder to remove from the workspace"));
		return;
	}
	if (Workspace::removeFolder(folder)) {
		if (!Workspace::file().isEmpty()) {
			QString error;
			Workspace::save(Workspace::file(), &error);
		}
		applyWorkspace();
	}
}

void MainWindow::saveWorkspaceAs()
{
	const QString start = Workspace::file().isEmpty() ? (m_root.isEmpty() ? QDir::homePath() : m_root) + QStringLiteral("/workspace.code-workspace") : Workspace::file();
	QString path = QFileDialog::getSaveFileName(this, tr("Save Workspace As"), start, tr("Workspaces (*.code-workspace)"));
	if (path.isEmpty()) {
		return;
	}
	if (!Workspace::isWorkspaceFile(path)) {
		path += QStringLiteral(".code-workspace");
	}
	QString error;
	if (!Workspace::save(path, &error)) {
		notify(tr("Could not save the workspace: %1").arg(error), Toast::Error);
		return;
	}
	applyWorkspace();
}

void MainWindow::applyWorkspace()
{
	m_root = Workspace::primary();
	Settings::setWorkspace(Workspace::paths(), Workspace::file());
	QStringList names;
	for (const Workspace::Folder &f : Workspace::folders()) {
		names << f.name;
	}
	m_explorer->setRoots(Workspace::paths(), names, Workspace::title());
	m_search->setRoots(Workspace::paths());
	m_project->setRoot(m_root);
	m_testing->setRoot(m_root);
	applyEnvProfile();
	if (Settings::boolValue("security.dependencies.checkOnOpen")) {
		QTimer::singleShot(4000, this, [this] { checkDependencies(true); });
	}
	m_problems->setRoot(m_root);
	m_references->setRoot(m_root);
	GitService::instance().setRoot(m_root);
	CompletionBridge::setProjectRoot(m_root);
	QTimer::singleShot(2500, this, &MainWindow::suggestProjectSetup);
	QTimer::singleShot(3000, this, &MainWindow::checkAssets);
	readProjectManifest(RyProject::findIn(m_root));
	noteLogContext();
	LanguageServers::instance().setWorkspace(m_root);
	Snippets::setWorkspaceRoot(m_root);
	ExtensionManager::instance().setWorkspaceFolders(Workspace::paths());
	QSettings session;
	session.remove(QStringLiteral("session/folder"));
	session.remove(QStringLiteral("session/folders"));
	session.remove(QStringLiteral("session/workspace"));
	if (!m_root.isEmpty()) {
		m_terminal->setWorkingDirectory(m_root);
		if (!Workspace::file().isEmpty()) {
			addRecentFolder(Workspace::file());
			session.setValue(QStringLiteral("session/workspace"), Workspace::file());
		} else if (Workspace::folders().size() > 1) {
			session.setValue(QStringLiteral("session/folders"), Workspace::paths());
		} else {
			addRecentFolder(m_root);
			session.setValue(QStringLiteral("session/folder"), m_root);
		}
	}
	updateWindowTitle();
	updateRemoteSync();
	rebindLanguageServers();
	reattachDevContainer();
	showSidePanel(ExplorerPanelIndex);
	updateLayoutButtons();
	updateStatus();
}

void MainWindow::rebindLanguageServers()
{
	for (EditorTab *t : allTabs()) {
		if (auto *tab = qobject_cast<CodeEditorTab *>(t)) {
			const bool primaryView = !tab->editor()->isDocumentShared() || tab->editor()->property("ryteAnnounced").toBool();
			tab->editor()->setLspClient(nullptr);
			if (auto *client = LanguageServers::instance().clientFor(tab->editor()->language().id)) {
				tab->editor()->setLspClient(client, primaryView);
			}
		}
	}
}

void MainWindow::restartLanguageServersForTarget()
{
	// The folder's tools moved (an SSH folder's path became known, a container started or stopped).
	LanguageServers::instance().restartAll();
	rebindLanguageServers();
}

QIcon MainWindow::tabIcon(EditorTab *tab) const
{
	// Pinned and read-only tabs say so with an icon (RYTE uses icons, not emoji); a compact pinned tab
	// is icon-only, so it keeps the file icon.
	const bool compactPinned = isPinned(tab) && Settings::boolValue("workbench.editor.compactPinnedTabs");
	if (isPinned(tab) && !compactPinned) {
		return RYTE_THEME.icon(QStringLiteral("pin"));
	}
	if (isReadOnlyFile(tab) || tab->property("ryteViewOnly").toBool()) {
		return RYTE_THEME.icon(QStringLiteral("lock"));
	}
	// A file icon theme from an extension decides the icons of file tabs; RYTE's own otherwise.
	if (auto *code = qobject_cast<CodeEditorTab *>(tab); code && !code->filePath().isEmpty() && FileIconTheme::isActive()) {
		if (const QIcon themed = FileIconTheme::icon(code->filePath(), false); !themed.isNull()) {
			return themed;
		}
	}
	return RYTE_THEME.icon(tab->iconName());
}

void MainWindow::wireCodeTab(CodeEditorTab *code)
{
	CodeEditor *editor = code->editor();
	wireExtensionEditorEvents(code);
	addHttpButton(code);
	wireSecurity(code);
	connect(editor, &CodeEditor::definitionRequested, this, [this, code](const QString &p, int l, int c) {
		// "← where you were" in the status bar for a few seconds after jumping.
		const QString fromPath = code->filePath();
		const int fromLine = code->editor()->textCursor().blockNumber();
		openFile(p, l, c);
		if (!fromPath.isEmpty() && !(CodeEditorTab::samePath(fromPath, p) && qAbs(fromLine - l) < 2)) {
			m_backStatus->setText(QStringLiteral("← %1:%2").arg(QFileInfo(fromPath).fileName()).arg(fromLine + 1));
			m_backStatus->setProperty("rytePath", fromPath);
			m_backStatus->setProperty("ryteLine", fromLine);
			m_backStatus->show();
			m_backStatusTimer.start();
		}
	});
	connect(editor, &CodeEditor::referencesFound, this, [this](const QString &symbol, const QList<LspLocation> &locations) {
		m_references->showReferences(symbol, locations);
		showBottomTab(ReferencesTab);
	});
	connect(editor, &CodeEditor::workspaceEditReady, this, &MainWindow::applyWorkspaceEdit);
	connect(editor, &CodeEditor::compareConflictRequested, this, [this, code](const QString &current, const QString &incoming) {
		openDiff(tr("%1: Current ↔ Incoming").arg(code->title()), tr("Current Change"), current, code->filePath(), tr("Incoming Change"), incoming, false);
	});
	connect(editor, &CodeEditor::cursorInfoChanged, this, [this, code](int l, int c, int selected, int cursors) {
		if (currentTab() != code) {
			return;
		}
		QString text = tr("Ln %1, Col %2").arg(l).arg(c);
		if (selected > 0) {
			text += tr(" (%1 selected)").arg(selected);
		}
		if (cursors > 1) {
			text += tr("  ·  %1 cursors").arg(cursors);
		}
		const QString language = code->editor()->language().id;
		QString countTip;
		if (Settings::boolValue("workbench.statusBar.showWordCount") && (language == QLatin1String("markdown") || language == QLatin1String("plaintext"))
			&& code->editor()->document()->characterCount() < 400000) {
			text += documentCountText(code, &countTip);
		}
		m_cursorStatus->setToolTip(countTip.isEmpty() ? tr("Go to Line (Ctrl+G)") : countTip + QStringLiteral("\n\n") + tr("Click to go to a line"));
		m_cursorStatus->setText(text);
		updateSelectionStatus(code);
		extrasCursorMoved(code);
		recordNavigation(code->filePath(), l);
	});
	connect(editor, &CodeEditor::statusMessage, this, [this](const QString &m) { notify(m); });
	connect(editor, &CodeEditor::searchErrorRequested, this, &MainWindow::searchErrorOnWeb);
	connect(editor, &CodeEditor::replRequested, this, &MainWindow::runSelectionInPythonRepl);
	connect(editor, &CodeEditor::openAsImageRequested, this, [this, code](const QString &p) { openAsImage(code, p); });
#ifdef RYTE_HAS_WEBENGINE
	connect(editor, &CodeEditor::searchWebRequested, this, [this](const QString &text) { openBrowser(RyteWeb::searchUrl(text)); });
	connect(editor, &CodeEditor::debateSelectionRequested, this, [this] { startAiDebate(); });
#endif
	connect(code, &CodeEditorTab::compareWithDiskRequested, this, [this, code] {
		if (QTabWidget *g = groupOf(code)) {
			setActiveGroup(g);
			g->setCurrentWidget(code);
		}
		compareActiveFile(0);
	});
	connect(code, &CodeEditorTab::gitChangesRequested, this, [this](const QString &path) { openGitChanges(path, false); });
	connect(code, &CodeEditorTab::breadcrumbFileClicked, this, [this](const QString &path) {
		showSidePanel(ExplorerPanelIndex);
		m_explorer->revealFile(path);
	});
	connect(editor->document(), &QTextDocument::contentsChanged, this, [this] {
		if (Settings::stringValue("files.autoSave") == QLatin1String("afterDelay")) {
			m_autoSaveTimer.start(qMax(100, Settings::intValue("files.autoSaveDelay")));
		}
	});
	// Unsaved text is backed up a moment after typing (hot exit) and saving drops the backup.
	connect(editor->document(), &QTextDocument::contentsChanged, &m_backupTimer, qOverload<>(&QTimer::start));
	connect(editor->document(), &QTextDocument::modificationChanged, &m_backupTimer, qOverload<>(&QTimer::start));
	// Edits typed in this view go to the recent locations list (Ctrl+Tab).
	// Tied to the tab, not the window: a document can outlive the tab (split views share it), and a
	// change after the tab closed reached a tab with no editor (crash in hasFocus()).
	connect(editor->document(), &QTextDocument::contentsChange, code, [this, code](int position, int, int added) {
		if (code->editor() && code->editor()->hasFocus()) {
			recordEditLocation(code, position + added);
		}
	});
	connect(code, &CodeEditorTab::fileDeleted, this, [this, code] {
		if (Settings::boolValue("workbench.editor.closeOnFileDelete") && !code->isModified()) {
			closeTab(code);
		}
	});
	applyCoverage(code);
	collabWireTab(code);
}

namespace {

// Preview tabs carry the source file's path but are not the file itself.
bool isPreviewTab(EditorTab *tab)
{
#ifdef RYTE_HAS_WEBENGINE
	if (qobject_cast<HtmlPreview *>(tab)) {
		return true;
	}
#endif
	return qobject_cast<MarkdownPreview *>(tab) != nullptr || qobject_cast<DiffView *>(tab) != nullptr;
}

QString readText(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	const QByteArray data = f.readAll();
	return TextCodec::decode(data, TextCodec::detect(data, true)).replace(QLatin1String("\r\n"), QLatin1String("\n"));
}

} // namespace

EditorTab *MainWindow::openFile(const QString &path, int line, int column)
{
	const QFileInfo fi(path);
	if (!fi.exists() || fi.isDir()) {
		if (fi.isDir()) {
			openFolder(path);
		}
		return nullptr;
	}
	// Prefer the active group, then any group that already shows the file.
	QList<QTabWidget *> search = { m_activeGroup };
	for (QTabWidget *g : m_groups) {
		if (g != m_activeGroup) {
			search << g;
		}
	}
	for (QTabWidget *g : search) {
		for (int i = 0; i < g->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(g->widget(i));
			if (tab && !tab->filePath().isEmpty() && !isPreviewTab(tab)
				&& CodeEditorTab::samePath(tab->filePath(), fi.absoluteFilePath())) {
				setActiveGroup(g);
				g->setCurrentIndex(i);
				if (!m_openTransient) {
					keepTab(tab); // opened for real (double click, Ctrl+P …)
				}
				if (line >= 0) {
					if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
						code->editor()->goToLine(line, column);
					}
				}
				return tab;
			}
		}
	}

	EditorTab *tab = nullptr;
	const QString abs = fi.absoluteFilePath();
	const QString suffix = fi.suffix().toLower();
	bool svgAsImage = false;
	bool svgAsk = false;
	if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
		// SVG is both an image and code: use the remembered choice, how it was
		// open last session, or ask inside the tab.
		QString mode = m_sessionSvgModes.value(abs, Settings::stringValue("files.svgOpenMode"));
		if (suffix == QLatin1String("svgz")) {
			mode = QStringLiteral("image"); // compressed, not readable as text
		}
		svgAsk = mode != QLatin1String("image") && mode != QLatin1String("code");
		svgAsImage = mode == QLatin1String("image");
	}
	// Off: documents, sheets, slides, 3D and CAD open read-only in the viewers.
	const bool officeEdit = Settings::boolValue("office.openInEditor");
	if (svgAsk) {
		auto *notice = new OpenAsNotice(abs, m_activeGroup);
		const auto choose = [this, notice](const QString &path, bool image) {
			if (notice->rememberChoice()) {
				Settings::setValue(QStringLiteral("files.svgOpenMode"), image ? QStringLiteral("image") : QStringLiteral("code"));
			}
			image ? replaceTab(notice, createImageViewer(path, groupOf(notice))) : openAsText(notice, path);
		};
		connect(notice, &OpenAsNotice::openAsImageRequested, this, [choose](const QString &path) { choose(path, true); });
		connect(notice, &OpenAsNotice::openAsCodeRequested, this, [choose](const QString &path) { choose(path, false); });
		tab = notice;
	} else if (SearchEditorTab::isSearchFile(abs)) {
		auto *search = new SearchEditorTab(m_activeGroup);
		connect(search, &SearchEditorTab::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
		search->load(abs);
		tab = search;
	} else if (suffix == QLatin1String("ryui")) {
		tab = wireUiDesigner(new UiDesigner(abs, m_activeGroup)); // Dev Studio
	} else if (officeEdit && DocumentEditor::handles(abs)) {
		tab = new DocumentEditor(abs, m_activeGroup); // Word, Hancom, OpenDocument: editable
	} else if (officeEdit && SheetEditor::handles(abs)) {
		tab = new SheetEditor(abs, m_activeGroup); // Excel: formulas, styles, charts
	} else if (officeEdit && SlideEditor::handles(abs)) {
		tab = new SlideEditor(abs, m_activeGroup); // PowerPoint: slides, shapes, slide show
	} else if (OfficeViewer::handles(abs)) {
		tab = new OfficeViewer(abs, m_activeGroup); // Word, Hancom, Excel, PowerPoint: read-only
	} else if (officeEdit && ModelEditor::handles(abs)) {
		tab = new ModelEditor(abs, m_activeGroup); // 3D: objects, transforms, GLB/OBJ/STL/PLY out
	} else if (ModelViewer::handles(abs)) {
		tab = new ModelViewer(abs, m_activeGroup);
	} else if (officeEdit && DrawingEditor::handles(abs)) {
		tab = new DrawingEditor(abs, m_activeGroup); // CAD: DXF, and DWG through a converter
	} else if (PcapView::handles(abs)) {
		tab = new PcapView(abs, m_activeGroup); // packet captures: list, layers, bytes, TCP streams
	} else if (suffix == QLatin1String("ipynb")) {
		tab = new NotebookEditor(abs, m_root, m_activeGroup); // Jupyter: cells run in a Python kernel
	} else if (suffix == QLatin1String("ryflow")) {
		tab = new FlowEditor(abs, m_activeGroup); // Dev Studio: visual programs
	} else if (suffix == QLatin1String("ryshader")) {
		tab = new ShaderEditor(abs, m_activeGroup);
	} else if (suffix == QLatin1String("rypix")) {
		tab = new PixelEditor(abs, QSize(32, 32), m_activeGroup); // Designer Studio: layers and frames
	} else if (Languages::isFontFile(abs)) {
		tab = new FontViewer(abs, m_activeGroup);
	} else if (svgAsImage || Languages::isImageFile(abs)) {
		tab = createImageViewer(abs, m_activeGroup);
#ifdef RYTE_HAS_PDF
	} else if (suffix == QLatin1String("pdf")) {
		tab = new PdfViewer(abs, m_activeGroup);
#endif
	} else if (SceneEditor::handles(abs)) {
		auto *scene = new SceneEditor(abs, m_activeGroup); // Dev Studio: 2D games
		connect(scene, &SceneEditor::openFileRequested, this, [this](const QString &path) { openFile(path); });
		tab = scene;
	} else if (VideoEditor::handles(abs)) {
		tab = new VideoEditor(abs, m_activeGroup); // multi-track video projects
	} else if (AudioEditor::handles(abs) && Settings::boolValue("audio.openInEditor")) {
		tab = new AudioEditor(abs, m_activeGroup); // waveform and spectral editing
#ifdef RYTE_HAS_MULTIMEDIA
	} else if (Languages::isAudioFile(abs) || Languages::isVideoFile(abs)) {
		tab = new MediaViewer(abs, Languages::isVideoFile(abs), m_activeGroup);
#endif
#ifdef RYTE_HAS_SQL
	} else if (SqliteViewer::isDatabase(abs)) {
		tab = new SqliteViewer(abs, m_activeGroup);
#endif
	} else if (ArchiveViewer::handles(abs)) {
		auto *archive = new ArchiveViewer(abs, m_activeGroup); // ZIP, 7z, RAR, TAR, ISO…: look inside, extract
		connect(archive, &ArchiveViewer::openFileRequested, this, [this](const QString &path) { openFile(path); });
		tab = archive;
	} else if (Languages::looksBinary(abs) && BinaryFile::sniffFile(abs)) {
		auto *binary = new BinaryView(abs, m_activeGroup);
		connect(binary, &BinaryView::openHexRequested, this, [this](const QString &path, qint64 offset) { openHexEditor(path, offset); });
		connect(binary, &BinaryView::reverseRequested, this, [this](const QString &path) { openReverse(path); });
		tab = binary;
	} else if (Languages::looksBinary(abs)) {
		// Like VS Code: don't dump binary data into the text editor unless asked to.
		auto *notice = new BinaryNotice(abs, m_activeGroup);
		connect(notice, &BinaryNotice::openAnywayRequested, this, [this, notice](const QString &path) { openAsText(notice, path); });
		connect(notice, &BinaryNotice::openHexRequested, this, [this, notice](const QString &path) { replaceTab(notice, new HexEditor(path, groupOf(notice))); });
		tab = notice;
	} else {
		const int maxMb = qMax(1, Settings::intValue("files.maxSizeMB"));
		if (fi.size() > qint64(maxMb) * 1024 * 1024) {
			notify(tr("%1 is too large to open (over %2 MB)").arg(fi.fileName()).arg(maxMb), Toast::Warning);
			return nullptr;
		}
		bool readOnly = false;
		if (!confirmLargeFile(abs, &readOnly)) {
			return nullptr;
		}
		auto *code = new CodeEditorTab(abs, m_activeGroup);
		wireCodeTab(code);
		tab = code;
		if (readOnly) {
			code->editor()->setReadOnly(true);
			code->setProperty("ryteViewOnly", true);
		}
		QTimer::singleShot(0, this, [this, abs] { offerFolderOf(abs); });
		if (line >= 0) {
			code->editor()->goToLine(line, column);
		}
		if (!code->guessedEncoding().isEmpty() && Settings::boolValue("files.notifyGuessedEncoding")) {
			notify(tr("%1 is not UTF-8, so it was opened as %2. Click the encoding in the status bar to change it.")
					   .arg(fi.fileName(), TextCodec::label(code->guessedEncoding())),
				Toast::Info, { { tr("Reopen with Encoding…"), [this] { encodingPicker(); } } });
		}
	}
	if (m_openTransient && Settings::boolValue("workbench.editor.enablePreview")) {
		tab->setProperty("ryteTransient", true);
	}
	// Pictures, fonts and media belong to the Designer Studio; the Studio follows the opened file.
	if (tab->property("ryteStudio").toString().isEmpty() && Settings::boolValue("workbench.studioFollowsFile")) {
		const QString studio = studioForFile(abs);
		if (!studio.isEmpty()) {
			tab->setProperty("ryteStudio", studio);
		}
	}
	addTab(tab);
	addRecentFile(abs);
	return tab;
}

void MainWindow::addTab(EditorTab *tab, bool focus, QTabWidget *group)
{
	if (m_panelMaximized) {
		togglePanelMaximized(); // the new editor has to be seen
	}
	if (!group) {
		// A locked group keeps its editors; new ones go to another group.
		group = groupForNewEditor();
		if (group != m_activeGroup) {
			setActiveGroup(group);
		}
	}
	const int index = group->addTab(tab, Settings::boolValue("workbench.editor.showIcons") ? tabIcon(tab) : QIcon(), tab->title());
	group->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
	connect(tab, &EditorTab::titleChanged, this, [this] { refreshTabLabels(); });
	connect(tab, &EditorTab::modificationChanged, this, [this, tab](bool modified) {
		if (modified) {
			keepTab(tab); // a preview tab you start editing stays
		}
		updateTabTitle(tab);
		notifyStudioChanged(tab); // extensions watching Studio editors (edited, or saved)
	});
	if (focus) {
		group->setCurrentIndex(index);
	}
	if (m_welcome && tab != m_welcome) {
		if (QTabWidget *wg = groupOf(m_welcome)) {
			wg->removeTab(wg->indexOf(m_welcome));
			m_welcome->deleteLater();
		}
	}
	tab->setProperty("ryteActivated", ++m_activationCounter); // new tabs count as just used
	refreshTabLabels();
	enforceTabLimit(group);
	onCurrentTabChanged();
}

void MainWindow::updateTabTitle(EditorTab *tab)
{
	m_openEditorsTimer.start();
	QTabWidget *g = groupOf(tab);
	if (!g) {
		return;
	}
	const int index = g->indexOf(tab);
	const bool mark = tab->isModified() && Settings::boolValue("workbench.editor.highlightModifiedTabs");
	// With auto save on, unsaved tabs get a hollow dot: RYTE saves them in a moment.
	const bool autoSaves = Settings::stringValue("files.autoSave") != QLatin1String("off") && !tab->filePath().isEmpty();
	const QString label = (mark ? (autoSaves ? QStringLiteral("◌ ") : QStringLiteral("● ")) : QString()) + tabLabel(tab);
	const bool compact = isPinned(tab) && Settings::boolValue("workbench.editor.compactPinnedTabs") && Settings::boolValue("workbench.editor.showIcons");
	if (compact) {
		g->setTabText(index, mark ? QStringLiteral("●") : QString()); // icon only
	} else {
		g->setTabText(index, label);
	}
	if (Settings::boolValue("workbench.editor.showIcons")) {
		g->setTabIcon(index, tabIcon(tab)); // pinned and read-only tabs show a pin or a lock
	}
	if (tab == currentTab()) {
		updateWindowTitle();
	} else {
		updateDirtyIndicator();
	}
	g->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
}

EditorTab *MainWindow::currentTab() const
{
	return m_activeGroup ? qobject_cast<EditorTab *>(m_activeGroup->currentWidget()) : nullptr;
}

CodeEditorTab *MainWindow::currentCodeTab() const
{
	return m_activeGroup ? qobject_cast<CodeEditorTab *>(m_activeGroup->currentWidget()) : nullptr;
}

void MainWindow::applyExplorerSections()
{
	// A hidden section hides its header too; shown again, it keeps its collapsed state.
	const bool editors = Settings::boolValue("explorer.openEditors.visible");
	m_openEditorsHeader->setVisible(editors);
	m_openEditors->setVisible(editors && !QSettings().value(QStringLiteral("explorer/collapsed/openEditors"), false).toBool());
	const bool timeline = Settings::boolValue("explorer.timeline.visible");
	m_timelineHeader->setVisible(timeline);
	m_timeline->setVisible(timeline && !QSettings().value(QStringLiteral("explorer/collapsed/timeline"), false).toBool());
}

void MainWindow::refreshOpenEditors()
{
	if (!m_openEditors) {
		return;
	}
	QList<OpenEditorsView::Item> items;
	for (int g = 0; g < m_groups.size(); ++g) {
		QTabWidget *group = m_groups[g];
		for (int i = 0; i < group->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(group->widget(i));
			if (!tab) {
				continue;
			}
			OpenEditorsView::Item item;
			item.tab = tab;
			item.title = tab->title();
			item.detail = tab->filePath().isEmpty() ? QString()
				: QDir::toNativeSeparators(m_root.isEmpty() ? QFileInfo(tab->filePath()).absolutePath()
															: QDir(m_root).relativeFilePath(QFileInfo(tab->filePath()).absolutePath()));
			if (item.detail == QLatin1String(".")) {
				item.detail.clear();
			}
			item.icon = tab->iconName();
			if (FileIconTheme::isActive()) {
				item.themedIcon = tabIcon(tab);
			}
			item.modified = tab->isModified();
			item.active = group == m_activeGroup && group->currentWidget() == tab;
			item.group = g;
			items << item;
		}
	}
	m_openEditors->setItems(items, int(m_groups.size()));
	// As tall as its rows, up to nine, like VS Code.
	const int rows = int(items.size()) + (m_groups.size() > 1 ? int(m_groups.size()) : 0);
	m_openEditors->setFixedHeight(qBound(28, rows * 24 + 4, 9 * 24 + 4));
	if (auto *tab = currentTab(); tab && !tab->filePath().isEmpty() && !isPreviewTab(tab)) {
		m_timeline->setFile(tab->filePath());
	}
}

void MainWindow::onCurrentTabChanged()
{
	m_openEditorsTimer.start();
	if (EditorTab *tab = currentTab()) {
		tab->setProperty("ryteActivated", ++m_activationCounter); // for the editor limit
	}
	updateStudioButtons();
	if (ExtensionManager::instance().host()->isReady()) {
		ExtensionManager::instance().sendEvent(QStringLiteral("activeEditor"), currentCodeTab() ? extensionEditorState(currentCodeTab()) : QJsonObject());
	}
	if (!m_cursorStatus || !m_outline) {
		return;
	}
	auto *code = currentCodeTab();
	if (m_search && currentTab()) {
		m_search->setActiveFile(currentTab()->filePath());
	}
	if (code) {
		const QTextCursor c = code->editor()->textCursor();
		m_cursorStatus->setText(tr("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
		if (!code->filePath().isEmpty() && Settings::boolValue("explorer.autoReveal")) {
			m_explorer->revealFile(code->filePath());
		}
	}
	m_outline->setSource(code);
	updateWindowTitle();
	if (m_terminal) {
		const QString file = currentTab() ? currentTab()->filePath() : QString();
		m_terminal->setSuggestedFolder(file.isEmpty() ? QString() : QFileInfo(file).absolutePath());
	}
	if (m_debugPanel) {
		const QString file = code ? code->filePath() : QString();
		const bool debuggable = !file.isEmpty() && DebugManager::instance().canDebug(file);
		m_debugPanel->setTarget(file.isEmpty() ? tr("Open a source file to debug it.")
			: debuggable ? tr("Debug target: %1").arg(QFileInfo(file).fileName())
						 : tr("Debugging isn't available for %1 files yet.").arg(code->editor()->language().name),
			debuggable);
	}
	updateStatus();
}

bool MainWindow::saveTab(EditorTab *tab, bool forceDialog)
{
	if (!tab) {
		return false;
	}
	if (auto *search = qobject_cast<SearchEditorTab *>(tab); search && (forceDialog || search->filePath().isEmpty())) {
		const QString name = search->title().remove(QLatin1Char(':')).remove(QLatin1Char('/')).simplified();
		QString path = QFileDialog::getSaveFileName(this, tr("Save As"), (m_root.isEmpty() ? QDir::homePath() : m_root) + QLatin1Char('/') + name + QStringLiteral(".code-search"),
			tr("Search results (*.code-search)"));
		if (path.isEmpty()) {
			return false;
		}
		if (!SearchEditorTab::isSearchFile(path)) {
			path += QStringLiteral(".code-search");
		}
		const bool ok = search->saveAs(path);
		updateTabTitle(search);
		return ok;
	}
	auto *code = qobject_cast<CodeEditorTab *>(tab);
	if (code && !forceDialog && isReadOnlyFile(code)) {
		if (QMessageBox::question(this, tr("Read-Only File"), tr("%1 can't be written (it is read-only). Save it under another name?").arg(code->title()))
			!= QMessageBox::Yes) {
			return false;
		}
		forceDialog = true;
	}
	if (code && (forceDialog || code->isUntitled())) {
		QString start = code->filePath().isEmpty() ? m_root : code->filePath();
		// Untitled: a name from the text (first heading, class or line) and the language's extension.
		if (code->filePath().isEmpty()) {
			const QString name = suggestedFileName(code);
			if (!name.isEmpty()) {
				start = (m_root.isEmpty() ? QDir::homePath() : m_root) + QLatin1Char('/') + name;
			}
		}
		const QString path = QFileDialog::getSaveFileName(this, tr("Save As"), start);
		if (path.isEmpty()) {
			return false;
		}
		const bool ok = code->saveAs(path);
		updateTabTitle(code);
		return ok;
	}
	if (!tab->save()) {
		if (!tab->filePath().isEmpty()) {
			RYTE_LOG_ERROR("Filesystem").error(QStringLiteral("SaveFailed")) << "Could not save " << tab->filePath();
			notify(tr("Could not save %1").arg(tab->title()), Toast::Error);
		}
		return false;
	}
	RYTE_LOG_DEBUG("Filesystem") << "Saved " << tab->filePath();
	collabSaved(tab);
	GitService::instance().scheduleRefresh();
	if (Snippets::isSnippetFile(tab->filePath())) {
		Snippets::invalidate(); // new snippets work right away
	}
	return true;
}

void MainWindow::saveAll()
{
	QSet<QTextDocument *> saved;
	for (EditorTab *tab : allTabs()) {
		if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
			if (saved.contains(code->editor()->document())) {
				continue;
			}
			saved.insert(code->editor()->document());
		}
		if (tab->isModified()) {
			saveTab(tab);
		}
	}
}

bool MainWindow::closeTab(EditorTab *tab)
{
	QTabWidget *g = tab ? groupOf(tab) : nullptr;
	return g ? closeTab(g, g->indexOf(tab)) : true;
}

bool MainWindow::closeTab(QTabWidget *group, int index)
{
	auto *tab = qobject_cast<EditorTab *>(group->widget(index));
	if (!tab) {
		return true;
	}
	if (auto *code = qobject_cast<CodeEditorTab *>(tab); code && !code->scratchId().isEmpty()) {
		saveScratches(); // the note stays; reopen it from Open Scratch Tab…
	}
	// A split view of a modified document only needs confirmation when it's the last view.
	bool lastView = true;
	if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
		if (code->editor()->isDocumentShared()) {
			lastView = code->editor()->document()->property("ryteRefs").toInt() <= 1;
		}
	}
	if (tab->isModified() && lastView) {
		const auto answer = QMessageBox::question(this, tr("Unsaved changes"),
			tr("Save changes to %1 before closing?").arg(tab->title()),
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
		if (answer == QMessageBox::Cancel) {
			return false;
		}
		if (answer == QMessageBox::Save && !saveTab(tab)) {
			return false;
		}
		if (answer == QMessageBox::Discard && qobject_cast<ThemeEditor *>(tab)) {
			RYTE_THEME.loadInitialTheme();
		}
	}
	if (!tab->filePath().isEmpty() && !isPreviewTab(tab) && QFileInfo::exists(tab->filePath())) {
		QStringList closedHere = group->property("ryteClosedFiles").toStringList();
		closedHere << tab->filePath();
		group->setProperty("ryteClosedFiles", closedHere);
		m_closedEditors.removeAll(tab->filePath());
		m_closedEditors << tab->filePath(); // for Reopen Closed Editor
		while (m_closedEditors.size() > 50) {
			m_closedEditors.removeFirst();
		}
	}
	group->removeTab(index);
	disconnect(tab, nullptr, this, nullptr); // a closing editor must not reach back into the window while it is destroyed
	tab->deleteLater();
	if (group->count() == 0 && m_groups.size() > 1) {
		removeGroup(group);
	}
	m_backupTimer.start();
	refreshTabLabels();
	onCurrentTabChanged();
	return true;
}

void MainWindow::closeOtherTabs()
{
	EditorTab *keep = currentTab();
	QStringList closed;
	for (EditorTab *tab : allTabs()) {
		if (tab != keep && groupOf(tab) == m_activeGroup && !isPinned(tab)) {
			const QString path = tab->filePath();
			if (!closeTab(tab)) {
				break;
			}
			closed << path;
		}
	}
	announceClosedTabs(closed);
}

void MainWindow::newUntitled()
{
	auto *tab = CodeEditorTab::untitled(tr("Untitled-%1").arg(++m_untitledCounter), m_activeGroup);
	const QString defaultLanguage = Settings::stringValue("files.defaultLanguage");
	if (!defaultLanguage.isEmpty()) {
		tab->editor()->setLanguage(Languages::byId(defaultLanguage));
	}
	wireCodeTab(tab);
	addTab(tab);
}

void MainWindow::showWelcome()
{
	if (!m_welcome) {
		m_welcome = new WelcomePage(m_activeGroup);
		connect(m_welcome, &WelcomePage::openFolder, this, &MainWindow::openFolderDialog);
		connect(m_welcome, &WelcomePage::openFile, this, &MainWindow::openFileDialog);
		connect(m_welcome, &WelcomePage::newFile, this, &MainWindow::newUntitled);
		connect(m_welcome, &WelcomePage::cloneRepository, this, &MainWindow::cloneRepository);
		connect(m_welcome, &WelcomePage::openRecent, this, &MainWindow::openFolder);
		connect(m_welcome, &WelcomePage::openThemeStudio, this, &MainWindow::openThemeStudio);
		connect(m_welcome, &WelcomePage::openCommandPalette, this, &MainWindow::commandPalette);
		connect(m_welcome, &WelcomePage::runCommand, this, &MainWindow::runCommandById);
		connect(m_welcome, &WelcomePage::openWhatsNew, this, &MainWindow::openWhatsNew);
		const int index = m_activeGroup->addTab(m_welcome, RYTE_THEME.icon(m_welcome->iconName()), m_welcome->title());
		m_activeGroup->setCurrentIndex(index);
	} else if (QTabWidget *g = groupOf(m_welcome)) {
		g->setCurrentWidget(m_welcome);
	}
}

void MainWindow::openThemeStudio()
{
	for (EditorTab *tab : allTabs()) {
		if (qobject_cast<ThemeEditor *>(tab)) {
			setActiveGroup(groupOf(tab));
			m_activeGroup->setCurrentWidget(tab);
			return;
		}
	}
	addTab(new ThemeEditor(m_activeGroup));
}

void MainWindow::openKeybindings()
{
	for (EditorTab *tab : allTabs()) {
		if (qobject_cast<KeybindingsPage *>(tab)) {
			setActiveGroup(groupOf(tab));
			m_activeGroup->setCurrentWidget(tab);
			return;
		}
	}
	auto *page = new KeybindingsPage(m_commands, m_activeGroup);
	connect(page, &KeybindingsPage::openFileRequested, this, [this](const QString &path) { openFile(path); });
	addTab(page);
}

void MainWindow::openSettings()
{
	for (EditorTab *tab : allTabs()) {
		if (qobject_cast<SettingsPage *>(tab)) {
			setActiveGroup(groupOf(tab));
			m_activeGroup->setCurrentWidget(tab);
			return;
		}
	}
	auto *page = new SettingsPage(m_activeGroup);
	wireSettingsPage(page);
	connect(page, &SettingsPage::restartRequested, this, [this] {
		const QString program = QCoreApplication::applicationFilePath();
		if (close()) {
			QProcess::startDetached(program, {});
		}
	});
	// Editors and panels follow Settings::notifier() themselves.
	connect(page, &SettingsPage::settingsChanged, this, &MainWindow::updateStatus);
	connect(page, &SettingsPage::openFileRequested, this, [this](const QString &path) {
		if (!QFileInfo::exists(path)) {
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			if (f.open(QIODevice::WriteOnly)) {
				f.write("{\n}\n");
			}
		}
		openFile(path);
	});
	addTab(page);
}

void MainWindow::openDiff(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, const QString &rightLabel,
	const QString &rightText, bool liveRight)
{
	CodeEditor *live = nullptr;
	if (liveRight) {
		// The right side edits the file itself, through its editor.
		auto *code = qobject_cast<CodeEditorTab *>(openFile(path));
		live = code ? code->editor() : nullptr;
	}
	auto *view = new DiffView(title, { leftLabel, leftText }, { rightLabel, rightText }, path, live, m_activeGroup);
	connect(view, &DiffView::openFileRequested, this, [this](const QString &p) { openFile(p); });
	addTab(view);
}

void MainWindow::compareFiles(const QString &left, const QString &right)
{
	const QString l = QFileInfo(left).fileName();
	const QString r = QFileInfo(right).fileName();
	openDiff(QStringLiteral("%1 ↔ %2").arg(l, r), QDir::toNativeSeparators(left), readText(left), right, QDir::toNativeSeparators(right), readText(right),
		false);
}

void MainWindow::openGitChanges(const QString &path, bool staged)
{
	auto &git = GitService::instance();
	const QString name = QFileInfo(path).fileName();
	QPointer<MainWindow> self(this);
	// Working tree changes: the staged (index) version against the file.
	// Staged changes: HEAD against the index.
	git.showFile(staged ? QStringLiteral("HEAD") : QString(), path, [self, path, name, staged](bool, QByteArray before) {
		if (!self) {
			return;
		}
		const QString left = TextCodec::decode(before, TextCodec::detect(before, true)).replace(QLatin1String("\r\n"), QLatin1String("\n"));
		if (!staged) {
			self->openDiff(MainWindow::tr("%1 (Working Tree)").arg(name), MainWindow::tr("%1 (Index)").arg(name), left, path, MainWindow::tr("%1 (Working Tree)").arg(name),
				QString(), true);
			return;
		}
		GitService::instance().showFile(QString(), path, [self, path, name, left](bool, QByteArray after) {
			if (self) {
				const QString right = TextCodec::decode(after, TextCodec::detect(after, true)).replace(QLatin1String("\r\n"), QLatin1String("\n"));
				self->openDiff(MainWindow::tr("%1 (Staged)").arg(name), MainWindow::tr("%1 (HEAD)").arg(name), left, path, MainWindow::tr("%1 (Index)").arg(name), right, false);
			}
		});
	});
}

void MainWindow::compareActiveFile(int with)
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	const QString path = tab->filePath();
	const QString name = tab->title();
	if (with == 0) {
		if (path.isEmpty()) {
			return;
		}
		QFile f(path);
		QString saved;
		if (f.open(QIODevice::ReadOnly)) {
			saved = TextCodec::decode(f.readAll(), tab->encoding()).replace(QLatin1String("\r\n"), QLatin1String("\n"));
		}
		openDiff(tr("%1 (Saved ↔ Editor)").arg(name), tr("%1 (Saved)").arg(name), saved, path, tr("%1 (Editor)").arg(name), QString(), true);
	} else if (with == 1) {
		const QString clip = QApplication::clipboard()->text().replace(QLatin1String("\r\n"), QLatin1String("\n"));
		if (path.isEmpty()) {
			return;
		}
		openDiff(tr("Clipboard ↔ %1").arg(name), tr("Clipboard"), clip, path, name, QString(), true);
	} else {
		const QString other = QFileDialog::getOpenFileName(this, tr("Compare With"), m_root);
		if (other.isEmpty() || path.isEmpty()) {
			return;
		}
		openDiff(QStringLiteral("%1 ↔ %2").arg(QFileInfo(other).fileName(), name), QDir::toNativeSeparators(other), readText(other), path, name,
			QString(), true);
	}
}

void MainWindow::openPreviewFor(const QString &path)
{
	if (auto *code = qobject_cast<CodeEditorTab *>(openFile(path))) {
		setActiveGroup(groupOf(code));
		openMarkdownPreview();
	}
}

void MainWindow::openBrowser(const QUrl &url, bool focusAddress)
{
#ifdef RYTE_HAS_WEBENGINE
	auto *tab = new BrowserTab(url, m_activeGroup);
	addTab(tab);
	if (focusAddress) {
		QTimer::singleShot(0, tab, [tab] { tab->focusAddressBar(); });
	}
#else
	Q_UNUSED(url);
	Q_UNUSED(focusAddress);
#endif
}

void MainWindow::openHtmlPreview(CodeEditorTab *source, const QString &path)
{
#ifdef RYTE_HAS_WEBENGINE
	QTabWidget *target = m_activeGroup;
	if (Settings::boolValue("htmlPreview.openToSide")) {
		const int index = int(m_groups.indexOf(m_activeGroup));
		target = index + 1 < m_groups.size() ? m_groups.at(index + 1)
			: m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	}
	auto *preview = new HtmlPreview(path, source, target);
	connect(preview, &HtmlPreview::consoleMessage, this, [this](const QString &m) { appendOutput(QStringLiteral("[HTML] ") + m); });
	connect(preview, &HtmlPreview::openInBrowserRequested, this, [this](const QUrl &u) { openBrowser(u); });
	addTab(preview, true, target);
	if (target != m_groups.first()) {
		QList<int> sizes;
		for (int i = 0; i < m_groups.size(); ++i) {
			sizes << 1000;
		}
		m_editorSplit->setSizes(sizes);
	}
#else
	Q_UNUSED(source);
	Q_UNUSED(path);
	notify(tr("This build of RYTE has no HTML preview"), Toast::Warning);
#endif
}

void MainWindow::openShaderPreview()
{
#ifdef RYTE_HAS_WEBENGINE
	auto *code = currentCodeTab();
	if (!code || code->filePath().isEmpty() || !ShaderSource::isShaderFile(code->filePath())) {
		notify(tr("Open a shader file (.frag, .glsl, .hlsl, .shader …) to preview it"), Toast::Warning);
		return;
	}
	QTabWidget *target = m_activeGroup;
	const int index = int(m_groups.indexOf(m_activeGroup));
	target = index + 1 < m_groups.size() ? m_groups.at(index + 1)
		: m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	addTab(new ShaderPreview(code->filePath(), code, target), true, target);
#else
	notify(tr("This build of RYTE has no shader preview (it needs Qt WebEngine)"), Toast::Warning);
#endif
}

void MainWindow::openMarkdownPreview()
{
	auto *code = currentCodeTab();
	const QString suffix = code ? QFileInfo(code->filePath()).suffix().toLower() : QString();
	if (code && (suffix == QLatin1String("html") || suffix == QLatin1String("htm") || suffix == QLatin1String("xhtml"))) {
		openHtmlPreview(code, code->filePath());
		return;
	}
	// Data files: CSV / TSV as a table, JSON as a tree.
	if (code && (suffix == QLatin1String("csv") || suffix == QLatin1String("tsv") || code->editor()->language().id == QLatin1String("csv"))) {
		openDataView(0);
		return;
	}
	if (code && (suffix == QLatin1String("json") || suffix == QLatin1String("jsonc") || code->editor()->language().id == QLatin1String("json"))) {
		openDataView(1);
		return;
	}
	if (!code || code->editor()->language().id != QLatin1String("markdown")) {
		notify(tr("Open a Markdown, HTML, CSV or JSON file to preview it"), Toast::Warning);
		return;
	}
	if (!Settings::boolValue("markdown.preview.openToSide")) {
		addTab(new MarkdownPreview(code, m_activeGroup));
		return;
	}
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1)
		: m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	addTab(new MarkdownPreview(code, target), true, target);
	QList<int> sizes;
	for (int i = 0; i < m_groups.size(); ++i) {
		sizes << 1000;
	}
	m_editorSplit->setSizes(sizes);
}

void MainWindow::applyWorkspaceEdit(const LspWorkspaceEdit &edit)
{
	int files = 0;
	int changes = 0;
	for (auto it = edit.constBegin(); it != edit.constEnd(); ++it) {
		CodeEditorTab *target = nullptr;
		for (EditorTab *tab : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(tab);
			if (code && CodeEditorTab::samePath(code->filePath(), it.key())) {
				target = code;
				break;
			}
		}
		if (!target) {
			target = qobject_cast<CodeEditorTab *>(openFile(it.key()));
		}
		if (target) {
			target->editor()->applyEdits(it.value());
			++files;
			changes += int(it.value().size());
		}
	}
	if (changes > 0) {
		notify(tr("Applied %1 change(s) in %2 file(s)").arg(changes).arg(files), Toast::Success);
	}
}

// ---------------------------------------------------------------------------
// Panels
// ---------------------------------------------------------------------------

void MainWindow::openFolderDialog()
{
	if (singleFileBlocks({})) {
		return;
	}
	const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Folder"), m_root.isEmpty() ? QDir::homePath() : m_root);
	if (!dir.isEmpty()) {
		openFolder(dir);
	}
}

void MainWindow::openFileDialog()
{
	if (singleFileBlocks({})) {
		return;
	}
	const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open File"), m_root);
	for (const QString &f : files) {
		openFile(f);
	}
}

void MainWindow::cloneRepository()
{
	bool ok = false;
	const QString url = QInputDialog::getText(this, tr("Clone Repository"), tr("Repository URL"), QLineEdit::Normal,
		QStringLiteral("https://github.com/"), &ok).trimmed();
	if (!ok || url.isEmpty()) {
		return;
	}
	const QString cloneDir = Settings::stringValue("git.defaultCloneDirectory");
	const QString parent = QFileDialog::getExistingDirectory(this, tr("Choose a folder to clone into"),
		!cloneDir.isEmpty() && QDir(cloneDir).exists() ? cloneDir : QDir::homePath());
	if (parent.isEmpty()) {
		return;
	}
	QString name = QUrl(url).fileName();
	if (name.endsWith(QLatin1String(".git"))) {
		name.chop(4);
	}
	const QString target = QDir(parent).filePath(name.isEmpty() ? QStringLiteral("repository") : name);
	notify(tr("Cloning %1…").arg(url));
	showBottomTab(OutputTab);
	GitService::instance().clone(url, target, [this, target](bool success, const QString &out) {
		if (success) {
			notify(tr("Cloned into %1").arg(target), Toast::Success);
			if (Settings::boolValue("git.openAfterClone")) {
				openFolder(target);
			}
		} else {
			notify(tr("Clone failed: %1").arg(out.trimmed().section(QLatin1Char('\n'), -1)), Toast::Error);
		}
	});
}

void MainWindow::appendOutput(const QString &text)
{
	m_output->appendPlainText(text);
}

void MainWindow::notify(const QString &message, int kind)
{
	Toast::notify(m_backdrop, message, static_cast<Toast::Kind>(kind));
}

void MainWindow::addRecentFolder(const QString &path)
{
	QSettings s;
	QStringList recent = s.value(QStringLiteral("recentFolders")).toStringList();
	// macOS can hand the same Korean path over decomposed or composed; keep one, composed.
	const QString composed = path.normalized(QString::NormalizationForm_C);
	recent.removeIf([&](const QString &p) { return p.normalized(QString::NormalizationForm_C) == composed; });
	recent.prepend(composed);
	while (recent.size() > qMax(1, Settings::intValue("workbench.recentLimit"))) {
		recent.removeLast();
	}
	s.setValue(QStringLiteral("recentFolders"), recent);
	rebuildRecentMenu();
	if (m_welcome) {
		m_welcome->refreshRecent();
	}
}

void MainWindow::addRecentFile(const QString &path)
{
	QSettings s;
	QStringList recent = s.value(QStringLiteral("recentFiles")).toStringList();
	recent.removeAll(path);
	recent.prepend(path);
	while (recent.size() > qMax(1, Settings::intValue("workbench.recentLimit"))) {
		recent.removeLast();
	}
	s.setValue(QStringLiteral("recentFiles"), recent);
	rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
	m_recentMenu->clear();
	// Older lists may hold the same folder twice (decomposed and composed Korean); clean them once.
	const QStringList stored = QSettings().value(QStringLiteral("recentFolders")).toStringList();
	QStringList folders;
	for (const QString &p : stored) {
		const QString composed = p.normalized(QString::NormalizationForm_C);
		if (!folders.contains(composed)) {
			folders << composed;
		}
	}
	if (folders != stored) {
		QSettings().setValue(QStringLiteral("recentFolders"), folders);
	}
	const QStringList files = QSettings().value(QStringLiteral("recentFiles")).toStringList();
	m_recentMenu->addAction(tr("More…") + QLatin1Char('\t') + QKeySequence(tr("Ctrl+R")).toString(QKeySequence::NativeText), this, [this] { openRecentPicker(); });
	m_recentMenu->addSeparator();
	for (const QString &path : folders) {
		m_recentMenu->addAction(RYTE_THEME.icon(QStringLiteral("folder")), QDir::toNativeSeparators(path), this, [this, path] { openFolder(path); });
	}
	if (!folders.isEmpty() && !files.isEmpty()) {
		m_recentMenu->addSeparator();
	}
	for (const QString &path : files) {
		m_recentMenu->addAction(RYTE_THEME.icon(QStringLiteral("file")), QDir::toNativeSeparators(path), this, [this, path] { openFile(path); });
	}
	if (folders.isEmpty() && files.isEmpty()) {
		m_recentMenu->addAction(tr("(empty)"))->setEnabled(false);
	} else {
		m_recentMenu->addSeparator();
		m_recentMenu->addAction(tr("Clear Recent"), this, [this] {
			QSettings().remove(QStringLiteral("recentFolders"));
			QSettings().remove(QStringLiteral("recentFiles"));
			rebuildRecentMenu();
		});
	}
}

void MainWindow::openRecentPicker()
{
	QList<PaletteItem> items;
	for (const QString &path : QSettings().value(QStringLiteral("recentFolders")).toStringList()) {
		items << PaletteItem { QFileInfo(path).fileName(), QDir::toNativeSeparators(path), QStringLiteral("folder"), [this, path] { openFolder(path); } };
	}
	for (const QString &path : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
		if (QFileInfo::exists(path)) {
			items << PaletteItem { QFileInfo(path).fileName(), QDir::toNativeSeparators(path), QStringLiteral("file"), [this, path] { openFile(path); } };
		}
	}
	m_palette->open(items, tr("Open recent folder or file"));
}

void MainWindow::closeAllTabs(bool savedOnly)
{
	QStringList closed;
	for (EditorTab *tab : allTabs()) {
		if ((savedOnly && tab->isModified()) || isPinned(tab)) {
			continue;
		}
		const QString path = tab->filePath();
		if (!closeTab(tab)) {
			break;
		}
		closed << path;
	}
	announceClosedTabs(closed);
	ensureWelcome();
}

void MainWindow::reopenClosedEditor()
{
	if (reopenClosedGroup()) {
		return;
	}
	while (!m_closedEditors.isEmpty()) {
		const QString path = m_closedEditors.takeLast();
		if (QFileInfo::exists(path)) {
			openFile(path);
			return;
		}
	}
}

void MainWindow::updateStatus()
{
	if (!m_branchStatus) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	auto &git = GitService::instance();
	if (git.isRepository()) {
		QString text = git.branch();
		if (git.ahead()) {
			text += QStringLiteral(" ↑%1").arg(git.ahead());
		}
		if (git.behind()) {
			text += QStringLiteral(" ↓%1").arg(git.behind());
		}
		if (!git.files().isEmpty()) {
			text += QStringLiteral("*");
		}
		m_branchStatus->setIcon(RYTE_THEME.icon(QStringLiteral("branch"), t.color("statusBarText")));
		m_branchStatus->setText(text);
		m_branchStatus->show();
	} else {
		m_branchStatus->hide();
	}

	m_problemStatus->setVisible(Settings::boolValue("problems.showInStatusBar"));
	m_themeStatus->setVisible(Settings::boolValue("workbench.statusBar.showTheme"));
	m_encodingStatus->setVisible(currentCodeTab() && Settings::boolValue("workbench.statusBar.showEncoding"));
	m_lspStatus->setVisible(Settings::boolValue("workbench.statusBar.showLanguageServer"));
	const int errors = m_problems->errorCount();
	const int warnings = m_problems->warningCount();
	{
		// Error icon, count, warning icon, count in one picture: a tool button holds a single icon,
		// and the warning sign must be an icon too, not a ⚠ glyph.
		const QFontMetrics fm(m_problemStatus->font());
		const int icon = 14;
		const QString e = QString::number(errors);
		const QString w = QString::number(warnings);
		const int width = icon + 4 + fm.horizontalAdvance(e) + 10 + icon + 4 + fm.horizontalAdvance(w);
		const int height = qMax(icon, fm.height());
		const qreal dpr = m_problemStatus->devicePixelRatioF();
		QPixmap pm(QSize(width, height) * dpr);
		pm.setDevicePixelRatio(dpr);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setFont(m_problemStatus->font());
		int x = 0;
		for (const auto &[name, count, color] : { std::tuple { "error", e, errors ? t.color("error") : t.color("statusBarText") },
				 std::tuple { "warning", w, warnings ? t.color("warning") : t.color("statusBarText") } }) {
			RYTE_THEME.icon(QString::fromLatin1(name), color).paint(&p, QRect(x, (height - icon) / 2, icon, icon));
			x += icon + 4;
			p.setPen(t.color("statusBarText"));
			p.drawText(QRect(x, 0, fm.horizontalAdvance(count), height), Qt::AlignVCenter | Qt::AlignLeft, count);
			x += fm.horizontalAdvance(count) + 10;
		}
		p.end();
		m_problemStatus->setIconSize(QSize(width, height));
		m_problemStatus->setIcon(QIcon(pm));
		m_problemStatus->setText(QString());
		m_problemStatus->setAccessibleName(tr("%n error(s)", nullptr, errors) + QStringLiteral(", ") + tr("%n warning(s)", nullptr, warnings));
	}

	m_themeStatus->setIcon(RYTE_THEME.icon(QStringLiteral("palette"), t.color("statusBarText")));
	m_themeStatus->setText(t.name);

	if (auto *code = currentCodeTab()) {
		const LanguageDef &lang = code->editor()->language();
		m_languageStatus->setText(lang.name);
		const bool python = lang.id == QLatin1String("python") && Settings::boolValue("python.showInterpreterInStatusBar");
		m_pythonStatus->setVisible(python);
		if (python) {
			const QString interpreter = PythonEnv::interpreter(m_root);
			if (interpreter.isEmpty()) {
				m_pythonStatus->setText(tr("Select Interpreter"));
			} else {
				m_pythonStatus->setText(PythonEnv::label(interpreter));
				m_pythonStatus->setToolTip(QDir::toNativeSeparators(interpreter));
				if (PythonEnv::label(interpreter) == QLatin1String("Python")) {
					// Probe the version off the UI thread, then refresh.
					QPointer<MainWindow> self(this);
					(void)QtConcurrent::run([self, interpreter] {
						PythonEnv::version(interpreter);
						QMetaObject::invokeMethod(qApp, [self] {
							if (self) {
								self->updateStatus();
							}
						}, Qt::QueuedConnection);
					});
				}
			}
		}
		const EditorOptions &opt = code->editor()->options();
		m_indentStatus->setText(opt.insertSpaces ? tr("Spaces: %1").arg(opt.tabSize) : tr("Tab Size: %1").arg(opt.tabSize));
		m_encodingStatus->setText(TextCodec::label(code->encoding()));
		m_eolStatus->setText(code->isCrlf() ? QStringLiteral("CRLF") : QStringLiteral("LF"));
		m_eolStatus->setVisible(Settings::boolValue("workbench.statusBar.showEncoding"));
		const QString serverId = LanguageServers::serverForLanguage(lang.id);
		if (serverId.isEmpty()) {
			m_lspStatus->clear();
		} else {
			const QString status = LanguageServers::instance().statusFor(serverId);
			m_lspStatus->setText(QStringLiteral("{ } %1").arg(status == QLatin1String("ready") ? serverId
																								 : serverId + QStringLiteral(": ") + LanguageServers::instance().statusText(serverId)));
		}
		m_cursorStatus->setVisible(Settings::boolValue("workbench.statusBar.showCursorPosition"));
		m_indentStatus->setVisible(Settings::boolValue("workbench.statusBar.showIndentation"));
	} else {
		m_languageStatus->setText(QString());
		m_pythonStatus->hide();
		m_lspStatus->clear();
		m_cursorStatus->hide();
		m_indentStatus->hide();
		m_eolStatus->hide();
	}
	updateStatusExtras();
}

void MainWindow::indentationPicker()
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	CodeEditor *editor = tab->editor();
	// Indentation chosen here applies to this file only, like VS Code.
	const auto chooseSize = [this, editor](bool spaces) {
		QList<PaletteItem> sizes;
		const int current = editor->options().tabSize;
		for (int n = 1; n <= 8; ++n) {
			sizes << PaletteItem { QString::number(n), n == current ? tr("current") : QString(), QString(), [this, editor, n, spaces] {
				editor->setProperty("ryteIndentTab", n);
				editor->setProperty("ryteIndentSpaces", spaces);
				editor->applySettings();
				updateStatus();
			} };
		}
		QTimer::singleShot(0, this, [this, sizes] { m_palette->open(sizes, tr("Select tab size")); });
	};
	QList<PaletteItem> items = {
		{ tr("Indent Using Spaces"), QString(), QString(), [chooseSize] { chooseSize(true); } },
		{ tr("Indent Using Tabs"), QString(), QString(), [chooseSize] { chooseSize(false); } },
		{ tr("Change Tab Display Size"), QString(), QString(), [chooseSize, editor] { chooseSize(editor->options().insertSpaces); } },
		{ tr("Detect Indentation from Content"), QString(), QString(), [this, editor] {
			editor->setProperty("ryteIndentTab", QVariant());
			editor->setProperty("ryteIndentSpaces", QVariant());
			editor->applySettings();
			updateStatus();
		} },
		{ tr("Convert Indentation to Spaces"), QString(), QString(), [this, editor] { editor->convertIndentation(false); updateStatus(); } },
		{ tr("Convert Indentation to Tabs"), QString(), QString(), [this, editor] { editor->convertIndentation(true); updateStatus(); } },
	};
	m_palette->open(items, tr("Select action"));
}

void MainWindow::lineEndingPicker()
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	QPointer<CodeEditorTab> target(tab);
	const QList<PaletteItem> items = {
		{ QStringLiteral("LF"), tab->isCrlf() ? QString() : tr("current"), QString(), [this, target] {
			if (target) {
				target->setLineEnding(false);
				updateStatus();
			}
		} },
		{ QStringLiteral("CRLF"), tab->isCrlf() ? tr("current") : QString(), QString(), [this, target] {
			if (target) {
				target->setLineEnding(true);
				updateStatus();
			}
		} },
	};
	m_palette->open(items, tr("Select end of line sequence"));
}

void MainWindow::encodingPicker()
{
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		return;
	}
	QPointer<CodeEditorTab> target(tab);
	const auto chooseEncoding = [this, target](bool reopen) {
		if (!target) {
			return;
		}
		QList<PaletteItem> items;
		for (const TextCodec::Encoding &e : TextCodec::all()) {
			const QString id = e.id;
			items << PaletteItem { e.label, id == target->encoding() ? tr("current") : QString(), QString(), [this, target, id, reopen] {
				if (!target) {
					return;
				}
				if (reopen) {
					if (target->isModified() && QMessageBox::question(this, tr("Reopen with Encoding"),
							tr("Reopening discards the unsaved changes in %1. Continue?").arg(target->title())) != QMessageBox::Yes) {
						return;
					}
					target->reopenWithEncoding(id);
				} else {
					if (!TextCodec::canEncode(target->editor()->toPlainText(), id)) {
						notify(tr("Some characters can't be written in %1 and were replaced.").arg(TextCodec::label(id)), Toast::Warning);
					}
					target->saveWithEncoding(id);
				}
				updateStatus();
			} };
		}
		QTimer::singleShot(0, this, [this, items, reopen] {
			m_palette->open(items, reopen ? tr("Select file encoding to reopen with") : tr("Select file encoding to save with"));
		});
	};
	const QList<PaletteItem> actions = {
		{ tr("Reopen with Encoding"), QString(), QString(), [chooseEncoding] { chooseEncoding(true); } },
		{ tr("Save with Encoding"), QString(), QString(), [chooseEncoding] { chooseEncoding(false); } },
	};
	m_palette->open(actions, tr("Select action"));
}

void MainWindow::showAbout()
{
	QMessageBox box(this);
	box.setWindowTitle(tr("About RYTE"));
	box.setIconPixmap(QPixmap(QStringLiteral(":/icons/app-256.png")).scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
	box.setText(QStringLiteral("<h2>RYTE</h2><p>%1 %2</p><p>%3 <b>korscripterdev</b></p>")
		.arg(tr("Version"), QStringLiteral(RYTE_VERSION), tr("Made by")));
	box.exec();
}

void MainWindow::openHelp(const QString &section)
{
	HelpPage *page = nullptr;
	for (EditorTab *tab : allTabs()) {
		if (auto *h = qobject_cast<HelpPage *>(tab)) {
			page = h;
			setActiveGroup(groupOf(tab));
			m_activeGroup->setCurrentWidget(tab);
			break;
		}
	}
	if (!page) {
		page = new HelpPage(m_commands, m_activeGroup);
		addTab(page);
	}
	if (!section.isEmpty()) {
		page->showSection(section);
	}
}

void MainWindow::replaceTab(EditorTab *oldTab, EditorTab *newTab)
{
	QTabWidget *g = groupOf(oldTab);
	if (!g) {
		newTab->deleteLater();
		return;
	}
	const int index = g->indexOf(oldTab);
	g->removeTab(index);
	oldTab->deleteLater();
	setActiveGroup(g);
	const int at = g->insertTab(index, newTab, RYTE_THEME.icon(newTab->iconName()), newTab->title());
	g->setTabToolTip(at, newTab->filePath().isEmpty() ? newTab->title() : QDir::toNativeSeparators(newTab->filePath()));
	connect(newTab, &EditorTab::titleChanged, this, [this, newTab] { updateTabTitle(newTab); });
	connect(newTab, &EditorTab::modificationChanged, this, [this, newTab] { updateTabTitle(newTab); });
	g->setCurrentIndex(at);
	onCurrentTabChanged();
}

ImageViewer *MainWindow::createImageViewer(const QString &path, QWidget *parent)
{
	auto *viewer = new ImageViewer(path, parent);
	connect(viewer, &ImageViewer::openAsCodeRequested, this, [this, viewer](const QString &p) { openAsText(viewer, p); });
	return viewer;
}

void MainWindow::openAsText(EditorTab *placeholder, const QString &path)
{
	QTabWidget *g = groupOf(placeholder);
	if (!g) {
		return;
	}
	auto *code = new CodeEditorTab(path, g);
	wireCodeTab(code);
	replaceTab(placeholder, code);
}

void MainWindow::openAsImage(EditorTab *placeholder, const QString &path)
{
	QTabWidget *g = groupOf(placeholder);
	if (!g) {
		return;
	}
	if (placeholder->isModified() && QMessageBox::question(this, tr("Unsaved changes"),
			tr("Save changes to %1 before closing?").arg(placeholder->title()), QMessageBox::Save | QMessageBox::Discard) == QMessageBox::Save) {
		placeholder->save();
	}
	replaceTab(placeholder, createImageViewer(path, g));
}

// ---------------------------------------------------------------------------
// Session
// ---------------------------------------------------------------------------

void MainWindow::restoreSession(bool force)
{
	// Startup: a chosen project instead of the last session, or the last session even when restoring is off.
	const QString startup = Settings::stringValue("workbench.startupEditor");
	const QString startupProject = Settings::stringValue("workbench.startupProject").trimmed();
	if (!force && startup == QLatin1String("project") && !startupProject.isEmpty() && QFileInfo::exists(startupProject)) {
		restoreBackups();
		openPaths({ QFileInfo(startupProject).absoluteFilePath() });
		ensureWelcome();
		return;
	}
	if (!force && !Settings::boolValue("workbench.restoreSession") && startup != QLatin1String("lastProject")) {
		restoreBackups(); // unsaved text is never dropped
		ensureWelcome();
		return;
	}
	QSettings s;
	const QString workspaceFile = s.value(QStringLiteral("session/workspace")).toString();
	const QStringList folders = s.value(QStringLiteral("session/folders")).toStringList();
	const QString folder = s.value(QStringLiteral("session/folder")).toString();
	if (!workspaceFile.isEmpty() && QFileInfo::exists(workspaceFile)) {
		openWorkspaceFile(workspaceFile);
	} else if (folders.size() > 1) {
		QList<Workspace::Folder> list;
		for (const QString &f : folders) {
			if (QDir(f).exists()) {
				list << Workspace::Folder { f, QString() };
			}
		}
		Workspace::setFolders(list);
		applyWorkspace();
	} else if (!folder.isEmpty() && QDir(folder).exists()) {
		openFolder(folder);
	}
	// Files that open more than one way (SVG) come back the way they were open.
	const QVariantMap modes = s.value(QStringLiteral("session/openModes")).toMap();
	for (auto it = modes.constBegin(); it != modes.constEnd(); ++it) {
		m_sessionSvgModes.insert(it.key(), it.value().toString());
	}
	// Split editors come back in their groups; a single group from the plain list.
	if (!restoreEditorLayout(s.value(QStringLiteral("session/layout")).toMap())) {
		const QStringList files = s.value(QStringLiteral("session/files")).toStringList();
		for (const QString &f : files) {
			if (QFileInfo::exists(f)) {
				openFile(f);
			}
		}
	}
	const QString current = s.value(QStringLiteral("session/current")).toString();
	if (!current.isEmpty()) {
		openFile(current);
	}
	m_sessionSvgModes.clear();
	restoreScratches();
	restoreBackups();
	ensureWelcome();
}

void MainWindow::ensureWelcome()
{
	if (allTabs().isEmpty()) {
		const QString startup = Settings::stringValue("workbench.startupEditor");
		if (startup == QLatin1String("newUntitledFile")) {
			newUntitled();
		} else if (startup != QLatin1String("none")) {
			showWelcome();
		}
	}
	if (m_panelVisible) {
		m_bottomTabs->setCurrentIndex(TerminalTab);
	}
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	if (!confirmUncommittedOnClose()) {
		event->ignore();
		return;
	}
	QStringList unsaved;
	QSet<QTextDocument *> seen;
	for (EditorTab *tab : allTabs()) {
		if (isHotExitTab(tab)) {
			continue; // kept in Backups and brought back on the next start
		}
		if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
			if (seen.contains(code->editor()->document())) {
				continue;
			}
			seen.insert(code->editor()->document());
		}
		if (tab->isModified()) {
			unsaved << tab->title();
		}
	}
	if (!unsaved.isEmpty()) {
		const auto answer = QMessageBox::question(this, tr("Unsaved changes"),
			tr("Save changes to %1 file(s) before closing?\n\n%2").arg(unsaved.size()).arg(unsaved.join(QLatin1Char('\n'))),
			QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::SaveAll);
		if (answer == QMessageBox::Cancel) {
			event->ignore();
			return;
		}
		if (answer == QMessageBox::SaveAll) {
			saveAll();
		}
	} else if (Settings::boolValue("window.confirmBeforeClose")
		&& QMessageBox::question(this, tr("Quit RYTE"), tr("Close the window?")) != QMessageBox::Yes) {
		event->ignore();
		return;
	}
	m_backupTimer.stop();
	writeBackups();
	m_scratchTimer.stop();
	saveScratches();
	QStringList scratch;
	for (EditorTab *tab : allTabs()) {
		if (auto *code = qobject_cast<CodeEditorTab *>(tab); code && !code->scratchId().isEmpty()) {
			scratch << code->scratchId();
		}
	}
	QSettings s;
	s.setValue(QStringLiteral("session/scratch"), scratch);
	s.setValue(QStringLiteral("session/layout"), editorLayout(m_editorSplit));
	s.setValue(QStringLiteral("window/fullscreen"), isFullScreen());
	QStringList files;
	QVariantMap openModes;
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty() && !isPreviewTab(tab) && !files.contains(tab->filePath())) {
			files << tab->filePath();
			const QString suffix = QFileInfo(tab->filePath()).suffix().toLower();
			if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
				if (qobject_cast<ImageViewer *>(tab)) {
					openModes.insert(QFileInfo(tab->filePath()).absoluteFilePath(), QStringLiteral("image"));
				} else if (qobject_cast<CodeEditorTab *>(tab)) {
					openModes.insert(QFileInfo(tab->filePath()).absoluteFilePath(), QStringLiteral("code"));
				}
			}
		}
	}
	s.setValue(QStringLiteral("session/files"), files);
	s.setValue(QStringLiteral("session/openModes"), openModes);
	s.setValue(QStringLiteral("session/current"), currentTab() ? currentTab()->filePath() : QString());
	s.setValue(QStringLiteral("window/geometry"), saveGeometry());
	saveLayoutState();
	LanguageServers::instance().stopAll();
	event->accept();
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void MainWindow::applyGroupSettings(QTabWidget *group)
{
	group->setTabsClosable(Settings::stringValue("workbench.editor.tabCloseButton") != QLatin1String("off"));
	group->setMovable(Settings::boolValue("workbench.editor.tabsMovable"));
	if (auto *editorGroup = qobject_cast<EditorGroup *>(group)) {
		editorGroup->setWrapTabs(Settings::boolValue("workbench.editor.wrapTabs"));
		editorGroup->setTabsShown(Settings::boolValue("workbench.editor.showTabs"));
	} else {
		group->tabBar()->setVisible(Settings::boolValue("workbench.editor.showTabs"));
	}
	group->tabBar()->setSelectionBehaviorOnRemove(Settings::boolValue("workbench.editor.focusRecentOnClose") ? QTabBar::SelectPreviousTab : QTabBar::SelectRightTab);
}

void MainWindow::updateWindowTitle()
{
	QString title = Settings::stringValue("window.title");
	if (title.trimmed().isEmpty()) {
		title = QStringLiteral("${folder} — RYTE");
	}
	EditorTab *tab = currentTab();
	QString folder = m_root.isEmpty() ? QString() : QFileInfo(m_root).fileName();
	if (Workspace::isMultiRoot()) {
		folder = Workspace::title().isEmpty() ? tr("Untitled (Workspace)") : tr("%1 (Workspace)").arg(Workspace::title());
	}
	const QString file = tab ? tab->title() : QString();
	title.replace(QLatin1String("${folder}"), folder);
	title.replace(QLatin1String("${file}"), file);
	title.replace(QLatin1String("${dirty}"), tab && tab->isModified() ? QStringLiteral("●") : QString());
	// Tidy separators left over by empty variables.
	title = title.trimmed();
	for (const QString &sep : { QStringLiteral("—"), QStringLiteral("-"), QStringLiteral("·"), QStringLiteral("|") }) {
		while (title.startsWith(sep)) {
			title = title.mid(sep.size()).trimmed();
		}
		while (title.endsWith(sep)) {
			title.chop(sep.size());
			title = title.trimmed();
		}
	}
	setWindowTitle(title.isEmpty() ? QStringLiteral("RYTE") : title);
	updateDirtyIndicator();
}

void MainWindow::applyWorkbenchSettings(const QString &key)
{
	const bool all = key.isEmpty();
	const auto is = [&](const char *prefix) { return all || key.startsWith(QLatin1String(prefix)); };
	if (!all && (key == QLatin1String("explorer.openEditors.visible") || key == QLatin1String("explorer.timeline.visible"))) {
		applyExplorerSections();
	}

	if (is("workbench.sideBar.location")) {
		const Side side = Settings::stringValue("workbench.sideBar.location") == QLatin1String("right") ? Side::Right : Side::Left;
		if (side != m_sidebarSide) {
			setSidebarSide(side);
		}
	}
	if (is("workbench.panel.defaultLocation") && !all) {
		const QString v = Settings::stringValue("workbench.panel.defaultLocation");
		const PanelPosition position = v == QLatin1String("left") ? PanelPosition::Left : v == QLatin1String("right") ? PanelPosition::Right : PanelPosition::Bottom;
		if (position != m_panelPosition) {
			setPanelPosition(position);
		}
	}
	if (is("workbench.activityBar.visible")) {
		m_activityVisible = Settings::boolValue("workbench.activityBar.visible");
		m_activityBar->setVisible(m_activityVisible && !m_zen);
	}
	if (is("workbench.statusBar")) {
		m_statusVisible = Settings::boolValue("workbench.statusBar.visible");
		m_statusBar->setVisible(m_statusVisible && !m_zen);
		updateStatus();
	}
	if (is("problems.") || is("workbench.statusBar")) {
		updateStatus();
	}
	if (is("workbench.commandCenter")) {
		m_commandCenter->setVisible(Settings::boolValue("workbench.commandCenter"));
	}
	if (is("workbench.layoutControl")) {
		const bool on = Settings::boolValue("workbench.layoutControl");
		for (QToolButton *b : { m_layoutButton, m_primaryButton, m_panelButton, m_secondaryButton }) {
			b->setVisible(on);
		}
	}
	if (is("workbench.editor.")) {
		for (QTabWidget *g : m_groups) {
			applyGroupSettings(g);
			for (int i = 0; i < g->count(); ++i) {
				if (auto *tab = qobject_cast<EditorTab *>(g->widget(i))) {
					g->setTabIcon(i, Settings::boolValue("workbench.editor.showIcons") ? tabIcon(tab) : QIcon());
					updateTabTitle(tab);
				}
			}
		}
	}
	if (is("window.title")) {
		updateWindowTitle();
	}
	if (is("window.nativeTitleBar") && !all) {
		applyWindowChrome();
	}
	if (is("window.menuBarVisibility")) {
#ifndef Q_OS_MACOS
		menuBar()->setVisible(Settings::stringValue("window.menuBarVisibility") != QLatin1String("hidden"));
#endif
	}
	if (is("workbench.recentLimit") && !all) {
		QSettings s;
		QStringList recent = s.value(QStringLiteral("recentFolders")).toStringList();
		recent = recent.mid(0, qMax(1, Settings::intValue("workbench.recentLimit")));
		s.setValue(QStringLiteral("recentFolders"), recent);
		rebuildRecentMenu();
	}
	if (is("workbench.welcome") && m_welcome) {
		m_welcome->refreshRecent();
	}
}

void MainWindow::openPaths(const QStringList &paths)
{
	if (shouldStartSingleFile(paths)) {
		startSingleFileMode(paths.first());
	} else if (singleFileBlocks(paths)) {
		return;
	}
	bool openedFolder = false;
	for (const QString &p : paths) {
		if (p.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) || p.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
			openBrowser(QUrl(p));
			continue;
		}
		const QFileInfo fi(p);
		if (fi.isFile() && p.endsWith(QLatin1String(".rypack"), Qt::CaseInsensitive)) {
			importRyPack(fi.absoluteFilePath()); // asks where to put it; nothing is unpacked without that
			continue;
		}
		if (fi.isFile() && RyProject::isProjectFile(p) && !openedFolder) {
			openProjectFile(fi.absoluteFilePath());
			openedFolder = true;
		} else if (fi.isFile() && Workspace::isWorkspaceFile(p)) {
			openWorkspaceFile(fi.absoluteFilePath());
			openedFolder = true;
		} else if (fi.isDir() && !openedFolder) {
			openFolder(fi.absoluteFilePath());
			openedFolder = true;
		} else if (fi.isDir()) {
			addFolderToWorkspace(fi.absoluteFilePath()); // several folders: a multi-root workspace
		} else if (fi.isFile()) {
			openFile(fi.absoluteFilePath());
		}
	}
	// Bring the window forward when another launch handed us files.
	if (isMinimized()) {
		showNormal();
	}
	raise();
	activateWindow();
}
