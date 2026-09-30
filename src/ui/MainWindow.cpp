#include "ui/MainWindow.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/ImageViewer.h"
#include "editor/Languages.h"
#include "explorer/ExplorerPanel.h"
#include "explorer/SearchPanel.h"
#include "fontview/FontViewer.h"
#include "git/GitPanel.h"
#include "git/GitService.h"
#include "lsp/LanguageServers.h"
#include "project/ProjectPanel.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalWidget.h"
#include "theme/ThemeEditor.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/ProblemsPanel.h"
#include "ui/SettingsPage.h"
#include "ui/Toast.h"
#include "ui/WelcomePage.h"

#include <QApplication>
#include <QCloseEvent>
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
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

namespace {

enum SidePanels { ExplorerPanelIndex, SearchPanelIndex, GitPanelIndex, ProjectPanelIndex };
enum BottomTabs { TerminalTab, OutputTab, ProblemsTab };

QFrame *makeCard(const QString &name, QWidget *parent)
{
	auto *card = new QFrame(parent);
	card->setObjectName(name);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(1, 1, 1, 1);
	layout->setSpacing(0);
	return card;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent)
{
	setObjectName(QStringLiteral("RyteMain"));
	setWindowTitle(QStringLiteral("RYTE"));
	setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));
	setAcceptDrops(true);
	if (const QScreen *screen = QGuiApplication::primaryScreen()) {
		const QRect avail = screen->availableGeometry();
		resize(qMin(1440, int(avail.width() * 0.88)), qMin(900, int(avail.height() * 0.88)));
		move(avail.center() - rect().center());
	}

	buildLayout();
	buildMenus();
	buildStatusBar();

	auto &servers = LanguageServers::instance();
	connect(&servers, &LanguageServers::logMessage, this, &MainWindow::appendOutput);
	connect(&servers, &LanguageServers::notify, this, [this](const QString &m) { notify(m); });
	connect(&servers, &LanguageServers::diagnosticsChanged, m_problems, &ProblemsPanel::setDiagnostics);
	connect(&servers, &LanguageServers::statusChanged, this, &MainWindow::updateStatus);

	auto &git = GitService::instance();
	connect(&git, &GitService::output, this, &MainWindow::appendOutput);
	connect(&git, &GitService::statusChanged, this, &MainWindow::updateStatus);
	connect(&git, &GitService::operationFinished, this, [this](const QString &op, bool ok, const QString &msg) {
		notify(QStringLiteral("%1: %2").arg(op, msg.isEmpty() ? (ok ? tr("done") : tr("failed")) : msg), ok ? Toast::Success : Toast::Error);
	});

	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		const int gap = RYTE_THEME.theme().panelGap;
		m_backdrop->layout()->setContentsMargins(gap, gap, gap, 0);
		m_backdrop->layout()->setSpacing(gap);
		m_hSplit->setHandleWidth(gap);
		m_vSplit->setHandleWidth(gap);
		setWindowOpacity(RYTE_THEME.theme().windowOpacity);
		for (int i = 0; i < m_tabs->count(); ++i) {
			if (auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i))) {
				m_tabs->setTabIcon(i, RYTE_THEME.icon(tab->iconName()));
			}
		}
		applyWindowChrome();
		updateStatus();
	});

	m_autoSaveTimer.setSingleShot(true);
	m_autoSaveTimer.setInterval(1000);
	connect(&m_autoSaveTimer, &QTimer::timeout, this, [this] {
		for (int i = 0; i < m_tabs->count(); ++i) {
			auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i));
			if (tab && tab->isModified() && !tab->filePath().isEmpty()) {
				tab->save();
			}
		}
	});
	connect(qApp, &QApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
		if (state != Qt::ApplicationActive && QSettings().value(QStringLiteral("editor/autoSave")).toString() == QLatin1String("onFocusChange")) {
			m_autoSaveTimer.stop();
			m_autoSaveTimer.setInterval(0);
			m_autoSaveTimer.start();
			m_autoSaveTimer.setInterval(1000);
		}
		if (state == Qt::ApplicationActive) {
			GitService::instance().scheduleRefresh();
		}
	});

	const QByteArray geometry = QSettings().value(QStringLiteral("window/geometry")).toByteArray();
	if (!geometry.isEmpty()) {
		restoreGeometry(geometry);
	}
	setWindowOpacity(RYTE_THEME.theme().windowOpacity);
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

void MainWindow::buildLayout()
{
	m_backdrop = new Backdrop(this);
	setCentralWidget(m_backdrop);
	const int gap = RYTE_THEME.theme().panelGap;

	auto *outer = new QVBoxLayout(m_backdrop);
	outer->setContentsMargins(gap, gap, gap, 0);
	outer->setSpacing(gap);

	auto *row = new QHBoxLayout;
	row->setSpacing(gap);
	outer->addLayout(row, 1);

	m_activityBar = new ActivityBar(m_backdrop);
	m_activityBar->addItem(QStringLiteral("files"), tr("Explorer (Ctrl+Shift+E)"));
	m_activityBar->addItem(QStringLiteral("search"), tr("Search (Ctrl+Shift+F)"));
	m_activityBar->addItem(QStringLiteral("git"), tr("Source Control (Ctrl+Shift+G)"));
	m_activityBar->addItem(QStringLiteral("project"), tr("Project, Build & Run"));
	m_activityBar->addBottomItem(QStringLiteral("palette"), tr("Theme Studio"), [this] { openThemeStudio(); });
	m_activityBar->addBottomItem(QStringLiteral("settings"), tr("Settings"), [this] { openSettings(); });
	row->addWidget(m_activityBar);

	m_hSplit = new QSplitter(Qt::Horizontal, m_backdrop);
	m_hSplit->setHandleWidth(gap);
	m_hSplit->setChildrenCollapsible(false);
	row->addWidget(m_hSplit, 1);

	// Side bar.
	m_sideCard = makeCard(QStringLiteral("Card"), m_hSplit);
	m_sideStack = new QStackedWidget(m_sideCard);
	m_sideCard->layout()->addWidget(m_sideStack);
	m_explorer = new ExplorerPanel(m_sideStack);
	m_search = new SearchPanel(m_sideStack);
	m_git = new GitPanel(m_sideStack);
	m_project = new ProjectPanel(m_sideStack);
	m_sideStack->addWidget(m_explorer);
	m_sideStack->addWidget(m_search);
	m_sideStack->addWidget(m_git);
	m_sideStack->addWidget(m_project);
	m_sideCard->setMinimumWidth(0);
	m_hSplit->addWidget(m_sideCard);

	// Editor + bottom panel.
	m_vSplit = new QSplitter(Qt::Vertical, m_hSplit);
	m_vSplit->setHandleWidth(gap);
	m_vSplit->setChildrenCollapsible(false);
	m_hSplit->addWidget(m_vSplit);
	m_hSplit->setStretchFactor(1, 1);
	m_hSplit->setSizes({ m_sidebarWidth, 1000 });

	m_editorCard = makeCard(QStringLiteral("EditorCard"), m_vSplit);
	m_tabs = new QTabWidget(m_editorCard);
	m_tabs->setTabsClosable(true);
	m_tabs->setMovable(true);
	m_tabs->setDocumentMode(true);
	m_tabs->setElideMode(Qt::ElideMiddle);
	m_tabs->tabBar()->setExpanding(false);
	m_tabs->tabBar()->setUsesScrollButtons(true);
	m_editorCard->layout()->setContentsMargins(6, 0, 6, 4);
	m_editorCard->layout()->addWidget(m_tabs);
	m_vSplit->addWidget(m_editorCard);

	m_bottomCard = makeCard(QStringLiteral("Card"), m_vSplit);
	m_bottomTabs = new QTabWidget(m_bottomCard);
	m_bottomTabs->setObjectName(QStringLiteral("PanelTabs"));
	m_bottomTabs->setDocumentMode(true);
	m_bottomCard->layout()->setContentsMargins(6, 0, 6, 4);
	m_bottomCard->layout()->addWidget(m_bottomTabs);
	m_terminal = new TerminalWidget(m_bottomTabs);
	m_output = new QPlainTextEdit(m_bottomTabs);
	m_output->setReadOnly(true);
	m_output->setFrameShape(QFrame::NoFrame);
	m_output->setMaximumBlockCount(5000);
	m_output->setStyleSheet(QStringLiteral("background: transparent;"));
	m_problems = new ProblemsPanel(m_bottomTabs);
	m_bottomTabs->addTab(m_terminal, RYTE_THEME.icon(QStringLiteral("terminal")), tr("Terminal"));
	m_bottomTabs->addTab(m_output, RYTE_THEME.icon(QStringLiteral("info")), tr("Output"));
	m_bottomTabs->addTab(m_problems, RYTE_THEME.icon(QStringLiteral("warning")), tr("Problems"));
	auto *closePanel = new QToolButton(m_bottomTabs);
	closePanel->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	closePanel->setToolTip(tr("Hide panel (Ctrl+J)"));
	m_bottomTabs->setCornerWidget(closePanel, Qt::TopRightCorner);
	m_vSplit->addWidget(m_bottomCard);
	m_vSplit->setStretchFactor(0, 1);
	m_bottomCard->hide();

	m_palette = new CommandPalette(m_backdrop);
	m_palette->setTextHandler([this](const QString &text) {
		if (auto *tab = currentCodeTab()) {
			const QStringList parts = text.mid(1).split(QLatin1Char(':'));
			tab->editor()->goToLine(parts.value(0).toInt() - 1, qMax(0, parts.value(1).toInt() - 1));
		}
		return true;
	});

	connect(m_activityBar, &ActivityBar::currentChanged, this, &MainWindow::showSidePanel);
	connect(m_activityBar, &ActivityBar::toggleRequested, this, &MainWindow::toggleSidebar);
	connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
	connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::onCurrentTabChanged);
	connect(closePanel, &QToolButton::clicked, this, [this] { setPanelVisible(false); });

	connect(m_explorer, &ExplorerPanel::fileActivated, this, [this](const QString &p) { openFile(p); });
	connect(m_explorer, &ExplorerPanel::openFolderRequested, this, &MainWindow::openFolderDialog);
	connect(m_explorer, &ExplorerPanel::openTerminalAt, this, [this](const QString &dir) {
		m_terminal->setWorkingDirectory(dir);
		showBottomTab(TerminalTab);
		m_terminal->focusInput();
	});
	connect(m_explorer, &ExplorerPanel::fileRenamed, this, [this](const QString &from, const QString &to) {
		for (int i = 0; i < m_tabs->count(); ++i) {
			auto *tab = qobject_cast<CodeEditorTab *>(m_tabs->widget(i));
			if (tab && CodeEditorTab::samePath(tab->filePath(), from)) {
				tab->saveAs(to);
				updateTabTitle(tab);
			}
		}
	});
	connect(m_search, &SearchPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_problems, &ProblemsPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_problems, &ProblemsPanel::countsChanged, this, &MainWindow::updateStatus);
	connect(m_git, &GitPanel::openDiff, this, [this](const QString &title, const QString &diff) {
		addTab(new CodeEditorTab(title, diff, QStringLiteral("diff"), m_tabs));
	});
	connect(m_git, &GitPanel::openFile, this, [this](const QString &p) { openFile(p); });
	connect(m_git, &GitPanel::cloneRequested, this, &MainWindow::cloneRepository);
	connect(m_project, &ProjectPanel::runInTerminal, this, &MainWindow::runInTerminal);
	connect(m_project, &ProjectPanel::runCurrentFile, this, &MainWindow::runCurrentFile);
	connect(m_terminal, &TerminalWidget::commandFinished, this, [this](const QString &, int code) {
		if (!m_runAfterBuild) {
			return;
		}
		m_runAfterBuild = false;
		if (code != 0) {
			notify(tr("Build failed"), Toast::Error);
			return;
		}
		const QString exe = ProjectTools::findBuiltExecutable(m_root);
		if (exe.isEmpty()) {
			notify(tr("Build succeeded, but no executable was found in build/"), Toast::Warning);
			return;
		}
		m_terminal->runCommand(ProjectTools::quote(exe), m_root);
	});

	m_activityBar->setCurrent(ExplorerPanelIndex, false);
}

QAction *MainWindow::addCommand(QMenu *menu, const QString &text, const QKeySequence &shortcut, std::function<void()> fn, const QString &icon)
{
	QAction *action = menu->addAction(text);
	if (!shortcut.isEmpty()) {
		action->setShortcut(shortcut);
		action->setShortcutContext(Qt::ApplicationShortcut);
	}
	if (!icon.isEmpty()) {
		action->setData(icon);
	}
	connect(action, &QAction::triggered, this, [fn] { fn(); });
	addAction(action);
	m_commands << action;
	return action;
}

void MainWindow::buildMenus()
{
	QMenuBar *bar = menuBar();

	QMenu *file = bar->addMenu(tr("&File"));
	addCommand(file, tr("New File"), QKeySequence::New, [this] { newUntitled(); }, QStringLiteral("file"));
	addCommand(file, tr("Open File…"), QKeySequence::Open, [this] { openFileDialog(); }, QStringLiteral("file-code"));
	addCommand(file, tr("Open Folder…"), QKeySequence(tr("Ctrl+K, Ctrl+O")), [this] { openFolderDialog(); }, QStringLiteral("folder-open"));
	m_recentMenu = file->addMenu(tr("Open Recent"));
	rebuildRecentMenu();
	addCommand(file, tr("Clone Git Repository…"), QKeySequence(), [this] { cloneRepository(); }, QStringLiteral("git"));
	file->addSeparator();
	addCommand(file, tr("Save"), QKeySequence::Save, [this] { saveTab(currentTab()); }, QStringLiteral("check"));
	addCommand(file, tr("Save As…"), QKeySequence(tr("Ctrl+Shift+S")), [this] { saveTab(currentTab(), true); });
	addCommand(file, tr("Save All"), QKeySequence(tr("Ctrl+Alt+S")), [this] { saveAll(); });
	file->addSeparator();
	addCommand(file, tr("Close Editor"), QKeySequence(tr("Ctrl+W")), [this] { closeTab(m_tabs->currentIndex()); }, QStringLiteral("close"));
	addCommand(file, tr("Close Folder"), QKeySequence(), [this] { openFolder(QString()); });
	file->addSeparator();
	addCommand(file, tr("Settings"), QKeySequence(tr("Ctrl+,")), [this] { openSettings(); }, QStringLiteral("settings"));
	addCommand(file, tr("Theme Studio"), QKeySequence(tr("Ctrl+K, Ctrl+T")), [this] { openThemeStudio(); }, QStringLiteral("palette"));
	file->addSeparator();
	QAction *quit = addCommand(file, tr("Exit"), QKeySequence::Quit, [this] { close(); });
	quit->setMenuRole(QAction::QuitRole);

	auto withEditor = [this](std::function<void(CodeEditor *)> fn) {
		return [this, fn] {
			if (auto *tab = currentCodeTab()) {
				fn(tab->editor());
			}
		};
	};

	QMenu *edit = bar->addMenu(tr("&Edit"));
	addCommand(edit, tr("Undo"), QKeySequence::Undo, withEditor([](CodeEditor *e) { e->undo(); }))->setShortcutContext(Qt::WidgetShortcut);
	addCommand(edit, tr("Redo"), QKeySequence::Redo, withEditor([](CodeEditor *e) { e->redo(); }))->setShortcutContext(Qt::WidgetShortcut);
	edit->addSeparator();
	addCommand(edit, tr("Cut"), QKeySequence(), withEditor([](CodeEditor *e) { e->cut(); }));
	addCommand(edit, tr("Copy"), QKeySequence(), withEditor([](CodeEditor *e) { e->copy(); }));
	addCommand(edit, tr("Paste"), QKeySequence(), withEditor([](CodeEditor *e) { e->paste(); }));
	edit->addSeparator();
	addCommand(edit, tr("Find"), QKeySequence::Find, [this] { if (auto *t = currentCodeTab()) t->showFind(false); }, QStringLiteral("search"));
	addCommand(edit, tr("Replace"), QKeySequence(tr("Ctrl+H")), [this] { if (auto *t = currentCodeTab()) t->showFind(true); });
	addCommand(edit, tr("Find in Files"), QKeySequence(tr("Ctrl+Shift+F")), [this] {
		showSidePanel(SearchPanelIndex);
		m_search->focusSearch();
	}, QStringLiteral("search"));
	edit->addSeparator();
	addCommand(edit, tr("Toggle Line Comment"), QKeySequence(), withEditor([](CodeEditor *e) { e->toggleLineComment(); }));
	addCommand(edit, tr("Duplicate Line"), QKeySequence(), withEditor([](CodeEditor *e) { e->duplicateLines(); }));
	addCommand(edit, tr("Move Line Up"), QKeySequence(), withEditor([](CodeEditor *e) { e->moveLines(-1); }));
	addCommand(edit, tr("Move Line Down"), QKeySequence(), withEditor([](CodeEditor *e) { e->moveLines(1); }));
	addCommand(edit, tr("Format Document"), QKeySequence(tr("Shift+Alt+F")), withEditor([](CodeEditor *e) { e->formatDocument(); }));
	addCommand(edit, tr("Trigger Suggest"), QKeySequence(), withEditor([](CodeEditor *e) { e->triggerCompletion(true); }));

	QMenu *view = bar->addMenu(tr("&View"));
	addCommand(view, tr("Command Palette…"), QKeySequence(tr("Ctrl+Shift+P")), [this] { commandPalette(); }, QStringLiteral("search"));
	addCommand(view, tr("Quick Open File…"), QKeySequence(tr("Ctrl+P")), [this] { quickOpen(); }, QStringLiteral("file"));
	view->addSeparator();
	addCommand(view, tr("Explorer"), QKeySequence(tr("Ctrl+Shift+E")), [this] { showSidePanel(ExplorerPanelIndex); }, QStringLiteral("files"));
	addCommand(view, tr("Source Control"), QKeySequence(tr("Ctrl+Shift+G")), [this] { showSidePanel(GitPanelIndex); }, QStringLiteral("git"));
	addCommand(view, tr("Project, Build & Run"), QKeySequence(tr("Ctrl+Shift+R")), [this] { showSidePanel(ProjectPanelIndex); }, QStringLiteral("project"));
	view->addSeparator();
	addCommand(view, tr("Toggle Side Bar"), QKeySequence(tr("Ctrl+B")), [this] { toggleSidebar(); }, QStringLiteral("sidebar"));
	addCommand(view, tr("Toggle Panel"), QKeySequence(tr("Ctrl+J")), [this] { togglePanel(); }, QStringLiteral("panel"));
	addCommand(view, tr("Terminal"), QKeySequence(tr("Ctrl+`")), [this] {
		if (m_panelVisible && m_bottomTabs->currentIndex() == TerminalTab) {
			setPanelVisible(false);
		} else {
			showBottomTab(TerminalTab);
			m_terminal->focusInput();
		}
	}, QStringLiteral("terminal"));
	addCommand(view, tr("Output"), QKeySequence(tr("Ctrl+Shift+U")), [this] { showBottomTab(OutputTab); }, QStringLiteral("info"));
	addCommand(view, tr("Problems"), QKeySequence(tr("Ctrl+Shift+M")), [this] { showBottomTab(ProblemsTab); }, QStringLiteral("warning"));
	view->addSeparator();
	addCommand(view, tr("Zen Mode"), QKeySequence(tr("Ctrl+K, Z")), [this] { toggleZenMode(); });
	addCommand(view, tr("Toggle Full Screen"), QKeySequence(tr("F11")), [this] { isFullScreen() ? showNormal() : showFullScreen(); });
	addCommand(view, tr("Zoom In (Editor Font)"), QKeySequence(tr("Ctrl+=")), [] {
		Theme t = RYTE_THEME.theme();
		t.editorFontSize = qMin(48, t.editorFontSize + 1);
		RYTE_THEME.setTheme(t, false);
	});
	addCommand(view, tr("Zoom Out (Editor Font)"), QKeySequence(tr("Ctrl+-")), [] {
		Theme t = RYTE_THEME.theme();
		t.editorFontSize = qMax(8, t.editorFontSize - 1);
		RYTE_THEME.setTheme(t, false);
	});
	addCommand(view, tr("Color Theme…"), QKeySequence(tr("Ctrl+K, Ctrl+Shift+T")), [this] { themePicker(); }, QStringLiteral("palette"));

	QMenu *go = bar->addMenu(tr("&Go"));
	addCommand(go, tr("Go to File…"), QKeySequence(), [this] { quickOpen(); });
	addCommand(go, tr("Go to Line…"), QKeySequence(tr("Ctrl+G")), [this] { goToLine(); });
	addCommand(go, tr("Go to Definition"), QKeySequence(), withEditor([](CodeEditor *e) { e->goToDefinition(); }));
	go->addSeparator();
	addCommand(go, tr("Next Editor"), QKeySequence(tr("Ctrl+Tab")), [this] {
		if (m_tabs->count()) {
			m_tabs->setCurrentIndex((m_tabs->currentIndex() + 1) % m_tabs->count());
		}
	});
	addCommand(go, tr("Previous Editor"), QKeySequence(tr("Ctrl+Shift+Tab")), [this] {
		if (m_tabs->count()) {
			m_tabs->setCurrentIndex((m_tabs->currentIndex() - 1 + m_tabs->count()) % m_tabs->count());
		}
	});

	QMenu *run = bar->addMenu(tr("&Run"));
	addCommand(run, tr("Run Project"), QKeySequence(tr("F5")), [this] { runProject(int(ProjectTools::Action::Run)); }, QStringLiteral("play"));
	addCommand(run, tr("Run Current File"), QKeySequence(tr("Ctrl+F5")), [this] { runCurrentFile(); }, QStringLiteral("play"));
	addCommand(run, tr("Build Project"), QKeySequence(tr("Ctrl+Shift+B")), [this] { runProject(int(ProjectTools::Action::Build)); }, QStringLiteral("build"));
	addCommand(run, tr("Run Tests"), QKeySequence(), [this] { runProject(int(ProjectTools::Action::Test)); }, QStringLiteral("check"));
	addCommand(run, tr("Clean"), QKeySequence(), [this] { runProject(int(ProjectTools::Action::Clean)); }, QStringLiteral("trash"));
	addCommand(run, tr("Stop"), QKeySequence(tr("Shift+F5")), [this] { m_terminal->stop(); }, QStringLiteral("close"));
	run->addSeparator();
	addCommand(run, tr("Restart Language Server"), QKeySequence(), [this] {
		if (auto *tab = currentCodeTab()) {
			const QString id = LanguageServers::serverForLanguage(tab->editor()->language().id);
			if (!id.isEmpty()) {
				LanguageServers::instance().restart(id);
			}
		}
	}, QStringLiteral("refresh"));

	QMenu *terminal = bar->addMenu(tr("&Terminal"));
	addCommand(terminal, tr("Focus Terminal"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->focusInput(); }, QStringLiteral("terminal"));
	addCommand(terminal, tr("Clear Terminal"), QKeySequence(), [this] { m_terminal->clear(); });
	addCommand(terminal, tr("Run Command…"), QKeySequence(), [this] {
		bool ok = false;
		const QString cmd = QInputDialog::getText(this, tr("Run Command"), tr("Command"), QLineEdit::Normal, QString(), &ok);
		if (ok && !cmd.trimmed().isEmpty()) {
			runInTerminal(cmd, m_root);
		}
	});

	QMenu *gitMenu = bar->addMenu(tr("G&it"));
	auto &git = GitService::instance();
	addCommand(gitMenu, tr("Git: Refresh"), QKeySequence(), [&git] { git.refresh(); }, QStringLiteral("refresh"));
	addCommand(gitMenu, tr("Git: Commit…"), QKeySequence(), [this] { showSidePanel(GitPanelIndex); }, QStringLiteral("check"));
	addCommand(gitMenu, tr("Git: Pull"), QKeySequence(), [&git] { git.pull(); }, QStringLiteral("download"));
	addCommand(gitMenu, tr("Git: Push"), QKeySequence(), [&git] { git.push(); }, QStringLiteral("upload"));
	addCommand(gitMenu, tr("Git: Fetch"), QKeySequence(), [&git] { git.fetch(); }, QStringLiteral("refresh"));
	addCommand(gitMenu, tr("Git: Initialize Repository"), QKeySequence(), [&git] { git.init(); }, QStringLiteral("git"));
	addCommand(gitMenu, tr("Git: Clone…"), QKeySequence(), [this] { cloneRepository(); }, QStringLiteral("git"));

	QMenu *help = bar->addMenu(tr("&Help"));
	addCommand(help, tr("Welcome"), QKeySequence(), [this] { showWelcome(); }, QStringLiteral("logo"));
	addCommand(help, tr("Show All Commands"), QKeySequence(), [this] { commandPalette(); });
	QAction *about = addCommand(help, tr("About RYTE"), QKeySequence(), [this] { showAbout(); }, QStringLiteral("info"));
	about->setMenuRole(QAction::AboutRole);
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
	m_languageStatus = new QLabel(m_statusBar);
	m_lspStatus = new QLabel(m_statusBar);
	m_themeStatus = new QToolButton(m_statusBar);
	m_themeStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_themeStatus->setIconSize(QSize(14, 14));
	auto *encoding = new QLabel(QStringLiteral("UTF-8"), m_statusBar);

	layout->addWidget(m_branchStatus);
	layout->addWidget(m_problemStatus);
	layout->addStretch();
	layout->addWidget(m_cursorStatus);
	layout->addWidget(encoding);
	layout->addWidget(m_languageStatus);
	layout->addWidget(m_lspStatus);
	layout->addWidget(m_themeStatus);
	static_cast<QVBoxLayout *>(m_backdrop->layout())->addWidget(m_statusBar);

	connect(m_branchStatus, &QToolButton::clicked, this, [this] { showSidePanel(GitPanelIndex); });
	connect(m_problemStatus, &QToolButton::clicked, this, [this] { showBottomTab(ProblemsTab); });
	connect(m_themeStatus, &QToolButton::clicked, this, &MainWindow::themePicker);
	updateStatus();
}

void MainWindow::applyWindowChrome()
{
#ifdef Q_OS_WIN
	const HWND hwnd = reinterpret_cast<HWND>(winId());
	const BOOL dark = RYTE_THEME.theme().dark ? TRUE : FALSE;
	DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
	const int round = 2; /* DWMWCP_ROUND */
	DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
	const COLORREF caption = RGB(RYTE_THEME.theme().color("background").red(), RYTE_THEME.theme().color("background").green(),
		RYTE_THEME.theme().color("background").blue());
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
// Folders and files
// ---------------------------------------------------------------------------

void MainWindow::openFolder(const QString &path)
{
	m_root = path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	m_explorer->setRoot(m_root);
	m_search->setRoot(m_root);
	m_project->setRoot(m_root);
	m_problems->setRoot(m_root);
	GitService::instance().setRoot(m_root);
	LanguageServers::instance().setWorkspace(m_root);
	if (!m_root.isEmpty()) {
		m_terminal->setWorkingDirectory(m_root);
		addRecentFolder(m_root);
		setWindowTitle(QStringLiteral("%1 — RYTE").arg(QFileInfo(m_root).fileName()));
		QSettings().setValue(QStringLiteral("session/folder"), m_root);
	} else {
		setWindowTitle(QStringLiteral("RYTE"));
		QSettings().remove(QStringLiteral("session/folder"));
	}
	// Re-attach open editors to the new workspace's language servers.
	for (int i = 0; i < m_tabs->count(); ++i) {
		if (auto *tab = qobject_cast<CodeEditorTab *>(m_tabs->widget(i))) {
			tab->editor()->setLspClient(nullptr);
			if (auto *client = LanguageServers::instance().clientFor(tab->editor()->language().id)) {
				tab->editor()->setLspClient(client);
			}
		}
	}
	showSidePanel(ExplorerPanelIndex);
	updateStatus();
}

EditorTab *MainWindow::openFile(const QString &path, int line, int column)
{
	const QFileInfo fi(path);
	if (!fi.exists() || fi.isDir()) {
		if (fi.isDir()) {
			openFolder(path);
		}
		return nullptr;
	}
	for (int i = 0; i < m_tabs->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i));
		if (tab && !tab->filePath().isEmpty() && CodeEditorTab::samePath(tab->filePath(), fi.absoluteFilePath())) {
			m_tabs->setCurrentIndex(i);
			if (line >= 0) {
				if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
					code->editor()->goToLine(line, column);
				}
			}
			return tab;
		}
	}

	EditorTab *tab = nullptr;
	const QString abs = fi.absoluteFilePath();
	if (Languages::isFontFile(abs)) {
		tab = new FontViewer(abs, m_tabs);
	} else if (Languages::isImageFile(abs)) {
		tab = new ImageViewer(abs, m_tabs);
	} else {
		if (fi.size() > 50 * 1024 * 1024) {
			notify(tr("%1 is too large to open (over 50 MB)").arg(fi.fileName()), Toast::Warning);
			return nullptr;
		}
		auto *code = new CodeEditorTab(abs, m_tabs);
		connect(code->editor(), &CodeEditor::definitionRequested, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
		connect(code->editor(), &CodeEditor::cursorInfoChanged, this, [this](int l, int c) {
			m_cursorStatus->setText(tr("Ln %1, Col %2").arg(l).arg(c));
		});
		connect(code->editor(), &CodeEditor::statusMessage, this, [this](const QString &m) { notify(m); });
		connect(code, &EditorTab::modificationChanged, this, [this](bool modified) {
			if (modified && QSettings().value(QStringLiteral("editor/autoSave")).toString() == QLatin1String("afterDelay")) {
				m_autoSaveTimer.start();
			}
		});
		connect(code->editor()->document(), &QTextDocument::contentsChanged, this, [this] {
			if (QSettings().value(QStringLiteral("editor/autoSave")).toString() == QLatin1String("afterDelay")) {
				m_autoSaveTimer.start();
			}
		});
		tab = code;
		if (line >= 0) {
			code->editor()->goToLine(line, column);
		}
	}
	addTab(tab);
	return tab;
}

void MainWindow::addTab(EditorTab *tab, bool focus)
{
	const int index = m_tabs->addTab(tab, RYTE_THEME.icon(tab->iconName()), tab->title());
	m_tabs->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
	connect(tab, &EditorTab::titleChanged, this, [this, tab] { updateTabTitle(tab); });
	connect(tab, &EditorTab::modificationChanged, this, [this, tab] { updateTabTitle(tab); });
	if (focus) {
		m_tabs->setCurrentIndex(index);
	}
	if (m_welcome && tab != m_welcome && m_tabs->count() > 1) {
		const int w = m_tabs->indexOf(m_welcome);
		if (w >= 0) {
			m_tabs->removeTab(w);
			m_welcome->deleteLater();
		}
	}
}

void MainWindow::updateTabTitle(EditorTab *tab)
{
	const int index = m_tabs->indexOf(tab);
	if (index < 0) {
		return;
	}
	m_tabs->setTabText(index, tab->isModified() ? QStringLiteral("● ") + tab->title() : tab->title());
	m_tabs->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
}

EditorTab *MainWindow::currentTab() const
{
	return qobject_cast<EditorTab *>(m_tabs->currentWidget());
}

CodeEditorTab *MainWindow::currentCodeTab() const
{
	return qobject_cast<CodeEditorTab *>(m_tabs->currentWidget());
}

void MainWindow::onCurrentTabChanged(int index)
{
	if (index >= 0) {
		Anim::fadeIn(m_tabs->widget(index), 170);
		if (auto *code = currentCodeTab()) {
			code->editor()->setFocus();
			const QTextCursor c = code->editor()->textCursor();
			m_cursorStatus->setText(tr("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
			if (!code->filePath().isEmpty()) {
				m_explorer->revealFile(code->filePath());
			}
		}
	}
	updateStatus();
}

bool MainWindow::saveTab(EditorTab *tab, bool forceDialog)
{
	if (!tab) {
		return false;
	}
	auto *code = qobject_cast<CodeEditorTab *>(tab);
	if (code && (forceDialog || code->isUntitled())) {
		const QString start = code->filePath().isEmpty() ? m_root : code->filePath();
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
			notify(tr("Could not save %1").arg(tab->title()), Toast::Error);
		}
		return false;
	}
	GitService::instance().scheduleRefresh();
	return true;
}

void MainWindow::saveAll()
{
	for (int i = 0; i < m_tabs->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i));
		if (tab && tab->isModified()) {
			saveTab(tab);
		}
	}
}

bool MainWindow::closeTab(int index)
{
	auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(index));
	if (!tab) {
		return true;
	}
	if (tab->isModified()) {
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
	m_tabs->removeTab(index);
	tab->deleteLater();
	return true;
}

void MainWindow::newUntitled()
{
	addTab(CodeEditorTab::untitled(tr("Untitled-%1").arg(++m_untitledCounter), m_tabs));
}

void MainWindow::showWelcome()
{
	if (!m_welcome) {
		m_welcome = new WelcomePage(m_tabs);
		connect(m_welcome, &WelcomePage::openFolder, this, &MainWindow::openFolderDialog);
		connect(m_welcome, &WelcomePage::openFile, this, &MainWindow::openFileDialog);
		connect(m_welcome, &WelcomePage::newFile, this, &MainWindow::newUntitled);
		connect(m_welcome, &WelcomePage::cloneRepository, this, &MainWindow::cloneRepository);
		connect(m_welcome, &WelcomePage::openRecent, this, &MainWindow::openFolder);
		connect(m_welcome, &WelcomePage::openThemeStudio, this, &MainWindow::openThemeStudio);
		connect(m_welcome, &WelcomePage::openCommandPalette, this, &MainWindow::commandPalette);
		addTab(m_welcome);
	} else {
		m_tabs->setCurrentWidget(m_welcome);
	}
}

void MainWindow::openThemeStudio()
{
	for (int i = 0; i < m_tabs->count(); ++i) {
		if (qobject_cast<ThemeEditor *>(m_tabs->widget(i))) {
			m_tabs->setCurrentIndex(i);
			return;
		}
	}
	addTab(new ThemeEditor(m_tabs));
}

void MainWindow::openSettings()
{
	for (int i = 0; i < m_tabs->count(); ++i) {
		if (qobject_cast<SettingsPage *>(m_tabs->widget(i))) {
			m_tabs->setCurrentIndex(i);
			return;
		}
	}
	auto *page = new SettingsPage(m_tabs);
	connect(page, &SettingsPage::settingsChanged, this, [this] {
		for (int i = 0; i < m_tabs->count(); ++i) {
			if (auto *code = qobject_cast<CodeEditorTab *>(m_tabs->widget(i))) {
				code->editor()->applySettings();
			}
		}
	});
	addTab(page);
}

// ---------------------------------------------------------------------------
// Panels
// ---------------------------------------------------------------------------

void MainWindow::showSidePanel(int index)
{
	m_activityBar->setCurrent(index);
	if (m_sideStack->currentIndex() != index) {
		m_sideStack->setCurrentIndex(index);
		Anim::fadeIn(m_sideStack->currentWidget(), 180);
	}
	if (!m_sidebarVisible) {
		setSidebarVisible(true);
	}
}

void MainWindow::toggleSidebar()
{
	setSidebarVisible(!m_sidebarVisible);
}

void MainWindow::setSidebarVisible(bool visible, bool animate)
{
	if (visible == m_sidebarVisible && m_sideCard->isVisible() == visible) {
		return;
	}
	m_sidebarVisible = visible;
	m_activityBar->setExpanded(visible);
	if (visible) {
		m_sideCard->setMaximumWidth(0);
		m_sideCard->show();
		Anim::animateWidth(m_sideCard, 0, m_sidebarWidth, animate ? 240 : 0, [this] {
			m_sideCard->setMinimumWidth(160);
			m_sideCard->setMaximumWidth(QWIDGETSIZE_MAX);
			m_hSplit->setSizes({ m_sidebarWidth, m_hSplit->width() - m_sidebarWidth });
		});
	} else {
		m_sidebarWidth = qMax(180, m_sideCard->width());
		m_sideCard->setMinimumWidth(0);
		Anim::animateWidth(m_sideCard, m_sideCard->width(), 0, animate ? 200 : 0, [this] {
			m_sideCard->hide();
			m_sideCard->setMaximumWidth(QWIDGETSIZE_MAX);
		});
	}
}

void MainWindow::togglePanel()
{
	setPanelVisible(!m_panelVisible);
}

void MainWindow::setPanelVisible(bool visible, bool animate)
{
	if (visible == m_panelVisible) {
		return;
	}
	m_panelVisible = visible;
	if (visible) {
		m_bottomCard->setMaximumHeight(0);
		m_bottomCard->show();
		Anim::animateHeight(m_bottomCard, 0, m_panelHeight, animate ? 240 : 0, [this] {
			m_bottomCard->setMinimumHeight(80);
			m_bottomCard->setMaximumHeight(QWIDGETSIZE_MAX);
			m_vSplit->setSizes({ m_vSplit->height() - m_panelHeight, m_panelHeight });
		});
	} else {
		m_panelHeight = qMax(120, m_bottomCard->height());
		m_bottomCard->setMinimumHeight(0);
		Anim::animateHeight(m_bottomCard, m_bottomCard->height(), 0, animate ? 200 : 0, [this] {
			m_bottomCard->hide();
			m_bottomCard->setMaximumHeight(QWIDGETSIZE_MAX);
		});
	}
}

void MainWindow::showBottomTab(int index)
{
	m_bottomTabs->setCurrentIndex(index);
	setPanelVisible(true);
}

void MainWindow::toggleZenMode()
{
	m_zen = !m_zen;
	m_activityBar->setVisible(!m_zen);
	m_statusBar->setVisible(!m_zen);
	menuBar()->setVisible(!m_zen);
	if (m_zen) {
		setSidebarVisible(false);
		setPanelVisible(false);
		showFullScreen();
		notify(tr("Zen mode — press Ctrl+K Z to exit"));
	} else {
		setSidebarVisible(true);
		showNormal();
	}
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::openFolderDialog()
{
	const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Folder"), m_root.isEmpty() ? QDir::homePath() : m_root);
	if (!dir.isEmpty()) {
		openFolder(dir);
	}
}

void MainWindow::openFileDialog()
{
	const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open File"), m_root);
	for (const QString &f : files) {
		openFile(f);
	}
}

void MainWindow::quickOpen()
{
	if (m_root.isEmpty()) {
		openFileDialog();
		return;
	}
	static const QStringList skip = { ".git", "node_modules", "build", "out", ".gradle", ".idea", "bin", "obj", "__pycache__", ".venv", "venv", "target" };
	QList<PaletteItem> items;
	QDirIterator it(m_root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	const QDir root(m_root);
	while (it.hasNext() && items.size() < 30000) {
		const QString path = it.next();
		const QString rel = root.relativeFilePath(path);
		bool skipped = false;
		for (const QString &part : rel.split(QLatin1Char('/'))) {
			if (skip.contains(part)) {
				skipped = true;
				break;
			}
		}
		if (skipped) {
			continue;
		}
		const QString icon = Languages::isFontFile(path) ? QStringLiteral("font") : QStringLiteral("file-code");
		items << PaletteItem { QFileInfo(path).fileName(), rel, icon, [this, path] { openFile(path); } };
	}
	m_palette->open(items, tr("Search files by name (type : to go to a line)"));
}

void MainWindow::commandPalette()
{
	QList<PaletteItem> items;
	for (QAction *a : m_commands) {
		QString text = a->text();
		text.remove(QLatin1Char('&'));
		text.remove(QStringLiteral("…"));
		const QString shortcut = a->shortcut().toString(QKeySequence::NativeText);
		QPointer<QAction> action(a);
		items << PaletteItem { text, shortcut, a->data().toString(), [action] {
			if (action) {
				action->trigger();
			}
		} };
	}
	m_palette->open(items, tr("Type a command"));
}

void MainWindow::themePicker()
{
	QList<PaletteItem> items;
	const QString current = RYTE_THEME.theme().id;
	for (const Theme &t : RYTE_THEME.availableThemes()) {
		items << PaletteItem { t.name, t.id == current ? tr("current") : (t.builtIn ? tr("built-in") : tr("custom · %1").arg(t.author)),
			QStringLiteral("palette"), [t] { RYTE_THEME.setTheme(t, true); } };
	}
	items << PaletteItem { tr("Create or edit a theme…"), tr("Theme Studio"), QStringLiteral("plus"), [this] { openThemeStudio(); } };
	m_palette->open(items, tr("Select color theme"));
}

void MainWindow::goToLine()
{
	if (!currentCodeTab()) {
		return;
	}
	m_palette->open({}, tr("Line[:column]"), QStringLiteral(":"));
}

void MainWindow::cloneRepository()
{
	bool ok = false;
	const QString url = QInputDialog::getText(this, tr("Clone Repository"), tr("Repository URL"), QLineEdit::Normal,
		QStringLiteral("https://github.com/"), &ok).trimmed();
	if (!ok || url.isEmpty()) {
		return;
	}
	const QString parent = QFileDialog::getExistingDirectory(this, tr("Choose a folder to clone into"), QDir::homePath());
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
			openFolder(target);
		} else {
			notify(tr("Clone failed: %1").arg(out.trimmed().section(QLatin1Char('\n'), -1)), Toast::Error);
		}
	});
}

void MainWindow::runProject(int action)
{
	const auto act = static_cast<ProjectTools::Action>(action);
	if (m_root.isEmpty()) {
		if (act == ProjectTools::Action::Run) {
			runCurrentFile();
		}
		return;
	}
	QString cwd;
	const QString command = ProjectTools::commandFor(m_root, act, &cwd);
	if (command.isEmpty()) {
		if (act == ProjectTools::Action::Run) {
			runCurrentFile();
		} else {
			notify(tr("No build system detected in this folder"), Toast::Warning);
		}
		return;
	}
	saveAll();
	const bool cmake = QFileInfo::exists(m_root + QStringLiteral("/CMakeLists.txt"));
	m_runAfterBuild = cmake && act == ProjectTools::Action::Run;
	runInTerminal(command, cwd);
}

void MainWindow::runCurrentFile()
{
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		notify(tr("Open a source file to run it"), Toast::Warning);
		return;
	}
	saveTab(tab);
	QString cwd;
	const QString command = ProjectTools::runFileCommand(tab->filePath(), m_root, &cwd);
	if (command.isEmpty()) {
		notify(tr("Don't know how to run %1 files").arg(QFileInfo(tab->filePath()).suffix()), Toast::Warning);
		return;
	}
	runInTerminal(command, cwd);
}

void MainWindow::runInTerminal(const QString &command, const QString &cwd)
{
	showBottomTab(TerminalTab);
	m_terminal->runCommand(command, cwd.isEmpty() ? m_root : cwd);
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
	recent.removeAll(path);
	recent.prepend(path);
	while (recent.size() > 12) {
		recent.removeLast();
	}
	s.setValue(QStringLiteral("recentFolders"), recent);
	rebuildRecentMenu();
	if (m_welcome) {
		m_welcome->refreshRecent();
	}
}

void MainWindow::rebuildRecentMenu()
{
	m_recentMenu->clear();
	const QStringList recent = QSettings().value(QStringLiteral("recentFolders")).toStringList();
	for (const QString &path : recent) {
		m_recentMenu->addAction(QDir::toNativeSeparators(path), this, [this, path] { openFolder(path); });
	}
	if (recent.isEmpty()) {
		m_recentMenu->addAction(tr("(empty)"))->setEnabled(false);
	} else {
		m_recentMenu->addSeparator();
		m_recentMenu->addAction(tr("Clear Recent"), this, [this] {
			QSettings().remove(QStringLiteral("recentFolders"));
			rebuildRecentMenu();
		});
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

	const int errors = m_problems->errorCount();
	const int warnings = m_problems->warningCount();
	m_problemStatus->setIcon(RYTE_THEME.icon(QStringLiteral("error"), errors ? t.color("error") : t.color("statusBarText")));
	m_problemStatus->setText(QStringLiteral("%1  ⚠ %2").arg(errors).arg(warnings));

	m_themeStatus->setIcon(RYTE_THEME.icon(QStringLiteral("palette"), t.color("statusBarText")));
	m_themeStatus->setText(t.name);

	if (auto *code = currentCodeTab()) {
		const LanguageDef &lang = code->editor()->language();
		m_languageStatus->setText(lang.name);
		const QString serverId = LanguageServers::serverForLanguage(lang.id);
		if (serverId.isEmpty()) {
			m_lspStatus->clear();
		} else {
			const QString status = LanguageServers::instance().statusFor(serverId);
			m_lspStatus->setText(QStringLiteral("{ } %1").arg(status == QLatin1String("ready") ? serverId : serverId + QStringLiteral(": ") + status));
		}
		m_cursorStatus->show();
	} else {
		m_languageStatus->clear();
		m_lspStatus->clear();
		m_cursorStatus->hide();
	}
}

void MainWindow::showAbout()
{
	QMessageBox box(this);
	box.setWindowTitle(tr("About RYTE"));
	box.setIconPixmap(QPixmap(QStringLiteral(":/icons/app-256.png")).scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
	box.setText(QStringLiteral("<h2>RYTE</h2><p>%1 %2</p><p>%3</p>")
		.arg(tr("Version"), QStringLiteral(RYTE_VERSION), tr("A native C++ code editor by <b>korscripterdev</b>.")));
	box.setInformativeText(tr("Built with Qt %1. Language intelligence is provided by open-source language servers "
							  "(clangd, basedpyright, csharp-ls, Eclipse JDT LS, Kotlin Language Server).")
		.arg(QString::fromLatin1(qVersion())));
	box.exec();
}

// ---------------------------------------------------------------------------
// Session
// ---------------------------------------------------------------------------

void MainWindow::restoreSession()
{
	QSettings s;
	const QString folder = s.value(QStringLiteral("session/folder")).toString();
	if (!folder.isEmpty() && QDir(folder).exists()) {
		openFolder(folder);
	}
	const QStringList files = s.value(QStringLiteral("session/files")).toStringList();
	for (const QString &f : files) {
		if (QFileInfo::exists(f)) {
			openFile(f);
		}
	}
	const QString current = s.value(QStringLiteral("session/current")).toString();
	if (!current.isEmpty()) {
		openFile(current);
	}
	ensureWelcome();
}

void MainWindow::ensureWelcome()
{
	if (m_tabs->count() == 0) {
		showWelcome();
	}
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	QStringList unsaved;
	for (int i = 0; i < m_tabs->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i));
		if (tab && tab->isModified()) {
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
	}
	QSettings s;
	QStringList files;
	for (int i = 0; i < m_tabs->count(); ++i) {
		auto *tab = qobject_cast<EditorTab *>(m_tabs->widget(i));
		if (tab && !tab->filePath().isEmpty()) {
			files << tab->filePath();
		}
	}
	s.setValue(QStringLiteral("session/files"), files);
	s.setValue(QStringLiteral("session/current"), currentTab() ? currentTab()->filePath() : QString());
	s.setValue(QStringLiteral("window/geometry"), saveGeometry());
	LanguageServers::instance().stopAll();
	event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls()) {
		event->acceptProposedAction();
	}
}

void MainWindow::dropEvent(QDropEvent *event)
{
	for (const QUrl &url : event->mimeData()->urls()) {
		const QString path = url.toLocalFile();
		if (QFileInfo(path).isDir()) {
			openFolder(path);
		} else {
			openFile(path);
		}
	}
}
