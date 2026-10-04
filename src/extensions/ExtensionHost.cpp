#include "extensions/ExtensionHost.h"

#include "core/I18n.h"
#include "core/Settings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPointer>
#include <QProcessEnvironment>
#include <QSysInfo>
#include <QUuid>

ExtensionHost::ExtensionHost(QObject *parent)
	: QObject(parent)
{
	m_heartbeat.setInterval(15000);
	connect(&m_heartbeat, &QTimer::timeout, this, &ExtensionHost::heartbeat);
}

ExtensionHost::~ExtensionHost()
{
	stop();
}

QString ExtensionHost::executable()
{
#ifdef Q_OS_WIN
	const QString name = QStringLiteral("ryte-exthost.exe");
#else
	const QString name = QStringLiteral("ryte-exthost");
#endif
	const QString path = QDir(QCoreApplication::applicationDirPath()).filePath(name);
	return QFileInfo::exists(path) ? path : QString();
}

bool ExtensionHost::isRunning() const
{
	return m_process && m_process->state() != QProcess::NotRunning;
}

void ExtensionHost::start()
{
	if (isRunning()) {
		return;
	}
	const QString exe = executable();
	if (exe.isEmpty()) {
		emit log(QStringLiteral("error"), QString(), tr("The extension host (ryte-exthost) is missing, so JavaScript extensions can't run."));
		return;
	}
	m_ready = false;
	m_stopping = false;
	m_buffer.clear();
	m_process = new QProcess(this);
	m_process->setProgram(exe);
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	static const QString session = QUuid::createUuid().toString(QUuid::WithoutBraces);
	QJsonObject info {
		{ "language", I18n::effectiveLanguage() },
		{ "appVersion", QStringLiteral(RYTE_VERSION) },
		{ "appRoot", QDir::toNativeSeparators(QCoreApplication::applicationDirPath()) },
		{ "machineId", QString::fromLatin1(QSysInfo::machineUniqueId().toHex()) },
		{ "sessionId", session },
#ifdef Q_OS_WIN
		{ "shell", env.value(QStringLiteral("COMSPEC"), QStringLiteral("cmd.exe")) },
#else
		{ "shell", env.value(QStringLiteral("SHELL"), QStringLiteral("/bin/zsh")) },
#endif
	};
	env.insert(QStringLiteral("RYTE_EXTHOST_ENV"), QString::fromUtf8(QJsonDocument(info).toJson(QJsonDocument::Compact)));
	m_process->setProcessEnvironment(env);
	connect(m_process, &QProcess::readyReadStandardOutput, this, &ExtensionHost::readOutput);
	connect(m_process, &QProcess::readyReadStandardError, this, [this] {
		const QString text = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
		if (!text.isEmpty()) {
			emit log(QStringLiteral("error"), QString(), text);
		}
	});
	QProcess *process = m_process;
	connect(m_process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
		if (process != m_process) {
			return;
		}
		const bool crashed = !m_stopping && (status == QProcess::CrashExit || code != 0);
		m_ready = false;
		m_heartbeat.stop();
		failPending(tr("The extension host stopped."));
		m_process->deleteLater();
		m_process = nullptr;
		emit stopped(crashed);
		if (!m_stopping) {
			// Restart, unless it keeps crashing (3 times in a minute).
			const qint64 now = QDateTime::currentMSecsSinceEpoch();
			m_crashes << now;
			while (!m_crashes.isEmpty() && now - m_crashes.first() > 60000) {
				m_crashes.removeFirst();
			}
			if (m_crashes.size() <= 3) {
				emit log(QStringLiteral("warning"), QString(), tr("The extension host stopped unexpectedly; restarting it."));
				QTimer::singleShot(500, this, &ExtensionHost::start);
			} else {
				emit log(QStringLiteral("error"), QString(), tr("The extension host crashed repeatedly and was not restarted. Disable the extension at fault, then reload extensions."));
			}
		}
	});
	m_process->start();
}

void ExtensionHost::stop()
{
	if (!m_process) {
		return;
	}
	m_stopping = true;
	m_heartbeat.stop();
	if (m_ready) {
		send(QJsonObject { { "jsonrpc", "2.0" }, { "id", m_nextId++ }, { "method", "shutdown" }, { "params", QJsonObject() } });
		m_process->closeWriteChannel();
		if (!m_process->waitForFinished(1500)) {
			m_process->kill();
			m_process->waitForFinished(1000);
		}
	} else {
		m_process->kill();
		m_process->waitForFinished(1000);
	}
	m_ready = false;
	failPending(tr("The extension host stopped."));
	m_queue.clear();
	if (m_process) {
		m_process->deleteLater();
		m_process = nullptr;
	}
}

void ExtensionHost::request(const QString &method, const QJsonObject &params, Reply done)
{
	const int id = m_nextId++;
	if (done) {
		m_pending.insert(id, std::move(done));
	}
	const QJsonObject message { { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", params } };
	if (m_ready) {
		send(message);
	} else {
		m_queue << message;
		start();
	}
}

void ExtensionHost::notify(const QString &method, const QJsonObject &params)
{
	const QJsonObject message { { "jsonrpc", "2.0" }, { "method", method }, { "params", params } };
	if (m_ready) {
		send(message);
	} else if (isRunning()) {
		m_queue << message;
	}
}

void ExtensionHost::send(const QJsonObject &message)
{
	if (!m_process) {
		return;
	}
	m_process->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
}

void ExtensionHost::readOutput()
{
	m_buffer += m_process->readAllStandardOutput();
	for (;;) {
		const qsizetype nl = m_buffer.indexOf('\n');
		if (nl < 0) {
			break;
		}
		const QByteArray line = m_buffer.left(nl).trimmed();
		m_buffer.remove(0, nl + 1);
		if (!line.isEmpty()) {
			handleLine(line);
		}
	}
}

void ExtensionHost::handleLine(const QByteArray &line)
{
	const QJsonObject message = QJsonDocument::fromJson(line).object();
	if (message.isEmpty()) {
		emit log(QStringLiteral("info"), QString(), QString::fromUtf8(line));
		return;
	}
	const QString method = message.value(QStringLiteral("method")).toString();
	if (method.isEmpty()) {
		// A response to one of our requests.
		const int id = message.value(QStringLiteral("id")).toInt();
		if (id == -1000) {
			m_awaitingPong = false;
			return;
		}
		const Reply reply = m_pending.take(id);
		if (reply) {
			const QString error = message.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
			reply(message.value(QStringLiteral("result")), message.contains(QStringLiteral("error")) ? (error.isEmpty() ? tr("Error") : error) : QString());
		}
		return;
	}
	const QJsonObject params = message.value(QStringLiteral("params")).toObject();
	if (method == QLatin1String("ready")) {
		m_ready = true;
		m_crashes.removeIf([](qint64 t) { return QDateTime::currentMSecsSinceEpoch() - t > 60000; });
		m_heartbeat.start();
		emit ready();
		const QList<QJsonObject> queued = std::exchange(m_queue, {});
		for (const QJsonObject &m : queued) {
			send(m);
		}
		return;
	}
	if (method == QLatin1String("log")) {
		emit log(params.value(QStringLiteral("level")).toString(), params.value(QStringLiteral("extension")).toString(), params.value(QStringLiteral("message")).toString());
		return;
	}
	Reply reply;
	if (message.contains(QStringLiteral("id"))) {
		const QJsonValue id = message.value(QStringLiteral("id"));
		QPointer<ExtensionHost> self(this);
		reply = [self, id](const QJsonValue &result, const QString &error) {
			if (!self) {
				return;
			}
			QJsonObject response { { "jsonrpc", "2.0" }, { "id", id } };
			if (error.isEmpty()) {
				response.insert(QStringLiteral("result"), result.isUndefined() ? QJsonValue() : result);
			} else {
				response.insert(QStringLiteral("error"), QJsonObject { { "code", -32000 }, { "message", error } });
			}
			self->send(response);
		};
	}
	if (m_handler) {
		m_handler(method, params, reply);
	} else if (reply) {
		reply(QJsonValue(), tr("Not available"));
	}
}

void ExtensionHost::heartbeat()
{
	if (!m_ready) {
		return;
	}
	if (m_awaitingPong) {
		// No answer for a whole interval: an extension is stuck in a loop.
		emit log(QStringLiteral("error"), QString(), tr("The extension host stopped responding (an extension may be stuck in a loop); restarting it."));
		m_awaitingPong = false;
		if (m_process) {
			m_process->kill();
		}
		return;
	}
	m_awaitingPong = true;
	send(QJsonObject { { "jsonrpc", "2.0" }, { "id", -1000 }, { "method", "ping" }, { "params", QJsonObject() } });
}

void ExtensionHost::failPending(const QString &error)
{
	const QHash<int, Reply> pending = std::exchange(m_pending, {});
	for (const Reply &r : pending) {
		r(QJsonValue(), error);
	}
}
