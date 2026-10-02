#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>

// A pseudo terminal with a child process: forkpty() on macOS / Linux and
// ConPTY (Windows 10 1809+) on Windows. Output arrives as raw VT bytes (UTF-8).
class Pty : public QObject
{
	Q_OBJECT

public:
	explicit Pty(QObject *parent = nullptr);
	~Pty() override;

	static bool isSupported(); // false on Windows without ConPTY

	bool start(const QString &program, const QStringList &arguments, const QString &workingDirectory, const QProcessEnvironment &environment, int columns,
		int rows);
	bool isRunning() const { return m_running; }
	qint64 pid() const { return m_pid; }
	void write(const QByteArray &data);
	void resize(int columns, int rows);
	// Interrupt (Ctrl+C), then terminate the whole process tree.
	void terminate();
	// A program other than the shell runs in the foreground (unix; always false on Windows).
	bool hasForegroundJob() const;
	QString errorString() const { return m_error; }

signals:
	void dataReceived(const QByteArray &data);
	void finished(int exitCode);

private:
	void handleExit(int exitCode);

	bool m_running = false;
	qint64 m_pid = 0;
	QString m_error;
	struct Private;
	Private *d = nullptr;
};
