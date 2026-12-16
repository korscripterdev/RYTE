#pragma once

#include <functional>

#include <QFileSystemModel>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QWidget>

class AnimatedTree;
class QLabel;
class QStackedWidget;

// Rules from settings like explorer.expandAllExclude: an entry with a slash is a path (the folder and
// everything in it), anything else a name wildcard ("node_modules", "*.log").
namespace ExplorerRules {
bool matches(const QStringList &rules, const QString &path);
QStringList toggled(QStringList rules, const QString &path); // adds the path, or removes it
} // namespace ExplorerRules

class ExplorerModel : public QFileSystemModel
{
	Q_OBJECT

public:
	using QFileSystemModel::QFileSystemModel;
	QVariant data(const QModelIndex &index, int role) const override;
	static QIcon iconFor(const QString &path, bool folder); // the explorer's icon for a file or folder
};

// Hides excluded / hidden entries and applies the configured sort order.
class ExplorerFilter : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	explicit ExplorerFilter(ExplorerModel *source, QObject *parent = nullptr);
	void reload();
	bool dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) override;

protected:
	bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
	bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
	ExplorerModel *m_source;
	QList<QRegularExpression> m_exclude;
	QStringList m_screenshotHidden; // only while screenshot mode is on
	bool m_showHidden = true;
	QString m_sort;
};

class QAction;
class QMenu;
class QSplitter;
class QToolButton;

class ExplorerPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExplorerPanel(QWidget *parent = nullptr);

	void setRoot(const QString &path);
	// Several folders (a multi-root workspace); names may be empty to use the folder names.
	void setRoots(const QStringList &folders, const QStringList &names, const QString &title);
	QString root() const { return m_roots.isEmpty() ? QString() : m_roots.first().path; }
	void revealFile(const QString &path);
	void expandAllFolders(); // every root, except explorer.expandAllExclude
	void screenshotTree();   // the active root
	// Collapsible sections around the folder tree, like VS Code's OPEN EDITORS and TIMELINE.
	QWidget *addSection(const QString &id, const QString &title, QWidget *content, bool above, int height);
	// Adds extension menu items to the context menu of a file or folder (set by the main window).
	static std::function<void(QMenu *menu, const QString &path, bool folder)> contextMenuHook;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

signals:
	void fileActivated(const QString &path);
	void filePreviewRequested(const QString &path); // single click: a preview tab
	void openFolderRequested();
	void openTerminalAt(const QString &path);
	void fileRenamed(const QString &from, const QString &to);
	void previewRequested(const QString &path);
	void convertMediaRequested(const QStringList &paths);
	void apktoolRequested(const QString &path);
	void vectorEditRequested(const QString &path);
	void compareRequested(const QString &left, const QString &right);
	void addFolderRequested();
	void removeFolderRequested(const QString &folder);
	void findInFolderRequested(const QString &folder);
	void copyContentsRequested(const QString &path);
	// Files moved to the trash (originals and where they are now), for Undo.
	void movedToTrash(const QStringList &originals, const QStringList &inTrash);

private:
	struct Root {
		QString path;
		ExplorerModel *model = nullptr;
		ExplorerFilter *filter = nullptr;
		AnimatedTree *tree = nullptr;
		QToolButton *header = nullptr;
		QWidget *box = nullptr;
	};
	Root *createRoot(const QString &path, const QString &name, bool withHeader);
	void clearRoots();
	Root *activeRoot();
	Root *rootFor(const QString &path);
	void showContextMenu(Root *root, const QPoint &pos);
	void trash(const QStringList &paths);
	void addToGitIgnore(const QString &pattern);
	void createEntry(const QString &directory, bool folder);
	// Ctrl+C / Ctrl+V of files, also between RYTE and the file manager.
	void copyFiles(Root *root);
	void pasteFiles(const QString &directory);
	void createFileWithText(const QString &directory, const QString &text);
	// ExplorerExtras.cpp
	void duplicateEntry(Root *root, const QString &path);
	QStringList selectedPaths(Root *root) const;
	void updateActionBar();
	void rebuildFavorites();
	void setFavorite(const QString &folder, bool on);
	void showQuickLook(const QString &path);
	void hideQuickLook();
	void convertFiles(const QStringList &paths, const QString &lineEnding, const QString &encoding);
	void batchRename(const QStringList &paths);
	void setExpandedRecursively(Root *root, const QModelIndex &index, bool expand);
	void expandAll(Root *root, const QModelIndex &index); // every folder below, except explorer.expandAllExclude
	void showSortMenu();
	QAction *m_hiddenToggle = nullptr;
	QAction *m_revealToggle = nullptr;
	QWidget *m_actionBar = nullptr;
	QLabel *m_actionLabel = nullptr;
	QToolButton *m_compareSelected = nullptr;
	class QListWidget *m_favorites = nullptr;
	QWidget *m_favoritesSection = nullptr;
	QPointer<class QFrame> m_quickLook;
	QString m_quickLookPath;
	QString directoryFor(const Root *root, const QModelIndex &index) const;
	QString pathOf(const Root *root, const QModelIndex &index) const;
	bool isDir(const Root *root, const QModelIndex &index) const;
	void applySettings();
	void applySettings(Root *root);

	QList<Root> m_roots;
	QString m_compareWith; // "Select for Compare"
	QLabel *m_title;
	QStackedWidget *m_stack;
	QSplitter *m_rootsHost;
	int m_activeRoot = 0;
};
