#pragma once

#include <QFileSystemModel>
#include <QWidget>

class QTreeView;
class QLabel;
class QStackedWidget;

class ExplorerModel : public QFileSystemModel
{
	Q_OBJECT

public:
	using QFileSystemModel::QFileSystemModel;
	QVariant data(const QModelIndex &index, int role) const override;
};

class ExplorerPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExplorerPanel(QWidget *parent = nullptr);

	void setRoot(const QString &path);
	QString root() const { return m_root; }
	void revealFile(const QString &path);

signals:
	void fileActivated(const QString &path);
	void openFolderRequested();
	void openTerminalAt(const QString &path);
	void fileRenamed(const QString &from, const QString &to);

private:
	void showContextMenu(const QPoint &pos);
	void createEntry(const QString &directory, bool folder);
	QString directoryFor(const QModelIndex &index) const;

	QString m_root;
	QLabel *m_title;
	QStackedWidget *m_stack;
	ExplorerModel *m_model;
	QTreeView *m_tree;
};
