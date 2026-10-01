#include "core/SingleInstance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace SingleInstance {

namespace {

QString serverName()
{
	// One name per user so different accounts never talk to each other.
	const QByteArray user = qgetenv("USERNAME").isEmpty() ? qgetenv("USER") : qgetenv("USERNAME");
	return QStringLiteral("ryte-") + QString::fromLatin1(QCryptographicHash::hash(user + QDir::homePath().toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

} // namespace

bool forward(const QStringList &paths)
{
	QLocalSocket socket;
	socket.connectToServer(serverName());
	if (!socket.waitForConnected(400)) {
		return false;
	}
#ifdef Q_OS_WIN
	// Let the running instance bring its window to the front.
	AllowSetForegroundWindow(ASFW_ANY);
#endif
	QJsonArray array;
	for (const QString &p : paths) {
		array.append(p);
	}
	socket.write(QJsonDocument(array).toJson(QJsonDocument::Compact) + '\n');
	socket.flush();
	socket.waitForBytesWritten(1000);
	socket.disconnectFromServer();
	return true;
}

Server::Server(QObject *parent)
	: QObject(parent)
	, m_server(new QLocalServer(this))
{
	connect(m_server, &QLocalServer::newConnection, this, [this] {
		while (QLocalSocket *socket = m_server->nextPendingConnection()) {
			connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
				if (!socket->canReadLine()) {
					return;
				}
				QStringList paths;
				for (const QJsonValue &v : QJsonDocument::fromJson(socket->readLine()).array()) {
					paths << v.toString();
				}
				emit pathsReceived(paths);
				socket->disconnectFromServer();
			});
			connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
		}
	});
}

bool Server::listen()
{
	if (m_server->listen(serverName())) {
		return true;
	}
	// A stale socket from a crashed instance: remove it and try again.
	QLocalServer::removeServer(serverName());
	return m_server->listen(serverName());
}

}
