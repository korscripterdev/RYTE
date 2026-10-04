#pragma once

#include <QJsonArray>
#include <QTreeWidget>
#include <QWidget>

class QLabel;
class QVBoxLayout;

// A tree view an extension fills through ryte.window.createTreeView /
// registerTreeDataProvider. Children load when a node is expanded.
class ExtensionTreeView : public QTreeWidget
{
	Q_OBJECT

public:
	ExtensionTreeView(const QString &viewId, QWidget *parent = nullptr);

	QString viewId() const { return m_viewId; }
	void reload();                        // asks for the root again
	void refresh(const QString &handle);  // one node, or everything for ""
	void setMessage(const QString &message);

signals:
	void commandRequested(const QString &command, const QJsonArray &args);
	void contextMenuRequested(const QString &viewId, const QString &contextValue, const QString &handle, const QPoint &globalPos);

private:
	void load(QTreeWidgetItem *parent, const QString &handle);
	void fill(QTreeWidgetItem *parent, const QJsonArray &children);
	QTreeWidgetItem *findHandle(QTreeWidgetItem *from, const QString &handle) const;

	QString m_viewId;
	QString m_message;
	int m_generation = 0;
};

// A side bar page (or a section of the Explorer) with an extension's views.
class ExtensionViewPage : public QWidget
{
	Q_OBJECT

public:
	ExtensionViewPage(const QString &title, QWidget *parent = nullptr);
	// The section header (title + title actions) and the tree.
	QWidget *addView(const QString &viewId, const QString &name, ExtensionTreeView *tree, QWidget *titleActions);

private:
	QVBoxLayout *m_layout;
};
