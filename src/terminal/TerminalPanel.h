#pragma once

#include <QPointer>
#include <QWidget>

class QListWidget;
class QSplitter;
class QStackedWidget;
class QToolButton;
class TerminalWidget;

// Several terminals in the panel, like VS Code: New Terminal, Split Terminal
// (side by side in a group), a list to switch between them, rename and kill.
// The calls MainWindow makes go to the active terminal; a command arriving
// while that one is busy gets a new terminal so nothing is interrupted.
class TerminalPanel : public QWidget
{
	Q_OBJECT

public:
	explicit TerminalPanel(QWidget *parent = nullptr);

	TerminalWidget *active() const;
	TerminalWidget *newTerminal(bool split = false);
	void killActive();
	void renameActive();
	void focusNext(int step);

	// The active terminal's API.
	void setWorkingDirectory(const QString &dir);
	QString workingDirectory() const;
	void runCommand(const QString &command, const QString &cwd = QString(), bool clearFirst = false);
	// A terminal of its own, named `name`, running `command` in `cwd` (an AI agent, a server).
	TerminalWidget *runInNewTerminal(const QString &command, const QString &cwd, const QString &name);
	bool isBusy() const;
	void stop();
	void clear();
	void focusInput();
	bool sendInput(const QString &text);
	QString currentCommand() const;

	// A new terminal that starts in dir ("Open in Terminal" on a tab).
	TerminalWidget *newTerminalAt(const QString &dir);
	// The folder of the active editor: offers "cd" when an idle shell is somewhere else.
	void setSuggestedFolder(const QString &dir);
	// Scrolls the active terminal to the last line containing one of the texts and flashes it.
	bool revealText(const QStringList &needles);
	// Every terminal with its display name (running processes list).
	QList<QPair<QString, TerminalWidget *>> terminals() const;
	void showTerminal(TerminalWidget *terminal);
	// Commands of the active terminal (shell integration).
	bool scrollToCommand(int direction);
	void copyLastCommand(bool output);
	void showFind(); // find in the active terminal's output

signals:
	void commandFinished(const QString &command, int exitCode);
	// The same, with the command's output as plain text (for problem matchers).
	void commandCompleted(const QString &command, int exitCode, const QString &output);
	void openFileRequested(const QString &path, int line, int column);
	void openUrlRequested(const QString &url);
	void serverDetected(const QString &url);
	void busyChanged();
	void activeNameChanged(const QString &name);
	void commandTimed(const QString &command, int exitCode, qint64 ms);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	struct Entry
	{
		QPointer<TerminalWidget> terminal;
		QPointer<QSplitter> group;
		QString name;
		bool renamed = false; // named by the user: no automatic name
	};
	QString displayName(const Entry &e) const;
	void updateSuggestion();
	void setActive(TerminalWidget *terminal);
	void rebuildList();
	int indexOf(TerminalWidget *terminal) const;

	QStackedWidget *m_groups;
	QWidget *m_side;
	QListWidget *m_list;
	QList<Entry> m_entries;
	QPointer<TerminalWidget> m_active;
	QString m_cwd;
	int m_counter = 0;
	QToolButton *m_cdButton = nullptr;
	QString m_suggested;
};
