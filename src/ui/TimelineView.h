#pragma once

#include <QTreeWidget>

// TIMELINE section of the explorer for the active file: its Local History
// (every save) and Git commits, newest first. Click shows the version against
// the current file; Local History versions can be restored.
class TimelineView : public QTreeWidget
{
	Q_OBJECT

public:
	explicit TimelineView(QWidget *parent = nullptr);
	void setFile(const QString &path);
	QString file() const { return m_path; }

signals:
	// label: "main.cpp (3 minutes ago)"; contents: that version's bytes.
	void compareRequested(const QString &path, const QString &label, const QByteArray &contents);
	void restoreRequested(const QString &path, const QByteArray &contents);

private:
	void reload();
	void showMenu(const QPoint &pos);
	static QString relativeTime(const QDateTime &time);

	QString m_path;
	int m_generation = 0;
};
