#include "ui/MainWindow.h"

#include "editor/CompletionBridge.h"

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
#include "editor/CodeScreenshot.h"
#include "theme/LanguagePackEditor.h"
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
#include "ui/CommandConsole.h"
#include "ui/CommandSystem.h"
#include "ui/PackageDialog.h"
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
#include "media/player/MediaViewer.h"
#endif
#include "ui/Toast.h"
#include "ui/WelcomePage.h"

#include <QFile>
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

// The menu bar: every command with its id, shortcut and icon.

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
	file->setProperty("commandCategory", "FILE"); // COMMAND.FILE.… (ui/CommandSystem)
	addCommand(file, QT_TR_NOOP("New File"), QKeySequence::New, [this] { newUntitled(); }, QStringLiteral("file"));
	QMenu *scratch = file->addMenu(tr("Scratch Tabs"));
	addCommand(scratch, QT_TR_NOOP("New Scratch Tab…"), QKeySequence(), [this] { newScratchTab(); }, QStringLiteral("file-code"));
	addCommand(scratch, QT_TR_NOOP("Open Scratch Tab…"), QKeySequence(), [this] { scratchPicker(); }, QStringLiteral("file-code"));
	addCommand(scratch, QT_TR_NOOP("Delete Scratch Tab"), QKeySequence(), [this] { deleteScratch(currentCodeTab()); }, QStringLiteral("trash"));
	addCommand(file, QT_TR_NOOP("Open File…"), QKeySequence::Open, [this] { openFileDialog(); }, QStringLiteral("file-code"));
	addCommand(file, QT_TR_NOOP("Open Folder…"), QKeySequence(tr("Ctrl+K, Ctrl+O")), [this] { openFolderDialog(); }, QStringLiteral("folder-open"));
	QMenu *workspace = file->addMenu(tr("Workspace"));
	addCommand(workspace, QT_TR_NOOP("Open Workspace from File…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Workspace from File"), m_root, tr("Workspaces (*.code-workspace)"));
		if (!path.isEmpty()) {
			openWorkspaceFile(path);
		}
	}, QStringLiteral("folder-open"));
	addCommand(workspace, QT_TR_NOOP("Add Folder to Workspace…"), QKeySequence(), [this] { addFolderToWorkspace(); }, QStringLiteral("folder"));
	addCommand(workspace, QT_TR_NOOP("Remove Folder from Workspace…"), QKeySequence(), [this] { removeFolderFromWorkspace(); });
	addCommand(workspace, QT_TR_NOOP("Save Workspace As…"), QKeySequence(), [this] { saveWorkspaceAs(); });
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
	QMenu *activeFile = file->addMenu(tr("Active File"));
	addCommand(activeFile, QT_TR_NOOP("Copy Path of Active File"), QKeySequence(tr("Shift+Alt+C")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			FileActions::copyPath(currentTab()->filePath());
		}
	}, QStringLiteral("copy"));
	addCommand(activeFile, QT_TR_NOOP("Copy Relative Path of Active File"), QKeySequence(tr("Ctrl+K, Ctrl+Shift+C")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			const QString path = currentTab()->filePath();
			QApplication::clipboard()->setText(m_root.isEmpty() ? QDir::toNativeSeparators(path) : QDir(m_root).relativeFilePath(path));
		}
	}, QStringLiteral("copy"));
	addCommand(activeFile, QT_TR_NOOP("Reveal Active File in File Explorer"), QKeySequence(tr("Shift+Alt+R")), [this] {
		if (currentTab() && !currentTab()->filePath().isEmpty()) {
			FileActions::reveal(currentTab()->filePath());
		}
	}, QStringLiteral("folder-open"));
	addCommand(activeFile, QT_TR_NOOP("Reveal Active File in Explorer View"), QKeySequence(), [this] {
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
	addCommand(activeFile, QT_TR_NOOP("Undo History…"), QKeySequence(), [this] { undoHistoryPicker(); }, QStringLiteral("undo"));
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("Close Editor"), QKeySequence(tr("Ctrl+W")), [this] { closeTab(currentTab()); }, QStringLiteral("close"));
	addCommand(file, QT_TR_NOOP("Close Other Editors"), QKeySequence(), [this] { closeOtherTabs(); });
	addCommand(file, QT_TR_NOOP("Close All Editors"), QKeySequence(tr("Ctrl+K, Ctrl+W")), [this] { closeAllTabs(false); });
	addCommand(file, QT_TR_NOOP("Close Saved Editors"), QKeySequence(tr("Ctrl+K, U")), [this] { closeAllTabs(true); });
	addCommand(file, QT_TR_NOOP("Reopen Closed Editor"), QKeySequence(tr("Ctrl+Shift+T")), [this] { reopenClosedEditor(); }, QStringLiteral("undo"));
	addCommand(file, QT_TR_NOOP("Close Folder"), QKeySequence(), [this] { openFolder(QString()); });
	file->addSeparator();
	addCommand(file, QT_TR_NOOP("Settings"), QKeySequence(tr("Ctrl+,")), [this] { openSettings(); }, QStringLiteral("settings"));
	QMenu *preferences = file->addMenu(tr("Preferences"));
	addCommand(preferences, QT_TR_NOOP("Configure User Snippets"), QKeySequence(), [this] { configureUserSnippets(); }, QStringLiteral("file-code"));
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
		addCommand(preferences, QT_TR_NOOP("File Associations…"), QKeySequence(), [this] {
			FileAssociationsDialog dialog(this);
			dialog.exec();
		}, QStringLiteral("file"));
	}
	addCommand(preferences, QT_TR_NOOP("Open Settings (JSON)"), QKeySequence(), [this] {
		openSettings();
		if (auto *page = qobject_cast<SettingsPage *>(currentTab())) {
			emit page->openFileRequested(Settings::filePath());
		}
	}, QStringLiteral("settings"));
	addCommand(preferences, QT_TR_NOOP("Open Workspace Settings (JSON)"), QKeySequence(), [this] {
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
	addCommand(preferences, QT_TR_NOOP("Open Keyboard Shortcuts"), QKeySequence(tr("Ctrl+K, Ctrl+S")), [this] { openKeybindings(); }, QStringLiteral("settings"));
	addCommand(preferences, QT_TR_NOOP("Open Keyboard Shortcuts (JSON)"), QKeySequence(), [this] { openFile(Keybindings::filePath()); }, QStringLiteral("settings"));
	addCommand(preferences, QT_TR_NOOP("Theme Studio"), QKeySequence(tr("Ctrl+K, Ctrl+T")), [this] { openThemeStudio(); }, QStringLiteral("palette"));
	addCommand(preferences, QT_TR_NOOP("Preferences: Edit Language Pack…"), QKeySequence(), [this] {
		LanguagePackEditor dialog(this);
		dialog.exec();
	}, QStringLiteral("globe"));
	file->addSeparator();
	QAction *quit = addCommand(file, QT_TR_NOOP("Exit"), QKeySequence::Quit, [this] { close(); });
	quit->setMenuRole(QAction::QuitRole);

	QMenu *edit = bar->addMenu(tr("&Edit"));
	edit->setProperty("commandCategory", "EDIT");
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
	addCommand(edit, QT_TR_NOOP("Mosaic Selection"), QKeySequence(), withEditor([](CodeEditor *e) { e->toggleMosaic(); }), QStringLiteral("eye-off"));
	addCommand(edit, QT_TR_NOOP("Remove All Mosaics"), QKeySequence(), withEditor([](CodeEditor *e) { e->clearMosaics(); }));
	addCommand(edit, QT_TR_NOOP("Code Screenshot…"), QKeySequence(), withEditor([this](CodeEditor *e) {
		CodeScreenshot::Dialog dialog(e, this);
		dialog.exec();
	}), QStringLiteral("camera"));
	edit->addSeparator();
	addEditorCommand(edit, QT_TR_NOOP("Toggle Line Comment"), "Ctrl+/", withEditor([](CodeEditor *e) { e->toggleLineComment(); }));
	addEditorCommand(edit, QT_TR_NOOP("Toggle Block Comment"), "Shift+Alt+A", withEditor([](CodeEditor *e) { e->toggleBlockComment(); }));
	addCommand(edit, QT_TR_NOOP("Format Document"), QKeySequence(tr("Shift+Alt+F")), withEditor([](CodeEditor *e) { e->formatDocument(); }));
	addCommand(edit, QT_TR_NOOP("Format Selection"), QKeySequence(tr("Ctrl+K, Ctrl+F")), withEditor([](CodeEditor *e) { e->formatSelection(); }));
	addCommand(edit, QT_TR_NOOP("Organize Imports"), QKeySequence(tr("Shift+Alt+O")), withEditor([](CodeEditor *e) { e->organizeImports(); }));
	addCommand(edit, QT_TR_NOOP("Emmet: Expand Abbreviation"), QKeySequence(), withEditor([](CodeEditor *e) { e->expandEmmet(); }));
	addEditorCommand(edit, QT_TR_NOOP("Trigger Suggest"), "Ctrl+Space", withEditor([](CodeEditor *e) { e->triggerCompletion(true); }));
	addCommand(edit, QT_TR_NOOP("Completion: Show Engine Status"), QKeySequence(), [this] { notify(CompletionBridge::statusText(), Toast::Info); });
	addCommand(edit, QT_TR_NOOP("Completion: Clear Learned Suggestions"), QKeySequence(), [this] {
		CompletionBridge::clearLearning();
		notify(tr("The completion engine forgot what it learned from your choices."), Toast::Info);
	});
	addCommand(edit, QT_TR_NOOP("Completion: Rebuild Project Index"), QKeySequence(), [this] {
		const QString root = CompletionBridge::service().projectRoot();
		const QString cache = CompletionBridge::service().index().options().cacheFile;
		CompletionBridge::setProjectRoot(QString());
		if (!cache.isEmpty()) {
			QFile::remove(cache);
		}
		CompletionBridge::setProjectRoot(root);
		notify(tr("Rebuilding the completion index of the folder."), Toast::Info);
	});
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
	selection->setProperty("commandCategory", "SELECTION");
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
	view->setProperty("commandCategory", "VIEW");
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
	addCommand(view, QT_TR_NOOP("Preferences: File Icon Theme…"), QKeySequence(), [this] { fileIconThemePicker(); }, QStringLiteral("file"));

	QMenu *go = bar->addMenu(tr("&Go"));
	go->setProperty("commandCategory", "GO");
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
	run->setProperty("commandCategory", "RUN");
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
	addCommand(run, QT_TR_NOOP("Debug: Select and Start Debugging…"), QKeySequence(), [this] { debugConfigurationPicker(); }, QStringLiteral("bug"));
	addCommand(run, QT_TR_NOOP("Debug: Open launch.json"), QKeySequence(), [this] { openLaunchJson(); }, QStringLiteral("settings"));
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
	addCommand(run, QT_TR_NOOP("Package Program as App or Installer…"), QKeySequence(), [this] {
		const QString current = currentTab() ? currentTab()->filePath() : QString();
		PackageDialog::open(this, QFileInfo(current).isExecutable() ? current : QString());
	}, QStringLiteral("package"));
	addCommand(run, QT_TR_NOOP("Java: Gradle or Maven Tasks…"), QKeySequence(), [this] { gradleOrMavenTasks(); }, QStringLiteral("build"));
	addCommand(run, QT_TR_NOOP("Java: Show Dependency Tree"), QKeySequence(), [this] {
		const bool maven = QFileInfo::exists(QDir(m_root).filePath(QStringLiteral("pom.xml")));
		if (m_root.isEmpty()) {
			return;
		}
		runInTerminal(maven ? QStringLiteral("mvn dependency:tree") : ProjectTools::gradleCommand(m_root) + QStringLiteral(" dependencies --console=plain"), m_root);
	}, QStringLiteral("list-tree"));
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
	terminal->setProperty("commandCategory", "TERMINAL");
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
	gitMenu->setProperty("commandCategory", "GIT");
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
	help->setProperty("commandCategory", "HELP");
	addCommand(help, QT_TR_NOOP("RYTE Help"), QKeySequence(tr("F1")), [this] { openHelp(); }, QStringLiteral("help"));
	addCommand(help, QT_TR_NOOP("Keyboard Shortcuts"), QKeySequence(), [this] { openHelp(tr("Commands and Keyboard Shortcuts")); });
	addCommand(help, QT_TR_NOOP("Settings Reference"), QKeySequence(), [this] { openHelp(tr("All Settings")); });
	help->addSeparator();
	addCommand(help, QT_TR_NOOP("Help: What's New"), QKeySequence(), [this] { openWhatsNew(); }, QStringLiteral("info"));
	buildStartCommands(file, view, help);
	buildStudioCommands(view);
	addCommand(help, QT_TR_NOOP("Help: VS Code Shortcut Differences"), QKeySequence(), [this] { showVsCodeKeyDifferences(); }, QStringLiteral("keyboard"));
	addCommand(help, QT_TR_NOOP("Help: Report a Problem…"), QKeySequence(), [this] { reportProblem(); }, QStringLiteral("bug"));
	addCommand(help, QT_TR_NOOP("Install Language Servers for This Folder…"), QKeySequence(), [this] { installLanguageServersForFolder(); }, QStringLiteral("download"));
	addCommand(help, QT_TR_NOOP("Shell Command: Install 'ryte' Command in PATH"), QKeySequence(), [this] {
		// The terminal edition ships inside the app (macOS) or in bin/ next to it.
		const QDir dir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
		const QString cli = dir.filePath(QStringLiteral("../Helpers/ryte"));
#elif defined(Q_OS_WIN)
		const QString cli = dir.filePath(QStringLiteral("bin/ryte.exe"));
#else
		const QString cli = dir.filePath(QStringLiteral("bin/ryte"));
#endif
		if (!QFileInfo::exists(cli)) {
			notify(tr("The terminal edition is not part of this build."), Toast::Warning);
			return;
		}
		QProcess p;
		p.start(cli, { QStringLiteral("--install-path") });
		const bool ok = p.waitForFinished(20000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
		if (ok) {
			notify(tr("Open a new terminal and type ryte."), Toast::Success);
		} else {
			notify(QString::fromLocal8Bit(p.readAllStandardError()).trimmed(), Toast::Error);
		}
	}, QStringLiteral("terminal"));
	help->addSeparator();
	addCommand(help, QT_TR_NOOP("Welcome"), QKeySequence(), [this] { showWelcome(); }, QStringLiteral("logo"));
	addCommand(help, QT_TR_NOOP("Show All Commands"), QKeySequence(), [this] { commandPalette(); });
	addCommand(help, QT_TR_NOOP("Check for Updates…"), QKeySequence(), [this] { checkForUpdates(false); }, QStringLiteral("download"));
	QAction *about = addCommand(help, QT_TR_NOOP("About RYTE"), QKeySequence(), [this] { showAbout(); }, QStringLiteral("info"));
	about->setMenuRole(QAction::AboutRole);

	// Everything above by name, and the screen by number: COMMAND.… in the Command Console.
	m_commandSystem = new CommandSystem(this, m_commandConsole);
	addCommand(view, QT_TR_NOOP("Command Console"), QKeySequence(tr("Ctrl+Alt+;")), [this] { m_commandSystem->openConsole(false); }, QStringLiteral("terminal"));
	addCommand(view, QT_TR_NOOP("Inspect GUI Elements"), QKeySequence(tr("Ctrl+Shift+Alt+;")), [this] {
		m_commandSystem->execute(m_commandSystem->inspecting() ? QStringLiteral("COMMAND.GUI.INSPECT.OFF") : QStringLiteral("COMMAND.GUI.INSPECT"));
	}, QStringLiteral("list"));
	addCommand(help, QT_TR_NOOP("Command Help"), QKeySequence(), [this] { m_commandSystem->openHelpBrowser(); }, QStringLiteral("help"));
}
