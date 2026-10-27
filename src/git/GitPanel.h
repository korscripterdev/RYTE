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
	void pushRequested(); // the push button: MainWindow shows what goes first

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void rebuild();
	void commit();
	void showBranchMenu();
	void showRemoteDialog();
	void showItemMenu(const QPoint &pos);
	QStringList selectedPaths(bool staged) const;
	bool chooseFilesToCommit(const QString &message);
	void rememberMessage(const QString &message);
	void showPrefixMenu();
	QStringList m_history;  // earlier commit messages, newest first (↑ / ↓)
	int m_historyIndex = -1;
	QString m_draft;        // what was typed before ↑
	QToolButton *m_prefixButton = nullptr;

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
