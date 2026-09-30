#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// "Run and Debug" side panel: variables, watch, call stack and breakpoints.
class DebugPanel : public QWidget
{
	Q_OBJECT

public:
	explicit DebugPanel(QWidget *parent = nullptr);
	void setTarget(const QString &description, bool debuggable);

signals:
	void startRequested();
	void openLocation(const QString &path, int line);

private:
	void refreshState();
	void rebuildVariables();
	void rebuildWatches();
	void rebuildStack();
	void rebuildBreakpoints();
	void fillChildren(QTreeWidgetItem *item);
	QTreeWidget *section(const QString &title, QWidget *parent, QWidget *extra = nullptr);

	QLabel *m_target;
	QPushButton *m_start;
	QTreeWidget *m_variables;
	QTreeWidget *m_watch;
	QTreeWidget *m_stack;
	QTreeWidget *m_breakpoints;
};
