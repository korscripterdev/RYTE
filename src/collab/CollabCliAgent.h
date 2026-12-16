#pragma once
#include "ai/AgentWorkspaceData.h"
#include <QTemporaryDir>

// Local-only adapter for the same official CLI runner used by AgentWorkspace.
// No executable path, environment or login data is accepted from collaboration messages.
class CollabCliAgent : public QObject
{
	Q_OBJECT
public:
	explicit CollabCliAgent(QObject *parent = nullptr);
	static QStringList arguments(const QString &backend, const QString &model);
	bool start(const QString &program, const QString &backend, const QString &model, const QString &prompt,
			   QString *error);
	bool busy() const { return m_runner.busy(); }
	void stop();
signals:
	void delta(const QString &text);
	void finished(bool success, bool stopped, const QString &text, const QString &error);

private:
	QTemporaryDir m_folder;
	AgentWork::Runner m_runner;
};
