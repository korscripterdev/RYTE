#pragma once

#include "core/ProblemMatchers.h"

#include "lsp/LspClient.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

class ActivityBar;
class DebugConsole;
class DebugPanel;
class DebugToolbar;
class Backdrop;
class CodeEditorTab;
class ImageViewer;
class CommandPalette;
class EditorTab;
class ExplorerPanel;
class GitPanel;
class OutlinePanel;
class ProblemsPanel;
class ProjectPanel;
class QFrame;
class QHBoxLayout;
class QLabel;
class QMenu;
class QMenuBar;
class QPlainTextEdit;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QToolButton;
class ReferencesPanel;
class HierarchyPanel;
class SearchPanel;
class TerminalPanel;
class WelcomePage;
class OpenEditorsView;
class TimelineView;
class ExtensionsPanel;
class ExtensionTreeView;
class TerminalWidget;
class QComboBox;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget *parent = nullptr);

	void openFolder(const QString &path);
	// Multi-root workspaces (.code-workspace).
	void openWorkspaceFile(const QString &path);
	void addFolderToWorkspace(const QString &folder = QString());
	void removeFolderFromWorkspace(const QString &folder = QString());
	void saveWorkspaceAs();
	// Files and folders handed over by the system or a second launch.
	void openPaths(const QStringList &paths);
	EditorTab *openFile(const QString &path, int line = -1, int column = 0);
	void restoreSession();
	void ensureWelcome(); // shows the welcome page when no editor is open

protected:
	void closeEvent(QCloseEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void changeEvent(QEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	enum class Side { Left, Right };
	enum class PanelPosition { Bottom, Left, Right };

	// Construction
	void buildLayout();
	void buildTitleStrip(QHBoxLayout *layout);
	void buildMenus();
	// Tools menu (MainWindowTools.cpp).
	void buildToolsMenu(QMenuBar *bar);
	QString askText(const QString &label, const QString &initial);
	bool isPinned(EditorTab *tab) const;
	void togglePinned(EditorTab *tab);
	void recordNavigation(const QString &path, int line);
	void navigate(int direction);
	void runGit(const QStringList &args, const QString &doneMessage);
	void pasteFromHistory();
	void insertSymbol();
	void showBookmarks();

	// Extensions (MainWindowExtensions.cpp).
	using ExtensionReply = std::function<void(const QJsonValue &result, const QString &error)>;
	void setupExtensions();
	void rebuildExtensionContributions();
	bool handleExtensionRequest(const QString &method, const QJsonObject &params, const ExtensionReply &reply);
	void executeAnyCommand(const QString &command, const QJsonArray &args, const ExtensionReply &reply);
	QJsonObject extensionEditorState(CodeEditorTab *tab) const;
	CodeEditorTab *codeTabForPath(const QString &path) const;
	QString extensionPathOf(CodeEditorTab *tab) const;
	QVariant extensionContextKey(const QString &key) const;
	// run: how a chosen command runs (default: with args).
	void populateExtensionMenu(QMenu *menu, const QString &menuId, const QJsonArray &args, const std::function<void(const QString &)> &run = {});
	void runExtensionAction(const QString &action);
	void showExtensionsPanel();
	void newExtension();
	void packageExtension(const QString &folder = QString());
	void appendExtensionOutput(const QString &channel, const QString &text, bool newline, bool clear, bool show);
	void wireExtensionEditorEvents(CodeEditorTab *tab);
	void layoutExtensionStatusItems();
	void openExtensionDetails(const QString &id);
	ExtensionsPanel *m_extensionsPanel = nullptr;
	int m_extensionsPanelIndex = -1;
	QList<QAction *> m_extensionActions;
	struct ExtensionStatusItem {
		QPointer<QToolButton> button;
		bool left = true;
		int priority = 0;
	};
	QHash<QString, ExtensionStatusItem> m_extensionStatusItems;
	QHash<QString, QPointer<ExtensionTreeView>> m_extensionTrees;
	QList<QPointer<QWidget>> m_extensionSections; // explorer sections and panel tabs from extensions
	struct ExtensionContainer {
		int index = -1; // activity bar and side stack index
		QPointer<QWidget> page;
	};
	QHash<QString, ExtensionContainer> m_extensionContainers;
	QHash<QString, QPointer<TerminalWidget>> m_extensionTerminals;
	QHash<QString, QPointer<EditorTab>> m_extensionWebviews;
	QHash<QString, QPointer<QLabel>> m_extensionProgress;
	QHash<QString, QVariant> m_extensionContext;      // setContext keys from extensions
	QHash<QString, QVariant> m_menuContext;           // view / viewItem / resource keys while a menu is built
	QComboBox *m_outputChannel = nullptr;
	QStackedWidget *m_outputStack = nullptr;
	QHash<QString, QPlainTextEdit *> m_outputChannels;
	QLabel *m_extensionMessage = nullptr;
	QTimer m_extensionMessageTimer;
	QList<QPair<QString, int>> m_navBack;
	QList<QPair<QString, int>> m_navForward;
	QString m_navPath;
	int m_navLine = -1;
	bool m_navigating = false;
	QStringList m_clipboardHistory;
	QStringList m_recentCommands;
	bool m_editorMaximized = false;
	bool m_restoreSidebar = true;
	bool m_restorePanel = true;
	bool m_restoreSecondary = false;
	void buildStatusBar();
	QAction *addCommand(QMenu *menu, const char *id, const QKeySequence &shortcut, std::function<void()> fn, const QString &icon = QString());
	QAction *addEditorCommand(QMenu *menu, const char *id, const char *editorKeys, std::function<void()> fn, const QString &icon = QString());
	void applyWindowChrome();

	// Layout
	void applyLayout();
	void updateLayoutButtons();
	void showLayoutMenu();
	void setSidebarSide(Side side);
	void setPanelPosition(PanelPosition position);
	void saveLayoutState();

	// Editor groups and tabs
	QTabWidget *createGroup();
	QTabWidget *activeGroup() const { return m_activeGroup; }
	void setActiveGroup(QTabWidget *group);
	QList<EditorTab *> allTabs() const;
	QTabWidget *groupOf(EditorTab *tab) const;
	void addTab(EditorTab *tab, bool focus = true, QTabWidget *group = nullptr);
	EditorTab *currentTab() const;
	CodeEditorTab *currentCodeTab() const;
	bool closeTab(QTabWidget *group, int index);
	bool closeTab(EditorTab *tab);
	void closeOtherTabs();
	bool saveTab(EditorTab *tab, bool forceDialog = false);
	void saveAll();
	void updateTabTitle(EditorTab *tab);
	void onCurrentTabChanged();
	void wireCodeTab(CodeEditorTab *tab);
	void splitEditor();
	void showWelcome();
	void openThemeStudio();
	void openSettings();
	void openKeybindings();
	void openMarkdownPreview();
	void openPreviewFor(const QString &path);
	// Diff editor: right side live when the file is open in an editor.
	void openDiff(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, const QString &rightLabel,
		const QString &rightText, bool liveRight);
	void compareFiles(const QString &left, const QString &right);
	void openGitChanges(const QString &path, bool staged);
	void compareActiveFile(int with); // 0 saved, 1 clipboard, 2 another file
	void openBrowser(const QUrl &url = QUrl(), bool focusAddress = false);
	void openHtmlPreview(CodeEditorTab *source, const QString &path);
	void newUntitled();
	void applyWorkspaceEdit(const LspWorkspaceEdit &edit);

	// Panels
	void showSidePanel(int index);
	void setSidebarVisible(bool visible, bool animate = true);
	void setSecondaryVisible(bool visible, bool animate = true);
	void setPanelVisible(bool visible, bool animate = true);
	void showBottomTab(int index);
	void toggleZenMode();
	void animateCard(QFrame *card, bool visible, bool horizontal, int *size, int minimum, bool animate);

	// Commands
	void openFolderDialog();
	void openFileDialog();
	void quickOpen();
	void newSearchEditor(bool fromSearchView);
	void showHierarchy(const QString &kind, const QString &direction);
	void workspaceSymbols();
	void configureUserSnippets();
	void applyWorkspace();
	void commandPalette();
	void goToSymbol();
	void themePicker();
	void languagePicker();
	void pythonInterpreterPicker();
	void indentationPicker();
	void lineEndingPicker();
	void encodingPicker();
	void startPythonRepl(const QString &thenSend = QString());
	void runSelectionInPythonRepl();
	void createPythonEnvironment();
	void goToLine();
	void cloneRepository();
	void runProject(int action);
	void runCurrentFile();
	// tasks.json
	void taskPicker();
	bool runTask(const QString &label);
	bool runDefaultTask(const QString &group);
	void configureTasks();
	void startDebugging();
	void wireDebugger();
	void runInTerminal(const QString &command, const QString &cwd);
	void appendOutput(const QString &text);
	void notify(const QString &message, int kind = 0);
	void addRecentFolder(const QString &path);
	void rebuildRecentMenu();
	void addRecentFile(const QString &path);
	void openRecentPicker();
	void closeAllTabs(bool savedOnly);
	void reopenClosedEditor();
	void updateStatus();
	void showAbout();
	void openHelp(const QString &section = QString());
	void openAsText(EditorTab *placeholder, const QString &path);
	void openAsImage(EditorTab *placeholder, const QString &path);
	void replaceTab(EditorTab *oldTab, EditorTab *newTab);
	ImageViewer *createImageViewer(const QString &path, QWidget *parent);

	QString m_root;
	Backdrop *m_backdrop = nullptr;
	QHBoxLayout *m_row = nullptr;
	ActivityBar *m_activityBar = nullptr;
	QSplitter *m_hSplit = nullptr;
	QSplitter *m_vSplit = nullptr;
	QFrame *m_sideCard = nullptr;
	QStackedWidget *m_sideStack = nullptr;
	QFrame *m_secondaryCard = nullptr;
	QFrame *m_editorCard = nullptr;
	QSplitter *m_editorSplit = nullptr;
	QList<QTabWidget *> m_groups;
	QHash<QString, QString> m_sessionSvgModes; // path -> "image"/"code" while restoring the session
	QTabWidget *m_activeGroup = nullptr;
	QFrame *m_bottomCard = nullptr;
	QTabWidget *m_bottomTabs = nullptr;
	QFrame *m_statusBar = nullptr;
	QWidget *m_titleStrip = nullptr;

	ExplorerPanel *m_explorer = nullptr;
	OpenEditorsView *m_openEditors = nullptr;
	QWidget *m_openEditorsHeader = nullptr;
	TimelineView *m_timeline = nullptr;
	QWidget *m_timelineHeader = nullptr;
	QTimer m_openEditorsTimer;
	void refreshOpenEditors();
	void applyExplorerSections();
	SearchPanel *m_search = nullptr;
	GitPanel *m_git = nullptr;
	ProjectPanel *m_project = nullptr;
	OutlinePanel *m_outline = nullptr;
	DebugPanel *m_debugPanel = nullptr;
	DebugConsole *m_debugConsole = nullptr;
	DebugToolbar *m_debugToolbar = nullptr;
	QLabel *m_debugStatus = nullptr;
	TerminalPanel *m_terminal = nullptr;
	QPlainTextEdit *m_output = nullptr;
	ProblemsPanel *m_problems = nullptr;
	ReferencesPanel *m_references = nullptr;
	HierarchyPanel *m_hierarchy = nullptr;
	CommandPalette *m_palette = nullptr;
	QPointer<WelcomePage> m_welcome;

	QToolButton *m_commandCenter = nullptr;
	QToolButton *m_layoutButton = nullptr;
	QToolButton *m_primaryButton = nullptr;
	QToolButton *m_panelButton = nullptr;
	QToolButton *m_secondaryButton = nullptr;

	QToolButton *m_branchStatus = nullptr;
	QToolButton *m_problemStatus = nullptr;
	QLabel *m_cursorStatus = nullptr;
	QToolButton *m_indentStatus = nullptr;
	QToolButton *m_eolStatus = nullptr;
	QToolButton *m_languageStatus = nullptr;
	QLabel *m_lspStatus = nullptr;
	QToolButton *m_themeStatus = nullptr;
	QToolButton *m_encodingStatus = nullptr;
	QToolButton *m_pythonStatus = nullptr;
	QString m_replCommand;
	QString m_pendingVenv;
	// Problem matchers waiting for a command's output (by command line).
	struct PendingMatch
	{
		QList<ProblemMatchers::Matcher> matchers;
		QString cwd;
		QString owner; // Diagnostics owner
		QString label;
	};
	QHash<QString, PendingMatch> m_pendingMatchers;
	void publishProblems(const QString &command, int exitCode, const QString &output);
	int m_lastErrorCount = 0;
	void applyWorkbenchSettings(const QString &key);
	void updateWindowTitle();
	void applyGroupSettings(QTabWidget *group);
	QMenu *m_recentMenu = nullptr;
	QStringList m_closedEditors;

	QList<QAction *> m_commands;
	Side m_sidebarSide = Side::Left;
	PanelPosition m_panelPosition = PanelPosition::Bottom;
	int m_sidebarWidth = 280;
	int m_secondaryWidth = 260;
	int m_panelSize = 260;
	bool m_sidebarVisible = true;
	bool m_secondaryVisible = false;
	bool m_panelVisible = true;
	bool m_activityVisible = true;
	bool m_statusVisible = true;
	bool m_zen = false;
	bool m_runAfterBuild = false;
	int m_untitledCounter = 0;
	QTimer m_autoSaveTimer;
};
