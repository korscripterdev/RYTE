#pragma once

#include "project/Snapshots.h"

#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;
class QTreeWidget;

// The AI workspace's Changes tab: a snapshot of the project is taken before agents that may edit
// files start, and every file that differs from it afterwards is listed for review. Each file opens
// in the diff editor (where single changes can be reverted), and can be kept or put back.
// The list shows every change in the folder since the snapshot, including the user's own.
class AgentChanges : public QWidget
{
	Q_OBJECT
public:
	explicit AgentChanges(const QString &root, QWidget *parent = nullptr);
	QString baseline() const { return m_baseline; }
	void setBaseline(const QString &id); // restored from the saved workspace
	// Takes the baseline snapshot when there is none, then calls `then` (also when it fails).
	void begin(const std::function<void()> &then);
	void refresh();
	bool busy() const { return m_busy; }

signals:
	// Left side is the file as it was before the agents; the right side is the file now.
	void diffRequested(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, bool exists);
	void changesFound(int count);
	void baselineChanged();

private:
	void fill(const Snapshots::Difference &difference);
	void revert(const QStringList &paths);
	void keepAll();
	void openSelected();
	void setBusy(bool busy, const QString &status = {});

	QString m_root;
	QString m_baseline;
	Snapshots::Snapshot m_before;
	Snapshots::Difference m_difference;
	bool m_busy = false;
	QLabel *m_status;
	QTreeWidget *m_list;
	QPushButton *m_review;
	QPushButton *m_revert;
	QPushButton *m_revertAll;
	QPushButton *m_keepAll;
	QPushButton *m_refresh;
};
