#pragma once

#include <QImage>
#include <QTimer>
#include <QWidget>

class QPlainTextEdit;

// Zoomed-out rendering of the whole document, like VS Code's minimap.
// Click or drag to scroll; the translucent slider shows the visible region.
class Minimap : public QWidget
{
	Q_OBJECT

public:
	explicit Minimap(QPlainTextEdit *editor);
	void scheduleRender();

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	void render();
	int scrollOffset() const;
	void scrollTo(int y);

	QPlainTextEdit *m_editor;
	QImage m_image;
	QTimer m_timer;
	bool m_dragging = false;
	bool m_hover = false;
	int m_lineHeight = 2;
};
