#pragma once

#include "ai/AgentWorkspaceData.h"
#include "editor/EditorTab.h"

#include <QHash>
#include <QPointer>
#include <QQueue>
#include <QSet>

class QComboBox;
class QDialog;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTreeWidget;
class AgentChanges;
class ReadableBrowser;

class AgentWorkspace : public EditorTab
{
	Q_OBJECT
public:
	explicit AgentWorkspace(const QString &folder, QWidget *parent = nullptr);
	~AgentWorkspace() override;
	QString title() const override { return tr("AI Workspace"); }
	QString iconName() const override { return QStringLiteral("sparkle"); }
	QString folder() const { return m_folder; }
	bool isModified() const override { return m_runner.busy(); }
	bool save() override;

signals:
	// Opens the diff editor: the file before the agents on the left, the file now on the right.
	void diffRequested(const QString &title, const QString &leftLabel, const QString &leftText, const QString &path, bool exists);

private:
	// stage starts a discussion round ("1", "2" or "final"); team marks a job the team run queued, not the user.
	struct Job { AgentWork::Agent agent; QString request; QString stage = {}; bool team = false; };
	AgentWork::Agent *selected();
	void load();
	void rebuildList();
	void selectAgent();
	void updateAgent();
	void refreshState();
	void render();
	void addAgent();
	void removeAgent();
	void moveAgent(int direction);
	void enqueue(bool all, const QString &message = QString());
	void runNext();
	void stop();
	void append(const QString &agentId, const QString &speaker, const QString &text);
	void connectAccount();
	void probe(const QString &backend);
	void forwardResult();
	QString storagePath() const;
	QString nameFor(const QString &id) const;
	void showError(const QString &text);

	QString m_folder;
	QList<AgentWork::Agent> m_agents;
	QList<AgentWork::Entry> m_history;
	QHash<QString, QString> m_states;
	QHash<QString, QString> m_connections;
	QSet<QString> m_needsLogin;
	QHash<QString, QPointer<QProcess>> m_probes;
	QQueue<Job> m_queue;
	AgentWork::Runner m_runner;
	QString m_activeId;
	QString m_activeStage;
	qint64 m_watchedAgent = 0; // the running agent whose stray windows AgentDisplay moves out of sight
	bool m_watchedAllowRun = false; // whether the current job may run programs (so its windows are caught)
	QList<AgentWork::Agent> m_crew; // the team of the current run, for queueing the work after the assignment step
	QString m_topic;
	QString m_live;
	QString m_activity;
	bool m_loading = false;
	bool m_closing = false;
	QPointer<QDialog> m_login;
	QTimer m_renderTimer;
	QTimer m_saveTimer;

	QTreeWidget *m_list;
	QLineEdit *m_name;
	QLineEdit *m_role;
	QComboBox *m_backend;
	QComboBox *m_model;
	QComboBox *m_access;
	QPlainTextEdit *m_objective;
	QPlainTextEdit *m_task;
	QPlainTextEdit *m_input;
	QLabel *m_connection;
	QLabel *m_status;
	QLabel *m_empty;
	QPushButton *m_start;
	QPushButton *m_stop;
	QPushButton *m_run;
	QPushButton *m_connect;
	QPushButton *m_send;
	QPushButton *m_teamSend;
	QPushButton *m_forward;
	QPushButton *m_remove;
	QPushButton *m_add;
	QPushButton *m_up;
	QPushButton *m_down;
	QTabWidget *m_tabs;
	QWidget *m_composer;
	ReadableBrowser *m_chat;
	ReadableBrowser *m_team;
	AgentChanges *m_changes;
};
