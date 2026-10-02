#pragma once

#include <QProcess>
#include <QTextCharFormat>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

// Fallback terminal (terminal.integrated.mode = "simple"): a command runner with a shell-like prompt. Each command runs in its own shell
// process, so builds and scripts stream their output (with ANSI colors) here.
class SimpleTerminal : public QWidget
{
	Q_OBJECT

public:
	explicit SimpleTerminal(QWidget *parent = nullptr);

	void setWorkingDirectory(const QString &dir);
	QString workingDirectory() const { return m_cwd; }
	void runCommand(const QString &command, const QString &cwd = QString());
	bool isBusy() const;
	void stop();
	void clear();
	void focusInput();
	// Sends a line of input to the running program (e.g. code to a Python REPL).
	bool sendInput(const QString &text);
	QString currentCommand() const { return isBusy() ? m_currentCommand : QString(); }
	QString lastCommandOutput() const;

signals:
	void commandFinished(const QString &command, int exitCode);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void submit();
	void appendAnsi(const QString &text);
	QString decodeOutput(const QByteArray &bytes);
	void appendLine(const QString &text, const QColor &color);
	void updatePrompt();
	void applyTheme();
	void applySettings();
	QByteArray encodeInput(const QString &text) const;
	QColor ansiColor(int code, bool bright) const;

	QPlainTextEdit *m_output;
	QLineEdit *m_input;
	QLabel *m_prompt;
	QToolButton *m_stop;
	QProcess *m_process = nullptr;
	QString m_cwd;
	QString m_currentCommand;
	QStringList m_history;
	int m_historyIndex = -1;
	QTextCharFormat m_format;
	QString m_pendingEscape;
	QByteArray m_pendingBytes;
	int m_outputStartBlock = 0;
};
