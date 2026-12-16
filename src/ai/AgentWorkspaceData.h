#pragma once

#include <QHash>
#include <QByteArrayView>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringDecoder>
#include <QTimer>

namespace AgentWork {

struct Agent {
	QString id;
	QString name;
	QString role;
	QString task;
	QString backend = QStringLiteral("claude");
	QString model;
	bool allowEdits = false;
	bool allowRun = false; // also commands without asking, and RYTE's win_ tools to start and play the programs it builds
	QJsonObject toJson() const;
	static Agent fromJson(const QJsonObject &object);
};

struct Entry {
	QString agentId;
	QString speaker; // user, assistant or system
	QString text;
	QString time;
	QJsonObject toJson() const;
	static Entry fromJson(const QJsonObject &object);
};

bool supported(const QString &backend);
QStringList arguments(const Agent &agent);
// For agents that may run apps: RYTE's MCP server (`mcp`, ryte-mcp) on the CLI's command line or, for Gemini, in a settings file.
void addRyteTools(const Agent &agent, const QString &mcp, QStringList *arguments, QProcessEnvironment *environment);
QStringList loginArguments(const QString &backend);
QStringList statusArguments(const QString &backend);
bool validModel(const QString &model);
bool claudeAuthenticated(const QByteArray &status);
// names maps agent ids to display names, so agents can refer to each other in a discussion.
// Agent ids in the order a plan's last "ORDER: name, name" line gives; list order when the plan names none.
QStringList workOrder(const QString &plan, const QList<Agent> &agents);
QString prompt(const Agent &agent, const QString &objective, const QList<Entry> &history, const QString &request,
	const QHash<QString, QString> &names = {});

// Newline-delimited events from the unmodified official CLIs. Never interprets events as commands.
class Stream {
public:
	void feed(const QByteArray &bytes);
	void finish();
	QString takeDelta();
	QString activity;
	QString text;
	QString error;
	QString result;
private:
	void line(QByteArrayView bytes);
	void append(const QString &value);
	QByteArray m_pending;
	QString m_delta;
	QString m_plain;
	bool m_json = false;
	bool m_partial = false;
};

class Runner : public QObject
{
	Q_OBJECT
public:
	explicit Runner(QObject *parent = nullptr);
	~Runner() override;
	bool busy() const;
	void start(const QString &program, const QStringList &arguments, const QString &input, const QString &folder,
		const QProcessEnvironment &environment, int timeoutMs = 600000);
	void stop();
signals:
	void started(qint64 pid);
	void delta(const QString &text);
	void activity(const QString &text);
	void finished(bool success, bool stopped, const QString &text, const QString &error);
private:
	void consume(bool drainAll = false);
	void complete(int code, const QString &failure = QString());
	QProcess m_process;
	QTimer m_timeout;
	QTimer m_outputTimer;
	Stream m_stream;
	QStringDecoder m_stderr { QStringDecoder::Utf8 };
	QString m_errors;
	QString m_input;
	bool m_active = false;
	bool m_stopped = false;
	bool m_timedOut = false;
};

} // namespace AgentWork
