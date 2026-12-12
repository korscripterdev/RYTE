#include "ui/MainWindow.h"

#include "studio/home/DevProjectPanel.h"
#include "studio/home/HackPanel.h"

#include "core/Workspace.h"
#include "debug/DebugConsole.h"
#include "debug/DebugPanel.h"
#include "debug/DebugToolbar.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "explorer/ExplorerPanel.h"
#include "explorer/SearchPanel.h"
#include "git/GitPanel.h"
#include "project/ProjectPanel.h"
#include "project/ProjectTools.h"
#include "terminal/TerminalPanel.h"
#include "theme/ThemeManager.h"
#include "ui/ActivityBar.h"
#include "ui/Animations.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/CommandConsole.h"
#include "ui/EditorSplitter.h"
#include "ui/HierarchyPanel.h"
#include "ui/OutlinePanel.h"
#include "ui/OpenEditorsView.h"
#include "ui/TimelineView.h"
#include "ui/ProblemsPanel.h"
#include "ui/ReferencesPanel.h"
#ifdef RYTE_HAS_WEBENGINE
#include "web/WebEngine.h"
#endif
#include "testing/TestingPanel.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSettings>
#include <climits>

#include "core/Env.h"
#include "core/Settings.h"
#include "core/TextCodec.h"
#include "python/PythonEnv.h"
#include <QPixmap>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#endif

#include "ui/MainWindowPanels.h"

// The window layout: cards, splitters, the title strip, side bar / panel positions and
// their animations, zen mode.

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
	addCommandBundles();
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
	m_devPanel = new DevProjectPanel(m_sideStack);
	m_sideStack->addWidget(m_devPanel);
	m_devPanel->setFolderSource([this] { return m_root; });
	connect(m_devPanel, &DevProjectPanel::openRequested, this, [this](const QString &path) { openFile(path); });
	connect(m_devPanel, &DevProjectPanel::newRequested, this, [this](DevProjectPanel::NewKind kind) { newDevFile(kind); });
	connect(m_devPanel, &DevProjectPanel::runRequested, this, &MainWindow::runDevTab);
	connect(m_devPanel, &DevProjectPanel::openFolderRequested, this, &MainWindow::openFolderDialog);
	m_hackPanel = new HackPanel(m_sideStack);
	m_sideStack->addWidget(m_hackPanel);
	m_hackPanel->setFolderSource([this] { return m_root; });
	connect(m_hackPanel, &HackPanel::openRequested, this, [this](const QString &path) { openReverse(path); });
	connect(m_hackPanel, &HackPanel::runCommand, this, &MainWindow::runCommandById);
	connect(m_hackPanel, &HackPanel::openFolderRequested, this, &MainWindow::openFolderDialog);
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
	m_commandConsole = new CommandConsole(m_bottomTabs);
	m_bottomTabs->addTab(m_commandConsole, RYTE_THEME.icon(QStringLiteral("terminal")), tr("Commands"));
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
	connect(m_explorer, &ExplorerPanel::convertMediaRequested, this, [this](const QStringList &paths) { openMediaConverter(paths); });
	connect(m_explorer, &ExplorerPanel::apktoolRequested, this, &MainWindow::runApktool);
	connect(m_explorer, &ExplorerPanel::vectorEditRequested, this, &MainWindow::openVectorEditor);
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
	m_toolsButton = stripButton(tr("Development Tools"), m_backdrop);
	layout->addWidget(m_toolsButton);
	addDevKitButtons(layout);
	layout->addSpacing(4);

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
	m_launcherButton = stripButton(tr("RYTE Launcher: settings, themes, commands, open editors, the web (Ctrl+Alt+Shift+T)"), m_backdrop);
	layout->addWidget(m_launcherButton);
	layout->addSpacing(8);
	// Studio switch: a segmented row, the active Studio highlighted.
	const QList<QPair<QString, QString>> studios { { QStringLiteral("code"), tr("Code") }, { QStringLiteral("dev"), tr("Dev") },
		{ QStringLiteral("designer"), tr("Designer") }, { QStringLiteral("hack"), tr("Hackable") } };
	for (const auto &s : studios) {
		auto *b = new QToolButton(m_backdrop);
		b->setText(s.second);
		b->setCheckable(true);
		b->setAutoRaise(true);
		b->setToolTip(tr("%1 Studio · click again for its start page").arg(s.second));
		b->setFixedHeight(26);
		const QString id = s.first;
		connect(b, &QToolButton::clicked, this, [this, id] { switchStudio(id); });
		m_studioButtons.insert(id, b);
		layout->addWidget(b);
	}
	m_studioButtons.value(QStringLiteral("code"))->setChecked(true);
	layout->addSpacing(6);
	m_recoveryButton = new QToolButton(m_backdrop);
	m_recoveryButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_recoveryButton->setIconSize(QSize(14, 14));
	m_recoveryButton->setText(QApplication::translate("RecoveryCenter", "Recovery Center"));
	m_recoveryButton->setToolTip(tr("Workspace: Recovery Center"));
	m_recoveryButton->setAutoRaise(true);
	m_recoveryButton->setFixedHeight(26);
	layout->addWidget(m_recoveryButton);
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
	connect(m_launcherButton, &QToolButton::clicked, this, &MainWindow::openLauncher);
	connect(m_toolsButton, &QToolButton::clicked, this, &MainWindow::showDevelopmentTools);
	connect(m_recoveryButton, &QToolButton::clicked, this, &MainWindow::openRecoveryCenter);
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
	m_launcherButton->setIcon(RYTE_THEME.icon(QStringLiteral("zap"), off));
	m_toolsButton->setIcon(RYTE_THEME.icon(QStringLiteral("devtools"), off));
	updateDevKitIcons();
	m_recoveryButton->setIcon(RYTE_THEME.icon(QStringLiteral("restart"), off));
	m_primaryButton->setIcon(RYTE_THEME.icon(m_sidebarVisible ? primary + QStringLiteral("-on") : primary, m_sidebarVisible ? on : off));
	m_panelButton->setIcon(RYTE_THEME.icon(m_panelVisible ? panel + QStringLiteral("-on") : panel, m_panelVisible ? on : off));
	m_secondaryButton->setIcon(RYTE_THEME.icon(m_secondaryVisible ? secondary + QStringLiteral("-on") : secondary, m_secondaryVisible ? on : off));

	m_commandCenter->setIcon(RYTE_THEME.icon(QStringLiteral("search"), t.color("textMuted")));
	m_commandCenter->setText(!m_singleFile.isEmpty() ? tr("Undefined Project · %1").arg(QFileInfo(m_singleFile).fileName())
			: m_root.isEmpty()            ? QStringLiteral("RYTE")
			: !m_projectName.isEmpty()    ? m_projectName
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

void MainWindow::animateCard(QFrame *card, bool visible, bool horizontal, int *size, int minimum, bool animate)
{
	const bool sideCard = card == m_sideCard || card == m_secondaryCard;
	const int ms = animate ? Anim::ms(sideCard ? "animation.sideBar" : "animation.panel", 230) : 0;
	auto *splitter = qobject_cast<QSplitter *>(card->parentWidget());
	const int index = splitter ? splitter->indexOf(card) : -1;
	// The editor area (or what holds it) takes the space the card gives up, frame by frame.
	int follower = -1;
	for (int i = 0; splitter && i < splitter->count(); ++i) {
		QWidget *w = splitter->widget(i);
		if (w == m_editorSplit || w->isAncestorOf(m_editorSplit)) {
			follower = i;
		}
	}
	const auto setMinimum = [card, horizontal](int value) { horizontal ? card->setMinimumWidth(value) : card->setMinimumHeight(value); };
	if (index < 0 || follower < 0) {
		card->setVisible(visible); // not in a splitter with the editors: no motion to share
		return;
	}
	// While the card moves, what is inside it keeps its full size and is only uncovered or covered:
	// laying out a file tree at every in-between width is what made opening stutter.
	QLayout *inside = card->layout();
	const auto release = [inside] {
		if (inside) {
			inside->setEnabled(true);
			inside->activate();
		}
	};
	if (visible) {
		const int target = qMax(minimum, *size);
		setMinimum(0);
		if (inside && ms > 0) {
			card->resize(horizontal ? QSize(target, splitter->height()) : QSize(splitter->width(), target));
			inside->setEnabled(true);
			inside->setGeometry(card->rect());
			inside->setEnabled(false);
			// Draw it once off screen first: the first paint (styles, icons, glyphs) is the slow one,
			// and paid here it no longer lands in the first frames of the motion.
			QPixmap warm(card->size());
			card->render(&warm);
		}
		// Shown at zero: otherwise the splitter lays it out at full size for a moment and the editor
		// jumps to its final width and back before the motion starts.
		horizontal ? card->setMaximumWidth(0) : card->setMaximumHeight(0);
		QList<int> sizes = splitter->sizes();
		sizes[index] = 0;
		card->show();
		splitter->setSizes(sizes);
		Anim::animateSplitter(splitter, index, follower, 0, target, ms, [setMinimum, minimum, release] {
			setMinimum(minimum);
			release();
		});
	} else {
		const int current = splitter->sizes().value(index);
		*size = qMax(minimum, current);
		setMinimum(0);
		if (inside && ms > 0) {
			inside->setEnabled(false);
		}
		Anim::animateSplitter(splitter, index, follower, current, 0, ms, [card, setMinimum, minimum, release] {
			card->hide();
			setMinimum(minimum);
			release();
		});
	}
}

void MainWindow::showSidePanel(int index)
{
	m_activityBar->setCurrent(index);
	if (m_sideStack->currentIndex() != index) {
		m_sideStack->setCurrentIndex(index);
		// Fading while the side bar slides open draws the panel into an off-screen image at every
		// width, which stutters; the slide is motion enough.
		if (m_sidebarVisible) {
			Anim::fadeIn(m_sideStack->currentWidget(), 180);
		}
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
	m_toolsButton->setVisible(!m_zen);
	for (const auto &b : std::as_const(m_devKitButtons)) {
		b.first->setVisible(!m_zen);
	}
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
