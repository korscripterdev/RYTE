#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QProcess>
#include <QProcessEnvironment>

// Runs notebook cells in one long-lived Python process, so variables stay between cells.
// RYTE ships its own small kernel (a Python script that speaks JSON lines over stdin and
// stdout), so the notebook runs with any Python 3 interpreter; Jupyter does not need to be
// installed. Cells run one at a time in the order they were sent.
class NotebookKernel : public QObject
{
	Q_OBJECT

public:
	explicit NotebookKernel(QObject *parent = nullptr);
	~NotebookKernel() override;

	// env: the environment with the interpreter activated (PythonEnv::activate).
	void setInterpreter(const QString &python, const QString &workingDir, const QProcessEnvironment &env);
	QString interpreter() const { return m_python; }
	// Queues code and returns its id (the kernel starts on the first call).
	int execute(const QString &code);
	void sendInput(const QString &text);
	// Stops the running cell with KeyboardInterrupt and drops the queued ones. On Windows,
	// where a console process cannot be sent Ctrl+C from here, this restarts the kernel.
	void interrupt();
	void restart(); // a fresh process: every variable is gone
	void shutdown();
	bool isRunning() const { return m_process && m_process->state() != QProcess::NotRunning; }
	bool isBusy() const { return m_current >= 0; }
	int currentId() const { return m_current; }

	static QByteArray script();

signals:
	void output(int id, const QJsonObject &output);   // an nbformat output object
	void finished(int id, int executionCount, bool ok); // executionCount is -1 when it never ran
	void inputRequested(int id, const QString &prompt);
	void busyChanged(bool busy);
	void failed(const QString &message);

private:
	void start();
	void sendNext();
	void readStdout();
	void readStderr();
	void dropQueue();
	void onExit();

	QProcess *m_process = nullptr;
	QString m_python;
	QString m_workingDir;
	QProcessEnvironment m_env;
	QByteArray m_buffer;
	QList<QPair<int, QString>> m_queue;
	int m_current = -1;
	int m_nextId = 1;
	bool m_stopping = false;
};
