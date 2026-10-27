#include "ui/MainWindow.h"

#include "extensions/ExtensionManager.h"

#include "core/Diagnostics.h"
#include "core/FileSearch.h"
#include "core/Hangul.h"
#include "core/Workspace.h"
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
#include "web/WebEngine.h"
#endif
#include "ui/FileAssociationsDialog.h"
#include "core/FileAssociations.h"
#include "editor/BinaryNotice.h"
#include "data/HexEditor.h"
#include "testing/TestingPanel.h"
#ifdef RYTE_HAS_SQL
#include "sql/SqliteViewer.h"
#endif
#include "editor/OpenAsNotice.h"
#include "editor/DiffView.h"
#ifdef RYTE_HAS_PDF
#include "pdf/PdfViewer.h"
#endif
#ifdef RYTE_HAS_MULTIMEDIA
#include "media/MediaViewer.h"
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

namespace {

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
	wireHelpFeatures();
	wireExtras();
	wireBig();
	QTimer::singleShot(3000, this, &MainWindow::recommendHangulFont);
	setupExtensions();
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

	connect(Settings::notifier(), &Settings::Notifier::changed, this, &MainWindow::applyWorkbenchSettings);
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
	m_activityBar->addItem(QStringLiteral("check"), tr("Testing"));
#ifdef RYTE_HAS_WEBENGINE
	m_activityBar->addBottomItem(QStringLiteral("globe"), tr("Web Browser"), [this] { openBrowser(QUrl(), true); });
	// Links that open a new window become RYTE browser tabs.
	RyteWeb::setNewTabHandler([this](const QUrl &url) { openBrowser(url); });
#endif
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
	m_openEditors = new OpenEditorsView(m_explorer);
	m_openEditorsHeader = m_explorer->addSection(QStringLiteral("openEditors"), tr("OPEN EDITORS"), m_openEditors, true, 130);
	m_timeline = new TimelineView(m_explorer);
	m_timelineHeader = m_explorer->addSection(QStringLiteral("timeline"), tr("TIMELINE"), m_timeline, false, 170);
	m_openEditorsTimer.setSingleShot(true);
	m_openEditorsTimer.setInterval(0);
	connect(&m_openEditorsTimer, &QTimer::timeout, this, &MainWindow::refreshOpenEditors);
	connect(m_openEditors, &OpenEditorsView::activateRequested, this, [this](EditorTab *tab) {
		if (QTabWidget *g = groupOf(tab)) {
			setActiveGroup(g);
			g->setCurrentWidget(tab);
			tab->setFocus();
		}
	});
	connect(m_openEditors, &OpenEditorsView::closeRequested, this, [this](EditorTab *tab) { closeTab(tab); });
	connect(m_openEditors, &OpenEditorsView::saveRequested, this, [this](EditorTab *tab) { saveTab(tab); });
	connect(m_openEditors, &OpenEditorsView::closeAllRequested, this, [this] { closeAllTabs(false); });
	connect(m_openEditors, &OpenEditorsView::closeOthersRequested, this, [this](EditorTab *keep) {
		for (EditorTab *tab : allTabs()) {
			if (tab != keep && !closeTab(tab)) {
				return;
			}
		}
	});
	connect(m_timeline, &TimelineView::compareRequested, this, [this](const QString &path, const QString &label, const QByteArray &data) {
		const QString text = TextCodec::decode(data, TextCodec::detect(data, true)).replace(QLatin1String("\r\n"), QLatin1String("\n"));
		const QString name = QFileInfo(path).fileName();
		openDiff(QStringLiteral("%1 ↔ %2").arg(label, name), label, text, path, name, QString(), true);
	});
	connect(m_timeline, &TimelineView::restoreRequested, this, [this](const QString &path, const QByteArray &data) {
		auto *code = qobject_cast<CodeEditorTab *>(openFile(path));
		if (!code) {
			return;
		}
		// One undo step, left unsaved so the restore can be reviewed first.
		QTextCursor c(code->editor()->document());
		c.beginEditBlock();
		c.select(QTextCursor::Document);
		c.insertText(TextCodec::decode(data, code->encoding()).replace(QLatin1String("\r\n"), QLatin1String("\n")));
		c.endEditBlock();
		notify(tr("Restored an earlier version of %1. Save to keep it.").arg(code->title()), Toast::Success);
	});
	applyExplorerSections();
	m_search = new SearchPanel(m_sideStack);
	m_git = new GitPanel(m_sideStack);
	m_project = new ProjectPanel(m_sideStack);
	m_sideStack->addWidget(m_explorer);
	m_sideStack->addWidget(m_search);
	m_sideStack->addWidget(m_git);
	m_sideStack->addWidget(m_project);
	m_debugPanel = new DebugPanel(m_sideStack);
	m_sideStack->addWidget(m_debugPanel);
	m_testing = new TestingPanel(m_sideStack);
	m_sideStack->addWidget(m_testing);
	m_sideCard->setMinimumWidth(160);

	// Editor + bottom panel.
	m_vSplit = new QSplitter(Qt::Vertical, m_hSplit);
	m_vSplit->setHandleWidth(gap);
	m_vSplit->setChildrenCollapsible(false);

	m_editorCard = makeCard(QStringLiteral("EditorCard"), m_vSplit);
	m_editorCard->layout()->setContentsMargins(6, 0, 6, 4);
	m_editorSplit = new EditorSplitter(Qt::Horizontal, m_editorCard);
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
	m_terminal = new TerminalPanel(m_bottomTabs);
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
	m_hierarchy = new HierarchyPanel(m_bottomTabs);
	m_bottomTabs->addTab(m_hierarchy, RYTE_THEME.icon(QStringLiteral("list-tree")), tr("Hierarchy"));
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
			// ":42", ":42:7", ":50%" (half way), ":+10" / ":-5" (from the cursor line), ":$" (the end).
			CodeEditor *editor = tab->editor();
			const QStringList parts = text.mid(1).trimmed().split(QLatin1Char(':'));
			const QString where = parts.value(0).trimmed();
			const int lines = editor->blockCount();
			const int current = editor->textCursor().blockNumber();
			int line = where.toInt() - 1;
			if (where == QLatin1String("$")) {
				line = lines - 1;
			} else if (where.endsWith(QLatin1Char('%'))) {
				line = int(qRound(qBound(0.0, where.chopped(1).toDouble(), 100.0) / 100.0 * (lines - 1)));
			} else if (where.startsWith(QLatin1Char('+')) || where.startsWith(QLatin1Char('-'))) {
				line = current + where.toInt();
			}
			editor->goToLine(qBound(0, line, lines - 1), qMax(0, parts.value(1).toInt() - 1));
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
	connect(m_explorer, &ExplorerPanel::filePreviewRequested, this, &MainWindow::openFilePreview);
	connect(m_explorer, &ExplorerPanel::openFolderRequested, this, &MainWindow::openFolderDialog);
	connect(m_explorer, &ExplorerPanel::previewRequested, this, &MainWindow::openPreviewFor);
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
		QTimer::singleShot(0, this, [this, from, to] { updateImportsAfterRename(from, to); });
	});
	connect(m_search, &SearchPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_search, &SearchPanel::openSearchEditorRequested, this, [this] { newSearchEditor(true); });
	connect(m_explorer, &ExplorerPanel::findInFolderRequested, this, [this](const QString &folder) {
		showSidePanel(SearchPanelIndex);
		m_search->searchInFolder(folder);
	});
	connect(m_explorer, &ExplorerPanel::addFolderRequested, this, [this] { addFolderToWorkspace(); });
	connect(m_explorer, &ExplorerPanel::removeFolderRequested, this, [this](const QString &folder) { removeFolderFromWorkspace(folder); });
	m_search->setOpenTextsProvider([this] {
		QHash<QString, QString> texts;
		for (EditorTab *tab : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(tab);
			if (code && !code->filePath().isEmpty() && code->isModified()) {
				texts.insert(QDir::cleanPath(code->filePath()), code->editor()->toPlainText());
			}
		}
		return texts;
	});
	m_search->setOpenFilesProvider([this] {
		QStringList files;
		for (EditorTab *tab : allTabs()) {
			if (!tab->filePath().isEmpty()) {
				files << tab->filePath();
			}
		}
		return files;
	});
	connect(m_search, &SearchPanel::replaceRequested, this, [this](const QHash<QString, QString> &contents) {
		int files = 0;
		for (auto it = contents.constBegin(); it != contents.constEnd(); ++it) {
			CodeEditorTab *open = nullptr;
			for (EditorTab *tab : allTabs()) {
				auto *code = qobject_cast<CodeEditorTab *>(tab);
				if (code && CodeEditorTab::samePath(code->filePath(), it.key())) {
					open = code;
					break;
				}
			}
			if (open) {
				// Open files change in their editor (one undo step) and stay unsaved, like VS Code.
				QTextCursor c(open->editor()->document());
				c.beginEditBlock();
				c.select(QTextCursor::Document);
				c.insertText(it.value());
				c.endEditBlock();
				++files;
				continue;
			}
			// Closed files keep their encoding and line endings.
			QFile in(it.key());
			if (!in.open(QIODevice::ReadOnly)) {
				continue;
			}
			const QByteArray original = in.readAll();
			in.close();
			const QString encoding = TextCodec::detect(original, true);
			QString text = it.value();
			if (original.contains("\r\n")) {
				text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
			}
			QSaveFile out(it.key());
			if (out.open(QIODevice::WriteOnly)) {
				out.write(TextCodec::encode(text, encoding));
				if (out.commit()) {
					++files;
				}
			}
		}
		notify(tr("Replaced in %n file(s)", nullptr, files), Toast::Success);
	});
	connect(m_problems, &ProblemsPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_problems, &ProblemsPanel::countsChanged, this, &MainWindow::updateStatus);
	connect(m_references, &ReferencesPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_hierarchy, &HierarchyPanel::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	connect(m_git, &GitPanel::openDiff, this, [this](const QString &title, const QString &diff) {
		addTab(new CodeEditorTab(title, diff, QStringLiteral("diff"), m_activeGroup));
	});
	connect(m_git, &GitPanel::openFile, this, [this](const QString &p) { openFile(p); });
	connect(m_git, &GitPanel::openChanges, this, &MainWindow::openGitChanges);
	connect(m_explorer, &ExplorerPanel::compareRequested, this, &MainWindow::compareFiles);
	connect(m_git, &GitPanel::cloneRequested, this, &MainWindow::cloneRepository);
	connect(m_project, &ProjectPanel::runInTerminal, this, &MainWindow::runInTerminal);
	connect(m_project, &ProjectPanel::runCurrentFile, this, &MainWindow::runCurrentFile);
	connect(m_terminal, &TerminalPanel::commandCompleted, this, &MainWindow::publishProblems);
	connect(m_terminal, &TerminalPanel::openFileRequested, this, [this](const QString &path, int line, int column) {
		openFile(path, qMax(0, line - 1), qMax(0, column - 1));
	});
	connect(m_terminal, &TerminalPanel::openUrlRequested, this, [](const QString &url) { QDesktopServices::openUrl(QUrl(url)); });
	connect(m_terminal, &TerminalPanel::commandFinished, this, [this](const QString &, int code) {
		if (!m_pendingVenv.isEmpty()) {
			const QString venv = m_pendingVenv;
			m_pendingVenv.clear();
			const QString python = venv + (Env::isWindows() ? QStringLiteral("/Scripts/python.exe") : QStringLiteral("/bin/python"));
			if (code == 0 && QFileInfo::exists(python)) {
				PythonEnv::select(m_root, python);
				notify(tr("Created and selected %1").arg(QDir::toNativeSeparators(venv)), Toast::Success);
			} else {
				notify(tr("Could not create the virtual environment"), Toast::Error);
			}
		}
		if (!m_runAfterBuild) {
			return;
		}
		m_runAfterBuild = false;
		if (code != 0) {
			if (Settings::boolValue("run.notifyOnFinish")) {
				notify(tr("Build failed"), Toast::Error, { { tr("Show Terminal"), [this] { showBottomTab(TerminalTab); } } });
			}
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
	m_commandCenter->setText(m_root.isEmpty() ? QStringLiteral("RYTE")
			: Workspace::isMultiRoot()     ? (Workspace::title().isEmpty() ? tr("Untitled (Workspace)") : tr("%1 (Workspace)").arg(Workspace::title()))
										   : QFileInfo(m_root).fileName());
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
	check(tr("Activity Bar"), m_activityVisible, [this] { Settings::setValue(QStringLiteral("workbench.activityBar.visible"), !m_activityVisible); });
	check(tr("Status Bar"), m_statusVisible, [this] { Settings::setValue(QStringLiteral("workbench.statusBar.visible"), !m_statusVisible); });
	check(tr("Minimap"), Settings::boolValue("editor.minimap.enabled"), [] {
		Settings::setValue(QStringLiteral("editor.minimap.enabled"), !Settings::boolValue("editor.minimap.enabled"));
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
	Settings::setValue(QStringLiteral("workbench.sideBar.location"), m_sidebarSide == Side::Left ? QStringLiteral("left") : QStringLiteral("right"));
	Settings::setValue(QStringLiteral("workbench.panel.defaultLocation"), m_panelPosition == PanelPosition::Bottom ? QStringLiteral("bottom")
			: m_panelPosition == PanelPosition::Left ? QStringLiteral("left") : QStringLiteral("right"));
	s.setValue(QStringLiteral("layout/sidebarVisible"), m_sidebarVisible);
	s.setValue(QStringLiteral("layout/secondaryVisible"), m_secondaryVisible);
	s.setValue(QStringLiteral("layout/panelVisible"), m_panelVisible);
	s.setValue(QStringLiteral("layout/sidebarWidth"), m_sidebarWidth);
	s.setValue(QStringLiteral("layout/secondaryWidth"), m_secondaryWidth);
	s.setValue(QStringLiteral("layout/panelSize"), m_panelSize);
}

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

	QMenu *file = bar->addMenu(tr("&File"));
	addCommand(file, QT_TR_NOOP("New File"), QKeySequence::New, [this] { newUntitled(); }, QStringLiteral("file"));
	addCommand(file, QT_TR_NOOP("New Scratch Tab…"), QKeySequence(), [this] { newScratchTab(); }, QStringLiteral("file-code"));
	addCommand(file, QT_TR_NOOP("Open Scratch Tab…"), QKeySequence(), [this] { scratchPicker(); }, QStringLiteral("file-code"));
	addCommand(file, QT_TR_NOOP("Delete Scratch Tab"), QKeySequence(), [this] { deleteScratch(currentCodeTab()); }, QStringLiteral("trash"));
	addCommand(file, QT_TR_NOOP("Open File…"), QKeySequence::Open, [this] { openFileDialog(); }, QStringLiteral("file-code"));
	addCommand(file, QT_TR_NOOP("Open Folder…"), QKeySequence(tr("Ctrl+K, Ctrl+O")), [this] { openFolderDialog(); }, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("Open Workspace from File…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Workspace from File"), m_root, tr("Workspaces (*.code-workspace)"));
		if (!path.isEmpty()) {
			openWorkspaceFile(path);
		}
	}, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("Add Folder to Workspace…"), QKeySequence(), [this] { addFolderToWorkspace(); }, QStringLiteral("folder"));
	addCommand(file, QT_TR_NOOP("Remove Folder from Workspace…"), QKeySequence(), [this] { removeFolderFromWorkspace(); });
	addCommand(file, QT_TR_NOOP("Save Workspace As…"), QKeySequence(), [this] { saveWorkspaceAs(); });
	m_recentMenu = file->addMenu(tr("Open Recent"));
	rebuildRecentMenu();
	// Ctrl+R also reloads a browser or HTML preview tab, like in a browser.
	addCommand(file, QT_TR_NOOP("Open Recent…"), QKeySequence(tr("Ctrl+R")), [this] {
#ifdef RYTE_HAS_WEBENGINE
		if (qobject_cast<BrowserTab *>(currentTab()) || qobject_cast<HtmlPreview *>(currentTab())) {
			currentTab()->reload();
			return;
		}
#endif
		openRecentPicker();
	}, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("New Window"), QKeySequence(tr("Ctrl+Shift+N")), [] {
		QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--new-window") });
	});
	addCommand(file, QT_TR_NOOP("Clone Git Repository…"), QKeySequence(), [this] { cloneRepository(); }, QStringLiteral("git"));
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("Save"), QKeySequence::Save, [this] {
		EditorTab *tab = currentTab();
		if (tab && saveTab(tab)) {
			saveFeedback(tab);
		}
	}, QStringLiteral("check"));
	addCommand(file, QT_TR_NOOP("Save As…"), QKeySequence(tr("Ctrl+Shift+S")), [this] { saveTab(currentTab(), true); });
	addCommand(file, QT_TR_NOOP("Save All"), QKeySequence(tr("Ctrl+Alt+S")), [this] { saveAll(); });
	addCommand(file, QT_TR_NOOP("Copy Path of Active File"), QKeySequence(tr("Shift+Alt+C")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			FileActions::copyPath(currentTab()->filePath());
		}
	}, QStringLiteral("copy"));
	addCommand(file, QT_TR_NOOP("Copy Relative Path of Active File"), QKeySequence(tr("Ctrl+K, Ctrl+Shift+C")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			const QString path = currentTab()->filePath();
			QApplication::clipboard()->setText(m_root.isEmpty() ? QDir::toNativeSeparators(path) : QDir(m_root).relativeFilePath(path));
		}
	}, QStringLiteral("copy"));
	addCommand(file, QT_TR_NOOP("Reveal Active File in File Explorer"), QKeySequence(tr("Shift+Alt+R")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			FileActions::reveal(currentTab()->filePath());
		}
	}, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("Reveal Active File in Explorer View"), QKeySequence(), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			showSidePanel(ExplorerPanelIndex);
			m_explorer->revealFile(currentTab()->filePath());
		}
	}, QStringLiteral("files"));
	QMenu *compare = file->addMenu(tr("Compare"));
	addCommand(compare, QT_TR_NOOP("Compare Active File with Saved"), QKeySequence(tr("Ctrl+K, D")), [this] { compareActiveFile(0); }, QStringLiteral("split"));
	addCommand(compare, QT_TR_NOOP("Compare Active File with Clipboard"), QKeySequence(tr("Ctrl+K, C")), [this] { compareActiveFile(1); }, QStringLiteral("split"));
	addCommand(compare, QT_TR_NOOP("Compare Active File With…"), QKeySequence(), [this] { compareActiveFile(2); }, QStringLiteral("split"));
	addCommand(file, QT_TR_NOOP("Revert File"), QKeySequence(), [this] {
		// Text files go back to what is on disk as one edit, so Undo brings your changes back.
		auto *code = currentCodeTab();
		if (code && !code->filePath().isEmpty()) {
			QFile f(code->filePath());
			if (f.open(QIODevice::ReadOnly)) {
				code->editor()->replaceAllText(TextCodec::decode(f.readAll(), code->encoding()).replace(QLatin1String("\r\n"), QLatin1String("\n")));
				code->editor()->document()->setModified(false);
				notify(tr("Reverted to the saved file. Undo (Ctrl+Z) brings your changes back."));
				return;
			}
		}
		if (auto *tab = currentTab()) {
			tab->reload();
		}
	}, QStringLiteral("undo"));
	addCommand(file, QT_TR_NOOP("Undo History…"), QKeySequence(), [this] { undoHistoryPicker(); }, QStringLiteral("undo"));
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("Close Editor"), QKeySequence(tr("Ctrl+W")), [this] { closeTab(currentTab()); }, QStringLiteral("close"));
	addCommand(file, QT_TR_NOOP("Close Other Editors"), QKeySequence(), [this] { closeOtherTabs(); });
	addCommand(file, QT_TR_NOOP("Close All Editors"), QKeySequence(tr("Ctrl+K, Ctrl+W")), [this] { closeAllTabs(false); });
	addCommand(file, QT_TR_NOOP("Close Saved Editors"), QKeySequence(tr("Ctrl+K, U")), [this] { closeAllTabs(true); });
	addCommand(file, QT_TR_NOOP("Reopen Closed Editor"), QKeySequence(tr("Ctrl+Shift+T")), [this] { reopenClosedEditor(); }, QStringLiteral("undo"));
	addCommand(file, QT_TR_NOOP("Close Folder"), QKeySequence(), [this] { openFolder(QString()); });
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("Settings"), QKeySequence(tr("Ctrl+,")), [this] { openSettings(); }, QStringLiteral("settings"));
	addCommand(file, QT_TR_NOOP("Configure User Snippets"), QKeySequence(), [this] { configureUserSnippets(); }, QStringLiteral("file-code"));
	QMenu *preferences = file->addMenu(tr("Preferences"));
	addCommand(preferences, QT_TR_NOOP("Preferences: Change a Setting…"), QKeySequence(), [this] {
		m_palette->setPrefixesNext(true);
		m_palette->setHelpNext(paletteHelpItems());
		m_palette->open({}, tr("Setting and value, e.g. tab size 2"), QStringLiteral("set "));
	}, QStringLiteral("settings"));
	addCommand(preferences, QT_TR_NOOP("Preferences: Check Settings"), QKeySequence(), [this] { checkSettings(); }, QStringLiteral("check"));
	addCommand(preferences, QT_TR_NOOP("Preferences: Restore Settings Backup…"), QKeySequence(), [this] { restoreSettingsBackup(); }, QStringLiteral("undo"));
	addCommand(preferences, QT_TR_NOOP("Preferences: Reset to Defaults…"), QKeySequence(), [this] { resetConfigurationDialog(); });
	addCommand(preferences, QT_TR_NOOP("Notifications: Show"), QKeySequence(), [this] {
		if (m_bellStatus && m_bellStatus->isVisible()) {
			Toast::showCenter(m_bellStatus, [this] { openSettingsAt(QStringLiteral("notifications.")); });
		} else {
			Toast::showCenter(m_statusBar, [this] { openSettingsAt(QStringLiteral("notifications.")); });
		}
	}, QStringLiteral("bell"));
	addCommand(preferences, QT_TR_NOOP("Notifications: Toggle Do Not Disturb"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("notifications.doNotDisturb"), !Settings::boolValue("notifications.doNotDisturb"));
		Toast::Center::instance().setDoNotDisturb(Settings::boolValue("notifications.doNotDisturb"));
	}, QStringLiteral("bell-off"));
	addCommand(preferences, QT_TR_NOOP("Notifications: Show Hidden Notifications Again"), QKeySequence(), [this] {
		Toast::Center::instance().resetHidden();
		notify(tr("Notifications you hid will show again."), Toast::Success);
	});
	if (FileAssociations::supported()) {
		addCommand(file, QT_TR_NOOP("File Associations…"), QKeySequence(), [this] {
			FileAssociationsDialog dialog(this);
			dialog.exec();
		}, QStringLiteral("file"));
	}
	addCommand(file, QT_TR_NOOP("Open Settings (JSON)"), QKeySequence(), [this] {
		openSettings();
		if (auto *page = qobject_cast<SettingsPage *>(currentTab())) {
			emit page->openFileRequested(Settings::filePath());
		}
	}, QStringLiteral("settings"));
	addCommand(file, QT_TR_NOOP("Open Workspace Settings (JSON)"), QKeySequence(), [this] {
		const QString path = Settings::workspaceSettingsPath();
		if (path.isEmpty()) {
			notify(tr("Open a folder first: workspace settings live in its .vscode folder."), 1);
			return;
		}
		if (!QFileInfo::exists(path)) {
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			if (f.open(QIODevice::WriteOnly)) {
				f.write("{\n\t// Settings for this folder only. They override your user settings, like in VS Code.\n\t// \"editor.tabSize\": 2,\n}\n");
			}
		}
		openFile(path);
	}, QStringLiteral("settings"));
	addCommand(file, QT_TR_NOOP("Open Keyboard Shortcuts"), QKeySequence(tr("Ctrl+K, Ctrl+S")), [this] { openKeybindings(); }, QStringLiteral("settings"));
	addCommand(file, QT_TR_NOOP("Open Keyboard Shortcuts (JSON)"), QKeySequence(), [this] { openFile(Keybindings::filePath()); }, QStringLiteral("settings"));
	addCommand(file, QT_TR_NOOP("Theme Studio"), QKeySequence(tr("Ctrl+K, Ctrl+T")), [this] { openThemeStudio(); }, QStringLiteral("palette"));
	file->addSeparator();
	QAction *quit = addCommand(file, QT_TR_NOOP("Exit"), QKeySequence::Quit, [this] { close(); });
	quit->setMenuRole(QAction::QuitRole);

	QMenu *edit = bar->addMenu(tr("&Edit"));
	addEditorCommand(edit, QT_TR_NOOP("Undo"), "Ctrl+Z", withEditor([](CodeEditor *e) { e->undo(); }), QStringLiteral("undo"));
	addEditorCommand(edit, QT_TR_NOOP("Redo"), "Ctrl+Y", withEditor([](CodeEditor *e) { e->redo(); }));
	edit->addSeparator();
	addEditorCommand(edit, QT_TR_NOOP("Cut"), "Ctrl+X", withEditor([](CodeEditor *e) { e->cut(); }));
	addEditorCommand(edit, QT_TR_NOOP("Copy"), "Ctrl+C", withEditor([](CodeEditor *e) { e->copy(); }));
	addEditorCommand(edit, QT_TR_NOOP("Paste"), "Ctrl+V", withEditor([](CodeEditor *e) { e->paste(); }));
	edit->addSeparator();
	addCommand(edit, QT_TR_NOOP("Find"), QKeySequence::Find, [this] {
		if (auto *hex = qobject_cast<HexEditor *>(currentTab())) {
			hex->showFind();
			return;
		}
#ifdef RYTE_HAS_PDF
		if (auto *pdf = qobject_cast<PdfViewer *>(currentTab())) {
			pdf->showFind();
			return;
		}
#endif
#ifdef RYTE_HAS_WEBENGINE
		if (auto *browser = qobject_cast<BrowserTab *>(currentTab())) {
			browser->showFind();
			return;
		}
#endif
		// In the terminal, Ctrl+F searches its output.
		if (QWidget *focus = QApplication::focusWidget(); focus && m_terminal->isAncestorOf(focus) && m_terminal->active()) {
			m_terminal->showFind();
			return;
		}
		if (auto *t = currentCodeTab()) {
			t->showFind(false);
		}
	}, QStringLiteral("search"));
	addCommand(edit, QT_TR_NOOP("Replace"), QKeySequence(tr("Ctrl+H")), [this] { if (auto *t = currentCodeTab()) t->showFind(true); });
	addCommand(edit, QT_TR_NOOP("Find in Files"), QKeySequence(tr("Ctrl+Shift+F")), [this] {
		showSidePanel(SearchPanelIndex);
		const QString selected = currentCodeTab() ? currentCodeTab()->editor()->textCursor().selectedText() : QString();
		if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator) && selected.size() < 200) {
			m_search->setQuery(selected);
		}
		m_search->focusSearch();
	}, QStringLiteral("search"));
	addCommand(edit, QT_TR_NOOP("Replace in Files"), QKeySequence(tr("Ctrl+Shift+H")), [this] {
		showSidePanel(SearchPanelIndex);
		m_search->focusReplace();
	}, QStringLiteral("search"));
	edit->addSeparator();
	addEditorCommand(edit, QT_TR_NOOP("Toggle Line Comment"), "Ctrl+/", withEditor([](CodeEditor *e) { e->toggleLineComment(); }));
	addEditorCommand(edit, QT_TR_NOOP("Toggle Block Comment"), "Shift+Alt+A", withEditor([](CodeEditor *e) { e->toggleBlockComment(); }));
	addCommand(edit, QT_TR_NOOP("Format Document"), QKeySequence(tr("Shift+Alt+F")), withEditor([](CodeEditor *e) { e->formatDocument(); }));
	addCommand(edit, QT_TR_NOOP("Format Selection"), QKeySequence(tr("Ctrl+K, Ctrl+F")), withEditor([](CodeEditor *e) { e->formatSelection(); }));
	addCommand(edit, QT_TR_NOOP("Organize Imports"), QKeySequence(tr("Shift+Alt+O")), withEditor([](CodeEditor *e) { e->organizeImports(); }));
	addCommand(edit, QT_TR_NOOP("Emmet: Expand Abbreviation"), QKeySequence(), withEditor([](CodeEditor *e) { e->expandEmmet(); }));
	addEditorCommand(edit, QT_TR_NOOP("Trigger Suggest"), "Ctrl+Space", withEditor([](CodeEditor *e) { e->triggerCompletion(true); }));
	QMenu *transform = edit->addMenu(tr("Transform"));
	addCommand(transform, QT_TR_NOOP("Transform to Uppercase"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Upper); }));
	addCommand(transform, QT_TR_NOOP("Transform to Lowercase"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Lower); }));
	addCommand(transform, QT_TR_NOOP("Transform to Title Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Title); }));
	addCommand(transform, QT_TR_NOOP("Transform to Snake Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Snake); }));
	addCommand(transform, QT_TR_NOOP("Transform to Camel Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Camel); }));
	addCommand(transform, QT_TR_NOOP("Transform to Pascal Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Pascal); }));
	addCommand(transform, QT_TR_NOOP("Transform to Kebab Case"), QKeySequence(), withEditor([](CodeEditor *e) { e->transformSelection(CodeEditor::Kebab); }));
	buildKoreanCommands(transform);
	QMenu *lines = edit->addMenu(tr("Lines"));
	addCommand(lines, QT_TR_NOOP("Sort Lines Ascending"), QKeySequence(), withEditor([](CodeEditor *e) { e->sortLines(); }));
	addCommand(lines, QT_TR_NOOP("Sort Lines Descending"), QKeySequence(), withEditor([](CodeEditor *e) { e->sortLinesDescending(); }));
	addCommand(lines, QT_TR_NOOP("Reverse Lines"), QKeySequence(), withEditor([](CodeEditor *e) { e->reverseLines(); }));
	addCommand(lines, QT_TR_NOOP("Delete Duplicate Lines"), QKeySequence(), withEditor([](CodeEditor *e) { e->deleteDuplicateLines(); }));
	addCommand(lines, QT_TR_NOOP("Join Lines"), QKeySequence(), withEditor([](CodeEditor *e) { e->joinLines(); }));
	addCommand(lines, QT_TR_NOOP("Trim Trailing Whitespace"), QKeySequence(tr("Ctrl+K, Ctrl+X")), withEditor([](CodeEditor *e) { e->trimTrailingWhitespace(); }));
	addEditorCommand(lines, QT_TR_NOOP("Indent Line"), "Ctrl+]", withEditor([](CodeEditor *e) { e->indentSelection(false); }));
	addEditorCommand(lines, QT_TR_NOOP("Outdent Line"), "Ctrl+[", withEditor([](CodeEditor *e) { e->indentSelection(true); }));
	addEditorCommand(lines, QT_TR_NOOP("Insert Line Below"), "Ctrl+Return", withEditor([](CodeEditor *e) { e->insertLine(false); }));
	addEditorCommand(lines, QT_TR_NOOP("Insert Line Above"), "Ctrl+Shift+Return", withEditor([](CodeEditor *e) { e->insertLine(true); }));
	addCommand(lines, QT_TR_NOOP("Toggle Semicolon at End of Line"), QKeySequence(tr("Ctrl+;")), withEditor([](CodeEditor *e) { e->toggleLineEnding(QLatin1Char(';')); }));
	addCommand(lines, QT_TR_NOOP("Toggle Trailing Commas"), QKeySequence(), withEditor([](CodeEditor *e) { e->toggleTrailingCommas(); }));
	addCommand(lines, QT_TR_NOOP("Reindent Selection"), QKeySequence(), withEditor([](CodeEditor *e) { e->reindentSelection(); }));
	addCommand(lines, QT_TR_NOOP("Convert Indentation to Spaces"), QKeySequence(), withEditor([](CodeEditor *e) { e->convertIndentation(false); }));
	addCommand(lines, QT_TR_NOOP("Convert Indentation to Tabs"), QKeySequence(), withEditor([](CodeEditor *e) { e->convertIndentation(true); }));

	QMenu *selection = bar->addMenu(tr("&Selection"));
	addEditorCommand(selection, QT_TR_NOOP("Select All"), "Ctrl+A", withEditor([](CodeEditor *e) { e->selectAll(); }));
	addEditorCommand(selection, QT_TR_NOOP("Expand Selection"), "Shift+Alt+Right", withEditor([](CodeEditor *e) { e->expandSelection(); }));
	addEditorCommand(selection, QT_TR_NOOP("Shrink Selection"), "Shift+Alt+Left", withEditor([](CodeEditor *e) { e->shrinkSelection(); }));
	addEditorCommand(selection, QT_TR_NOOP("Select Line"), "Ctrl+L", withEditor([](CodeEditor *e) { e->selectLine(); }));
	selection->addSeparator();
	addEditorCommand(selection, QT_TR_NOOP("Copy Line Up"), "Shift+Alt+Up", withEditor([](CodeEditor *e) { e->copyLines(true); }));
	addEditorCommand(selection, QT_TR_NOOP("Copy Line Down"), "Shift+Alt+Down", withEditor([](CodeEditor *e) { e->copyLines(false); }));
	addEditorCommand(selection, QT_TR_NOOP("Duplicate Selection"), "Ctrl+Shift+D", withEditor([](CodeEditor *e) { e->duplicateLines(); }));
	addEditorCommand(selection, QT_TR_NOOP("Move Line Up"), "Alt+Up", withEditor([](CodeEditor *e) { e->moveLines(-1); }));
	addEditorCommand(selection, QT_TR_NOOP("Move Line Down"), "Alt+Down", withEditor([](CodeEditor *e) { e->moveLines(1); }));
	addEditorCommand(selection, QT_TR_NOOP("Delete Line"), "Ctrl+Shift+K", withEditor([](CodeEditor *e) { e->deleteLines(); }));
	selection->addSeparator();
	addEditorCommand(selection, QT_TR_NOOP("Add Cursor Above"), "Ctrl+Alt+Up", withEditor([](CodeEditor *e) { e->addCursorVertical(-1); }));
	addEditorCommand(selection, QT_TR_NOOP("Add Cursor Below"), "Ctrl+Alt+Down", withEditor([](CodeEditor *e) { e->addCursorVertical(1); }));
	addEditorCommand(selection, QT_TR_NOOP("Add Next Occurrence"), "Ctrl+D", withEditor([](CodeEditor *e) { e->addNextOccurrence(); }));
	addEditorCommand(selection, QT_TR_NOOP("Select All Occurrences"), "Ctrl+Shift+L", withEditor([](CodeEditor *e) { e->selectAllOccurrences(); }));
	selection->addSeparator();
	addEditorCommand(selection, QT_TR_NOOP("Fold"), "Ctrl+Shift+[", withEditor([](CodeEditor *e) { e->foldAtCursor(true); }));
	addEditorCommand(selection, QT_TR_NOOP("Unfold"), "Ctrl+Shift+]", withEditor([](CodeEditor *e) { e->foldAtCursor(false); }));
	addCommand(selection, QT_TR_NOOP("Fold All"), QKeySequence(tr("Ctrl+K, Ctrl+0")), withEditor([](CodeEditor *e) { e->foldAll(); }));
	addCommand(selection, QT_TR_NOOP("Unfold All"), QKeySequence(tr("Ctrl+K, Ctrl+J")), withEditor([](CodeEditor *e) { e->unfoldAll(); }));
	selection->addSeparator();
	addCommand(selection, QT_TR_NOOP("Toggle Column Selection Mode"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("editor.columnSelection"), !Settings::boolValue("editor.columnSelection"));
	});

	QMenu *view = bar->addMenu(tr("&View"));
	addCommand(view, QT_TR_NOOP("Command Palette…"), QKeySequence(tr("Ctrl+Shift+P")), [this] { commandPalette(); }, QStringLiteral("search"));
	addCommand(view, QT_TR_NOOP("Quick Open File…"), QKeySequence(tr("Ctrl+P")), [this] { quickOpen(); }, QStringLiteral("file"));
	addCommand(view, QT_TR_NOOP("New Search Editor"), QKeySequence(tr("Ctrl+Shift+J")), [this] { newSearchEditor(false); }, QStringLiteral("search"));
	addCommand(view, QT_TR_NOOP("Open Search in Editor"), QKeySequence(), [this] { newSearchEditor(true); }, QStringLiteral("search"));
	view->addSeparator();
	addCommand(view, QT_TR_NOOP("Explorer"), QKeySequence(tr("Ctrl+Shift+E")), [this] { showSidePanel(ExplorerPanelIndex); }, QStringLiteral("files"));
	addCommand(view, QT_TR_NOOP("Source Control"), QKeySequence(tr("Ctrl+Shift+G")), [this] { showSidePanel(GitPanelIndex); }, QStringLiteral("git"));
	addCommand(view, QT_TR_NOOP("Project, Build & Run"), QKeySequence(tr("Ctrl+Shift+R")), [this] { showSidePanel(ProjectPanelIndex); }, QStringLiteral("project"));
	addCommand(view, QT_TR_NOOP("Outline"), QKeySequence(), [this] { setSecondaryVisible(true); }, QStringLiteral("list-tree"));
	view->addSeparator();
	addCommand(view, QT_TR_NOOP("Toggle Primary Side Bar"), QKeySequence(tr("Ctrl+B")), [this] { setSidebarVisible(!m_sidebarVisible); }, QStringLiteral("sidebar-left"));
	addCommand(view, QT_TR_NOOP("Toggle Secondary Side Bar"), QKeySequence(tr("Ctrl+Alt+B")), [this] { setSecondaryVisible(!m_secondaryVisible); }, QStringLiteral("sidebar-right"));
	addCommand(view, QT_TR_NOOP("Toggle Panel"), QKeySequence(tr("Ctrl+J")), [this] { setPanelVisible(!m_panelVisible); }, QStringLiteral("panel-bottom"));
	addCommand(view, QT_TR_NOOP("Move Primary Side Bar Left"), QKeySequence(), [this] { setSidebarSide(Side::Left); });
	addCommand(view, QT_TR_NOOP("Move Primary Side Bar Right"), QKeySequence(), [this] { setSidebarSide(Side::Right); });
	addCommand(view, QT_TR_NOOP("Move Panel to Bottom"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Bottom); });
	addCommand(view, QT_TR_NOOP("Move Panel Left"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Left); });
	addCommand(view, QT_TR_NOOP("Move Panel Right"), QKeySequence(), [this] { setPanelPosition(PanelPosition::Right); });
	addCommand(view, QT_TR_NOOP("Customize Layout…"), QKeySequence(), [this] { showLayoutMenu(); }, QStringLiteral("layout"));
	view->addSeparator();
	addCommand(view, QT_TR_NOOP("Terminal"), QKeySequence(tr("Ctrl+`")), [this] {
		showBottomTab(TerminalTab);
		m_terminal->focusInput();
	}, QStringLiteral("terminal"));
	addCommand(view, QT_TR_NOOP("Output"), QKeySequence(tr("Ctrl+Shift+U")), [this] { showBottomTab(OutputTab); }, QStringLiteral("info"));
	addCommand(view, QT_TR_NOOP("Problems"), QKeySequence(tr("Ctrl+Shift+M")), [this] { showBottomTab(ProblemsTab); }, QStringLiteral("warning"));
	addCommand(view, QT_TR_NOOP("References"), QKeySequence(), [this] { showBottomTab(ReferencesTab); }, QStringLiteral("search"));
	view->addSeparator();
	addCommand(view, QT_TR_NOOP("Split Editor"), QKeySequence(tr("Ctrl+\\")), [this] { splitEditor(); }, QStringLiteral("split"));
	addCommand(view, QT_TR_NOOP("Split Editor Down"), QKeySequence(tr("Ctrl+K, Ctrl+\\")), [this] { splitEditorTo(int(DropZone::Bottom)); }, QStringLiteral("split"));
	addCommand(view, QT_TR_NOOP("Split Editor Up"), QKeySequence(), [this] { splitEditorTo(int(DropZone::Top)); }, QStringLiteral("split"));
	addCommand(view, QT_TR_NOOP("Split Editor Left"), QKeySequence(), [this] { splitEditorTo(int(DropZone::Left)); }, QStringLiteral("split"));
	addCommand(view, QT_TR_NOOP("Flip Editor Layout"), QKeySequence(tr("Shift+Alt+0")), [this] { flipEditorLayout(); }, QStringLiteral("layout"));
	addCommand(view, QT_TR_NOOP("Make Editor Groups Equal Size"), QKeySequence(), [this] {
		static_cast<EditorSplitter *>(m_editorSplit)->equalize();
		for (QSplitter *nested : m_editorSplit->findChildren<QSplitter *>()) {
			if (auto *s = dynamic_cast<EditorSplitter *>(nested)) {
				s->equalize();
			}
		}
	}, QStringLiteral("layout"));
	addCommand(view, QT_TR_NOOP("Lock / Unlock Editor Group"), QKeySequence(), [this] {
		auto *g = qobject_cast<EditorGroup *>(m_activeGroup);
		setGroupLocked(m_activeGroup, g && !g->isLocked());
	});
	addCommand(view, QT_TR_NOOP("Keep Editor Open"), QKeySequence(tr("Ctrl+K, Return")), [this] { keepTab(currentTab()); });
	addCommand(view, QT_TR_NOOP("Show Editors in Group…"), QKeySequence(), [this] { tabListPicker(m_activeGroup); });
	addCommand(view, QT_TR_NOOP("Open Preview (Markdown / HTML)"), QKeySequence(tr("Ctrl+Shift+V")), [this] { openMarkdownPreview(); }, QStringLiteral("eye"));
#ifdef RYTE_HAS_WEBENGINE
	addCommand(view, QT_TR_NOOP("Web Browser"), QKeySequence(), [this] { openBrowser(QUrl(), true); }, QStringLiteral("globe"));
	addCommand(view, QT_TR_NOOP("Search the Web…"), QKeySequence(), [this] {
		const QString selected = currentCodeTab() ? currentCodeTab()->editor()->textCursor().selectedText().trimmed() : QString();
		if (!selected.isEmpty() && selected.size() < 300) {
			openBrowser(RyteWeb::searchUrl(selected));
		} else {
			openBrowser(QUrl(), true);
		}
	}, QStringLiteral("search"));
#endif
	addCommand(view, QT_TR_NOOP("Toggle Minimap"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("editor.minimap.enabled"), !Settings::boolValue("editor.minimap.enabled"));
	});
	addCommand(view, QT_TR_NOOP("Toggle Word Wrap"), QKeySequence(tr("Alt+Z")), [] {
		Settings::setValue(QStringLiteral("editor.wordWrap"), Settings::stringValue("editor.wordWrap") == QLatin1String("off") ? QStringLiteral("on") : QStringLiteral("off"));
	});
	addCommand(view, QT_TR_NOOP("Zen Mode"), QKeySequence(tr("Ctrl+K, Z")), [this] { toggleZenMode(); });
	addCommand(view, QT_TR_NOOP("Toggle Full Screen"), QKeySequence(tr("F11")), [this] {
		if (DebugManager::instance().state() == DebugManager::State::Stopped) {
			DebugManager::instance().stepInto();
			return;
		}
		isFullScreen() ? showNormal() : showFullScreen();
	});
	// In image and PDF tabs these zoom the document instead of the editor font.
	addCommand(view, QT_TR_NOOP("Zoom In (Editor Font)"), QKeySequence(tr("Ctrl+=")), [this] {
		if (auto *image = qobject_cast<ImageViewer *>(currentTab())) {
			image->zoomIn();
			return;
		}
#ifdef RYTE_HAS_PDF
		if (auto *pdf = qobject_cast<PdfViewer *>(currentTab())) {
			pdf->zoomBy(1.2);
			return;
		}
#endif
		Settings::setValue(QStringLiteral("editor.fontSize"), qMin(72, RYTE_THEME.theme().editorFontSize + 1));
	});
	addCommand(view, QT_TR_NOOP("Zoom Out (Editor Font)"), QKeySequence(tr("Ctrl+-")), [this] {
		if (auto *image = qobject_cast<ImageViewer *>(currentTab())) {
			image->zoomOut();
			return;
		}
#ifdef RYTE_HAS_PDF
		if (auto *pdf = qobject_cast<PdfViewer *>(currentTab())) {
			pdf->zoomBy(1 / 1.2);
			return;
		}
#endif
		Settings::setValue(QStringLiteral("editor.fontSize"), qMax(8, RYTE_THEME.theme().editorFontSize - 1));
	});
	addCommand(view, QT_TR_NOOP("Reset Zoom (Editor Font)"), QKeySequence(tr("Ctrl+0")), [this] {
		if (auto *image = qobject_cast<ImageViewer *>(currentTab())) {
			image->zoomToFit();
			return;
		}
#ifdef RYTE_HAS_PDF
		if (auto *pdf = qobject_cast<PdfViewer *>(currentTab())) {
			pdf->resetZoom();
			return;
		}
#endif
		Settings::reset(QStringLiteral("editor.fontSize"));
	});
	addCommand(view, QT_TR_NOOP("Change Language Mode…"), QKeySequence(tr("Ctrl+K, M")), [this] { languagePicker(); }, QStringLiteral("file-code"));
	addCommand(view, QT_TR_NOOP("Color Theme…"), QKeySequence(tr("Ctrl+K, Ctrl+Shift+T")), [this] { themePicker(); }, QStringLiteral("palette"));

	QMenu *go = bar->addMenu(tr("&Go"));
	addCommand(go, QT_TR_NOOP("Go to File…"), QKeySequence(), [this] { quickOpen(); });
	addCommand(go, QT_TR_NOOP("Go to Symbol in Editor…"), QKeySequence(tr("Ctrl+Shift+O")), [this] { goToSymbol(); }, QStringLiteral("list-tree"));
	addCommand(go, QT_TR_NOOP("Go to Line…"), QKeySequence(tr("Ctrl+G")), [this] {
		if (auto *hex = qobject_cast<HexEditor *>(currentTab())) {
			hex->goToOffset();
			return;
		}
		goToLine();
	});
	addEditorCommand(go, QT_TR_NOOP("Go to Definition"), "F12", withEditor([](CodeEditor *e) { e->goToDefinition(); }));
	addCommand(go, QT_TR_NOOP("Go to Declaration"), QKeySequence(), withEditor([](CodeEditor *e) { e->goTo(CodeEditor::Navigation::Declaration); }));
	addCommand(go, QT_TR_NOOP("Go to Type Definition"), QKeySequence(), withEditor([](CodeEditor *e) { e->goTo(CodeEditor::Navigation::TypeDefinition); }));
	addCommand(go, QT_TR_NOOP("Go to Implementations"), QKeySequence(tr("Ctrl+F12")), withEditor([](CodeEditor *e) { e->goTo(CodeEditor::Navigation::Implementation); }));
	addEditorCommand(go, QT_TR_NOOP("Peek Definition"), "Alt+F12", withEditor([](CodeEditor *e) { e->peekDefinition(); }));
	addEditorCommand(go, QT_TR_NOOP("Find All References"), "Shift+F12", withEditor([](CodeEditor *e) { e->findReferences(); }));
	addCommand(go, QT_TR_NOOP("Go to Symbol in Workspace…"), QKeySequence(tr("Ctrl+T")), [this] { workspaceSymbols(); }, QStringLiteral("search"));
	addCommand(go, QT_TR_NOOP("Show Call Hierarchy"), QKeySequence(tr("Shift+Alt+H")), [this] { showHierarchy(QStringLiteral("call"), QStringLiteral("incomingCalls")); }, QStringLiteral("list-tree"));
	addCommand(go, QT_TR_NOOP("Show Incoming Calls"), QKeySequence(), [this] { showHierarchy(QStringLiteral("call"), QStringLiteral("incomingCalls")); });
	addCommand(go, QT_TR_NOOP("Show Outgoing Calls"), QKeySequence(), [this] { showHierarchy(QStringLiteral("call"), QStringLiteral("outgoingCalls")); });
	addCommand(go, QT_TR_NOOP("Show Type Hierarchy"), QKeySequence(), [this] { showHierarchy(QStringLiteral("type"), QStringLiteral("supertypes")); }, QStringLiteral("list-tree"));
	addCommand(go, QT_TR_NOOP("Show Supertypes"), QKeySequence(), [this] { showHierarchy(QStringLiteral("type"), QStringLiteral("supertypes")); });
	addCommand(go, QT_TR_NOOP("Show Subtypes"), QKeySequence(), [this] { showHierarchy(QStringLiteral("type"), QStringLiteral("subtypes")); });
	addEditorCommand(go, QT_TR_NOOP("Rename Symbol"), "F2", withEditor([](CodeEditor *e) { e->renameSymbol(); }));
	addEditorCommand(go, QT_TR_NOOP("Quick Fix"), "Ctrl+.", withEditor([](CodeEditor *e) { e->showCodeActions(); }));
	addEditorCommand(go, QT_TR_NOOP("Go to Bracket"), "Ctrl+Shift+\\", withEditor([](CodeEditor *e) { e->jumpToBracket(false); }));
	addCommand(go, QT_TR_NOOP("Select to Bracket"), QKeySequence(), withEditor([](CodeEditor *e) { e->jumpToBracket(true); }));
	go->addSeparator();
	addCommand(go, QT_TR_NOOP("Next Problem"), QKeySequence(tr("F8")), [this] {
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
				tab->editor()->showProblemPeek(d);
				return;
			}
		}
		tab->editor()->goToLine(diags.first().line, diags.first().character);
		tab->editor()->showProblemPeek(diags.first());
	}, QStringLiteral("warning"));
	addCommand(go, QT_TR_NOOP("Previous Problem"), QKeySequence(tr("Shift+F8")), [this] {
		auto *tab = currentCodeTab();
		if (!tab || tab->editor()->diagnostics().isEmpty()) {
			return;
		}
		const int line = tab->editor()->textCursor().blockNumber();
		QList<LspDiagnostic> diags = tab->editor()->diagnostics();
		std::sort(diags.begin(), diags.end(), [](const LspDiagnostic &a, const LspDiagnostic &b) { return a.line > b.line; });
		for (const LspDiagnostic &d : diags) {
			if (d.line < line) {
				tab->editor()->goToLine(d.line, d.character);
				tab->editor()->showProblemPeek(d);
				return;
			}
		}
		tab->editor()->goToLine(diags.first().line, diags.first().character);
		tab->editor()->showProblemPeek(diags.first());
	}, QStringLiteral("warning"));
	addCommand(go, QT_TR_NOOP("Next Occurrence of Word"), QKeySequence(tr("Alt+F3")), [this] {
		if (auto *tab = currentCodeTab()) {
			tab->editor()->goToWordOccurrence(1);
		}
	});
	addCommand(go, QT_TR_NOOP("Previous Occurrence of Word"), QKeySequence(tr("Shift+Alt+F3")), [this] {
		if (auto *tab = currentCodeTab()) {
			tab->editor()->goToWordOccurrence(-1);
		}
	});
	addCommand(go, QT_TR_NOOP("Focus Breadcrumbs"), QKeySequence(tr("Ctrl+Shift+;")), [this] {
		if (auto *tab = currentCodeTab()) {
			tab->focusBreadcrumbs();
		}
	});
	// The Control key on macOS too (Cmd+Tab belongs to the system).
#ifdef Q_OS_MACOS
	const QKeySequence recentKeys(Qt::MetaModifier | Qt::Key_Tab);
	const QKeySequence recentBackKeys(Qt::MetaModifier | Qt::ShiftModifier | Qt::Key_Tab);
#else
	const QKeySequence recentKeys(Qt::ControlModifier | Qt::Key_Tab);
	const QKeySequence recentBackKeys(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_Tab);
#endif
	addCommand(go, QT_TR_NOOP("Recent Locations"), recentKeys, [this] { showRecentLocations(false); }, QStringLiteral("arrow-left"));
	addCommand(go, QT_TR_NOOP("Recent Locations (Oldest First)"), recentBackKeys, [this] { showRecentLocations(true); }, QStringLiteral("arrow-left"));
	static const char *const editorNumbers[] = { QT_TR_NOOP("Go to Editor 1"), QT_TR_NOOP("Go to Editor 2"), QT_TR_NOOP("Go to Editor 3"),
		QT_TR_NOOP("Go to Editor 4"), QT_TR_NOOP("Go to Editor 5"), QT_TR_NOOP("Go to Editor 6"), QT_TR_NOOP("Go to Editor 7"),
		QT_TR_NOOP("Go to Editor 8"), QT_TR_NOOP("Go to Last Editor") };
	QMenu *numbers = go->addMenu(tr("Go to Editor"));
	for (int n = 1; n <= 9; ++n) {
		addCommand(numbers, editorNumbers[n - 1], QKeySequence(Qt::ControlModifier | Qt::Key(Qt::Key_0 + n)), [this, n] { goToEditorIndex(n); });
	}
	addCommand(go, QT_TR_NOOP("Next Editor"), QKeySequence(tr("Ctrl+PgDown")), [this] {
		if (m_activeGroup->count()) {
			m_activeGroup->setCurrentIndex((m_activeGroup->currentIndex() + 1) % m_activeGroup->count());
		}
	});
	addCommand(go, QT_TR_NOOP("Previous Editor"), QKeySequence(tr("Ctrl+PgUp")), [this] {
		if (m_activeGroup->count()) {
			m_activeGroup->setCurrentIndex((m_activeGroup->currentIndex() - 1 + m_activeGroup->count()) % m_activeGroup->count());
		}
	});
	addCommand(go, QT_TR_NOOP("Focus Next Editor Group"), QKeySequence(tr("Ctrl+K, Ctrl+Right")), [this] {
		const int i = int(m_groups.indexOf(m_activeGroup));
		setActiveGroup(m_groups.at((i + 1) % m_groups.size()));
		if (auto *w = m_activeGroup->currentWidget()) {
			w->setFocus();
		}
	});

	QMenu *run = bar->addMenu(tr("&Run"));
	addCommand(run, QT_TR_NOOP("Start Debugging / Continue"), QKeySequence(tr("F5")), [this] {
		// In a browser or HTML preview tab F5 reloads, like in a browser.
		if (!DebugManager::instance().isActive() && currentTab()) {
#ifdef RYTE_HAS_WEBENGINE
			if (qobject_cast<BrowserTab *>(currentTab()) || qobject_cast<HtmlPreview *>(currentTab())) {
				currentTab()->reload();
				return;
			}
#endif
		}
		startDebugging();
	}, QStringLiteral("bug"));
	addCommand(run, QT_TR_NOOP("Run Without Debugging"), QKeySequence(tr("Ctrl+F5")), [this] { runProject(int(ProjectTools::Action::Run)); }, QStringLiteral("play"));
	addCommand(run, QT_TR_NOOP("Run Current File"), QKeySequence(), [this] { runCurrentFile(); }, QStringLiteral("play"));
	addCommand(run, QT_TR_NOOP("Run Current File with Options…"), QKeySequence(), [this] { editRunOptions(); }, QStringLiteral("settings"));
	addCommand(run, QT_TR_NOOP("Run Again"), QKeySequence(tr("Ctrl+Shift+F5")), [this] { runAgain(); }, QStringLiteral("repeat"));
	addCommand(run, QT_TR_NOOP("Pause"), QKeySequence(tr("F6")), [] { DebugManager::instance().pause(); }, QStringLiteral("pause"));
	addCommand(run, QT_TR_NOOP("Step Over"), QKeySequence(tr("F10")), [] { DebugManager::instance().stepOver(); }, QStringLiteral("step-over"));
	addEditorCommand(run, QT_TR_NOOP("Step Into"), "F11", [] { DebugManager::instance().stepInto(); }, QStringLiteral("step-into"));
	addCommand(run, QT_TR_NOOP("Step Out"), QKeySequence(tr("Shift+F11")), [] { DebugManager::instance().stepOut(); }, QStringLiteral("step-out"));
	addCommand(run, QT_TR_NOOP("Restart Debugging"), QKeySequence(), [] { DebugManager::instance().restart(); }, QStringLiteral("restart"));
	addCommand(run, QT_TR_NOOP("Toggle Breakpoint"), QKeySequence(tr("F9")), withEditor([](CodeEditor *e) { e->toggleBreakpointAtCursor(); }), QStringLiteral("breakpoint"));
	addCommand(run, QT_TR_NOOP("Remove All Breakpoints"), QKeySequence(), [] { DebugManager::instance().removeAllBreakpoints(); });
	addCommand(run, QT_TR_NOOP("Run and Debug View"), QKeySequence(tr("Ctrl+Shift+D")), [this] { showSidePanel(DebugPanelIndex); }, QStringLiteral("bug"));
	addCommand(run, QT_TR_NOOP("Debug Console"), QKeySequence(tr("Ctrl+Shift+Y")), [this] { showBottomTab(DebugConsoleTab); }, QStringLiteral("bug"));
	run->addSeparator();
	// tasks.json's default build/test task wins over the detected build system.
	addCommand(run, QT_TR_NOOP("Build Project"), QKeySequence(tr("Ctrl+Shift+B")), [this] {
		if (!runDefaultTask(QStringLiteral("build"))) {
			runProject(int(ProjectTools::Action::Build));
		}
	}, QStringLiteral("build"));
	addCommand(run, QT_TR_NOOP("Run Tests"), QKeySequence(), [this] {
		if (!runDefaultTask(QStringLiteral("test"))) {
			runProject(int(ProjectTools::Action::Test));
		}
	}, QStringLiteral("check"));
	addCommand(run, QT_TR_NOOP("Clean"), QKeySequence(), [this] { runProject(int(ProjectTools::Action::Clean)); }, QStringLiteral("trash"));
	addCommand(run, QT_TR_NOOP("Stop"), QKeySequence(tr("Shift+F5")), [this] {
		if (DebugManager::instance().isActive()) {
			DebugManager::instance().stop();
		} else {
			m_terminal->stop();
		}
	}, QStringLiteral("stop"));
	run->addSeparator();
	addCommand(run, QT_TR_NOOP("Python: Select Interpreter"), QKeySequence(), [this] { pythonInterpreterPicker(); }, QStringLiteral("file-code"));
	addCommand(run, QT_TR_NOOP("Python: Start REPL"), QKeySequence(), [this] { startPythonRepl(); }, QStringLiteral("terminal"));
	// Shift+Enter in a Python editor is handled by the editor itself (see CodeEditor::replRequested).
	addEditorCommand(run, QT_TR_NOOP("Python: Run Selection/Line in Python REPL"), "Shift+Return", [this] { runSelectionInPythonRepl(); },
		QStringLiteral("play"));
	addCommand(run, QT_TR_NOOP("Python: Create Environment"), QKeySequence(), [this] { createPythonEnvironment(); }, QStringLiteral("plus"));
	run->addSeparator();
	addCommand(run, QT_TR_NOOP("Restart Language Server"), QKeySequence(), [this] {
		if (auto *tab = currentCodeTab()) {
			const QString id = LanguageServers::serverForLanguage(tab->editor()->language().id);
			if (!id.isEmpty()) {
				LanguageServers::instance().restart(id);
			}
		}
	}, QStringLiteral("refresh"));

	QMenu *terminal = bar->addMenu(tr("&Terminal"));
	addCommand(terminal, QT_TR_NOOP("Focus Terminal"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->focusInput(); }, QStringLiteral("terminal"));
	addCommand(terminal, QT_TR_NOOP("Clear Terminal"), QKeySequence(), [this] { m_terminal->clear(); });
	addCommand(terminal, QT_TR_NOOP("New Terminal"), QKeySequence(tr("Ctrl+Shift+`")), [this] {
		showBottomTab(TerminalTab);
		m_terminal->newTerminal(false);
		m_terminal->focusInput();
	}, QStringLiteral("plus"));
	addCommand(terminal, QT_TR_NOOP("Split Terminal"), QKeySequence(tr("Ctrl+Shift+5")), [this] {
		showBottomTab(TerminalTab);
		m_terminal->newTerminal(true);
		m_terminal->focusInput();
	}, QStringLiteral("split"));
	addCommand(terminal, QT_TR_NOOP("Kill the Active Terminal"), QKeySequence(), [this] { m_terminal->killActive(); }, QStringLiteral("trash"));
	addCommand(terminal, QT_TR_NOOP("Rename Terminal…"), QKeySequence(), [this] { m_terminal->renameActive(); });
	addCommand(terminal, QT_TR_NOOP("Focus Next Terminal"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->focusNext(1); });
	addCommand(terminal, QT_TR_NOOP("Focus Previous Terminal"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->focusNext(-1); });
	addCommand(terminal, QT_TR_NOOP("Terminal: Scroll to Previous Command"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->scrollToCommand(-1); }, QStringLiteral("chevron-up"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Scroll to Next Command"), QKeySequence(), [this] { showBottomTab(TerminalTab); m_terminal->scrollToCommand(1); }, QStringLiteral("chevron-down"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Copy Last Command"), QKeySequence(), [this] { m_terminal->copyLastCommand(false); }, QStringLiteral("copy"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Copy Last Command Output"), QKeySequence(), [this] { m_terminal->copyLastCommand(true); }, QStringLiteral("copy"));
	addCommand(terminal, QT_TR_NOOP("Terminal: Show Environment"), QKeySequence(), [this] { showTerminalEnvironment(); });
	addCommand(terminal, QT_TR_NOOP("Terminal: Show Running Commands"), QKeySequence(), [this] { showRunningProcesses(); }, QStringLiteral("play"));
	addCommand(terminal, QT_TR_NOOP("Open Active File's Folder in Terminal"), QKeySequence(), [this] {
		if (EditorTab *tab = currentTab(); tab && !tab->filePath().isEmpty()) {
			openTerminalHere(tab->filePath());
		}
	}, QStringLiteral("terminal"));
	addCommand(terminal, QT_TR_NOOP("Run Command…"), QKeySequence(), [this] {
		bool ok = false;
		const QString cmd = QInputDialog::getText(this, tr("Run Command"), tr("Command"), QLineEdit::Normal, QString(), &ok);
		if (ok && !cmd.trimmed().isEmpty()) {
			runInTerminal(cmd, m_root);
		}
	});
	terminal->addSeparator();
	addCommand(terminal, QT_TR_NOOP("Run Task…"), QKeySequence(), [this] { taskPicker(); }, QStringLiteral("play"));
	addCommand(terminal, QT_TR_NOOP("Run Build Task"), QKeySequence(), [this] {
		if (!runDefaultTask(QStringLiteral("build"))) {
			taskPicker();
		}
	}, QStringLiteral("build"));
	addCommand(terminal, QT_TR_NOOP("Run Test Task"), QKeySequence(), [this] {
		if (!runDefaultTask(QStringLiteral("test"))) {
			taskPicker();
		}
	}, QStringLiteral("check"));
	addCommand(terminal, QT_TR_NOOP("Configure Tasks…"), QKeySequence(), [this] { configureTasks(); }, QStringLiteral("settings"));
	terminal->addSeparator();
	addCommand(terminal, QT_TR_NOOP("Run Selected Text"), QKeySequence(), [this] {
		if (auto *tab = currentCodeTab()) {
			const QString text = tab->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
			if (!text.trimmed().isEmpty()) {
				runInTerminal(text, m_root);
			}
		}
	});

	QMenu *gitMenu = bar->addMenu(tr("G&it"));
	auto &git = GitService::instance();
	addCommand(gitMenu, QT_TR_NOOP("Git: Refresh"), QKeySequence(), [&git] { git.refresh(); }, QStringLiteral("refresh"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Commit…"), QKeySequence(), [this] { showSidePanel(GitPanelIndex); }, QStringLiteral("check"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Pull"), QKeySequence(), [&git] { git.pull(); }, QStringLiteral("download"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Push"), QKeySequence(), [this] { pushWithSummary(); }, QStringLiteral("upload"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Fetch"), QKeySequence(), [&git] { git.fetch(); }, QStringLiteral("refresh"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Initialize Repository"), QKeySequence(), [&git] { git.init(); }, QStringLiteral("git"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Clone…"), QKeySequence(), [this] { cloneRepository(); }, QStringLiteral("git"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Show Changed Files"), QKeySequence(), [this] { showChangesPopup(); }, QStringLiteral("git"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Checkout to…"), QKeySequence(), [this] { checkoutPicker(); }, QStringLiteral("branch"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Show Stashes…"), QKeySequence(), [this] { showStashes(); });
	addCommand(gitMenu, QT_TR_NOOP("Git: Stash"), QKeySequence(), [this, &git] {
		bool ok = false;
		const QString message = QInputDialog::getText(this, tr("Stash"), tr("Message (optional)"), QLineEdit::Normal, QString(), &ok);
		if (ok) {
			git.stash(message.trimmed(), false);
		}
	});
	addCommand(gitMenu, QT_TR_NOOP("Git: Stash (Include Untracked)"), QKeySequence(), [&git] { git.stash(QString(), true); });
	addCommand(gitMenu, QT_TR_NOOP("Git: Pop Latest Stash"), QKeySequence(), [&git] { git.stashApply(QStringLiteral("stash@{0}"), true); });
	const auto stashPicker = [this, &git](int action) {
		git.stashList([this, action](QStringList stashes) {
			if (stashes.isEmpty()) {
				notify(tr("There are no stashes"), Toast::Info);
				return;
			}
			QList<PaletteItem> items;
			for (const QString &s : stashes) {
				const QString ref = s.section(QLatin1Char(':'), 0, 0);
				items << PaletteItem { s.section(QLatin1Char(':'), 1).trimmed(), ref, QString(), [action, ref] {
					auto &g = GitService::instance();
					action == 2 ? g.stashDrop(ref) : g.stashApply(ref, action == 1);
				} };
			}
			m_palette->open(items, action == 0 ? tr("Pick a stash to apply") : action == 1 ? tr("Pick a stash to pop") : tr("Pick a stash to drop"));
		});
	};
	addCommand(gitMenu, QT_TR_NOOP("Git: Apply Stash…"), QKeySequence(), [stashPicker] { stashPicker(0); });
	addCommand(gitMenu, QT_TR_NOOP("Git: Pop Stash…"), QKeySequence(), [stashPicker] { stashPicker(1); });
	addCommand(gitMenu, QT_TR_NOOP("Git: Drop Stash…"), QKeySequence(), [stashPicker] { stashPicker(2); }, QStringLiteral("trash"));
	addCommand(gitMenu, QT_TR_NOOP("Git: Toggle Blame Annotations"), QKeySequence(), [] {
		Settings::setValue(QStringLiteral("git.blame.editorDecoration.enabled"), !Settings::boolValue("git.blame.editorDecoration.enabled"));
	});
	gitMenu->addSeparator();
	addCommand(gitMenu, QT_TR_NOOP("Merge Conflict: Accept All Current"), QKeySequence(), withEditor([](CodeEditor *e) { e->resolveAllConflicts(CodeEditor::AcceptCurrent); }));
	addCommand(gitMenu, QT_TR_NOOP("Merge Conflict: Accept All Incoming"), QKeySequence(), withEditor([](CodeEditor *e) { e->resolveAllConflicts(CodeEditor::AcceptIncoming); }));
	addCommand(gitMenu, QT_TR_NOOP("Merge Conflict: Accept All Both"), QKeySequence(), withEditor([](CodeEditor *e) { e->resolveAllConflicts(CodeEditor::AcceptBoth); }));
	addCommand(gitMenu, QT_TR_NOOP("Merge Conflict: Next Conflict"), QKeySequence(), withEditor([](CodeEditor *e) { e->goToConflict(1); }));
	addCommand(gitMenu, QT_TR_NOOP("Merge Conflict: Previous Conflict"), QKeySequence(), withEditor([](CodeEditor *e) { e->goToConflict(-1); }));
	gitMenu->addSeparator();
	addCommand(gitMenu, QT_TR_NOOP("Git: Open Changes (Current File)"), QKeySequence(), [this] {
		auto *tab = currentCodeTab();
		if (!tab || tab->filePath().isEmpty()) {
			return;
		}
		openGitChanges(tab->filePath(), false);
	}, QStringLiteral("git"));

	buildExtraCommands({ file, edit, selection, view, go, run, terminal, gitMenu });
	buildBigCommands({ file, edit, selection, view, go, run, terminal, gitMenu });
	buildToolsMenu(bar);
	QMenu *help = bar->addMenu(tr("&Help"));
	addCommand(help, QT_TR_NOOP("RYTE Help"), QKeySequence(tr("F1")), [this] { openHelp(); }, QStringLiteral("help"));
	addCommand(help, QT_TR_NOOP("Keyboard Shortcuts"), QKeySequence(), [this] { openHelp(tr("Commands and Keyboard Shortcuts")); });
	addCommand(help, QT_TR_NOOP("Settings Reference"), QKeySequence(), [this] { openHelp(tr("All Settings")); });
	help->addSeparator();
	addCommand(help, QT_TR_NOOP("Help: What's New"), QKeySequence(), [this] { openWhatsNew(); }, QStringLiteral("info"));
	addCommand(help, QT_TR_NOOP("Help: VS Code Shortcut Differences"), QKeySequence(), [this] { showVsCodeKeyDifferences(); }, QStringLiteral("keyboard"));
	addCommand(help, QT_TR_NOOP("Help: Report a Problem…"), QKeySequence(), [this] { reportProblem(); }, QStringLiteral("bug"));
	addCommand(help, QT_TR_NOOP("Install Language Servers for This Folder…"), QKeySequence(), [this] { installLanguageServersForFolder(); }, QStringLiteral("download"));
	help->addSeparator();
	addCommand(help, QT_TR_NOOP("Welcome"), QKeySequence(), [this] { showWelcome(); }, QStringLiteral("logo"));
	addCommand(help, QT_TR_NOOP("Show All Commands"), QKeySequence(), [this] { commandPalette(); });
	QAction *about = addCommand(help, QT_TR_NOOP("About RYTE"), QKeySequence(), [this] { showAbout(); }, QStringLiteral("info"));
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

	m_branchStatus->setToolTip(tr("Show changed files"));
	connect(m_branchStatus, &QToolButton::clicked, this, &MainWindow::showChangesPopup);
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
	lockButton->setText(QStringLiteral("🔒"));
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
	m_problems->setRoot(m_root);
	m_references->setRoot(m_root);
	GitService::instance().setRoot(m_root);
	QTimer::singleShot(2500, this, &MainWindow::suggestProjectSetup);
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
	wireExtensionEditorEvents(code);
	addHttpButton(code);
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
	connect(editor->document(), &QTextDocument::contentsChange, this, [this, code](int position, int, int added) {
		if (code->editor()->hasFocus()) {
			recordEditLocation(code, position + added);
		}
	});
	connect(code, &CodeEditorTab::fileDeleted, this, [this, code] {
		if (Settings::boolValue("workbench.editor.closeOnFileDelete") && !code->isModified()) {
			closeTab(code);
		}
	});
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
	} else if (Languages::isFontFile(abs)) {
		tab = new FontViewer(abs, m_activeGroup);
	} else if (svgAsImage || Languages::isImageFile(abs)) {
		tab = createImageViewer(abs, m_activeGroup);
#ifdef RYTE_HAS_PDF
	} else if (suffix == QLatin1String("pdf")) {
		tab = new PdfViewer(abs, m_activeGroup);
#endif
#ifdef RYTE_HAS_MULTIMEDIA
	} else if (Languages::isAudioFile(abs) || Languages::isVideoFile(abs)) {
		tab = new MediaViewer(abs, Languages::isVideoFile(abs), m_activeGroup);
#endif
#ifdef RYTE_HAS_SQL
	} else if (SqliteViewer::isDatabase(abs)) {
		tab = new SqliteViewer(abs, m_activeGroup);
#endif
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
	const int index = group->addTab(tab, Settings::boolValue("workbench.editor.showIcons") ? RYTE_THEME.icon(tab->iconName()) : QIcon(), tab->title());
	group->setTabToolTip(index, tab->filePath().isEmpty() ? tab->title() : QDir::toNativeSeparators(tab->filePath()));
	connect(tab, &EditorTab::titleChanged, this, [this] { refreshTabLabels(); });
	connect(tab, &EditorTab::modificationChanged, this, [this, tab](bool modified) {
		if (modified) {
			keepTab(tab); // a preview tab you start editing stays
		}
		updateTabTitle(tab);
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
	const bool locked = isReadOnlyFile(tab) || tab->property("ryteViewOnly").toBool();
	const QString label = (mark ? (autoSaves ? QStringLiteral("◌ ") : QStringLiteral("● ")) : QString()) + (locked ? QStringLiteral("🔒 ") : QString()) + tabLabel(tab);
	if (isPinned(tab) && Settings::boolValue("workbench.editor.compactPinnedTabs") && Settings::boolValue("workbench.editor.showIcons")) {
		g->setTabText(index, mark ? QStringLiteral("●") : QString()); // icon only
	} else {
		g->setTabText(index, (isPinned(tab) ? QStringLiteral("📌 ") : QString()) + label);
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
			notify(tr("Could not save %1").arg(tab->title()), Toast::Error);
		}
		return false;
	}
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

void MainWindow::animateCard(QFrame *card, bool visible, bool horizontal, int *size, int minimum, bool animate)
{
	const bool sideCard = card == m_sideCard || card == m_secondaryCard;
	const int ms = animate ? Anim::ms(sideCard ? "animation.sideBar" : "animation.panel", 230) : 0;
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
	if (!visible && m_panelMaximized) {
		togglePanelMaximized();
	}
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
	Toast::Center::instance().setQuietReason(QStringLiteral("zen"), m_zen && Settings::boolValue("notifications.quietInZenMode"));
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

void MainWindow::showHierarchy(const QString &kind, const QString &direction)
{
	CodeEditorTab *tab = currentCodeTab();
	LspClient *client = tab ? tab->editor()->lspClient() : nullptr;
	const QString capability = kind == QLatin1String("type") ? QStringLiteral("typeHierarchyProvider") : QStringLiteral("callHierarchyProvider");
	if (!client || !client->isReady() || !client->hasCapability(capability)) {
		notify(kind == QLatin1String("type") ? tr("The language server has no type hierarchy for this file") : tr("The language server has no call hierarchy for this file"),
			Toast::Warning);
		return;
	}
	const QTextCursor c = tab->editor()->textCursor();
	QPointer<MainWindow> self(this);
	QPointer<LspClient> guard(client);
	client->prepareHierarchy(kind, tab->filePath(), c.blockNumber(), c.positionInBlock(), [self, guard, kind, direction](QList<LspHierarchyItem> items) {
		if (!self || !guard) {
			return;
		}
		if (items.isEmpty()) {
			self->notify(tr("No symbol at the cursor"), Toast::Info);
			return;
		}
		self->m_hierarchy->showHierarchy(guard, kind, direction, items);
		self->showBottomTab(HierarchyTab);
	});
}

void MainWindow::workspaceSymbols()
{
	CodeEditorTab *tab = currentCodeTab();
	LspClient *client = tab ? tab->editor()->lspClient() : nullptr;
	if (!client || !client->hasCapability(QStringLiteral("workspaceSymbolProvider"))) {
		notify(tr("Open a file with a language server to search its symbols"), Toast::Info);
		return;
	}
	QPointer<LspClient> guard(client);
	QPointer<MainWindow> self(this);
	m_palette->openDynamic(tr("Search symbols in the workspace"), [guard, self](const QString &query, std::function<void(QList<PaletteItem>)> done) {
		if (!guard || query.trimmed().isEmpty()) {
			done({});
			return;
		}
		guard->requestWorkspaceSymbols(query.trimmed(), [self, done](QList<LspHierarchyItem> symbols) {
			QList<PaletteItem> items;
			for (const LspHierarchyItem &s : std::as_const(symbols)) {
				const QString path = s.path;
				const int line = s.line;
				const int column = s.character;
				const QString detail = (s.detail.isEmpty() ? QString() : s.detail + QStringLiteral("  ·  ")) + FileSearch::displayPath(path);
				items << PaletteItem { s.name, detail, s.kind == 12 || s.kind == 6 ? QStringLiteral("play") : QStringLiteral("list-tree"),
					[self, path, line, column] {
						if (self) {
							self->openFile(path, line, column);
						}
					} };
			}
			done(items);
		});
	});
}

void MainWindow::newSearchEditor(bool fromSearchView)
{
	auto *tab = new SearchEditorTab(m_activeGroup);
	tab->setOpenTextsProvider([this] {
		QHash<QString, QString> texts;
		for (EditorTab *t : allTabs()) {
			auto *code = qobject_cast<CodeEditorTab *>(t);
			if (code && !code->filePath().isEmpty() && code->isModified()) {
				texts.insert(QDir::cleanPath(code->filePath()), code->editor()->toPlainText());
			}
		}
		return texts;
	});
	connect(tab, &SearchEditorTab::openLocation, this, [this](const QString &p, int l, int c) { openFile(p, l, c); });
	SearchEditorTab::Settings s;
	s.contextLines = qBound(0, Settings::intValue("search.searchEditor.defaultContextLines"), 20);
	if (fromSearchView) {
		s.query = m_search->queryText();
		s.include = m_search->includeText();
		s.exclude = m_search->excludeText();
		s.matchCase = m_search->matchCase();
		s.wholeWord = m_search->wholeWord();
		s.regex = m_search->useRegex();
	} else if (auto *code = currentCodeTab()) {
		const QString selected = code->editor()->textCursor().selectedText();
		if (!selected.contains(QChar::ParagraphSeparator)) {
			s.query = selected;
		}
	}
	addTab(tab);
	tab->setSearch(s, !s.query.isEmpty());
	tab->focusQuery();
}

void MainWindow::configureUserSnippets()
{
	const auto openOrCreate = [this](const QString &path, const QString &languageName) {
		if (!QFileInfo::exists(path)) {
			QDir().mkpath(QFileInfo(path).absolutePath());
			QFile f(path);
			if (f.open(QIODevice::WriteOnly)) {
				QString help = tr("Place your %1 snippets here. Each snippet has a name, a \"prefix\" that triggers it with Tab or in the suggestion list, a \"body\" and a \"description\". "
								  "Use $1, $2 for tab stops, $0 for the final caret position, ${1:label} for placeholders (the same number is edited together) and ${1|one,two|} for choices.")
								   .arg(languageName);
				QStringList comment;
				QString line;
				for (const QString &word : help.split(QLatin1Char(' '))) {
					if (line.size() + word.size() > 100) {
						comment << QStringLiteral("\t// ") + line.trimmed();
						line.clear();
					}
					line += word + QLatin1Char(' ');
				}
				comment << QStringLiteral("\t// ") + line.trimmed();
				const QString text = QStringLiteral("{\n%1\n\t//\n\t// \"Print to console\": {\n\t// \t\"prefix\": \"log\",\n\t// \t\"body\": [\n\t// \t\t\"console.log('$1');\",\n\t// \t\t\"$2\"\n\t// \t],\n\t// \t\"description\": \"Log output to console\"\n\t// }\n}\n")
										 .arg(comment.join(QLatin1Char('\n')));
				f.write(text.toUtf8());
			}
		}
		Snippets::invalidate();
		openFile(path);
	};
	QList<PaletteItem> items;
	items << PaletteItem { tr("New Global Snippets file…"), tr("for every language"), QStringLiteral("plus"), [this, openOrCreate] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("New Global Snippets file"), tr("File name"), QLineEdit::Normal, QStringLiteral("global"), &ok).trimmed();
		if (ok && !name.isEmpty()) {
			openOrCreate(Snippets::userSnippetsDir() + QLatin1Char('/') + name + QStringLiteral(".code-snippets"), tr("global"));
		}
	} };
	if (!m_root.isEmpty()) {
		const QString root = m_root;
		items << PaletteItem { tr("New Snippets file for '%1'…").arg(QFileInfo(root).fileName()), QDir::toNativeSeparators(root + QStringLiteral("/.vscode")), QStringLiteral("plus"),
			[this, openOrCreate, root] {
				bool ok = false;
				const QString name = QInputDialog::getText(this, tr("New Snippets file"), tr("File name"), QLineEdit::Normal, QFileInfo(root).fileName(), &ok).trimmed();
				if (ok && !name.isEmpty()) {
					openOrCreate(root + QStringLiteral("/.vscode/") + name + QStringLiteral(".code-snippets"), QFileInfo(root).fileName());
				}
			} };
	}
	// Existing snippet files.
	QStringList existing;
	for (const QFileInfo &fi : QDir(Snippets::userSnippetsDir()).entryInfoList({ QStringLiteral("*.json"), QStringLiteral("*.code-snippets") }, QDir::Files)) {
		existing << fi.absoluteFilePath();
	}
	if (!m_root.isEmpty()) {
		for (const QFileInfo &fi : QDir(m_root + QStringLiteral("/.vscode")).entryInfoList({ QStringLiteral("*.code-snippets") }, QDir::Files)) {
			existing << fi.absoluteFilePath();
		}
	}
	for (const QString &path : std::as_const(existing)) {
		items << PaletteItem { QFileInfo(path).fileName(), tr("existing snippets"), QStringLiteral("file-code"), [this, path] { openFile(path); } };
	}
	for (const LanguageDef *lang : Languages::all()) {
		const QString path = Snippets::userSnippetsDir() + QLatin1Char('/') + lang->id + QStringLiteral(".json");
		if (existing.contains(path)) {
			continue;
		}
		const QString name = lang->name;
		items << PaletteItem { name, QStringLiteral("(%1)").arg(lang->id), QStringLiteral("file-code"), [openOrCreate, path, name] { openOrCreate(path, name); } };
	}
	m_palette->open(items, tr("Select snippets file or create snippets"));
}

void MainWindow::quickOpen()
{
	QList<PaletteItem> items;
	QSet<QString> listed;
	const auto relative = [](const QString &path) {
		for (const QString &root : Workspace::paths()) {
			if (QDir::cleanPath(path).startsWith(QDir::cleanPath(root) + QLatin1Char('/'))) {
				return QDir(root).relativeFilePath(path);
			}
		}
		return QDir::toNativeSeparators(path);
	};
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty() && !listed.contains(tab->filePath())) {
			const QString path = tab->filePath();
			listed.insert(path);
			items << PaletteItem { tab->title(), tr("open editor"), tab->iconName(), [this, path] { openQuickResult(path); }, relative(path) };
		}
	}
	// Recently opened files next, so an empty Ctrl+P lists them first.
	int recent = 0;
	for (const QString &path : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
		if (recent >= 10 || listed.contains(path) || !QFileInfo(path).isFile()) {
			continue;
		}
		listed.insert(path);
		++recent;
		items << PaletteItem { QFileInfo(path).fileName(), tr("recently opened") + QStringLiteral("  ·  ") + relative(path), QStringLiteral("file-code"),
			[this, path] { openQuickResult(path); }, relative(path) };
	}
	for (const QString &folderRoot : Workspace::paths()) {
		const QStringList skip = Settings::listValue("search.exclude") + Settings::listValue("files.exclude");
		QList<QRegularExpression> skipPatterns;
		for (const QString &pattern : skip) {
			skipPatterns << QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern.trimmed()), QRegularExpression::CaseInsensitiveOption);
		}
		QDirIterator it(folderRoot, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
		const QDir root(folderRoot);
		const qsizetype firstFile = items.size();
		const int limit = qMax(1000, Settings::intValue("quickOpen.maxFiles"));
		while (it.hasNext() && items.size() < limit) {
			const QString path = it.next();
			const QString rel = root.relativeFilePath(path);
			bool skipped = false;
			for (const QString &part : rel.split(QLatin1Char('/'))) {
				for (const QRegularExpression &re : skipPatterns) {
					if (re.match(part).hasMatch()) {
						skipped = true;
						break;
					}
				}
				if (skipped) {
					break;
				}
			}
			if (skipped) {
				continue;
			}
			if (listed.contains(path)) {
				continue;
			}
			const QString icon = Languages::isFontFile(path) ? QStringLiteral("font") : QStringLiteral("file-code");
			// The relative path is searched too: "ui/main" finds src/ui/MainWindow.cpp.
			items << PaletteItem { QFileInfo(path).fileName(), Workspace::folders().size() > 1 ? FileSearch::displayPath(path) : rel, icon,
				[this, path] { openQuickResult(path); }, rel };
		}
		// Folder order, files by name (가나다, file2 before file10) until something is typed.
		if (Settings::boolValue("explorer.naturalSort")) {
			std::stable_sort(items.begin() + firstFile, items.end(), [](const PaletteItem &x, const PaletteItem &y) {
				return Hangul::naturalCompare(x.alias, y.alias) < 0;
			});
		}
	}
	items << PaletteItem { tr("> Show All Commands"), QKeySequence(tr("Ctrl+Shift+P")).toString(QKeySequence::NativeText), QStringLiteral("search"),
		[this] { commandPalette(); } };
	m_palette->setLocationSuffixes(true);
	m_palette->setHelpNext(paletteHelpItems());
	m_palette->open(items, tr("Search files by name (file:line or file@symbol; type : to go to a line)"));
}

// Quick Open result, with "file:12:3" or "file@symbol" from what was typed.
void MainWindow::openQuickResult(const QString &path)
{
	const QString suffix = m_palette->locationSuffix();
	static const QRegularExpression lineCol(QStringLiteral("^:(\\d+)(?::(\\d+))?$"));
	const QRegularExpressionMatch m = lineCol.match(suffix);
	if (m.hasMatch()) {
		openFile(path, m.captured(1).toInt() - 1, qMax(0, m.captured(2).toInt() - 1));
		return;
	}
	auto *code = qobject_cast<CodeEditorTab *>(openFile(path));
	const QString symbol = suffix.startsWith(QLatin1Char('@')) ? suffix.mid(1) : QString();
	if (!code || symbol.isEmpty()) {
		return;
	}
	// A symbol from the outline, else the first place the name appears.
	std::function<bool(const QList<LspSymbol> &)> find = [&](const QList<LspSymbol> &symbols) {
		for (const LspSymbol &s : symbols) {
			if (s.name.compare(symbol, Qt::CaseInsensitive) == 0 || (s.name.startsWith(symbol, Qt::CaseInsensitive) && symbol.size() > 2)) {
				code->editor()->goToLine(s.line, s.character);
				return true;
			}
			if (find(s.children)) {
				return true;
			}
		}
		return false;
	};
	if (!find(code->symbols())) {
		const QTextCursor hit = code->editor()->document()->find(QRegularExpression(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(symbol))));
		if (!hit.isNull()) {
			code->editor()->goToLine(hit.blockNumber(), hit.positionInBlock() - int(symbol.size()));
		}
	}
}

void MainWindow::commandPalette()
{
	QList<PaletteItem> items;
	for (QAction *a : m_commands) {
		if (a->property("paletteHidden").toBool()) {
			continue;
		}
		QString text = a->text().section(QLatin1Char('\t'), 0, 0);
		text.remove(QLatin1Char('&'));
		text.remove(QStringLiteral("…"));
		QString shortcut = Keybindings::displayText(a->shortcut());
		if (shortcut.isEmpty()) {
			shortcut = Keybindings::displayText(a->text().section(QLatin1Char('\t'), 1));
		}
		QPointer<QAction> action(a);
		const QString id = a->property("commandId").toString();
		items << PaletteItem { text, shortcut, a->data().toString(), [action] {
			if (action) {
				// Extension commands skip their key bindings' when-clauses when chosen here.
				action->setProperty("fromPalette", true);
				action->trigger();
				if (action) {
					action->setProperty("fromPalette", false);
				}
			}
		}, id == text ? QString() : id };
	}
	// Recently used commands first.
	if (Settings::boolValue("workbench.commandPalette.recentFirst")) {
		QList<PaletteItem> recent;
		for (const QString &id : std::as_const(m_recentCommands)) {
			for (int i = 0; i < items.size(); ++i) {
				if (items.at(i).alias == id || (items.at(i).alias.isEmpty() && items.at(i).label == tr(id.toUtf8().constData()))) {
					PaletteItem item = items.takeAt(i);
					item.detail = item.detail.isEmpty() ? tr("recently used") : item.detail + QStringLiteral("  ·  ") + tr("recently used");
					recent << item;
					break;
				}
			}
		}
		items = recent + items;
	}
	m_palette->setEnglishInput(InputSource::wantedFor("palette"));
	m_palette->setPrefixesNext(true);
	m_palette->setHelpNext(paletteHelpItems());
	m_palette->open(items, tr("Type a command (? for help, \"set\" to change a setting)"));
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
				}, QString(), OutlinePanel::kindName(s.kind) };
			add(s.children, s.name);
		}
	};
	add(code->symbols(), QString());
	m_palette->setGroupWithColon(true);
	m_palette->open(items, tr("Go to symbol in editor (type : to group by kind)"));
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
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveProjectFiles();
	}
	const bool cmake = QFileInfo::exists(m_root + QStringLiteral("/CMakeLists.txt"));
	m_runAfterBuild = cmake && act == ProjectTools::Action::Run;
	runInTerminal(command, cwd);
}

namespace {

Tasks::Context taskContext(const QString &root, CodeEditorTab *tab)
{
	Tasks::Context c;
	c.root = root;
	if (tab) {
		c.file = tab->filePath();
		c.line = tab->editor()->textCursor().blockNumber();
		c.selectedText = tab->editor()->textCursor().selectedText();
	}
	return c;
}

} // namespace

bool MainWindow::runTask(const QString &label)
{
	QString error;
	const QList<Tasks::Task> tasks = Tasks::load(m_root, &error);
	if (!error.isEmpty()) {
		notify(tr("tasks.json has an error: %1").arg(error), Toast::Error);
		return false;
	}
	const Tasks::Task *task = Tasks::find(tasks, label);
	if (!task) {
		return false;
	}
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveAll();
	}
	QString cwd;
	const QString command = Tasks::commandLine(tasks, *task, taskContext(m_root, currentCodeTab()), &cwd);
	if (command.isEmpty()) {
		return false;
	}
	appendOutput(tr("Task: %1").arg(task->label));
	// Problems from the task's output (its problemMatcher, or the built-in ones).
	PendingMatch pending;
	QString matcherError;
	for (const QJsonValue &value : Tasks::problemMatchers(tasks, *task)) {
		pending.matchers += ProblemMatchers::parse(value, m_root, &matcherError);
	}
	if (!matcherError.isEmpty()) {
		appendOutput(tr("Problem matcher: %1").arg(matcherError));
	}
	if (pending.matchers.isEmpty() && Settings::boolValue("problems.detectInOutput")) {
		pending.matchers = ProblemMatchers::autoDetect();
	}
	pending.cwd = cwd.isEmpty() ? m_root : cwd;
	pending.owner = QStringLiteral("task:") + task->label;
	pending.label = task->label;
	Diagnostics::instance().clearOwner(pending.owner);
	m_pendingMatchers.insert(command, pending);
	runInTerminal(command, cwd);
	return true;
}

bool MainWindow::runDefaultTask(const QString &group)
{
	const QList<Tasks::Task> tasks = Tasks::load(m_root);
	const Tasks::Task *task = Tasks::defaultTask(tasks, group);
	return task && runTask(task->label);
}

void MainWindow::taskPicker()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to run its tasks"), Toast::Warning);
		return;
	}
	QList<PaletteItem> items;
	for (const Tasks::Task &t : Tasks::load(m_root)) {
		const QString label = t.label;
		const QString detail = t.detail.isEmpty() ? (t.group.isEmpty() ? QString() : t.group) : t.detail;
		items << PaletteItem { label, detail, t.group == QLatin1String("test") ? QStringLiteral("check") : QStringLiteral("build"), [this, label] { runTask(label); } };
	}
	// Without tasks.json, offer the detected build system's actions.
	if (items.isEmpty()) {
		items << PaletteItem { tr("Build Project"), QString(), QStringLiteral("build"), [this] { runProject(int(ProjectTools::Action::Build)); } };
		items << PaletteItem { tr("Run Tests"), QString(), QStringLiteral("check"), [this] { runProject(int(ProjectTools::Action::Test)); } };
		items << PaletteItem { tr("Clean"), QString(), QStringLiteral("trash"), [this] { runProject(int(ProjectTools::Action::Clean)); } };
	}
	items << PaletteItem { tr("Configure Tasks…"), Tasks::filePath(m_root), QStringLiteral("settings"), [this] { configureTasks(); } };
	m_palette->open(items, tr("Select the task to run"));
}

void MainWindow::configureTasks()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to run its tasks"), Toast::Warning);
		return;
	}
	const QString path = Tasks::filePath(m_root);
	if (!QFileInfo::exists(path)) {
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile f(path);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(Tasks::templateJson());
		}
	}
	openFile(path);
}

void MainWindow::runCurrentFile()
{
	auto *tab = currentCodeTab();
	if (!tab || tab->filePath().isEmpty()) {
		notify(tr("Open a source file to run it"), Toast::Warning);
		return;
	}
	if (Settings::boolValue("run.saveBeforeRun")) {
		saveTab(tab);
	}
	QString cwd;
	QString command = ProjectTools::runFileCommand(tab->filePath(), m_root, &cwd);
	if (command.isEmpty()) {
		notify(tr("Don't know how to run %1 files").arg(QFileInfo(tab->filePath()).suffix()), Toast::Warning);
		return;
	}
	command = applyRunFileOptions(tab->filePath(), command);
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
	if (Settings::boolValue("debug.saveBeforeStart")) {
		saveAll();
	}
	m_debugConsole->clear();
	if (Settings::boolValue("debug.openDebugView")) {
		showSidePanel(DebugPanelIndex);
	}
	if (Settings::boolValue("debug.openDebugConsole")) {
		showBottomTab(DebugConsoleTab);
	}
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
		if (Settings::boolValue("debug.focusWindowOnBreak")) {
			raise();
			activateWindow();
		}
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
		m_debugStatus->setVisible(state != DebugManager::State::Idle && Settings::boolValue("debug.showInStatusBar"));
		const QString what = state == DebugManager::State::Preparing ? tr("preparing") : state == DebugManager::State::Stopped ? tr("paused") : tr("running");
		m_debugStatus->setText(tr("Debugging %1 (%2)").arg(d.sessionName(), what));
	});
}

void MainWindow::publishProblems(const QString &command, int exitCode, const QString &output)
{
	Q_UNUSED(exitCode);
	const auto it = m_pendingMatchers.constFind(command);
	if (it == m_pendingMatchers.constEnd()) {
		return;
	}
	const PendingMatch pending = it.value();
	m_pendingMatchers.erase(it);
	const QList<ProblemMatchers::Problem> problems = ProblemMatchers::match(pending.matchers, output, pending.cwd);
	QHash<QString, QList<LspDiagnostic>> byPath;
	int errors = 0;
	int warnings = 0;
	for (const ProblemMatchers::Problem &p : problems) {
		byPath[p.path] << p.diagnostic;
		errors += p.diagnostic.severity == 1;
		warnings += p.diagnostic.severity == 2;
	}
	for (auto p = byPath.constBegin(); p != byPath.constEnd(); ++p) {
		Diagnostics::instance().set(pending.owner, p.key(), p.value());
	}
	if (errors + warnings > 0) {
		const QString what = pending.label.isEmpty() ? tr("Output") : pending.label;
		notify(tr("%1: %2 errors, %3 warnings").arg(what).arg(errors).arg(warnings), errors > 0 ? Toast::Error : Toast::Warning);
		if (errors > 0 && Settings::boolValue("problems.autoReveal")) {
			showBottomTab(ProblemsTab);
		}
	}
}

void MainWindow::runInTerminal(const QString &command, const QString &cwd)
{
	if (!m_pendingMatchers.contains(command) && Settings::boolValue("problems.detectInOutput")) {
		PendingMatch pending;
		pending.matchers = ProblemMatchers::autoDetect();
		pending.cwd = cwd.isEmpty() ? m_root : cwd;
		pending.owner = QStringLiteral("run");
		Diagnostics::instance().clearOwner(pending.owner);
		m_pendingMatchers.insert(command, pending);
	}
	if (Settings::boolValue("run.focusTerminal")) {
		showBottomTab(TerminalTab);
	}
	recordRun(command, cwd.isEmpty() ? m_root : cwd);
	m_terminal->runCommand(command, cwd.isEmpty() ? m_root : cwd, Settings::boolValue("run.clearTerminal"));
}

// ---------------------------------------------------------------------------
// Python
// ---------------------------------------------------------------------------

void MainWindow::pythonInterpreterPicker()
{
	const QString root = m_root;
	const QString current = PythonEnv::interpreter(root);
	notify(tr("Looking for Python interpreters…"));
	QPointer<MainWindow> self(this);
	(void)QtConcurrent::run([self, root, current] {
		const QList<PythonEnv::Interpreter> found = PythonEnv::discover(root, true);
		QMetaObject::invokeMethod(qApp, [self, root, current, found] {
			if (!self) {
				return;
			}
			QList<PaletteItem> items;
			for (const PythonEnv::Interpreter &i : found) {
				QString label = QStringLiteral("Python ") + i.version;
				if (!i.name.isEmpty()) {
					label += QStringLiteral(" ('%1')").arg(i.name);
				}
				QString detail = i.kind + QStringLiteral("  ·  ") + QDir::toNativeSeparators(i.path);
				if (CodeEditorTab::samePath(i.path, current)) {
					detail = MainWindow::tr("current") + QStringLiteral("  ·  ") + detail;
				}
				const QString path = i.path;
				items << PaletteItem { label, detail, QStringLiteral("file-code"), [root, path] { PythonEnv::select(root, path); } };
			}
			items << PaletteItem { MainWindow::tr("Enter interpreter path…"), QString(), QStringLiteral("folder"), [self, root] {
				if (!self) {
					return;
				}
				const QString path = QFileDialog::getOpenFileName(self, MainWindow::tr("Select Python Interpreter"), root,
					Env::isWindows() ? QStringLiteral("python*.exe") : QString());
				if (!path.isEmpty()) {
					PythonEnv::select(root, path);
				}
			} };
			if (!root.isEmpty()) {
				items << PaletteItem { MainWindow::tr("Create Virtual Environment (.venv)…"), QString(), QStringLiteral("plus"), [self] {
					if (self) {
						self->createPythonEnvironment();
					}
				} };
			}
			self->m_palette->open(items, MainWindow::tr("Select Python interpreter (%n found)", nullptr, int(found.size())));
		}, Qt::QueuedConnection);
	});
}

void MainWindow::createPythonEnvironment()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first"), Toast::Warning);
		return;
	}
	const QString base = PythonEnv::interpreter(m_root);
	if (base.isEmpty()) {
		notify(tr("Python was not found on PATH"), Toast::Error);
		return;
	}
	const QString venv = QDir(m_root).filePath(QStringLiteral(".venv"));
	QString command = ProjectTools::quote(QDir::toNativeSeparators(base)) + QStringLiteral(" -m venv .venv");
	if (QFileInfo::exists(QDir(m_root).filePath(QStringLiteral("requirements.txt")))) {
		const QString venvPython = venv + (Env::isWindows() ? QStringLiteral("/Scripts/python.exe") : QStringLiteral("/bin/python"));
		command += QStringLiteral(" && ") + ProjectTools::quote(QDir::toNativeSeparators(venvPython)) + QStringLiteral(" -m pip install -r requirements.txt");
	}
	m_pendingVenv = venv;
	runInTerminal(command, m_root);
}

void MainWindow::startPythonRepl(const QString &thenSend)
{
	const QString python = PythonEnv::interpreter(m_root);
	if (python.isEmpty()) {
		notify(tr("Python was not found on PATH"), Toast::Error);
		return;
	}
	QString command = ProjectTools::quote(QDir::toNativeSeparators(python)) + QStringLiteral(" -i -u");
	const QString startup = Settings::stringValue("python.repl.startupCommand").trimmed();
	if (!startup.isEmpty()) {
		QString escaped = startup;
		escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
		command += QStringLiteral(" -c \"%1\"").arg(escaped);
	}
	m_replCommand = command;
	showBottomTab(TerminalTab);
	m_terminal->runCommand(command, m_root.isEmpty() ? QString() : m_root);
	m_terminal->focusInput();
	if (!thenSend.isEmpty()) {
		m_terminal->sendInput(thenSend);
	}
}

void MainWindow::runSelectionInPythonRepl()
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	CodeEditor *editor = tab->editor();
	QTextCursor c = editor->textCursor();
	QString code;
	if (c.hasSelection()) {
		code = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	} else {
		// The current line; a line opening a block ("def f():", "for ...:") takes the whole block.
		QTextBlock block = c.block();
		code = block.text();
		const auto indentOf = [](const QString &s) {
			int n = 0;
			while (n < s.size() && s[n].isSpace()) {
				++n;
			}
			return n;
		};
		const int baseIndent = indentOf(code);
		if (code.trimmed().endsWith(QLatin1Char(':'))) {
			QTextBlock next = block.next();
			while (next.isValid() && (next.text().trimmed().isEmpty() || indentOf(next.text()) > baseIndent)) {
				code += QLatin1Char('\n') + next.text();
				block = next;
				next = next.next();
			}
		}
		// Like VS Code: move past what was sent so Shift+Enter walks through the file.
		c.setPosition(block.position());
		c.movePosition(QTextCursor::NextBlock);
		editor->setTextCursor(c);
	}
	// Strip the common indentation so a nested block can be sent on its own.
	QStringList lines = code.split(QLatin1Char('\n'));
	int common = INT_MAX;
	for (const QString &l : lines) {
		if (!l.trimmed().isEmpty()) {
			int n = 0;
			while (n < l.size() && l[n].isSpace()) {
				++n;
			}
			common = qMin(common, n);
		}
	}
	if (common != INT_MAX && common > 0) {
		for (QString &l : lines) {
			l = l.mid(qMin(common, int(l.size())));
		}
	}
	lines.erase(std::remove_if(lines.begin(), lines.end(), [](const QString &l) { return l.trimmed().isEmpty(); }), lines.end());
	if (lines.isEmpty()) {
		return;
	}
	QString payload = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
	if (lines.size() > 1) {
		payload += QLatin1Char('\n'); // end the compound statement
	}
	showBottomTab(TerminalTab);
	if (!m_replCommand.isEmpty() && m_terminal->currentCommand() == m_replCommand) {
		m_terminal->sendInput(payload);
	} else {
		startPythonRepl(payload);
	}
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
	const QStringList folders = QSettings().value(QStringLiteral("recentFolders")).toStringList();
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
	m_problemStatus->setIcon(RYTE_THEME.icon(QStringLiteral("error"), errors ? t.color("error") : t.color("statusBarText")));
	m_problemStatus->setText(QStringLiteral("%1  ⚠ %2").arg(errors).arg(warnings));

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

void MainWindow::restoreSession()
{
	if (!Settings::boolValue("workbench.restoreSession")) {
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
					g->setTabIcon(i, Settings::boolValue("workbench.editor.showIcons") ? RYTE_THEME.icon(tab->iconName()) : QIcon());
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
	bool openedFolder = false;
	for (const QString &p : paths) {
		if (p.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) || p.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
			openBrowser(QUrl(p));
			continue;
		}
		const QFileInfo fi(p);
		if (fi.isFile() && Workspace::isWorkspaceFile(p)) {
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
