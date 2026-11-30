#pragma once

#include <QWidget>

class CommandSystem;
class QCompleter;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QStringListModel;

// The Command Console (View > Command Console): type COMMAND.… lines, see results, history and
// errors. Lives in the bottom panel, or in its own window (also over a modal dialog).
class CommandConsole : public QWidget
{
	Q_OBJECT

public:
	explicit CommandConsole(QWidget *parent = nullptr);
	void setSystem(CommandSystem *system);
	void focusInput();
	void print(const QString &text, int kind); // 0 the typed line, 1 a result, 2 an error
	void clear();
	void setInput(const QString &text);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void submit();
	void validate(const QString &text);
	void render();
	struct Entry {
		QString text;
		int kind;
	};
	void paint(const Entry &e);

	CommandSystem *m_system = nullptr;
	QPlainTextEdit *m_output;
	QLineEdit *m_filter;
	QLineEdit *m_input;
	QLabel *m_status;
	QCompleter *m_completer;
	QStringListModel *m_model;
	QList<Entry> m_entries;
	QStringList m_block; // lines between BEGIN and END
	bool m_inBlock = false;
	int m_historyIndex = -1;
};
