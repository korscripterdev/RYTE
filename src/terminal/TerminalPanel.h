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
	bool isBusy() const;
	void stop();
	void clear();
	void focusInput();
	bool sendInput(const QString &text);
	QString currentCommand() const;

signals:
	void commandFinished(const QString &command, int exitCode);
	// The same, with the command's output as plain text (for problem matchers).
	void commandCompleted(const QString &command, int exitCode, const QString &output);
	void openFileRequested(const QString &path, int line, int column);
	void openUrlRequested(const QString &url);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	struct Entry
	{
		QPointer<TerminalWidget> terminal;
		QPointer<QSplitter> group;
		QString name;
	};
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
};
