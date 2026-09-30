#include "debug/DapClient.h"

#include "core/Env.h"

#include <QJsonDocument>

DapClient::DapClient(QObject *parent)
	: QObject(parent)
{
}

DapClient::~DapClient()
{
	m_closing = true;
	stop();
}

void DapClient::startProcess(const QString &program, const QStringList &arguments, const QString &workingDirectory)
{
	m_process = new QProcess(this);
	m_process->setProcessEnvironment(Env::environment());
	m_process->setWorkingDirectory(workingDirectory);
	connect(m_process, &QProcess::readyReadStandardOutput, this, [this] { onData(m_process->readAllStandardOutput()); });
	connect(m_process, &QProcess::readyReadStandardError, this, [this] {
		const QString err = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
		if (!err.isEmpty()) {
			emit log(err);
		}
	});
	connect(m_process, &QProcess::started, this, &DapClient::connected);
	connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart && !m_closing) {
			emit closed(tr("Could not start the debug adapter: %1").arg(m_process->errorString()));
		}
	});
	connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
		if (!m_closing) {
			emit closed(tr("Debug adapter exited with code %1").arg(code));
		}
	});
	emit log(QStringLiteral("> %1 %2").arg(program, arguments.join(QLatin1Char(' '))));
	m_process->start(program, arguments);
}

void DapClient::connectTcp(const QString &host, quint16 port)
{
	m_socket = new QTcpSocket(this);
	connect(m_socket, &QTcpSocket::readyRead, this, [this] { onData(m_socket->readAll()); });
	connect(m_socket, &QTcpSocket::connected, this, &DapClient::connected);
	connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
		if (!m_closing) {
			emit closed(tr("Debug connection failed: %1").arg(m_socket->errorString()));
		}
	});
	connect(m_socket, &QTcpSocket::disconnected, this, [this] {
		if (!m_closing) {
			emit closed(tr("Debug adapter disconnected"));
		}
	});
	m_socket->connectToHost(host, port);
}

bool DapClient::isConnected() const
{
	return (m_process && m_process->state() == QProcess::Running) || (m_socket && m_socket->state() == QAbstractSocket::ConnectedState);
}

void DapClient::stop()
{
	m_closing = true;
	if (m_socket) {
		m_socket->disconnectFromHost();
	}
	if (m_process && m_process->state() != QProcess::NotRunning) {
		m_process->waitForFinished(600);
		if (m_process->state() != QProcess::NotRunning) {
			m_process->kill();
			m_process->waitForFinished(500);
		}
	}
}

void DapClient::write(const QJsonObject &message)
{
	const QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
	const QByteArray frame = "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
	if (m_process) {
		m_process->write(frame);
	} else if (m_socket) {
		m_socket->write(frame);
	}
}

int DapClient::request(const QString &command, const QJsonObject &arguments, ResponseHandler handler)
{
	const int seq = m_seq++;
	m_pending.insert(seq, { command, std::move(handler) });
	QJsonObject msg { { "seq", seq }, { "type", "request" }, { "command", command } };
	if (!arguments.isEmpty()) {
		msg["arguments"] = arguments;
	}
	write(msg);
	return seq;
}

void DapClient::respond(int requestSeq, const QString &command, bool success, const QJsonObject &body)
{
	write(QJsonObject {
		{ "seq", m_seq++ },
		{ "type", "response" },
		{ "request_seq", requestSeq },
		{ "command", command },
		{ "success", success },
		{ "body", body },
	});
}

void DapClient::onData(const QByteArray &data)
{
	m_buffer += data;
	while (true) {
		const int headerEnd = int(m_buffer.indexOf("\r\n\r\n"));
		if (headerEnd < 0) {
			return;
		}
		int length = -1;
		for (const QByteArray &line : m_buffer.left(headerEnd).split('\n')) {
			const QByteArray trimmed = line.trimmed();
			if (trimmed.toLower().startsWith("content-length:")) {
				length = trimmed.mid(15).trimmed().toInt();
			}
		}
		if (length < 0) {
			m_buffer.remove(0, headerEnd + 4);
			continue;
		}
		if (m_buffer.size() < headerEnd + 4 + length) {
			return;
		}
		const QByteArray body = m_buffer.mid(headerEnd + 4, length);
		m_buffer.remove(0, headerEnd + 4 + length);
		const QJsonDocument doc = QJsonDocument::fromJson(body);
		if (doc.isObject()) {
			handle(doc.object());
		}
	}
}

void DapClient::handle(const QJsonObject &message)
{
	const QString type = message.value("type").toString();
	if (type == QLatin1String("response")) {
		const int seq = message.value("request_seq").toInt();
		auto pending = m_pending.take(seq);
		if (pending.second) {
			pending.second(message.value("success").toBool(), message.value("body").toObject(), message.value("message").toString());
		}
	} else if (type == QLatin1String("event")) {
		emit event(message.value("event").toString(), message.value("body").toObject());
	} else if (type == QLatin1String("request")) {
		emit reverseRequest(message.value("seq").toInt(), message.value("command").toString(), message.value("arguments").toObject());
	}
}
