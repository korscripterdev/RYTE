#pragma once

#include <QPointer>
#include <QSize>
#include <QString>
#include <QWidget>

// A small handle in the bottom-right corner of a popup (command palette, recent locations,
// changed files …) that resizes the popup itself, not the main window like QSizeGrip
// does for child widgets. The size is remembered under a key for the next time.
class PopupGrip : public QWidget
{
	Q_OBJECT

public:
	// Adds a grip to popup; the size dragged to is stored as "popups/<key>".
	static PopupGrip *attach(QWidget *popup, const QString &key);
	// The size remembered for key, or fallback; bounded to fit in within (when valid).
	static QSize remembered(const QString &key, const QSize &fallback, const QSize &within = QSize());

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	PopupGrip(QWidget *popup, const QString &key);
	void place();

	QPointer<QWidget> m_popup;
	QString m_key;
	QPoint m_pressGlobal;
	QSize m_pressSize;
	bool m_dragging = false;
};
