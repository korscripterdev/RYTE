#pragma once

#include "editor/EditorTab.h"

#include <QAbstractScrollArea>
#include <QDateTime>

class QComboBox;
class QLabel;
class QLineEdit;
class QTextBrowser;
class QTreeWidget;

struct GraphCommit
{
	QString hash;
	QStringList parents;
	QString author;
	QString email;
	QDateTime date;
	QStringList refs; // "HEAD -> main", "origin/main", "tag: v1.0"
	QString subject;
	int lane = 0;
	QStringList before; // what each lane is waiting for above this row
	QStringList after;  // and below it
};

// The commits as rows with the branch lines drawn on the left.
class GraphList : public QAbstractScrollArea
{
	Q_OBJECT

public:
	explicit GraphList(QWidget *parent = nullptr);
	void setCommits(const QList<GraphCommit> &commits);
	const QList<GraphCommit> &commits() const { return m_commits; }
	int current() const { return m_current; }
	void setCurrent(int row);
	void setHighlight(const QString &text); // rows that contain it get a mark

signals:
	void currentChanged(int row);
	void activated(int row);
	void menuRequested(int row, const QPoint &globalPos);
	void nearEnd(); // scrolled close to the last row (load more)

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void scrollContentsBy(int dx, int dy) override;

private:
	int rowAt(int y) const;
	void updateScrollBar();
	QColor laneColor(int lane) const;
	int graphWidth() const;

	QList<GraphCommit> m_commits;
	int m_current = -1;
	int m_lanes = 1;
	QString m_highlight;
	int m_rowHeight = 24;
};

// The repository's history as a graph (all branches or the current one): search, the selected
// commit's message and files (double-click a file for its diff), and actions on a commit:
// checkout, new branch or tag, cherry-pick, revert, reset, interactive rebase, copy hash.
class GitGraphView : public EditorTab
{
	Q_OBJECT

public:
	explicit GitGraphView(QWidget *parent = nullptr);
	QString title() const override { return tr("Git Graph"); }
	QString iconName() const override { return QStringLiteral("branch"); }
	void reload() override;

signals:
	void diffRequested(const QString &commit, const QString &parent, const QString &path);
	void rebaseRequested(const QString &base);
	void message(const QString &text, bool error);

private:
	void load();
	void showDetails(int row);
	void showMenu(int row, const QPoint &globalPos);
	void findNext();
	void runGit(const QStringList &args, const QString &done);

	GraphList *m_list;
	QLineEdit *m_search;
	QComboBox *m_scope;
	QLabel *m_info;
	QTextBrowser *m_details;
	QTreeWidget *m_files;
	int m_limit = 1500;
	bool m_loading = false;
};
