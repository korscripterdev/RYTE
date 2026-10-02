#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

// Local History, like VS Code's: every save keeps a copy of the file in RYTE's
// data folder (History/<hash of the path>/), so earlier versions can be compared
// and restored from the Timeline even without Git.
namespace LocalHistory {

struct Entry
{
	QString file;       // the stored copy
	QDateTime time;
	QString source;     // what made the entry ("save", "restore", …)
};

void record(const QString &path, const QByteArray &contents, const QString &source = QStringLiteral("save"));
QList<Entry> entries(const QString &path); // newest first
QByteArray contents(const Entry &entry);
void remove(const Entry &entry);
void clear(const QString &path);

class Notifier : public QObject
{
	Q_OBJECT
signals:
	void changed(const QString &path);
};
Notifier *notifier();

} // namespace LocalHistory
