#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include <functional>

// The ryte-exthost process that runs extension JavaScript, and the JSON-RPC 2.0
// connection to it (one message per line over stdin / stdout). It is restarted
// when it crashes or stops answering.
class ExtensionHost : public QObject
{
	Q_OBJECT

public:
	using Reply = std::function<void(const QJsonValue &result, const QString &error)>;
	// Requests and notifications from the host; reply is empty for notifications.
	using Handler = std::function<void(const QString &method, const QJsonObject &params, const Reply &reply)>;

	explicit ExtensionHost(QObject *parent = nullptr);
	~ExtensionHost() override;

	static QString executable(); // empty when ryte-exthost is not installed next to RYTE
	void setHandler(Handler handler) { m_handler = std::move(handler); }

	void start();
	void stop();
	bool isRunning() const;
	bool isReady() const { return m_ready; }

	// Sent once the host is ready (queued until then).
	void request(const QString &method, const QJsonObject &params, Reply done = {});
	void notify(const QString &method, const QJsonObject &params);

signals:
	void ready();          // started (or restarted): extensions must be activated again
	void stopped(bool crashed);
	void log(const QString &level, const QString &extension, const QString &message);

private:
	void send(const QJsonObject &message);
	void readOutput();
	void handleLine(const QByteArray &line);
	void heartbeat();
	void failPending(const QString &error);

	QProcess *m_process = nullptr;
	Handler m_handler;
	QByteArray m_buffer;
	QList<QJsonObject> m_queue; // waiting for "ready"
	QHash<int, Reply> m_pending;
	int m_nextId = 1;
	bool m_ready = false;
	bool m_stopping = false;
	QTimer m_heartbeat;
	bool m_awaitingPong = false;
	QList<qint64> m_crashes; // restart times, to give up on a host that keeps crashing
};
