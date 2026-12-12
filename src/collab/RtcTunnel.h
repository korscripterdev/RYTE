#pragma once

#include <QObject>
#include <QJsonArray>

class QTcpSocket;
class QTcpServer;
class QWebEnginePage;

// A reliable ordered WebRTC data channel carries the existing collaboration protocol.
// TCP endpoints are loopback-only; no workspace listener is exposed to the network.
class RtcTunnel : public QObject
{
	Q_OBJECT
public:
	explicit RtcTunnel(QObject *parent = nullptr);
	~RtcTunnel() override;
	void offer(quint16 localPort, const QString &code, const QJsonArray &iceServers = {});
	void answer(const QString &invitation, const QJsonArray &iceServers = {});
	void acceptAnswer(const QString &answer);
	void close();
	QString code() const { return m_code; }
	bool isActive() const { return m_started && !m_closed; }
	signals:
	void description(const QString &token);
	void ready(quint16 guestPort);
	void failed(const QString &message);
	void closed();

private:
	void launch(const QString &script);
	void handleEvent(const QString &json);
	void attach(QTcpSocket *socket);
	void pump();
	void fail(const QString &message);
	QWebEnginePage *m_page = nullptr;
	QTcpServer *m_server = nullptr;
	QTcpSocket *m_socket = nullptr;
	QString m_code;
	quint16 m_hostPort = 0;
	bool m_busy = false, m_closed = false, m_started = false, m_answerAccepted = false;
};
