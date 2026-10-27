#pragma once

#include <QFrame>
#include <QTextCursor>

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
	// Where the user dragged the bar, relative to its usual place (kept per file).
	QPoint userOffset() const { return m_offset; }

	void selectAllMatches(); // a cursor on every match (Alt+Enter)
	void copyMatches(bool wholeLines);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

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
	QToolButton *m_preserveCase;
	QToolButton *m_inSelection;
	QTextCursor m_scope; // "find in selection": the range searched
	QPoint m_offset;
	QPoint m_dragStart;
	bool m_dragging = false;
	bool inScope(const QTextCursor &match) const;
	QList<QPair<int, int>> matches() const; // start, end of every match (in scope)
	void remember() const;
	QString replacementFor(const QString &matched) const;
};
