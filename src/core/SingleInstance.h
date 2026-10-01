#pragma once

#include <QObject>
#include <QStringList>

class QLocalServer;

// Keeps one RYTE window per user: a second launch (e.g. double-clicking a file
// in File Explorer or Finder) hands its paths to the running instance and exits.
namespace SingleInstance {

// Sends the paths to a running instance. Returns false when none is running.
bool forward(const QStringList &paths);

class Server : public QObject
{
	Q_OBJECT

public:
	explicit Server(QObject *parent = nullptr);
	bool listen();

signals:
	void pathsReceived(const QStringList &paths);

private:
	QLocalServer *m_server;
};

}
