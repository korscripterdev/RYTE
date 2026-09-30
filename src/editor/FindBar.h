#pragma once

#include <QFrame>

class CodeEditor;
class QLineEdit;
class QLabel;
class QToolButton;

class FindBar : public QFrame
{
	Q_OBJECT

public:
	FindBar(CodeEditor *editor, QWidget *parent = nullptr);

	void open(bool replace);
	void close();

protected:
	void keyPressEvent(QKeyEvent *event) override;

private:
	void find(bool backwards);
	void replaceOne();
	void replaceAll();
	void refresh();

	CodeEditor *m_editor;
	QLineEdit *m_find;
	QLineEdit *m_replace;
	QWidget *m_replaceRow;
	QLabel *m_count;
	QToolButton *m_case;
	QToolButton *m_regex;
};
