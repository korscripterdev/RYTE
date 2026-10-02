#pragma once

#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class GitPanel : public QWidget
{
	Q_OBJECT

public:
	explicit GitPanel(QWidget *parent = nullptr);

signals:
	void openDiff(const QString &title, const QString &diff);
	void openChanges(const QString &absolutePath, bool staged);
	void openFile(const QString &path);
	void cloneRequested();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void rebuild();
	void commit();
	void showBranchMenu();
	void showRemoteDialog();
	void showItemMenu(const QPoint &pos);
	QStringList selectedPaths(bool staged) const;

	QStackedWidget *m_stack;
	QLabel *m_branch;
	QToolButton *m_branchButton;
	QLabel *m_sync;
	QPlainTextEdit *m_message;
	QPushButton *m_commit;
	QTreeWidget *m_tree;
	QTreeWidgetItem *m_stagedRoot = nullptr;
	QTreeWidgetItem *m_changesRoot = nullptr;
};
