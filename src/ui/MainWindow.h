#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

class ActivityBar;
class Backdrop;
class CodeEditorTab;
class CommandPalette;
class EditorTab;
class ExplorerPanel;
class GitPanel;
class ProblemsPanel;
class ProjectPanel;
class QFrame;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QToolButton;
class SearchPanel;
class TerminalWidget;
class WelcomePage;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget *parent = nullptr);

	void openFolder(const QString &path);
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
	// Construction
	void buildLayout();
	void buildMenus();
	void buildStatusBar();
	QAction *addCommand(QMenu *menu, const QString &text, const QKeySequence &shortcut, std::function<void()> fn, const QString &icon = QString());
	void applyWindowChrome();

	// Tabs
	void addTab(EditorTab *tab, bool focus = true);
	EditorTab *currentTab() const;
	CodeEditorTab *currentCodeTab() const;
	bool closeTab(int index);
	bool saveTab(EditorTab *tab, bool forceDialog = false);
	void saveAll();
	void updateTabTitle(EditorTab *tab);
	void onCurrentTabChanged(int index);
	void showWelcome();
	void openThemeStudio();
	void openSettings();
	void newUntitled();

	// Panels
	void showSidePanel(int index);
	void toggleSidebar();
	void setSidebarVisible(bool visible, bool animate = true);
	void togglePanel();
	void setPanelVisible(bool visible, bool animate = true);
	void showBottomTab(int index);
	void toggleZenMode();

	// Commands
	void openFolderDialog();
	void openFileDialog();
	void quickOpen();
	void commandPalette();
	void themePicker();
	void goToLine();
	void cloneRepository();
	void runProject(int action);
	void runCurrentFile();
	void runInTerminal(const QString &command, const QString &cwd);
	void appendOutput(const QString &text);
	void notify(const QString &message, int kind = 0);
	void addRecentFolder(const QString &path);
	void rebuildRecentMenu();
	void updateStatus();
	void showAbout();

	QString m_root;
	Backdrop *m_backdrop = nullptr;
	ActivityBar *m_activityBar = nullptr;
	QSplitter *m_hSplit = nullptr;
	QSplitter *m_vSplit = nullptr;
	QFrame *m_sideCard = nullptr;
	QStackedWidget *m_sideStack = nullptr;
	QFrame *m_editorCard = nullptr;
	QTabWidget *m_tabs = nullptr;
	QFrame *m_bottomCard = nullptr;
	QTabWidget *m_bottomTabs = nullptr;
	QFrame *m_statusBar = nullptr;

	ExplorerPanel *m_explorer = nullptr;
	SearchPanel *m_search = nullptr;
	GitPanel *m_git = nullptr;
	ProjectPanel *m_project = nullptr;
	TerminalWidget *m_terminal = nullptr;
	QPlainTextEdit *m_output = nullptr;
	ProblemsPanel *m_problems = nullptr;
	CommandPalette *m_palette = nullptr;
	QPointer<WelcomePage> m_welcome;

	QToolButton *m_branchStatus = nullptr;
	QToolButton *m_problemStatus = nullptr;
	QLabel *m_cursorStatus = nullptr;
	QLabel *m_languageStatus = nullptr;
	QLabel *m_lspStatus = nullptr;
	QToolButton *m_themeStatus = nullptr;
	QMenu *m_recentMenu = nullptr;

	QList<QAction *> m_commands;
	int m_sidebarWidth = 280;
	int m_panelHeight = 240;
	bool m_sidebarVisible = true;
	bool m_panelVisible = false;
	bool m_zen = false;
	bool m_runAfterBuild = false;
	int m_untitledCounter = 0;
	QTimer m_autoSaveTimer;
};
