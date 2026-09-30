#pragma once

#include <QFrame>

class QToolButton;

// Floating debug controls shown at the top of the window during a session.
class DebugToolbar : public QFrame
{
	Q_OBJECT

public:
	explicit DebugToolbar(QWidget *host);
	void reposition();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;

private:
	void refresh();
	QToolButton *button(const QString &icon, const QString &tip);

	QToolButton *m_continue;
	QToolButton *m_stepOver;
	QToolButton *m_stepInto;
	QToolButton *m_stepOut;
	QToolButton *m_restart;
	QToolButton *m_stop;
	QPoint m_dragOffset;
	int m_userX = -1;
};
