#pragma once

#include "ai/AiProtocol.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>

#include <functional>

// One Model Context Protocol server over stdio (JSON-RPC 2.0, one message per line), the way
// Claude Desktop and Claude Code start them: { "command": …, "args": […], "env": {…} }.
class McpServer : public QObject
{
	Q_OBJECT

public:
	McpServer(const QString &name, const QJsonObject &config, QObject *parent = nullptr);
	~McpServer() override;
	void start();
	QString name() const { return m_name; }
	bool ready() const { return m_ready; }
	QString error() const { return m_error; }
	QList<Ai::Tool> tools() const { return m_tools; }
	void callTool(const QString &tool, const QJsonObject &arguments, std::function<void(QString text, bool isError)> done);

signals:
	void stateChanged();

private:
	void send(const QString &method, const QJsonObject &params, std::function<void(QJsonObject result, QString error)> reply = {});
	void notify(const QString &method, const QJsonObject &params = {});
	void readOutput();
	void fail(const QString &error);

	QString m_name;
	QJsonObject m_config;
	QProcess m_process;
	QByteArray m_buffer;
	int m_nextId = 1;
	QHash<int, std::function<void(QJsonObject, QString)>> m_pending;
	QList<Ai::Tool> m_tools;
	bool m_ready = false;
	QString m_error;
};

// The servers in ai.mcp.servers. Their tools reach the model as mcp__<server>__<tool>.
class McpManager : public QObject
{
	Q_OBJECT

public:
	static McpManager &instance();
	void reload(); // (re)starts the servers in the settings
	QList<McpServer *> servers() const { return m_servers; }
	QList<Ai::Tool> tools() const;
	bool owns(const QString &toolName) const;
	void call(const QString &toolName, const QJsonObject &arguments, std::function<void(QString text, bool isError)> done);

signals:
	void changed();

private:
	McpManager() = default;
	QList<McpServer *> m_servers;
};

// "mcp__server__tool" with characters every API accepts in tool names.
QString mcpToolName(const QString &server, const QString &tool);
