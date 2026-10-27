#pragma once

#include <QDialog>

#include <functional>

class QLabel;
class QTreeWidget;

// Interactive rebase without an editor: the commits after a base, oldest first. Drag them into
// a new order, choose pick / reword (with the new message) / squash / fixup / drop, then start.
// RYTE writes git's todo list itself, so no editor opens; conflicts stop the rebase as usual.
class RebaseDialog : public QDialog
{
	Q_OBJECT

public:
	RebaseDialog(const QString &base, QWidget *parent = nullptr);
	// Runs the rebase as set up; finished(ok, output) when git is done or stops.
	void start(std::function<void(bool ok, const QString &output)> finished);

private:
	void load();

	QString m_base;
	QTreeWidget *m_list;
	QLabel *m_info;
};
