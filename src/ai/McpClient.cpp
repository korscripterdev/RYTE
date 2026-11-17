#include "ai/McpClient.h"

#include "core/Settings.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>

QString mcpToolName(const QString &server, const QString &tool)
{
	static const QRegularExpression bad(QStringLiteral("[^A-Za-z0-9_-]"));
	QString name = QStringLiteral("mcp__%1__%2").arg(QString(server).replace(bad, QStringLiteral("_")), QString(tool).replace(bad, QStringLiteral("_")));
	return name.left(64); // the longest tool name the APIs accept
}

McpServer::McpServer(const QString &name, const QJsonObject &config, QObject *parent)
	: QObject(parent)
	, m_name(name)
	, m_config(config)
{
	connect(&m_process, &QProcess::readyReadStandardOutput, this, &McpServer::readOutput);
	connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) { fail(m_process.errorString()); });
	connect(&m_process, &QProcess::finished, this, [this](int code) {
		if (m_ready || m_error.isEmpty()) {
			const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed().right(300);
			fail(QCoreApplication::translate("Mcp", "stopped (code %1) %2").arg(code).arg(err));
		}
	});
}

McpServer::~McpServer()
{
	m_process.disconnect(this);
	m_process.kill();
	m_process.waitForFinished(1000);
}

void McpServer::start()
{
	const QString command = m_config.value(QStringLiteral("command")).toString();
	if (command.isEmpty()) {
		fail(QCoreApplication::translate("Mcp", "no \"command\" in its settings"));
		return;
	}
	QStringList args;
	for (const QJsonValue &v : m_config.value(QStringLiteral("args")).toArray()) {
		args << v.toString();
	}
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const QJsonObject extra = m_config.value(QStringLiteral("env")).toObject();
	for (auto it = extra.begin(); it != extra.end(); ++it) {
		env.insert(it.key(), it.value().toString());
	}
	m_process.setProcessEnvironment(env);
	if (m_config.contains(QStringLiteral("cwd"))) {
		m_process.setWorkingDirectory(m_config.value(QStringLiteral("cwd")).toString());
	}
	m_process.start(command, args);
	send(QStringLiteral("initialize"),
		QJsonObject { { QStringLiteral("protocolVersion"), QStringLiteral("2025-06-18") }, { QStringLiteral("capabilities"), QJsonObject() },
			{ QStringLiteral("clientInfo"), QJsonObject { { QStringLiteral("name"), QStringLiteral("RYTE") }, { QStringLiteral("version"), QCoreApplication::applicationVersion() } } } },
		[this](const QJsonObject &, const QString &error) {
			if (!error.isEmpty()) {
				fail(error);
				return;
			}
			notify(QStringLiteral("notifications/initialized"));
			send(QStringLiteral("tools/list"), {}, [this](const QJsonObject &result, const QString &error) {
				if (!error.isEmpty()) {
					fail(error);
					return;
				}
				m_tools.clear();
				for (const QJsonValue &v : result.value(QStringLiteral("tools")).toArray()) {
					const QJsonObject t = v.toObject();
					m_tools.append({ t.value(QStringLiteral("name")).toString(), t.value(QStringLiteral("description")).toString(),
						t.value(QStringLiteral("inputSchema")).toObject() });
				}
				m_ready = true;
				emit stateChanged();
			});
		});
}

void McpServer::send(const QString &method, const QJsonObject &params, std::function<void(QJsonObject, QString)> reply)
{
	const int id = m_nextId++;
	QJsonObject msg { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), id }, { QStringLiteral("method"), method } };
	if (!params.isEmpty() || method != QLatin1String("tools/list")) {
		msg.insert(QStringLiteral("params"), params);
	}
	if (reply) {
		m_pending.insert(id, std::move(reply));
	}
	m_process.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

void McpServer::notify(const QString &method, const QJsonObject &params)
{
	QJsonObject msg { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("method"), method } };
	if (!params.isEmpty()) {
		msg.insert(QStringLiteral("params"), params);
	}
	m_process.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

void McpServer::readOutput()
{
	m_buffer += m_process.readAllStandardOutput();
	int nl;
	while ((nl = int(m_buffer.indexOf('\n'))) >= 0) {
		const QByteArray line = m_buffer.left(nl).trimmed();
		m_buffer.remove(0, nl + 1);
		const QJsonObject msg = QJsonDocument::fromJson(line).object();
		if (msg.isEmpty() || !msg.contains(QStringLiteral("id"))) {
			continue; // notifications and log lines
		}
		if (msg.contains(QStringLiteral("method"))) {
			// A request from the server (e.g. ping): answer with an empty result.
			m_process.write(QJsonDocument(QJsonObject { { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), msg.value(QStringLiteral("id")) },
										   { QStringLiteral("result"), QJsonObject() } })
								.toJson(QJsonDocument::Compact)
				+ '\n');
			continue;
		}
		const int id = msg.value(QStringLiteral("id")).toInt();
		auto reply = m_pending.take(id);
		if (!reply) {
			continue;
		}
		const QJsonObject err = msg.value(QStringLiteral("error")).toObject();
		reply(msg.value(QStringLiteral("result")).toObject(), err.isEmpty() ? QString() : err.value(QStringLiteral("message")).toString());
	}
}

void McpServer::fail(const QString &error)
{
	m_ready = false;
	m_error = error;
	for (auto &reply : m_pending) {
		reply({}, error);
	}
	m_pending.clear();
	emit stateChanged();
}

void McpServer::callTool(const QString &tool, const QJsonObject &arguments, std::function<void(QString, bool)> done)
{
	if (!m_ready) {
		done(QCoreApplication::translate("Mcp", "The MCP server %1 is not running: %2").arg(m_name, m_error), true);
		return;
	}
	send(QStringLiteral("tools/call"), QJsonObject { { QStringLiteral("name"), tool }, { QStringLiteral("arguments"), arguments } },
		[done](const QJsonObject &result, const QString &error) {
			if (!error.isEmpty()) {
				done(error, true);
				return;
			}
			QStringList parts;
			for (const QJsonValue &v : result.value(QStringLiteral("content")).toArray()) {
				const QJsonObject c = v.toObject();
				const QString type = c.value(QStringLiteral("type")).toString();
				if (type == QLatin1String("text")) {
					parts << c.value(QStringLiteral("text")).toString();
				} else if (type == QLatin1String("resource")) {
					parts << c.value(QStringLiteral("resource")).toObject().value(QStringLiteral("text")).toString();
				} else {
					parts << QStringLiteral("[%1]").arg(type);
				}
			}
			if (parts.isEmpty() && result.contains(QStringLiteral("structuredContent"))) {
				parts << QString::fromUtf8(QJsonDocument(result.value(QStringLiteral("structuredContent")).toObject()).toJson());
			}
			done(parts.join(QLatin1Char('\n')), result.value(QStringLiteral("isError")).toBool());
		});
}

McpManager &McpManager::instance()
{
	static McpManager *manager = new McpManager;
	return *manager;
}

void McpManager::reload()
{
	qDeleteAll(m_servers);
	m_servers.clear();
	if (!Settings::boolValue("ai.enabled")) {
		emit changed();
		return;
	}
	const QJsonObject config = QJsonObject::fromVariantMap(Settings::value(QStringLiteral("ai.mcp.servers")).toMap());
	for (auto it = config.begin(); it != config.end(); ++it) {
		const QJsonObject c = it.value().toObject();
		if (c.value(QStringLiteral("disabled")).toBool()) {
			continue;
		}
		auto *server = new McpServer(it.key(), c, this);
		connect(server, &McpServer::stateChanged, this, &McpManager::changed);
		m_servers.append(server);
		server->start();
	}
	emit changed();
}

QList<Ai::Tool> McpManager::tools() const
{
	QList<Ai::Tool> out;
	for (McpServer *s : m_servers) {
		for (Ai::Tool t : s->tools()) {
			t.name = mcpToolName(s->name(), t.name);
			if (t.schema.isEmpty()) {
				t.schema = QJsonObject { { QStringLiteral("type"), QStringLiteral("object") } };
			}
			out.append(t);
		}
	}
	return out;
}

bool McpManager::owns(const QString &toolName) const
{
	return toolName.startsWith(QLatin1String("mcp__"));
}

void McpManager::call(const QString &toolName, const QJsonObject &arguments, std::function<void(QString, bool)> done)
{
	for (McpServer *s : m_servers) {
		for (const Ai::Tool &t : s->tools()) {
			if (mcpToolName(s->name(), t.name) == toolName) {
				s->callTool(t.name, arguments, std::move(done));
				return;
			}
		}
	}
	done(QCoreApplication::translate("Mcp", "No MCP tool named %1").arg(toolName), true);
}
