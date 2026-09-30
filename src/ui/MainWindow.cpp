#include "ui/MainWindow.h"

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
#include "terminal/TerminalWidget.h"
#include "theme/ThemeEditor.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/OutlinePanel.h"
#include "ui/ProblemsPanel.h"
#include "ui/ReferencesPanel.h"
#include "ui/SettingsPage.h"
#include "ui/Toast.h"
#include "ui/WelcomePage.h"

#include <QApplication>
#include <QClipboard>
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
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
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

namespace {

enum SidePanels { ExplorerPanelIndex, SearchPanelIndex, GitPanelIndex, ProjectPanelIndex, DebugPanelIndex };
enum BottomTabs { TerminalTab, OutputTab, ProblemsTab, ReferencesTab, DebugConsoleTab };

QFrame *makeCard(const QString &name, QWidget *parent)
{
	auto *card = new QFrame(parent);
	card->setObjectName(name);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(1, 1, 1, 1);
	layout->setSpacing(0);
	return card;
}

QToolButton *stripButton(const QString &tooltip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setToolTip(tooltip);
	b->setAutoRaise(true);
	b->setIconSize(QSize(18, 18));
	b->setFixedSize(30, 28);
	return b;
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

	QSettings s;
	m_sidebarSide = s.value(QStringLiteral("layout/sidebar"), QStringLiteral("left")).toString() == QLatin1String("right") ? Side::Right : Side::Left;
	const QString panel = s.value(QStringLiteral("layout/panel"), QStringLiteral("bottom")).toString();
	m_panelPosition = panel == QLatin1String("left") ? PanelPosition::Left : panel == QLatin1String("right") ? PanelPosition::Right : PanelPosition::Bottom;
	m_sidebarVisible = s.value(QStringLiteral("layout/sidebarVisible"), true).toBool();
	m_secondaryVisible = s.value(QStringLiteral("layout/secondaryVisible"), false).toBool();
	m_panelVisible = s.value(QStringLiteral("layout/panelVisible"), true).toBool();
	m_activityVisible = s.value(QStringLiteral("layout/activityBar"), true).toBool();
	m_statusVisible = s.value(QStringLiteral("layout/statusBar"), true).toBool();
	m_sidebarWidth = s.value(QStringLiteral("layout/sidebarWidth"), 280).toInt();
	m_secondaryWidth = s.value(QStringLiteral("layout/secondaryWidth"), 260).toInt();
	m_panelSize = s.value(QStringLiteral("layout/panelSize"), 260).toInt();

	buildLayout();
	buildMenus();
	buildStatusBar();
	applyLayout();

	auto &servers = LanguageServers::instance();
	connect(&servers, &LanguageServers::logMessage, this, &MainWindow::appendOutput);
	connect(&servers, &LanguageServers::notify, this, [this](const QString &m) { notify(m); });
	connect(&servers, &LanguageServers::diagnosticsChanged, m_problems, &ProblemsPanel::setDiagnostics);
	connect(&servers, &LanguageServers::statusChanged, this, &MainWindow::updateStatus);
	connect(&servers, &LanguageServers::clientReady, this, [this](const QString &, LspClient *client) {
		connect(client, &LspClient::applyEditRequested, this, &MainWindow::applyWorkspaceEdit, Qt::UniqueConnection);
	});

	auto &git = GitService::instance();
	connect(&git, &GitService::output, this, &MainWindow::appendOutput);
	connect(&git, &GitService::statusChanged, this, &MainWindow::updateStatus);
	connect(&git, &GitService::operationFinished, this, [this](const QString &op, bool ok, const QString &msg) {
		notify(QStringLiteral("%1: %2").arg(op, msg.isEmpty() ? (ok ? tr("done") : tr("failed")) : msg), ok ? Toast::Success : Toast::Error);
	});

	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		const int gap = RYTE_THEME.theme().panelGap;
		m_backdrop->layout()->setContentsMargins(gap, 0, gap, 0);
		m_backdrop->layout()->setSpacing(gap);
		m_row->setSpacing(gap);
		m_hSplit->setHandleWidth(gap);
		m_vSplit->setHandleWidth(gap);
		m_editorSplit->setHandleWidth(gap);
		setWindowOpacity(RYTE_THEME.theme().windowOpacity);
		for (EditorTab *tab : allTabs()) {
			if (QTabWidget *g = groupOf(tab)) {
				g->setTabIcon(g->indexOf(tab), RYTE_THEME.icon(tab->iconName()));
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

	m_autoSaveTimer.setSingleShot(true);
	m_autoSaveTimer.setInterval(1000);
	connect(&m_autoSaveTimer, &QTimer::timeout, this, [this] {
		for (EditorTab *tab : allTabs()) {
			if (tab->isModified() && !tab->filePath().isEmpty()) {
				tab->save();
			}
		}
	});
	connect(qApp, &QApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
		if (state != Qt::ApplicationActive && QSettings().value(QStringLiteral("editor/autoSave")).toString() == QLatin1String("onFocusChange")) {
			m_autoSaveTimer.start(0);
		}
		if (state == Qt::ApplicationActive) {
			GitService::instance().scheduleRefresh();
		}
	});

	const QByteArray geometry = s.value(QStringLiteral("window/geometry")).toByteArray();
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
	outer->setContentsMargins(gap, 0, gap, 0);
	outer->setSpacing(gap);

	auto *strip = new QHBoxLayout;
	strip->setContentsMargins(0, 4, 0, 0);
	buildTitleStrip(strip);
	outer->addLayout(strip);

	m_row = new QHBoxLayout;
	m_row->setSpacing(gap);
	outer->addLayout(m_row, 1);

	m_activityBar = new ActivityBar(m_backdrop);
	m_activityBar->addItem(QStringLiteral("files"), tr("Explorer (Ctrl+Shift+E)"));
	m_activityBar->addItem(QStringLiteral("search"), tr("Search (Ctrl+Shift+F)"));
	m_activityBar->addItem(QStringLiteral("git"), tr("Source Control (Ctrl+Shift+G)"));
	m_activityBar->addItem(QStringLiteral("project"), tr("Project, Build & Run"));
	m_activityBar->addItem(QStringLiteral("bug"), tr("Run and Debug (Ctrl+Shift+D)"));
	m_activityBar->addBottomItem(QStringLiteral("palette"), tr("Theme Studio"), [this] { openThemeStudio(); });
	m_activityBar->addBottomItem(QStringLiteral("settings"), tr("Settings"), [this] { openSettings(); });
	m_row->addWidget(m_activityBar);

	m_hSplit = new QSplitter(Qt::Horizontal, m_backdrop);
	m_hSplit->setHandleWidth(gap);
	m_hSplit->setChildrenCollapsible(false);
	m_row->addWidget(m_hSplit, 1);

	// Primary side bar.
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
	m_debugPanel = new DebugPanel(m_sideStack);
	m_sideStack->addWidget(m_debugPanel);
	m_sideCard->setMinimumWidth(160);

	// Editor + bottom panel.
	m_vSplit = new QSplitter(Qt::Vertical, m_hSplit);
	m_vSplit->setHandleWidth(gap);
	m_vSplit->setChildrenCollapsible(false);

	m_editorCard = makeCard(QStringLiteral("EditorCard"), m_vSplit);
	m_editorCard->layout()->setContentsMargins(6, 0, 6, 4);
	m_editorSplit = new QSplitter(Qt::Horizontal, m_editorCard);
	m_editorSplit->setHandleWidth(gap);
	m_editorSplit->setChildrenCollapsible(false);
	m_editorCard->layout()->addWidget(m_editorSplit);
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
	m_references = new ReferencesPanel(m_bottomTabs);
	m_bottomTabs->addTab(m_terminal, RYTE_THEME.icon(QStringLiteral("terminal")), tr("Terminal"));
	m_bottomTabs->addTab(m_output, RYTE_THEME.icon(QStringLiteral("info")), tr("Output"));
	m_bottomTabs->addTab(m_problems, RYTE_THEME.icon(QStringLiteral("warning")), tr("Problems"));
	m_bottomTabs->addTab(m_references, RYTE_THEME.icon(QStringLiteral("search")), tr("References"));
	m_debugConsole = new DebugConsole(m_bottomTabs);
	m_bottomTabs->addTab(m_debugConsole, RYTE_THEME.icon(QStringLiteral("bug")), tr("Debug Console"));
	auto *closePanel = new QToolButton(m_bottomTabs);
	closePanel->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	closePanel->setToolTip(tr("Hide panel (Ctrl+J)"));
	m_bottomTabs->setCornerWidget(closePanel, Qt::TopRightCorner);

	// Secondary side bar (outline).
	m_secondaryCard = makeCard(QStringLiteral("Card"), m_hSplit);
	m_outline = new OutlinePanel(m_secondaryCard);
	m_secondaryCard->layout()->addWidget(m_outline);
	m_secondaryCard->setMinimumWidth(160);

	m_palette = new CommandPalette(m_backdrop);
	m_palette->setTextHandler([this](const QString &text) {
		if (auto *tab = currentCodeTab()) {
			const QStringList parts = text.mid(1).split(QLatin1Char(':'));
			tab->editor()->goToLine(parts.value(0).toInt() - 1, qMax(0, parts.value(1).toInt() - 1));
		}
		return true;
	});

	setActiveGroup(createGroup());
	m_debugToolbar = new DebugToolbar(m_backdrop);
	wireDebugger();

	connect(m_activityBar, &ActivityBar::currentChanged, this, &MainWindow::showSidePanel);
	connect(m_activityBar, &ActivityBar::toggleRequested, this, [this] { setSidebarVisible(!m_sidebarVisible); });
	connect(closePanel, &QToolButton::clicked, this, [this] { setPanelVisible(false); });

	connect(m_explorer, &ExplorerPanel::fileActivated, this, [this](const QString &p) { openFile(p); });
	connect(m_explorer, &ExplorerPanel::openFolderRequested, this, &MainWindow::openFolderDialog);
	connect(m_explorer, &ExplorerPanel::openTerminalAt, this, [this](const QString &dir) {
		m_terminal->setWorkingDirectory(dir);
		showBottomTab(TerminalTab);
		m_terminal->focusInput();
	});
	connect(m_explorer, &ExplorerPanel::fileRenamed, this, [this](const QString &from, const QString &to) {
		for (EditorTab *tab : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(tab);
			if (code && CodeEditorTab::samePath(code->filePath(), from)) {
				code->saveAs(to);
				updateTabTitle(code);
			}
		}
	});
	connect(m_search, &SearchPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_problems, &ProblemsPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_problems, &ProblemsPanel::countsChanged, this, &MainWindow::updateStatus);
	connect(m_references, &ReferencesPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_git, &GitPanel::openDiff, this, [this](const QString &title, const QString &diff) {
		addTab(new CodeEditorTab(title, diff, QStringLiteral("diff"), m_activeGroup));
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
	connect(m_hSplit, &QSplitter::splitterMoved, this, [this] {
		if (m_sideCard->isVisible() && m_sideCard->maximumWidth() == QWIDGETSIZE_MAX) {
			m_sidebarWidth = m_sideCard->width();
		}
		if (m_secondaryCard->isVisible() && m_secondaryCard->maximumWidth() == QWIDGETSIZE_MAX) {
			m_secondaryWidth = m_secondaryCard->width();
		}
		if (m_panelPosition != PanelPosition::Bottom && m_bottomCard->isVisible()) {
			m_panelSize = m_bottomCard->width();
		}
	});
	connect(m_vSplit, &QSplitter::splitterMoved, this, [this] {
		if (m_panelPosition == PanelPosition::Bottom && m_bottomCard->isVisible()) {
			m_panelSize = m_bottomCard->height();
		}
	});

	m_activityBar->setCurrent(ExplorerPanelIndex, false);
}

void MainWindow::buildTitleStrip(QHBoxLayout *layout)
{
	layout->setSpacing(2);
	layout->addStretch(1);

	// Command center: a search box in the title area that opens quick open / the palette.
	m_commandCenter = new QToolButton(m_backdrop);
	m_commandCenter->setObjectName(QStringLiteral("CommandCenter"));
	m_commandCenter->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_commandCenter->setIconSize(QSize(14, 14));
	m_commandCenter->setMinimumWidth(360);
	m_commandCenter->setMaximumWidth(560);
	m_commandCenter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_commandCenter->setFixedHeight(28);
	m_commandCenter->setToolTip(tr("Search files (Ctrl+P) — commands with Ctrl+Shift+P"));
	layout->addWidget(m_commandCenter, 2);
	layout->addStretch(1);

	m_layoutButton = stripButton(tr("Customize Layout…"), m_backdrop);
	m_primaryButton = stripButton(tr("Toggle Primary Side Bar (Ctrl+B)"), m_backdrop);
	m_panelButton = stripButton(tr("Toggle Panel (Ctrl+J)"), m_backdrop);
	m_secondaryButton = stripButton(tr("Toggle Secondary Side Bar (Ctrl+Alt+B)"), m_backdrop);
	layout->addWidget(m_layoutButton);
	layout->addWidget(m_primaryButton);
	layout->addWidget(m_panelButton);
	layout->addWidget(m_secondaryButton);

	connect(m_commandCenter, &QToolButton::clicked, this, &MainWindow::quickOpen);
	connect(m_layoutButton, &QToolButton::clicked, this, &MainWindow::showLayoutMenu);
	connect(m_primaryButton, &QToolButton::clicked, this, [this] { setSidebarVisible(!m_sidebarVisible); });
	connect(m_panelButton, &QToolButton::clicked, this, [this] { setPanelVisible(!m_panelVisible); });
	connect(m_secondaryButton, &QToolButton::clicked, this, [this] { setSecondaryVisible(!m_secondaryVisible); });
}

void MainWindow::updateLayoutButtons()
{
	const Theme &t = RYTE_THEME.theme();
	const QColor on = t.color("iconActive");
	const QColor off = t.color("icon");
	const bool left = m_sidebarSide == Side::Left;
	const QString primary = left ? QStringLiteral("sidebar-left") : QStringLiteral("sidebar-right");
	const QString secondary = left ? QStringLiteral("sidebar-right") : QStringLiteral("sidebar-left");
	const QString panel = m_panelPosition == PanelPosition::Bottom ? QStringLiteral("panel-bottom")
		: m_panelPosition == PanelPosition::Left ? QStringLiteral("sidebar-left") : QStringLiteral("sidebar-right");

	m_layoutButton->setIcon(RYTE_THEME.icon(QStringLiteral("layout"), off));
	m_primaryButton->setIcon(RYTE_THEME.icon(m_sidebarVisible ? primary + QStringLiteral("-on") : primary, m_sidebarVisible ? on : off));
	m_panelButton->setIcon(RYTE_THEME.icon(m_panelVisible ? panel + QStringLiteral("-on") : panel, m_panelVisible ? on : off));
	m_secondaryButton->setIcon(RYTE_THEME.icon(m_secondaryVisible ? secondary + QStringLiteral("-on") : secondary, m_secondaryVisible ? on : off));

	m_commandCenter->setIcon(RYTE_THEME.icon(QStringLiteral("search"), t.color("textMuted")));
	m_commandCenter->setText(m_root.isEmpty() ? QStringLiteral("RYTE") : QFileInfo(m_root).fileName());
	m_commandCenter->setStyleSheet(QStringLiteral(
		"QToolButton#CommandCenter { background: %1; border: 1px solid %2; border-radius: %3px; color: %4; padding: 0 12px; }"
		"QToolButton#CommandCenter:hover { background: %5; border-color: %6; }")
			.arg(t.color("surfaceAlt").name(QColor::HexArgb), t.color("border").name(QColor::HexArgb))
			.arg(t.radiusSmall)
			.arg(t.color("textMuted").name(), t.color("hover").name(QColor::HexArgb), t.color("accent").name()));
}

void MainWindow::showLayoutMenu()
{
	QMenu menu(this);
	auto section = [&](const QString &title) {
		if (!menu.isEmpty()) {
			menu.addSeparator();
		}
		QAction *header = menu.addAction(title.toUpper());
		header->setEnabled(false);
		QFont f = header->font();
		f.setPointSizeF(f.pointSizeF() * 0.85);
		f.setBold(true);
		header->setFont(f);
	};
	auto check = [&](const QString &text, bool checked, std::function<void()> fn) {
		QAction *a = menu.addAction(text, this, fn);
		a->setCheckable(true);
		a->setChecked(checked);
		return a;
	};
	section(tr("Visibility"));
	check(tr("Primary Side Bar"), m_sidebarVisible, [this] { setSidebarVisible(!m_sidebarVisible); });
	check(tr("Secondary Side Bar (Outline)"), m_secondaryVisible, [this] { setSecondaryVisible(!m_secondaryVisible); });
	check(tr("Panel (Terminal, Output, Problems)"), m_panelVisible, [this] { setPanelVisible(!m_panelVisible); });
	check(tr("Activity Bar"), m_activityVisible, [this] {
		m_activityVisible = !m_activityVisible;
		m_activityBar->setVisible(m_activityVisible);
		saveLayoutState();
	});
	check(tr("Status Bar"), m_statusVisible, [this] {
		m_statusVisible = !m_statusVisible;
		m_statusBar->setVisible(m_statusVisible);
		saveLayoutState();
	});
	check(tr("Minimap"), QSettings().value(QStringLiteral("editor/minimap"), true).toBool(), [this] {
		const bool on = !QSettings().value(QStringLiteral("editor/minimap"), true).toBool();
		QSettings().setValue(QStringLiteral("editor/minimap"), on);
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				code->editor()->setMinimapVisible(on);
			}
		}
	});
	section(tr("Primary Side Bar Position"));
	check(tr("Left"), m_sidebarSide == Side::Left, [this] { setSidebarSide(Side::Left); });
	check(tr("Right"), m_sidebarSide == Side::Right, [this] { setSidebarSide(Side::Right); });
	section(tr("Panel Position"));
	check(tr("Bottom"), m_panelPosition == PanelPosition::Bottom, [this] { setPanelPosition(PanelPosition::Bottom); });
	check(tr("Left"), m_panelPosition == PanelPosition::Left, [this] { setPanelPosition(PanelPosition::Left); });
	check(tr("Right"), m_panelPosition == PanelPosition::Right, [this] { setPanelPosition(PanelPosition::Right); });
	section(tr("Modes"));
	menu.addAction(tr("Zen Mode"), this, &MainWindow::toggleZenMode);
	menu.addAction(tr("Full Screen"), this, [this] { isFullScreen() ? showNormal() : showFullScreen(); });
	menu.exec(m_layoutButton->mapToGlobal(QPoint(m_layoutButton->width() - menu.sizeHint().width(), m_layoutButton->height() + 4)));
}

void MainWindow::setSidebarSide(Side side)
{
	m_sidebarSide = side;
	applyLayout();
	saveLayoutState();
}

void MainWindow::setPanelPosition(PanelPosition position)
{
	m_panelPosition = position;
	m_panelSize = position == PanelPosition::Bottom ? 260 : 420;
	m_panelVisible = true;
	applyLayout();
	saveLayoutState();
}

void MainWindow::applyLayout()
{
	// Activity bar sits next to the primary side bar.
	m_row->removeWidget(m_activityBar);
	m_row->insertWidget(m_sidebarSide == Side::Left ? 0 : m_row->count(), m_activityBar);
	m_activityBar->setVisible(m_activityVisible && !m_zen);

	// Horizontal order: [primary] [panel?] [center] [panel?] [secondary], mirrored for a right side bar.
	QList<QWidget *> order;
	QWidget *first = m_sidebarSide == Side::Left ? static_cast<QWidget *>(m_sideCard) : m_secondaryCard;
	QWidget *last = m_sidebarSide == Side::Left ? static_cast<QWidget *>(m_secondaryCard) : m_sideCard;
	order << first;
	if (m_panelPosition == PanelPosition::Left) {
		order << m_bottomCard;
	}
	order << m_vSplit;
	if (m_panelPosition == PanelPosition::Right) {
		order << m_bottomCard;
	}
	order << last;
	if (m_panelPosition == PanelPosition::Bottom) {
		m_vSplit->insertWidget(1, m_bottomCard);
	}
	for (int i = 0; i < order.size(); ++i) {
		m_hSplit->insertWidget(i, order.at(i));
	}
	for (int i = 0; i < m_hSplit->count(); ++i) {
		m_hSplit->setStretchFactor(i, m_hSplit->widget(i) == m_vSplit ? 1 : 0);
	}
	m_vSplit->setStretchFactor(0, 1);

	m_sideCard->setVisible(m_sidebarVisible);
	m_secondaryCard->setVisible(m_secondaryVisible);
	m_bottomCard->setVisible(m_panelVisible);
	m_bottomCard->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
	m_bottomCard->setMinimumSize(m_panelPosition == PanelPosition::Bottom ? QSize(0, 80) : QSize(200, 0));
	m_activityBar->setExpanded(m_sidebarVisible);

	QList<int> sizes;
	for (int i = 0; i < m_hSplit->count(); ++i) {
		QWidget *w = m_hSplit->widget(i);
		sizes << (w == m_sideCard ? m_sidebarWidth : w == m_secondaryCard ? m_secondaryWidth : w == m_bottomCard ? m_panelSize : 1000);
	}
	m_hSplit->setSizes(sizes);
	if (m_panelPosition == PanelPosition::Bottom) {
		m_vSplit->setSizes({ 1000, m_panelSize });
	}
	updateLayoutButtons();
}

void MainWindow::saveLayoutState()
{
	QSettings s;
	s.setValue(QStringLiteral("layout/sidebar"), m_sidebarSide == Side::Left ? QStringLiteral("left") : QStringLiteral("right"));
	s.setValue(QStringLiteral("layout/panel"), m_panelPosition == PanelPosition::Bottom ? QStringLiteral("bottom")
			: m_panelPosition == PanelPosition::Left ? QStringLiteral("left") : QStringLiteral("right"));
	s.setValue(QStringLiteral("layout/sidebarVisible"), m_sidebarVisible);
	s.setValue(QStringLiteral("layout/secondaryVisible"), m_secondaryVisible);
	s.setValue(QStringLiteral("layout/panelVisible"), m_panelVisible);
	s.setValue(QStringLiteral("layout/activityBar"), m_activityVisible);
	s.setValue(QStringLiteral("layout/statusBar"), m_statusVisible);
	s.setValue(QStringLiteral("layout/sidebarWidth"), m_sidebarWidth);
	s.setValue(QStringLiteral("layout/secondaryWidth"), m_secondaryWidth);
	s.setValue(QStringLiteral("layout/panelSize"), m_panelSize);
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
	auto withEditor = [this](std::function<void(CodeEditor *)> fn) {
		return [this, fn] {
			if (auto *tab = currentCodeTab()) {
				fn(tab->editor());
			}
		};
	};
	// Editor keys are handled by the editor itself; the menu only shows the hint after the tab.
	auto hint = [](const QString &text, const char *keys) {
		return text + QLatin1Char('\t') + QKeySequence(QString::fromLatin1(keys)).toString(QKeySequence::NativeText);
	};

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
	addCommand(file, tr("Revert File"), QKeySequence(), [this] {
		if (auto *tab = currentTab()) {
			tab->reload();
		}
	}, QStringLiteral("undo"));
	file->addSeparator();
	addCommand(file, tr("Close Editor"), QKeySequence(tr("Ctrl+W")), [this] { closeTab(currentTab()); }, QStringLiteral("close"));
	addCommand(file, tr("Close Other Editors"), QKeySequence(), [this] { closeOtherTabs(); });
	addCommand(file, tr("Close Folder"), QKeySequence(), [this] { openFolder(QString()); });
	file->addSeparator();
	addCommand(file, tr("Settings"), QKeySequence(tr("Ctrl+,")), [this] { openSettings(); }, QStringLiteral("settings"));
	addCommand(file, tr("Theme Studio"), QKeySequence(tr("Ctrl+K, Ctrl+T")), [this] { openThemeStudio(); }, QStringLiteral("palette"));
	file->addSeparator();
	QAction *quit = addCommand(file, tr("Exit"), QKeySequence::Quit, [this] { close(); });
	quit->setMenuRole(QAction::QuitRole);

	QMenu *edit = bar->addMenu(tr("&Edit"));
	addCommand(edit, hint(tr("Undo"), "Ctrl+Z"), QKeySequence(), withEditor([](CodeEditor *e) { e->undo(); }), QStringLiteral("undo"));
	addCommand(edit, hint(tr("Redo"), "Ctrl+Y"), QKeySequence(), withEditor([](CodeEditor *e) { e->redo(); }));
	edit->addSeparator();
	addCommand(edit, hint(tr("Cut"), "Ctrl+X"), QKeySequence(), withEditor([](CodeEditor *e) { e->cut(); }));
	addCommand(edit, hint(tr("Copy"), "Ctrl+C"), QKeySequence(), withEditor([](CodeEditor *e) { e->copy(); }));
	addCommand(edit, hint(tr("Paste"), "Ctrl+V"), QKeySequence(), withEditor([](CodeEditor *e) { e->paste(); }));
	edit->addSeparator();
	addCommand(edit, tr("Find"), QKeySequence::Find, [this] { if (auto *t = currentCodeTab()) t->showFind(false); }, QStringLiteral("search"));
	addCommand(edit, tr("Replace"), QKeySequence(tr("Ctrl+H")), [this] { if (auto *t = currentCodeTab()) t->showFind(true); });
	addCommand(edit, tr("Find in Files"), QKeySequence(tr("Ctrl+Shift+F")), [this] {
		showSidePanel(SearchPanelIndex);
		m_search->focusSearch();
	}, QStringLiteral("search"));
	edit->addSeparator();
	addCommand(edit, hint(tr("Toggle Line Comment"), "Ctrl+/"), QKeySequence(), withEditor([](CodeEditor *e) { e->toggleLineComment(); }));
	addCommand(edit, hint(tr("Toggle Block Comment"), "Shift+Alt+A"), QKeySequence(), withEditor([](CodeEditor *e) { e->toggleBlockComment(); }));
	addCommand(edit, tr("Format Document"), QKeySequence(tr("Shift+Alt+F")), withEditor([](CodeEditor *e) { e->formatDocument(); }));
	addCommand(edit, hint(tr("Trigger Suggest"), "Ctrl+Space"), QKeySequence(), withEditor([](CodeEditor *e) { e->triggerCompletion(true); }));
	addCommand(edit, tr("Transform to Uppercase"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(0); }));
	addCommand(edit, tr("Transform to Lowercase"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(1); }));
	addCommand(edit, tr("Transform to Title Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(2); }));
	addCommand(edit, tr("Sort Lines Ascending"), QKeySequence(), withEditor([](CodeEditor *e) { e->sortLines(); }));

	QMenu *selection = bar->addMenu(tr("&Selection"));
	addCommand(selection, hint(tr("Select All"), "Ctrl+A"), QKeySequence(), withEditor([](CodeEditor *e) { e->selectAll(); }));
	addCommand(selection, hint(tr("Copy Line Down"), "Shift+Alt+Down"), QKeySequence(), withEditor([](CodeEditor *e) { e->duplicateLines(); }));
	addCommand(selection, hint(tr("Move Line Up"), "Alt+Up"), QKeySequence(), withEditor([](CodeEditor *e) { e->moveLines(-1); }));
	addCommand(selection, hint(tr("Move Line Down"), "Alt+Down"), QKeySequence(), withEditor([](CodeEditor *e) { e->moveLines(1); }));
	addCommand(selection, hint(tr("Delete Line"), "Ctrl+Shift+K"), QKeySequence(), withEditor([](CodeEditor *e) { e->deleteLines(); }));
	selection->addSeparator();
	addCommand(selection, hint(tr("Add Cursor Above"), "Ctrl+Alt+Up"), QKeySequence(), withEditor([](CodeEditor *e) { e->addCursorVertical(-1); }));
	addCommand(selection, hint(tr("Add Cursor Below"), "Ctrl+Alt+Down"), QKeySequence(), withEditor([](CodeEditor *e) { e->addCursorVertical(1); }));
	addCommand(selection, hint(tr("Add Next Occurrence"), "Ctrl+D"), QKeySequence(), withEditor([](CodeEditor *e) { e->addNextOccurrence(); }));
	addCommand(selection, hint(tr("Select All Occurrences"), "Ctrl+Shift+L"), QKeySequence(), withEditor([](CodeEditor *e) { e->selectAllOccurrences(); }));
	selection->addSeparator();
	addCommand(selection, hint(tr("Fold"), "Ctrl+Shift+["), QKeySequence(), withEditor([](CodeEditor *e) { e->foldAtCursor(true); }));
	addCommand(selection, hint(tr("Unfold"), "Ctrl+Shift+]"), QKeySequence(), withEditor([](CodeEditor *e) { e->foldAtCursor(false); }));
	addCommand(selection, tr("Fold All"), QKeySequence(tr("Ctrl+K, Ctrl+0")), withEditor([](CodeEditor *e) { e->foldAll(); }));
	addCommand(selection, tr("Unfold All"), QKeySequence(tr("Ctrl+K, Ctrl+J")), withEditor([](CodeEditor *e) { e->unfoldAll(); }));

	QMenu *view = bar->addMenu(tr("&View"));
	addCommand(view, tr("Command Palette…"), QKeySequence(tr("Ctrl+Shift+P")), [this] { commandPalette(); }, QStringLiteral("search"));
	addCommand(view, tr("Quick Open File…"), QKeySequence(tr("Ctrl+P")), [this] { quickOpen(); }, QStringLiteral("file"));
	view->addSeparator();
	addCommand(view, tr("Explorer"), QKeySequence(tr("Ctrl+Shift+E")), [this] { showSidePanel(ExplorerPanelIndex); }, QStringLiteral("files"));
	addCommand(view, tr("Source Control"), QKeySequence(tr("Ctrl+Shift+G")), [this] { showSidePanel(GitPanelIndex); }, QStringLiteral("git"));
	addCommand(view, tr("Project, Build & Run"), QKeySequence(tr("Ctrl+Shift+R")), [this] { showSidePanel(ProjectPanelIndex); }, QStringLiteral("project"));
	addCommand(view, tr("Outline"), QKeySequence(), [this] { setSecondaryVisible(true); }, QStringLiteral("list-tree"));
	view->addSeparator();
	addCommand(view, tr("Toggle Primary Side Bar"), QKeySequence(tr("Ctrl+B")), [this] { setSidebarVisible(!m_sidebarVisible); }, QStringLiteral("sidebar-left"));
	addCommand(view, tr("Toggle Secondary Side Bar"), QKeySequence(tr("Ctrl+Alt+B")), [this] { setSecondaryVisible(!m_secondaryVisible); }, QStringLiteral("sidebar-right"));
	addCommand(view, tr("Toggle Panel"), QKeySequence(tr("Ctrl+J")), [this] { setPanelVisible(!m_panelVisible); }, QStringLiteral("panel-bottom"));
	addCommand(view, tr("Move Primary Side Bar Left"), QKeySequence(), [this] { setSidebarSide(Side::Left); });
	addCommand(view, tr("Move Primary Side Bar Right"), QKeySequence(), [this] { setSidebarSide(Side::Right); });
	addCommand(view, tr("Move Panel to Bottom"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Bottom); });
	addCommand(view, tr("Move Panel Left"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Left); });
	addCommand(view, tr("Move Panel Right"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Right); });
	addCommand(view, tr("Customize Layout…"), QKeySequence(), [this] { showLayoutMenu(); }, QStringLiteral("layout"));
	view->addSeparator();
	addCommand(view, tr("Terminal"), QKeySequence(tr("Ctrl+`")), [this] {
		showBottomTab(TerminalTab);
		m_terminal->focusInput();
	}, QStringLiteral("terminal"));
	addCommand(view, tr("Output"), QKeySequence(tr("Ctrl+Shift+U")), [this] { showBottomTab(OutputTab); }, QStringLiteral("info"));
	addCommand(view, tr("Problems"), QKeySequence(tr("Ctrl+Shift+M")), [this] { showBottomTab(ProblemsTab); }, QStringLiteral("warning"));
	addCommand(view, tr("References"), QKeySequence(), [this] { showBottomTab(ReferencesTab); }, QStringLiteral("search"));
	view->addSeparator();
	addCommand(view, tr("Split Editor"), QKeySequence(tr("Ctrl+\\")), [this] { splitEditor(); }, QStringLiteral("split"));
	addCommand(view, tr("Open Markdown Preview"), QKeySequence(tr("Ctrl+Shift+V")), [this] { openMarkdownPreview(); }, QStringLiteral("eye"));
	addCommand(view, tr("Toggle Minimap"), QKeySequence(), [this] {
		const bool on = !QSettings().value(QStringLiteral("editor/minimap"), true).toBool();
		QSettings().setValue(QStringLiteral("editor/minimap"), on);
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				code->editor()->setMinimapVisible(on);
			}
		}
	});
	addCommand(view, tr("Toggle Word Wrap"), QKeySequence(tr("Alt+Z")), [this] {
		QSettings().setValue(QStringLiteral("editor/wordWrap"), !QSettings().value(QStringLiteral("editor/wordWrap"), false).toBool());
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				code->editor()->applySettings();
			}
		}
	});
	addCommand(view, tr("Zen Mode"), QKeySequence(tr("Ctrl+K, Z")), [this] { toggleZenMode(); });
	addCommand(view, tr("Toggle Full Screen"), QKeySequence(tr("F11")), [this] {
		if (DebugManager::instance().state() == DebugManager::State::Stopped) {
			DebugManager::instance().stepInto();
			return;
		}
		isFullScreen() ? showNormal() : showFullScreen();
	});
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
	addCommand(view, tr("Change Language Mode…"), QKeySequence(tr("Ctrl+K, M")), [this] { languagePicker(); }, QStringLiteral("file-code"));
	addCommand(view, tr("Color Theme…"), QKeySequence(tr("Ctrl+K, Ctrl+Shift+T")), [this] { themePicker(); }, QStringLiteral("palette"));

	QMenu *go = bar->addMenu(tr("&Go"));
	addCommand(go, tr("Go to File…"), QKeySequence(), [this] { quickOpen(); });
	addCommand(go, tr("Go to Symbol in Editor…"), QKeySequence(tr("Ctrl+Shift+O")), [this] { goToSymbol(); }, QStringLiteral("list-tree"));
	addCommand(go, tr("Go to Line…"), QKeySequence(tr("Ctrl+G")), [this] { goToLine(); });
	addCommand(go, hint(tr("Go to Definition"), "F12"), QKeySequence(), withEditor([](CodeEditor *e) { e->goToDefinition(); }));
	addCommand(go, hint(tr("Find All References"), "Shift+F12"), QKeySequence(), withEditor([](CodeEditor *e) { e->findReferences(); }));
	addCommand(go, hint(tr("Rename Symbol"), "F2"), QKeySequence(), withEditor([](CodeEditor *e) { e->renameSymbol(); }));
	addCommand(go, hint(tr("Quick Fix"), "Ctrl+."), QKeySequence(), withEditor([](CodeEditor *e) { e->showCodeActions(); }));
	go->addSeparator();
	addCommand(go, tr("Next Problem"), QKeySequence(tr("F8")), [this] {
		auto *tab = currentCodeTab();
		if (!tab || tab->editor()->diagnostics().isEmpty()) {
			return;
		}
		const int line = tab->editor()->textCursor().blockNumber();
		QList<LspDiagnostic> diags = tab->editor()->diagnostics();
		std::sort(diags.begin(), diags.end(), [](const LspDiagnostic &a, const LspDiagnostic &b) { return a.line < b.line; });
		for (const LspDiagnostic &d : diags) {
			if (d.line > line) {
				tab->editor()->goToLine(d.line, d.character);
				return;
			}
		}
		tab->editor()->goToLine(diags.first().line, diags.first().character);
	}, QStringLiteral("warning"));
	addCommand(go, tr("Next Editor"), QKeySequence(tr("Ctrl+Tab")), [this] {
		if (m_activeGroup->count()) {
			m_activeGroup->setCurrentIndex((m_activeGroup->currentIndex() + 1) % m_activeGroup->count());
		}
	});
	addCommand(go, tr("Previous Editor"), QKeySequence(tr("Ctrl+Shift+Tab")), [this] {
		if (m_activeGroup->count()) {
			m_activeGroup->setCurrentIndex((m_activeGroup->currentIndex() - 1 + m_activeGroup->count()) % m_activeGroup->count());
		}
	});
	addCommand(go, tr("Focus Next Editor Group"), QKeySequence(tr("Ctrl+K, Ctrl+Right")), [this] {
		const int i = int(m_groups.indexOf(m_activeGroup));
		setActiveGroup(m_groups.at((i + 1) % m_groups.size()));
		if (auto *w = m_activeGroup->currentWidget()) {
			w->setFocus();
		}
	});

	QMenu *run = bar->addMenu(tr("&Run"));
	addCommand(run, tr("Start Debugging / Continue"), QKeySequence(tr("F5")), [this] { startDebugging(); }, QStringLiteral("bug"));
	addCommand(run, tr("Run Without Debugging"), QKeySequence(tr("Ctrl+F5")), [this] { runProject(int(ProjectTools::Action::Run)); }, QStringLiteral("play"));
	addCommand(run, tr("Run Current File"), QKeySequence(), [this] { runCurrentFile(); }, QStringLiteral("play"));
	addCommand(run, tr("Pause"), QKeySequence(tr("F6")), [] { DebugManager::instance().pause(); }, QStringLiteral("pause"));
	addCommand(run, tr("Step Over"), QKeySequence(tr("F10")), [] { DebugManager::instance().stepOver(); }, QStringLiteral("step-over"));
	addCommand(run, hint(tr("Step Into"), "F11"), QKeySequence(), [] { DebugManager::instance().stepInto(); }, QStringLiteral("step-into"));
	addCommand(run, tr("Step Out"), QKeySequence(tr("Shift+F11")), [] { DebugManager::instance().stepOut(); }, QStringLiteral("step-out"));
	addCommand(run, tr("Restart Debugging"), QKeySequence(tr("Ctrl+Shift+F5")), [] { DebugManager::instance().restart(); }, QStringLiteral("restart"));
	addCommand(run, tr("Toggle Breakpoint"), QKeySequence(tr("F9")), withEditor([](CodeEditor *e) { e->toggleBreakpointAtCursor(); }), QStringLiteral("breakpoint"));
	addCommand(run, tr("Remove All Breakpoints"), QKeySequence(), [] { DebugManager::instance().removeAllBreakpoints(); });
	addCommand(run, tr("Run and Debug View"), QKeySequence(tr("Ctrl+Shift+D")), [this] { showSidePanel(DebugPanelIndex); }, QStringLiteral("bug"));
	addCommand(run, tr("Debug Console"), QKeySequence(tr("Ctrl+Shift+Y")), [this] { showBottomTab(DebugConsoleTab); }, QStringLiteral("bug"));
	run->addSeparator();
	addCommand(run, tr("Build Project"), QKeySequence(tr("Ctrl+Shift+B")), [this] { runProject(int(ProjectTools::Action::Build)); }, QStringLiteral("build"));
	addCommand(run, tr("Run Tests"), QKeySequence(), [this] { runProject(int(ProjectTools::Action::Test)); }, QStringLiteral("check"));
	addCommand(run, tr("Clean"), QKeySequence(), [this] { runProject(int(ProjectTools::Action::Clean)); }, QStringLiteral("trash"));
	addCommand(run, tr("Stop"), QKeySequence(tr("Shift+F5")), [this] {
		if (DebugManager::instance().isActive()) {
			DebugManager::instance().stop();
		} else {
			m_terminal->stop();
		}
	}, QStringLiteral("stop"));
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
	addCommand(terminal, tr("Run Selected Text"), QKeySequence(), [this] {
		if (auto *tab = currentCodeTab()) {
			const QString text = tab->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
			if (!text.trimmed().isEmpty()) {
				runInTerminal(text, m_root);
			}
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
	addCommand(gitMenu, tr("Git: Open Changes (Current File)"), QKeySequence(), [this] {
		auto *tab = currentCodeTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		const QString path = tab->filePath();
		GitService::instance().diff(path, false, [this, path](QString diff) {
			addTab(new CodeEditorTab(QFileInfo(path).fileName() + tr(" (diff)"), diff, QStringLiteral("diff"), m_activeGroup));
		});
	}, QStringLiteral("git"));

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
	m_indentStatus = new QLabel(m_statusBar);
	m_languageStatus = new QToolButton(m_statusBar);
	m_languageStatus->setToolTip(tr("Select Language Mode"));
	m_lspStatus = new QLabel(m_statusBar);
	m_themeStatus = new QToolButton(m_statusBar);
	m_themeStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_themeStatus->setIconSize(QSize(14, 14));
	auto *encoding = new QLabel(QStringLiteral("UTF-8"), m_statusBar);

	m_debugStatus = new QLabel(m_statusBar);
	m_debugStatus->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("warning").name()));
	m_debugStatus->hide();
	layout->addWidget(m_branchStatus);
	layout->addWidget(m_problemStatus);
	layout->addWidget(m_debugStatus);
	layout->addStretch();
	layout->addWidget(m_cursorStatus);
	layout->addWidget(m_indentStatus);
	layout->addWidget(encoding);
	layout->addWidget(m_languageStatus);
	layout->addWidget(m_lspStatus);
	layout->addWidget(m_themeStatus);
	static_cast<QVBoxLayout *>(m_backdrop->layout())->addWidget(m_statusBar);
	m_statusBar->setVisible(m_statusVisible);

	connect(m_branchStatus, &QToolButton::clicked, this, [this] { showSidePanel(GitPanelIndex); });
	connect(m_problemStatus, &QToolButton::clicked, this, [this] { showBottomTab(ProblemsTab); });
	connect(m_themeStatus, &QToolButton::clicked, this, &MainWindow::themePicker);
	connect(m_languageStatus, &QToolButton::clicked, this, &MainWindow::languagePicker);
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
	const QColor bg = RYTE_THEME.theme().color("background");
	const COLORREF caption = RGB(bg.red(), bg.green(), bg.blue());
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
	auto *group = new QTabWidget(m_editorSplit);
	group->setTabsClosable(true);
	group->setMovable(true);
	group->setDocumentMode(true);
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
	auto *splitButton = new QToolButton(actions);
	splitButton->setIcon(RYTE_THEME.icon(QStringLiteral("split")));
	splitButton->setToolTip(tr("Split Editor Right (Ctrl+\\)"));
	actionsLayout->addWidget(runButton);
	actionsLayout->addWidget(splitButton);
	group->setCornerWidget(actions, Qt::TopRightCorner);
	connect(splitButton, &QToolButton::clicked, this, [this, group] {
		setActiveGroup(group);
		splitEditor();
	});
	connect(runButton, &QToolButton::clicked, this, [this, group] {
		setActiveGroup(group);
		runProject(int(ProjectTools::Action::Run));
	});

	connect(group, &QTabWidget::tabCloseRequested, this, [this, group](int index) { closeTab(group, index); });
	connect(group, &QTabWidget::currentChanged, this, [this, group](int index) {
		if (index >= 0) {
			Anim::fadeIn(group->widget(index), 170);
		}
		if (group == m_activeGroup) {
			onCurrentTabChanged();
		}
	});
	connect(group->tabBar(), &QTabBar::customContextMenuRequested, this, [this, group](const QPoint &pos) {
		const int index = group->tabBar()->tabAt(pos);
		auto *tab = qobject_cast<EditorTab *>(group->widget(index));
		if (!tab) {
			return;
		}
		QMenu menu(this);
		menu.addAction(tr("Close"), this, [this, tab] { closeTab(tab); });
		menu.addAction(tr("Close Others"), this, [this, group, tab] {
			setActiveGroup(group);
			group->setCurrentWidget(tab);
			closeOtherTabs();
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("split")), tr("Split Right"), this, [this, group, tab] {
			setActiveGroup(group);
			group->setCurrentWidget(tab);
			splitEditor();
		});
		if (!tab->filePath().isEmpty()) {
			menu.addSeparator();
			menu.addAction(tr("Copy Path"), this, [tab] { QApplication::clipboard()->setText(QDir::toNativeSeparators(tab->filePath())); });
			menu.addAction(tr("Reveal in Explorer"), this, [this, tab] {
				showSidePanel(ExplorerPanelIndex);
				m_explorer->revealFile(tab->filePath());
			});
		}
		menu.exec(group->tabBar()->mapToGlobal(pos));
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

QTabWidget *MainWindow::groupOf(EditorTab *tab) const
{
	for (QTabWidget *g : m_groups) {
		if (g->indexOf(tab) >= 0) {
			return g;
		}
	}
	return nullptr;
}

void MainWindow::splitEditor()
{
	EditorTab *tab = currentTab();
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1) : nullptr;
	if (!target) {
		target = m_groups.size() >= 4 ? m_groups.last() : createGroup();
	}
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
	m_root = path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	m_explorer->setRoot(m_root);
	m_search->setRoot(m_root);
	m_project->setRoot(m_root);
	m_problems->setRoot(m_root);
	m_references->setRoot(m_root);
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
	for (EditorTab *t : allTabs()) {
		if (auto *tab = qobject_cast<CodeEditorTab *>(t)) {
			const bool primaryView = !tab->editor()->isDocumentShared() || tab->editor()->property("ryteAnnounced").toBool();
			tab->editor()->setLspClient(nullptr);
			if (auto *client = LanguageServers::instance().clientFor(tab->editor()->language().id)) {
				tab->editor()->setLspClient(client, primaryView);
			}
		}
	}
	showSidePanel(ExplorerPanelIndex);
	updateLayoutButtons();
	updateStatus();
}

void MainWindow::wireCodeTab(CodeEditorTab *code)
{
	CodeEditor *editor = code->editor();
	connect(editor, &CodeEditor::definitionRequested, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(editor, &CodeEditor::referencesFound, this, [this](const QString &symbol, const QList<LspLocation> &locations) {
		m_references->showReferences(symbol, locations);
		showBottomTab(ReferencesTab);
	});
	connect(editor, &CodeEditor::workspaceEditReady, this, &MainWindow::applyWorkspaceEdit);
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
		m_cursorStatus->setText(text);
	});
	connect(editor, &CodeEditor::statusMessage, this, [this](const QString &m) { notify(m); });
	connect(code, &CodeEditorTab::breadcrumbFileClicked, this, [this](const QString &path) {
		showSidePanel(ExplorerPanelIndex);
		m_explorer->revealFile(path);
	});
	connect(editor->document(), &QTextDocument::contentsChanged, this, [this] {
		if (QSettings().value(QStringLiteral("editor/autoSave")).toString() == QLatin1String("afterDelay")) {
			m_autoSaveTimer.start(1000);
		}
	});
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
			if (tab && !tab->filePath().isEmpty() && !qobject_cast<MarkdownPreview *>(tab)
				&& CodeEditorTab::samePath(tab->filePath(), fi.absoluteFilePath())) {
				setActiveGroup(g);
				g->setCurrentIndex(i);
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
	if (Languages::isFontFile(abs)) {
		tab = new FontViewer(abs, m_activeGroup);
	} else if (Languages::isImageFile(abs)) {
		tab = new ImageViewer(abs, m_activeGroup);
	} else {
		if (fi.size() > 50 * 1024 * 1024) {
			notify(tr("%1 is too large to open (over 50 MB)").arg(fi.fileName()), Toast::Warning);
			return nullptr;
		}
		auto *code = new CodeEditorTab(abs, m_activeGroup);
		wireCodeTab(code);
		tab = code;
		if (line >= 0) {
			code->editor()->goToLine(line, column);
		}
	}
	addTab(tab);
	return tab;
}

void MainWindow::addTab(EditorTab *tab, bool focus, QTabWidget *group)
{
	if (!group) {
		group = m_activeGroup;
	}
	const int index = group->addTab(tab, RYTE_THEME.icon(tab->iconName()), tab->title());
	group->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
	connect(tab, &EditorTab::titleChanged, this, [this, tab] { updateTabTitle(tab); });
	connect(tab, &EditorTab::modificationChanged, this, [this, tab] { updateTabTitle(tab); });
	if (focus) {
		group->setCurrentIndex(index);
	}
	if (m_welcome && tab != m_welcome) {
		if (QTabWidget *wg = groupOf(m_welcome)) {
			wg->removeTab(wg->indexOf(m_welcome));
			m_welcome->deleteLater();
		}
	}
	onCurrentTabChanged();
}

void MainWindow::updateTabTitle(EditorTab *tab)
{
	QTabWidget *g = groupOf(tab);
	if (!g) {
		return;
	}
	const int index = g->indexOf(tab);
	g->setTabText(index, tab->isModified() ? QStringLiteral("● ") + tab->title() : tab->title());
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

void MainWindow::onCurrentTabChanged()
{
	if (!m_cursorStatus || !m_outline) {
		return;
	}
	auto *code = currentCodeTab();
	if (code) {
		const QTextCursor c = code->editor()->textCursor();
		m_cursorStatus->setText(tr("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
		if (!code->filePath().isEmpty()) {
			m_explorer->revealFile(code->filePath());
		}
	}
	m_outline->setSource(code);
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
	group->removeTab(index);
	tab->deleteLater();
	if (group->count() == 0 && m_groups.size() > 1) {
		m_groups.removeAll(group);
		if (m_activeGroup == group) {
			m_activeGroup = m_groups.last();
		}
		group->deleteLater();
	}
	onCurrentTabChanged();
	return true;
}

void MainWindow::closeOtherTabs()
{
	EditorTab *keep = currentTab();
	for (EditorTab *tab : allTabs()) {
		if (tab != keep && groupOf(tab) == m_activeGroup && !closeTab(tab)) {
			return;
		}
	}
}

void MainWindow::newUntitled()
{
	auto *tab = CodeEditorTab::untitled(tr("Untitled-%1").arg(++m_untitledCounter), m_activeGroup);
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
	connect(page, &SettingsPage::restartRequested, this, [this] {
		const QString program = QCoreApplication::applicationFilePath();
		if (close()) {
			QProcess::startDetached(program, {});
		}
	});
	connect(page, &SettingsPage::settingsChanged, this, [this] {
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				code->editor()->applySettings();
			}
		}
		updateStatus();
	});
	addTab(page);
}

void MainWindow::openMarkdownPreview()
{
	auto *code = currentCodeTab();
	if (!code || code->editor()->language().id != QLatin1String("markdown")) {
		notify(tr("Open a Markdown file to preview it"), Toast::Warning);
		return;
	}
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1) : createGroup();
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

void MainWindow::animateCard(QFrame *card, bool visible, bool horizontal, int *size, int minimum, bool animate)
{
	const int ms = animate ? 230 : 0;
	if (visible) {
		const int target = qMax(minimum, *size);
		if (horizontal) {
			card->setMinimumWidth(0);
			card->setMaximumWidth(0);
		} else {
			card->setMinimumHeight(0);
			card->setMaximumHeight(0);
		}
		card->show();
		auto done = [card, horizontal, minimum] {
			if (horizontal) {
				card->setMinimumWidth(minimum);
				card->setMaximumWidth(QWIDGETSIZE_MAX);
			} else {
				card->setMinimumHeight(minimum);
				card->setMaximumHeight(QWIDGETSIZE_MAX);
			}
		};
		horizontal ? Anim::animateWidth(card, 0, target, ms, done) : Anim::animateHeight(card, 0, target, ms, done);
	} else {
		const int current = horizontal ? card->width() : card->height();
		*size = qMax(minimum, current);
		if (horizontal) {
			card->setMinimumWidth(0);
		} else {
			card->setMinimumHeight(0);
		}
		auto done = [card, horizontal] {
			card->hide();
			if (horizontal) {
				card->setMaximumWidth(QWIDGETSIZE_MAX);
			} else {
				card->setMaximumHeight(QWIDGETSIZE_MAX);
			}
		};
		horizontal ? Anim::animateWidth(card, current, 0, ms, done) : Anim::animateHeight(card, current, 0, ms, done);
	}
}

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

void MainWindow::setSidebarVisible(bool visible, bool animate)
{
	if (visible == m_sidebarVisible && m_sideCard->isVisible() == visible) {
		return;
	}
	m_sidebarVisible = visible;
	m_activityBar->setExpanded(visible);
	animateCard(m_sideCard, visible, true, &m_sidebarWidth, 160, animate);
	updateLayoutButtons();
	saveLayoutState();
}

void MainWindow::setSecondaryVisible(bool visible, bool animate)
{
	if (visible == m_secondaryVisible && m_secondaryCard->isVisible() == visible) {
		return;
	}
	m_secondaryVisible = visible;
	animateCard(m_secondaryCard, visible, true, &m_secondaryWidth, 160, animate);
	if (visible) {
		m_outline->setSource(currentCodeTab());
	}
	updateLayoutButtons();
	saveLayoutState();
}

void MainWindow::setPanelVisible(bool visible, bool animate)
{
	if (visible == m_panelVisible && m_bottomCard->isVisible() == visible) {
		return;
	}
	m_panelVisible = visible;
	const bool horizontal = m_panelPosition != PanelPosition::Bottom;
	animateCard(m_bottomCard, visible, horizontal, &m_panelSize, horizontal ? 200 : 80, animate);
	updateLayoutButtons();
	saveLayoutState();
}

void MainWindow::showBottomTab(int index)
{
	m_bottomTabs->setCurrentIndex(index);
	setPanelVisible(true);
}

void MainWindow::toggleZenMode()
{
	m_zen = !m_zen;
	m_activityBar->setVisible(!m_zen && m_activityVisible);
	m_statusBar->setVisible(!m_zen && m_statusVisible);
	menuBar()->setVisible(!m_zen);
	m_commandCenter->setVisible(!m_zen);
	for (QToolButton *b : { m_layoutButton, m_primaryButton, m_panelButton, m_secondaryButton }) {
		b->setVisible(!m_zen);
	}
	if (m_zen) {
		setSidebarVisible(false);
		setSecondaryVisible(false);
		setPanelVisible(false);
		showFullScreen();
		notify(tr("Zen mode — press Ctrl+K Z to exit"));
	} else {
		setSidebarVisible(true);
		setPanelVisible(true);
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
	QList<PaletteItem> items;
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty()) {
			const QString path = tab->filePath();
			items << PaletteItem { tab->title(), tr("open editor"), tab->iconName(), [this, path] { openFile(path); } };
		}
	}
	if (!m_root.isEmpty()) {
		static const QStringList skip = { ".git", "node_modules", "build", "out", ".gradle", ".idea", "bin", "obj", "__pycache__", ".venv", "venv", "target" };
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
	}
	items << PaletteItem { tr("> Show All Commands"), QKeySequence(tr("Ctrl+Shift+P")).toString(QKeySequence::NativeText), QStringLiteral("search"),
		[this] { commandPalette(); } };
	m_palette->open(items, tr("Search files by name (type : to go to a line)"));
}

void MainWindow::commandPalette()
{
	QList<PaletteItem> items;
	for (QAction *a : m_commands) {
		QString text = a->text().section(QLatin1Char('\t'), 0, 0);
		text.remove(QLatin1Char('&'));
		text.remove(QStringLiteral("…"));
		QString shortcut = a->shortcut().toString(QKeySequence::NativeText);
		if (shortcut.isEmpty()) {
			shortcut = a->text().section(QLatin1Char('\t'), 1);
		}
		QPointer<QAction> action(a);
		items << PaletteItem { text, shortcut, a->data().toString(), [action] {
			if (action) {
				action->trigger();
			}
		} };
	}
	m_palette->open(items, tr("Type a command"));
}

void MainWindow::goToSymbol()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> tab(code);
	std::function<void(const QList<LspSymbol> &, const QString &)> add = [&](const QList<LspSymbol> &symbols, const QString &container) {
		for (const LspSymbol &s : symbols) {
			const int line = s.line;
			const int col = s.character;
			items << PaletteItem { s.name, container.isEmpty() ? tr("line %1").arg(line + 1) : container, OutlinePanel::kindIcon(s.kind),
				[tab, line, col] {
					if (tab) {
						tab->editor()->goToLine(line, col);
					}
				} };
			add(s.children, s.name);
		}
	};
	add(code->symbols(), QString());
	m_palette->open(items, tr("Go to symbol in editor"));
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

void MainWindow::languagePicker()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	QList<PaletteItem> items;
	QPointer<CodeEditorTab> tab(code);
	const QString current = code->editor()->language().definitionName;
	items << PaletteItem { Languages::plainText().name, tr("plain text"), QStringLiteral("file"), [this, tab] {
		if (tab) {
			tab->editor()->setLanguage(Languages::plainText());
			updateStatus();
		}
	} };
	for (const LanguageDef *lang : Languages::all()) {
		const QString detail = lang->definitionName == current ? tr("current") : lang->section;
		const QString name = lang->definitionName;
		items << PaletteItem { lang->name, detail, QStringLiteral("file-code"), [this, tab, name] {
			if (tab) {
				tab->editor()->setLanguage(Languages::byId(name));
				updateStatus();
			}
		} };
	}
	m_palette->open(items, tr("Select language mode (%n languages)", nullptr, Languages::count()));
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

void MainWindow::startDebugging()
{
	auto &debug = DebugManager::instance();
	if (debug.isActive()) {
		debug.continueExecution();
		return;
	}
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		showSidePanel(DebugPanelIndex);
		notify(tr("Open a source file to debug it"), Toast::Warning);
		return;
	}
	if (!debug.canDebug(tab->filePath())) {
		notify(tr("Debugging isn't available for %1 files yet").arg(tab->editor()->language().name), Toast::Warning);
		return;
	}
	saveAll();
	m_debugConsole->clear();
	showSidePanel(DebugPanelIndex);
	showBottomTab(DebugConsoleTab);
	debug.start(tab->filePath(), m_root);
}

void MainWindow::wireDebugger()
{
	auto &debug = DebugManager::instance();
	connect(m_debugPanel, &DebugPanel::startRequested, this, &MainWindow::startDebugging);
	connect(m_debugPanel, &DebugPanel::openLocation, this, [this](const QString &path, int line) { openFile(path, line); });
	connect(&debug, &DebugManager::notify, this, [this](const QString &message, bool error) { notify(message, error ? Toast::Error : Toast::Info); });
	connect(&debug, &DebugManager::stopped, this, [this](const QString &path, int line, const QString &) {
		for (EditorTab *t : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
				code->editor()->setExecutionLine(-1);
			}
		}
		if (auto *code = qobject_cast<CodeEditorTab *>(openFile(path))) {
			code->editor()->setExecutionLine(line);
		}
		raise();
		activateWindow();
	});
	connect(&debug, &DebugManager::executionCleared, this, [this] {
		for (EditorTab *t : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(t)) {
				code->editor()->setExecutionLine(-1);
			}
		}
	});
	connect(&debug, &DebugManager::stateChanged, this, [this](DebugManager::State state) {
		if (!m_debugStatus) {
			return;
		}
		const auto &d = DebugManager::instance();
		m_debugStatus->setVisible(state != DebugManager::State::Idle);
		const QString what = state == DebugManager::State::Preparing ? tr("preparing") : state == DebugManager::State::Stopped ? tr("paused") : tr("running");
		m_debugStatus->setText(tr("Debugging %1 (%2)").arg(d.sessionName(), what));
	});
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
		QSettings s;
		const int tabSize = s.value(QStringLiteral("editor/tabSize"), 4).toInt();
		m_indentStatus->setText(s.value(QStringLiteral("editor/insertSpaces"), true).toBool() ? tr("Spaces: %1").arg(tabSize) : tr("Tab Size: %1").arg(tabSize));
		const QString serverId = LanguageServers::serverForLanguage(lang.id);
		if (serverId.isEmpty()) {
			m_lspStatus->clear();
		} else {
			const QString status = LanguageServers::instance().statusFor(serverId);
			m_lspStatus->setText(QStringLiteral("{ } %1").arg(status == QLatin1String("ready") ? serverId
																								 : serverId + QStringLiteral(": ") + LanguageServers::instance().statusText(serverId)));
		}
		m_cursorStatus->show();
		m_indentStatus->show();
	} else {
		m_languageStatus->setText(QString());
		m_lspStatus->clear();
		m_cursorStatus->hide();
		m_indentStatus->hide();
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
	if (allTabs().isEmpty()) {
		showWelcome();
	}
	if (m_panelVisible) {
		m_bottomTabs->setCurrentIndex(TerminalTab);
	}
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	QStringList unsaved;
	QSet<QTextDocument *> seen;
	for (EditorTab *tab : allTabs()) {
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
	}
	QSettings s;
	QStringList files;
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty() && !qobject_cast<MarkdownPreview *>(tab) && !files.contains(tab->filePath())) {
			files << tab->filePath();
		}
	}
	s.setValue(QStringLiteral("session/files"), files);
	s.setValue(QStringLiteral("session/current"), currentTab() ? currentTab()->filePath() : QString());
	s.setValue(QStringLiteral("window/geometry"), saveGeometry());
	saveLayoutState();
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
