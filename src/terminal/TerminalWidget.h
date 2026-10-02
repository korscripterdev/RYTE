#pragma once

#include <QElapsedTimer>
#include <QPointer>
#include <QWidget>

class Pty;
class SimpleTerminal;
class TerminalView;

// One terminal in the panel. Normally a real pseudo terminal (ConPTY on
// Windows, forkpty on macOS) drawn by TerminalView, running either:
//  - an interactive shell (New Terminal), with shell integration for zsh, bash
//    and PowerShell so RYTE knows the folder and when commands finish, or
//  - one command (runCommand: tasks, Run, build), which reports its exit code;
//    afterwards the terminal is reused by the next command, and a key starts a shell.
// With terminal.integrated.mode = "simple" the old line-based runner is used instead.
class TerminalWidget : public QWidget
{
	Q_OBJECT

public:
	explicit TerminalWidget(QWidget *parent = nullptr);
	~TerminalWidget() override;

	void setWorkingDirectory(const QString &dir);
	QString workingDirectory() const;
	void runCommand(const QString &command, const QString &cwd = QString());
	bool isBusy() const;
	// True when runCommand would not interrupt an interactive shell.
	bool canRunCommand() const;
	void stop();
	void clear();
	void focusInput();
	bool sendInput(const QString &text);
	QString currentCommand() const;
	// Output of the last command run with runCommand (plain text, for problem matchers).
	QString lastCommandOutput() const { return m_lastOutput; }
	QString title() const { return m_title; }
	void startShell();

signals:
	void commandFinished(const QString &command, int exitCode);
	void titleChanged(const QString &title);
	void openFileRequested(const QString &path, int line, int column);
	void openUrlRequested(const QString &url);

protected:
	void showEvent(QShowEvent *event) override;

private:
	enum class Session { None, Shell, Command };
	bool startSession(Session kind, const QString &command);
	void sessionFinished(int exitCode);
	void showContextMenu(const QPoint &globalPos);
	QString captureOutput() const;

	TerminalView *m_view = nullptr;
	SimpleTerminal *m_simple = nullptr;
	Pty *m_pty = nullptr;
	Session m_session = Session::None;
	QString m_cwd;
	QString m_command;      // command session: what runs
	QString m_shellCommand; // shell session: the command line the shell is running (integration)
	bool m_shellRunning = false;
	QString m_lastOutput;
	int m_outputStart = 0;  // first line of the command's output
	QElapsedTimer m_timer;
	QString m_title;
	bool m_reservedForCommand = false;
};
