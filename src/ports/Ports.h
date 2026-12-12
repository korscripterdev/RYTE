#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// TCP ports that programs on this computer listen on, and the processes behind them.
namespace Ports {

struct Listener {
	int port = 0;
	qint64 pid = 0;
	QString process;
	QString user;
	QStringList addresses; // *, 127.0.0.1, [::1] …
};

// `lsof -nP -iTCP -sTCP:LISTEN -F pcLn` (macOS, Linux).
QList<Listener> parseLsof(const QString &output);
// `netstat -ano -p tcp` (Windows); names come from `tasklist /fo csv /nh`.
QList<Listener> parseNetstat(const QString &output, const QHash<qint64, QString> &names);
QHash<qint64, QString> parseTasklist(const QString &csv);

// The command that lists listeners on this system, and the one that stops a process.
QString listProgram();
QStringList listArguments();
QString killProgram();
QStringList killArguments(qint64 pid, bool force);
QString replaceEnvPort(const QString &text, int before, int after);

} // namespace Ports
