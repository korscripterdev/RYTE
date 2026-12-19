#pragma once

#include "core/ProblemMatchers.h"
#include "git/GitHub.h"
#include "git/GitService.h"

#include "lsp/LspClient.h"
#include "ui/Toast.h"

#include <QHash>
#include <QMap>
#include <QSet>
#include <QLockFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QVariant>

#include <memory>

namespace Remote { struct Host; }
namespace DevContainer { struct Config; }
class ActivityBar;
class DebugConsole;
class DropOverlay;
class DebugPanel;
class DebugToolbar;
class Backdrop;
class CodeEditorTab;
class ImageViewer;
class CommandPalette;
class CommandConsole;
class CommandSystem;
struct PaletteItem;
class SettingsPage;
class AiChatPanel;
class EditorTab;
class ExplorerPanel;
class DependencyReport;
class QFileSystemWatcher;
namespace Dependencies {
class Checker;
}
namespace Updates {
class Checker;
}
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
class QProgressBar;

class MainWindow : public QMainWindow
{
	friend class CommandSystem; // runs the window's commands and panels by name
	Q_OBJECT

public:
	explicit MainWindow(QWidget *parent = nullptr);
	~MainWindow() override;
	void openMediaConverter(const QStringList &files = {});
	void runApktool(const QString &path); // decode an .apk, or build a decoded folder
	void openVectorEditor(const QString &path);

	void openFolder(const QString &path);
	// Multi-root workspaces (.code-workspace).
	void openWorkspaceFile(const QString &path);
	void addFolderToWorkspace(const QString &folder = QString());
	void removeFolderFromWorkspace(const QString &folder = QString());
	void saveWorkspaceAs();
	// Files and folders handed over by the system or a second launch.
	void openPaths(const QStringList &paths);
	void maybeRunFirstLaunchSetup(); // the setup wizard, once, for someone new to RYTE
	EditorTab *openFile(const QString &path, int line = -1, int column = 0);
	void restoreSession(bool force = false); // force: even when Restore Session is off
	// Moves the tab dropped during a tab drag (after QDrag::exec returns; the test driver too).
	void applyPendingTabDrop();
	void ensureWelcome(); // shows the welcome page when no editor is open

	void switchStudio(const QString &studio); // code, dev or designer: its last tab, else its start page
	void showStudioBeside(const QString &studio); // that Studio in an editor group beside the current one

protected:
	void closeEvent(QCloseEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void changeEvent(QEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	// Files dragged onto an editor group open there instead of being pasted as text.
	bool eventFilter(QObject *watched, QEvent *event) override;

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
	void pinClipboardItem(bool unpin); // pinned snippets stay at the top of the history, across restarts
	void insertSymbol();
	void showBookmarks();

	// Extensions (MainWindowExtensions.cpp).
	using ExtensionReply = std::function<void(const QJsonValue &result, const QString &error)>;
	void setupExtensions();
	void setupAi();
	void openAgentWorkspace();
	void setAiApiKey(const QString &providerId);
	void runAiCli(const QString &name);
	void rebuildExtensionContributions();
	bool handleExtensionRequest(const QString &method, const QJsonObject &params, const ExtensionReply &reply);
	// ryte/studio/* (MainWindowStudioApi.cpp): false when the method is not one of them.
	bool handleStudioRequest(const QString &method, const QJsonObject &params, const ExtensionReply &reply);
	void notifyStudioChanged(EditorTab *tab);
	void runStudioExtensionTool();
	void applyExtensionStyleSheets();
	void pruneStudioExtensions();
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
	AiChatPanel *m_aiPanel = nullptr;
	int m_aiPanelIndex = -1;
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
	QHash<QString, QString> m_clipboardSources; // copied text -> "file · language"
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
	QIcon tabIcon(EditorTab *tab) const; // the file icon theme's icon for file tabs
	void splitEditor();
	void splitEditorTo(int zone); // DropZone: a new group on that side with a second view
	void showSecondView(EditorTab *tab, QTabWidget *target);
	// Unsaved changes kept across restarts (hot exit), scratch tabs, recent edit locations
	// and the changes popup of the branch button (MainWindowFeatures.cpp).
	bool hotExitEnabled() const;
	bool isHotExitTab(EditorTab *tab) const;
	void writeBackups();
	void restoreBackups();
	QTimer m_backupTimer;
	// Each window (process) keeps its own Backups/<id>.json, locked while it runs, so a
	// second window neither overwrites nor restores the first one's unsaved text.
	QString m_backupId;
	std::unique_ptr<QLockFile> m_backupLock;
	void newScratchTab();
	void scratchPicker();
	CodeEditorTab *openScratch(const QString &id);
	void saveScratches();
	void deleteScratch(CodeEditorTab *tab);
	void restoreScratches();
	QTimer m_scratchTimer;
	struct EditLocation
	{
		QString path;
		QPointer<CodeEditorTab> tab; // untitled and scratch tabs have no path
		int line = 0;
	};
	QList<EditLocation> m_editLocations;
	void recordEditLocation(CodeEditorTab *tab, int position);
	void showRecentLocations(bool backwards);
	class RecentLocationsPopup *m_recentLocations = nullptr;
	void showChangesPopup();
	// Tabs and editor groups (MainWindowTabs.cpp): preview tabs, tab menu, hover preview,
	// labels for files with the same name, editor limit, locked groups, tear-off, the
	// saved split layout and reopening a closed group.
	void openFilePreview(const QString &path);
	void keepTab(EditorTab *tab);
	void showTabMenu(QTabWidget *group, int index, const QPoint &globalPos);
	QString tabPreviewHtml(QWidget *page) const;
	QString tabLabel(EditorTab *tab) const;
	void refreshTabLabels();
	void enforceTabLimit(QTabWidget *group);
	void enlargeActiveGroup();
	QTabWidget *groupForNewEditor();
	void setGroupLocked(QTabWidget *group, bool locked, bool announce = true);
	void tearOffTabs(const QList<EditorTab *> &tabs);
	QVariantMap editorLayout(QWidget *node) const;
	bool restoreEditorLayout(const QVariantMap &layout);
	void restoreLayoutNode(const QVariantMap &node, QTabWidget *group);
	void openInGroup(const QString &path, QTabWidget *group);
	bool reopenClosedGroup();
	void goToEditorIndex(int number);
	void flipEditorLayout();
	void tabListPicker(QTabWidget *group);
	void openQuickResult(const QString &path);
	// MainWindowFiles.cpp
	void updateImportsAfterRename(const QString &from, const QString &to);
	void offerFolderOf(const QString &path);
	bool isReadOnlyFile(const EditorTab *tab) const;
	bool confirmLargeFile(const QString &path, bool *readOnly);
	QSet<QString> m_offeredFolders;
	void undoHistoryPicker();
	void copyReferencePicker();
	bool m_openTransient = false;
	quint64 m_activationCounter = 0;
	struct ClosedGroup
	{
		QStringList files;
		QPointer<QTabWidget> neighbor;
		int zone = 0;
	};
	QList<ClosedGroup> m_closedGroups;
	// Dragging tabs between groups and into splits (MainWindowDrag.cpp).
	void dragTab(EditorTab *tab);
	QList<EditorTab *> tabsToDrag(EditorTab *tab) const; // the tab, or every selected tab
	QTabWidget *splitGroup(QTabWidget *beside, int edge); // edge: DropZone
	void moveTabToGroup(EditorTab *tab, QTabWidget *target);
	void removeGroup(QTabWidget *group);
	bool handleDrag(QWidget *widget, QEvent *event);
	struct PendingTabDrop
	{
		QList<QPointer<EditorTab>> tabs;
		QPointer<QTabWidget> group;
		int zone = 0;
	};
	PendingTabDrop m_pendingTabDrop;
	void showWelcome();
	void openThemeStudio();
	void openSettings();
	void openKeybindings();
	void openMarkdownPreview();
	void openShaderPreview(); // the active GLSL / HLSL / ShaderLab file, drawn live beside it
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
	void recentlyChangedFiles();
	void configureUserSnippets();
	void applyWorkspace();
	void commandPalette();
	QList<PaletteItem> commandItems(); // every command, as the palette lists them
	// MainWindowStart.cpp: new project, launcher, single-file mode, setup wizard.
	void buildStartCommands(QMenu *file, QMenu *view, QMenu *help);
	void newProject();
	void openProjectFile(const QString &path); // a .ryproj: validated, migrated (with a backup), then its folder
	void readProjectManifest(const QString &path); // the folder's .ryproj, quietly (name in the title)
	void createProjectFileForFolder();
	void openRecoveryCenter();
	// MainWindowLog.cpp: Workspace › Log Center and the context log events carry.
	void initLogging();
	void noteLogContext(); // the studio and project, when they change
	class LogCenter *logCenter() const; // the open one, or null
	class LogCenter *openLogCenter(bool focus = true);
	void openLogSource(const QString &file, int line);
	QString m_logStudio;
	QString m_logRoot;
	void autoSnapshot(); // a .ryproj project, at most hourly
	void exportRyPack();
	void importRyPack(const QString &path = QString()); // asks for the file when empty
	void openCompilerView(int page); // 0 assembly, 1 memory layout of the active C / C++ file
	// MainWindowStudio.cpp: Code / Designer Studio.
	static QString studioOf(const EditorTab *tab); // "code", "dev" or "designer"
	static QString studioForFile(const QString &path); // the Studio a file opens in; "" = Code
	void buildStudioCommands(QMenu *view);
	void updateStudioButtons();
	EditorTab *wireUiDesigner(class UiDesigner *designer); // opens its HTML preview
	void openLauncher();
	bool shouldStartSingleFile(const QStringList &paths) const;
	void startSingleFileMode(const QString &path);
	void leaveSingleFileMode();
	// In single-file mode: true (with a message) when paths other than the file would open.
	bool singleFileBlocks(const QStringList &paths);
	void runSetupWizard();
	// MainWindowAssets.cpp: oversized or non-power-of-two images and sounds as problems, and compression.
	void checkAssets();
	void compressAsset(const QString &path);
	void goToSymbol();
	void themePicker();
	void fileIconThemePicker();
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
	void rebindLanguageServers(); // every open editor asks for its language server again
	void restartLanguageServersForTarget();
	bool runDefaultTask(const QString &group);
	void configureTasks();
	void startDebugging();
	void prepareDebugView();
	void startDebugConfiguration(const QString &name); // from launch.json, after its preLaunchTask
	void debugConfigurationPicker();
	void openLaunchJson();
	void wireDebugger();
	void runInTerminal(const QString &command, const QString &cwd);
	void appendOutput(const QString &text);
	void notify(const QString &message, int kind = 0);

	// Status bar extras and notifications (MainWindowStatus.cpp).
	void notify(const QString &message, int kind, const QList<Toast::Action> &actions);
	QString commandKeys(const QString &commandId) const; // the shortcut of a command, for tooltips
	void runCommandById(const QString &commandId);
	void buildStatusExtras(QHBoxLayout *layout);
	// Environment profiles (.env.dev / .env.prod …, MainWindowEnv.cpp).
	void applyEnvProfile();
	void pickEnvProfile();
	void changeProjectPort(int port);
	void workspaceTerminals(bool stop);
	void nativeRecord(const QString &action);
	void nativeHotSwap();
	class HotReload *m_hotReload = nullptr;
	QPointer<TerminalWidget> m_dotnetWatchTerminal;
	void importGpuProfile(const QString &file = QString());
	void captureGpuProfile();
	QPointer<QProcess> m_gpuProcess;
	QString m_nativeTrace;
	QPointer<TerminalWidget> m_nativeReplayTerminal;
	void terminalFavourites();
	QList<QPointer<TerminalWidget>> m_workspaceTerminals;
	QToolButton *m_envStatus = nullptr;
	QHash<QString, QWidget *> statusItems() const;
	void showStatusBarMenu(QWidget *child, const QPoint &globalPos);
	void updateStatusExtras();
	QString indentationMismatch(CodeEditorTab *code) const;
	void updateSelectionStatus(CodeEditorTab *code);
	void updateInputMethodStatus();
	void updateBell();
	void updateStatusTooltips();
	void beginProgress(const QString &id, const QString &text);
	void setProgress(const QString &id, int percent, const QString &text = QString());
	void endProgress(const QString &id);
	void refreshProgress();
	void problemStatusClicked();
	void saveFeedback(EditorTab *tab);
	void updateDirtyIndicator();
	void commandEndedInBackground(const QString &command, int exitCode, qint64 ms);
	void openSettingsAt(const QString &search);
	// Reversible actions announce themselves with Undo instead of asking first.
	void wireUndoToasts();
	void announceClosedTabs(const QStringList &paths);
	QWidget *m_progressBox = nullptr;
	QLabel *m_progressLabel = nullptr;
	QProgressBar *m_progressBar = nullptr;
	QLabel *m_offlineStatus = nullptr;
	QLabel *m_selectionStatus = nullptr;
	QLabel *m_fileInfoStatus = nullptr;
	QToolButton *m_imeStatus = nullptr;
	QToolButton *m_bellStatus = nullptr;
	QTimer m_imeTimer;
	bool m_seenNonLatinInput = false;
	QMap<QString, QPair<QString, int>> m_progress; // id -> (text, percent or -1)

	// Terminal and run (MainWindowRun.cpp).
	void wireTerminalFeatures();
	// AI coding CLIs (MainWindowAiCli.cpp)
	void setupAiCli(QMenu *menu);
	// Operating-system work: QEMU, its GDB stub, Multiboot, GDT/IDT (MainWindowOsDev.cpp)
	void setupOsDev(QMenu *menu);
	void runInQemu(bool debug);
	void setupRemote(QMenu *menu);
	void gradleOrMavenTasks(); // SSH, SFTP and FTP hosts (MainWindowOsDev.cpp)
	void startAiCliAgent(const QString &cliId = QString());
	void showAiAgents();
	void sendSelectionToAgent();
	void shareToolsWithAgents();
	// Build Agent (MainWindowBuildAgent.cpp)
	void startBuildAgent();
	void buildAgentStep();
	void stopBuildAgent(const QString &why, Toast::Kind kind);
	class QProcess *m_buildAgentProcess = nullptr;
	int m_buildAgentRound = 0; // 0 = not running
	QMetaObject::Connection m_buildAgentWait;
	struct AgentSession
	{
		QPointer<TerminalWidget> terminal;
		QString cliId;
		QString name;
		QString folder;
		QString branch; // empty when it works in the project folder itself
	};
	QList<AgentSession> m_agents;
	void openTerminalHere(const QString &path);
	void updateRunningStatus();
	void showRunningProcesses();
	void showTerminalEnvironment();
	void fillRunMenu(QMenu *menu);
	void recordRun(const QString &command, const QString &cwd);
	void runAgain();
	void saveProjectFiles();
	struct RunFileOptions
	{
		QString arguments;
		QString input;    // file for standard input, relative to the source file
		QString expected; // file with the expected output
	};
	RunFileOptions runFileOptions(const QString &path) const;
	void editRunOptions();
	QString applyRunFileOptions(const QString &path, QString command);
	void checkExpectedOutput(const QString &command, int exitCode, const QString &output);
	struct RunRecord
	{
		QString command;
		QString cwd;
	};
	QList<RunRecord> m_runHistory;
	struct ExpectedCheck
	{
		QString command;
		QString expectedPath;
	};
	ExpectedCheck m_expectedCheck;
	QToolButton *m_runningStatus = nullptr;
	QTimer m_runningTimer;

	// Korean and input (MainWindowKorean.cpp).
	void buildKoreanCommands(QMenu *transform);
	void koreanIdentifierPicker();
	QString documentCountText(CodeEditorTab *code, QString *tooltip) const;
	void searchErrorOnWeb(const QString &message);
	void recommendHangulFont();

	// Settings, first steps and help (MainWindowHelp.cpp).
	void wireHelpFeatures();
	QList<PaletteItem> settingItems(const QString &rest);
	QList<PaletteItem> paletteHelpItems();
	void wireSettingsPage(SettingsPage *page);
	void offerSettingUndo(const QString &key, const QVariant &before, bool wasSet, const QString &languageId);
	void showWhereSettingIsUsed(const QString &key);
	void flashWidget(QWidget *target);
	void noteCommandUsed(const QString &commandId);
	void showVersionTour();
	void checkForUpdates(bool automatic); // Help > Check for Updates…, and once a day at startup
	Updates::Checker *m_updates = nullptr;
	void openWhatsNew();
	bool menuHelpClick(QMenu *menu, QEvent *event);
	void installVsCodeKeyHints();
	void showVsCodeKeyDifferences();
	void showShortcutCheatSheet();
	void checkSettings();
	void resetConfigurationDialog();
	void restoreSettingsBackup();
	void suggestProjectSetup();
	void installLanguageServersForFolder();
	void reportProblem();

	// Convenience part 3 (MainWindowExtras.cpp): commands for editing, moving, files, the
	// terminal, Git and language servers, plus status bar items (blame of the line, matches
	// of the selection, focus timer), the palette calculator and the problems / output panels.
	struct ExtraMenus
	{
		QMenu *file;
		QMenu *edit;
		QMenu *selection;
		QMenu *view;
		QMenu *go;
		QMenu *run;
		QMenu *terminal;
		QMenu *git;
	};
	void buildExtraCommands(const ExtraMenus &menus);
	void buildExtraStatusItems(QHBoxLayout *layout);
	void wireExtras();
	void extrasCursorMoved(CodeEditorTab *code);
	void surroundPicker();
	void changePairPicker();
	void reopenClosedEditorPicker();
	void newFileFromClipboard();
	void newFileNextToActive();
	QString suggestedFileName(CodeEditorTab *code) const;
	void openWithDefaultApp(const QString &path);
	void copyFileContents(const QString &path);
	void compareSelectionWithClipboard();
	void setAlwaysOnTop(bool on);
	void togglePanelMaximized();
	void copyCodeAsImage(bool save);
	void printActiveFile();
	void exportActiveFileAsHtml();
	void terminalContentsToEditor(bool save);
	void insertActiveFilePathInTerminal();
	void updateLineBlame(CodeEditorTab *code);
	void showLineCommit(bool copyHashOnly);
	void stageSelectedRanges();
	void stageActiveFile(int action); // 0 stage, 1 unstage, 2 discard
	void compareWithBranch();
	void updateMatchCount();
	void toggleFocusTimer();
	void updateFocusTimer();
	QList<PaletteItem> calculatorItems(const QString &expression);
	void labelBookmark();
	void wireOutputPanel();
	QToolButton *m_blameStatus = nullptr;
	QLabel *m_matchStatus = nullptr;
	QToolButton *m_timerStatus = nullptr;
	QToolButton *m_macroStatus = nullptr;
	QTimer m_focusTimer;
	qint64 m_focusTimerEnd = 0; // ms since epoch, 0 when the timer is off
	bool m_focusBreak = false;
	QHash<QString, QHash<int, GitBlameLine>> m_blameCache; // by file, while the file is unchanged
	QSet<QString> m_blamePending;
	QTimer m_blameTimer;
	QTimer m_matchTimer;
	bool m_panelMaximized = false;
	QList<int> m_panelRestoreSizes;

	// Big features (MainWindowBig.cpp): data views (CSV table, JSON tree, hex editor, SQLite),
	// the HTTP client, Git graph and interactive rebase, scripts, tests and tab sessions.
	void buildBigCommands(const ExtraMenus &menus);
	// Security (MainWindowSecurity.cpp)
	void buildSecurityCommands(QMenu *tools);
	void wireSecurity(CodeEditorTab *code);
	void scanTabSecurity(CodeEditorTab *tab);
	void scanWorkspaceSecrets();
	void scanHistorySecrets();
	void moveSecretToEnv();
	void runSemgrep(const QString &file); // empty: the whole folder
	void checkDependencies(bool automatic);
	void openWebScanner(int mode = 0); // 0 = XSS, 1 = SQL injection
	void openForensics(int mode = 0); // 0 = log, 1 = YARA, 2 = hash
	QPointer<DependencyReport> m_dependencyReport;
	Dependencies::Checker *m_dependencyChecker = nullptr;
	QFileSystemWatcher *m_lockWatcher = nullptr;
	// GitHub (MainWindowGitHub.cpp)
	void buildGitHubCommands(QMenu *git);
	void withGitHubRepo(std::function<void(GitHub::Repo)> then);
	void gitHubPicker(bool pullRequests);
	void openGitHubItem(const GitHub::Repo &repo, int number, bool pullRequest = false);
	void checkoutPullRequest(int number, const QString &headRef);
	void createPullRequest();
	GitHub::Client *m_github = nullptr;
	void wireBig();
	void openToSide(EditorTab *tab);
	void openDataView(int kind); // 0 table, 1 tree
	void openHexEditor(const QString &path, qint64 offset = -1);
	void openReverse(QString path); // asks for the file when empty, then the CPU
	void profilePythonFile(); // Run > Profile Current Python File
	void profileProgram();    // Run > Profile Program…: asks for the program and its arguments
	QString m_profileArgs;
	// Coverage (MainWindowCoverage.cpp): the Coverage tab, and its lines colored in every code editor.
	class CoverageView *coverageView();
	void applyCoverage(CodeEditorTab *code);
	void loadCoverageReport();
	void runPythonCoverage(bool tests);
	QPointer<class CoverageView> m_coverageView;
	// A remote folder opened over SSH: its local mirror is the workspace (MainWindowRemoteSync.cpp).
	void openRemoteFolder();
	void updateRemoteSync();
	void findRemoteRoot(const Remote::Host &host, const QString &remoteDir);
	// Dev containers (MainWindowDevContainer.cpp).
	bool loadDevContainer(DevContainer::Config *config, QString *docker, bool quiet);
	void attachDevContainer(const DevContainer::Config &config, const QString &docker);
	void reopenInContainer(bool rebuild);
	void reopenLocally();
	void openContainerTerminal();
	void reattachDevContainer();
	void syncRemoteNow(bool announce);
	QPointer<class RemoteSync> m_remoteSync;
	// Real-time co-editing (MainWindowCollab.cpp).
	void hostCollab(bool webRtc = false);
	void startCollabHost(bool webRtc);
	void showCollabSettings(bool hosting = true, bool rtc = false, int tab = 0);
	void populateCollabSettings();
	QPointer<class CollabSettingsDialog> m_collabSettings;
	int m_collabEngine = 0;
	QString m_collabProjectFolder, m_collabUser;
	quint16 m_collabPort = 47711;
	void showRtcCollab(bool hosting);
	void connectCollabGuest(const QString &host, quint16 port, const QString &code, const QString &name);
	class RtcTunnel *m_rtcTunnel = nullptr;
	void joinCollab();
	void openCollabFile();
	void shareCollabView(bool stop);
	void ensureShareTimer(); // host: stream m_sharedWidget to guests (every 100 ms)
	void startAiDebate();
	void ensureCollabDebate();
	void ensureUnityCollab();
	void openUnityCollab();
	QPointer<class UnityCollab> m_unityCollab;
	QPointer<class UnityCollabDialog> m_unityDialog;
	QPointer<class CollabDebate> m_collabDebate;
	QPointer<class CollabDebateDialog> m_debateDialog;
	void openCollabView();
	void applyCollabControl(const QString &peer, const QJsonObject &action);
	QPointer<QWidget> m_sharedWidget;
	class QTimer *m_sharedViewTimer = nullptr;
	QString m_sharedController;
	bool m_shareControlPending = false;
	QPointer<class SharedView> m_remoteView;
	void leaveCollab();
	void collabWireTab(CodeEditorTab *code);
	void collabSaved(EditorTab *tab);
	void showCollabCursors(const QString &relativePath);
	void clearCollabCursors();
	QString collabPath(const QString &filePath) const; // relative path in the session, empty when not shared
	CodeEditorTab *collabTab(const QString &relativePath) const;
	class CollabSession *m_collab = nullptr;
	QString m_collabCache; // guest: where the host's files are kept while joined
	QTimer *m_remoteTimer = nullptr;
	QString m_remoteError; // the last one shown, so a dead connection doesn't toast every few seconds
	void decompileJava(QString path); // CFR or Vineflower with the installed Java
	void decompileApk(QString path); // jadx: apk/dex/jar/class -> Java source in a chosen folder
	static bool isAndroidBinary(const QString &path);
	static bool isJavaBinary(const QString &path);
	void openGitGraph();
	void interactiveRebase(const QString &base);
	void rebaseFinished(bool ok, const QString &output);
	void sendHttpRequest();
	void addHttpButton(CodeEditorTab *code);
	void runScriptPicker();
	void saveSessionAs();
	void sessionPicker(bool remove);
	void restoreSessionLayout(const QVariantMap &layout);
	void followBranch();
	class TestingPanel *m_testing = nullptr;
	QPointer<class HttpResponseView> m_httpResponse;
	QString m_sessionBranch;
	QString m_sessionRoot;

	// Git (MainWindowGit.cpp).
	void wireGitFeatures();
	void gitOperationFinished(const QString &operation, bool ok, const QString &message);
	void showPullSummary(const QString &from, const QString &to);
	void resolveBlockedCheckout(const QString &branch, const QString &message);
	void pushWithSummary();
	void checkoutPicker();
	void showStashes();
	bool confirmUncommittedOnClose();
	void addRecentFolder(const QString &path);
	void rebuildRecentMenu();
	void addRecentFile(const QString &path);
	void openRecentPicker();
	void closeAllTabs(bool savedOnly);
	void reopenClosedEditor();
	void updateStatus();
	void showAbout();
	void openHelp(const QString &section = QString());
	void showDevelopmentTools();
	// Title strip tools next to Development Tools (MainWindowDevKits.cpp).
	void addDevKitButtons(QHBoxLayout *layout);
	// Bundles at the bottom of the activity bar: menus of commands added together, filled when opened.
	void addCommandBundles();
	void addCommandBundle(const QString &icon, const QString &tip, const QList<const char *> &ids,
		const char *toggleKey = nullptr, const QString &toggleText = QString());
	void addDevKitCommands(QMenu *tools);
	void updateDevKitIcons();
	void openApiWorkbench();
	void openCodeMap();
	class TraceView *traceView();
	void recordTrace();
	void openLoadTest();
	void openTranslations();
	void openScheduledJobs();
	void openDependencies();
	void toggleRecording();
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
	DropOverlay *m_dropOverlay = nullptr; // shown over an editor group while files are dragged onto it
	QTimer m_dropOverlayHide;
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
	// Dev and Hackable Studio's own workspaces (MainWindowDev.cpp): their side bar replaces the activity bar and side views.
	class DevProjectPanel *m_devPanel = nullptr;
	class HackPanel *m_hackPanel = nullptr;
	bool m_devMode = false; // one of those side bars is showing
	int m_sideBeforeDev = 0;
	bool m_sideShownBeforeDev = true;
	void setStudioWorkspace(const QString &studio);
	void showAgentScreen(); // MainWindowAiCli.cpp: the AI Screen tab
	qint64 m_agentScreenSeen = 0;
	void newDevFile(int kind);
	void runDevTab();
	class StudioHome *newStudioHome(const QString &studio, QTabWidget *group);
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
	CommandConsole *m_commandConsole = nullptr;
	CommandSystem *m_commandSystem = nullptr; // COMMAND.… lines (ui/CommandSystem.h)
	CommandPalette *m_palette = nullptr;
	QPointer<WelcomePage> m_welcome;

	QToolButton *m_commandCenter = nullptr;
	QToolButton *m_layoutButton = nullptr;
	QToolButton *m_launcherButton = nullptr;
	QToolButton *m_toolsButton = nullptr; // title strip: Development Tools and Encode / Decode
	QList<QPair<QToolButton *, QString>> m_devKitButtons; // with their icon names
	QToolButton *m_recordButton = nullptr;
	class ScreenRecorder *m_recorder = nullptr;
	QToolButton *m_recoveryButton = nullptr;
	QMap<QString, QToolButton *> m_studioButtons;	   // studio id → its button in the title strip
	QHash<QString, QPointer<EditorTab>> m_studioTabs; // studio id → the last tab used in it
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
	QToolButton *m_autoCloseStatus = nullptr;
	QToolButton *m_backStatus = nullptr; // "← file:line" after going to a definition
	QTimer m_backStatusTimer;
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
	QPair<QString, QString> m_debugAfterTask; // preLaunchTask label, configuration to start when it succeeds
	void publishProblems(const QString &command, int exitCode, const QString &output);
	int m_lastErrorCount = 0;
	void applyWorkbenchSettings(const QString &key);
	void updateWindowTitle();
	void applyGroupSettings(QTabWidget *group);
	QMenu *m_recentMenu = nullptr;
	QMenu *m_encodeMenu = nullptr; // Tools › Encode / Decode, also in the Development Tools popup
	QString m_singleFile;
	QString m_projectFile; // the open folder's .ryproj
	QString m_projectName; // single-file mode: the only file this window edits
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
