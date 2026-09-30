#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTcpSocket>
#include <functional>

// Debug Adapter Protocol client. Talks to an adapter over stdio (a child
// process) or over TCP (e.g. java-debug started by the Java language server).
class DapClient : public QObject
{
	Q_OBJECT

public:
	using ResponseHandler = std::function<void(bool success, const QJsonObject &body, const QString &message)>;

	explicit DapClient(QObject *parent = nullptr);
	~DapClient() override;

	void startProcess(const QString &program, const QStringList &arguments, const QString &workingDirectory);
	void connectTcp(const QString &host, quint16 port);
	void stop();
	bool isConnected() const;

	int request(const QString &command, const QJsonObject &arguments = QJsonObject(), ResponseHandler handler = {});
	void respond(int requestSeq, const QString &command, bool success, const QJsonObject &body = QJsonObject());

signals:
	void connected();
	void event(const QString &name, const QJsonObject &body);
	void reverseRequest(int seq, const QString &command, const QJsonObject &arguments);
	void closed(const QString &reason);
	void log(const QString &text);

private:
	void write(const QJsonObject &message);
	void onData(const QByteArray &data);
	void handle(const QJsonObject &message);

	QProcess *m_process = nullptr;
	QTcpSocket *m_socket = nullptr;
	QByteArray m_buffer;
	int m_seq = 1;
	bool m_closing = false;
	QHash<int, std::pair<QString, ResponseHandler>> m_pending;
};
