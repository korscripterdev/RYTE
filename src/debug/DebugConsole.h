#pragma once

#include <QWidget>

class QLineEdit;
class QPlainTextEdit;

// Program output during a debug session plus a REPL that evaluates in the current frame.
class DebugConsole : public QWidget
{
	Q_OBJECT

public:
	explicit DebugConsole(QWidget *parent = nullptr);
	void clear();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void append(const QString &category, const QString &text);
	void submit();

	QPlainTextEdit *m_output;
	QLineEdit *m_input;
	QStringList m_history;
	int m_historyIndex = -1;
};
