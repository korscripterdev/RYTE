#pragma once

#include <QFileSystemModel>
#include <QSortFilterProxyModel>
#include <QWidget>

class AnimatedTree;
class QLabel;
class QStackedWidget;

class ExplorerModel : public QFileSystemModel
{
	Q_OBJECT

public:
	using QFileSystemModel::QFileSystemModel;
	QVariant data(const QModelIndex &index, int role) const override;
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
	bool m_showHidden = true;
	QString m_sort;
};

class ExplorerPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExplorerPanel(QWidget *parent = nullptr);

	void setRoot(const QString &path);
	QString root() const { return m_root; }
	void revealFile(const QString &path);
	// Collapsible sections around the folder tree, like VS Code's OPEN EDITORS and TIMELINE.
	QWidget *addSection(const QString &id, const QString &title, QWidget *content, bool above, int height);

signals:
	void fileActivated(const QString &path);
	void openFolderRequested();
	void openTerminalAt(const QString &path);
	void fileRenamed(const QString &from, const QString &to);
	void previewRequested(const QString &path);
	void compareRequested(const QString &left, const QString &right);

private:
	void showContextMenu(const QPoint &pos);
	void createEntry(const QString &directory, bool folder);
	QString directoryFor(const QModelIndex &index) const;
	QString pathOf(const QModelIndex &index) const;
	bool isDir(const QModelIndex &index) const;
	void applySettings();

	QString m_root;
	QString m_compareWith; // "Select for Compare"
	QLabel *m_title;
	QStackedWidget *m_stack;
	ExplorerModel *m_model;
	ExplorerFilter *m_filter;
	AnimatedTree *m_tree;
};
