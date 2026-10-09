#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

// One row of the commit graph.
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

// Lane assignment: each lane waits for a commit; a commit takes the lane that waits for it,
// its first parent continues there, other parents get lanes of their own.
void layoutLanes(QList<GraphCommit> &commits);
