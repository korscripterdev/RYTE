#pragma once

#include "editor/EditorTab.h"

#include <QImage>
#include <QPixmap>
#include <QPointF>

class QMovie;
class QVariantAnimation;
class QSvgRenderer;

// Image tab: smooth zoom toward the mouse, sharp pixels and a pixel grid when
// zoomed in far, Space+drag (or middle-drag) to pan, click / Alt+click to zoom.
// Animated images (GIF, WebP, APNG) play, with pause and frame stepping.
class ImageViewer : public EditorTab
{
	Q_OBJECT

public:
	explicit ImageViewer(const QString &filePath, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	void reload() override;

	void zoomIn();
	void zoomOut();
	void zoomToFit();
	void zoomToActualSize();
	bool isSvg() const { return m_svg != nullptr; }
	bool isAnimated() const { return m_movie != nullptr; }
	void togglePlayback();
	void stepFrame(int delta);

signals:
	void openAsCodeRequested(const QString &path);

protected:
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void keyReleaseEvent(QKeyEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;

private:
	qreal fitScale() const;
	QPointF viewCenter() const;
	QPointF imageToView(const QPointF &p) const;
	QPointF viewToImage(const QPointF &p) const;
	void zoomAt(qreal targetScale, const QPointF &anchorView, bool animate = true);
	void setScaleAround(qreal scale, const QPointF &anchorView, const QPointF &anchorImage);
	void clampCenter();
	void updateCursorShape();
	QRect playButtonRect() const;
	void showFrame();

	QString m_path;
	QImage m_image;
	QPixmap m_pixmap;
	qreal m_scale = 1.0;
	QPointF m_center;        // image coordinate shown at the middle of the view
	bool m_fit = true;       // follow the window size until the user zooms
	QVariantAnimation *m_zoomAnimation = nullptr;
	qreal m_zoomFrom = 1.0;
	qreal m_zoomTo = 1.0;
	QPointF m_anchorView;
	QPointF m_anchorImage;
	bool m_spaceHeld = false;
	bool m_panning = false;
	bool m_pressed = false;
	bool m_dragged = false;
	QPointF m_pressPos;
	QPointF m_lastPos;
	QPointF m_mouse{ -1, -1 };
	QPixmap m_checker;
	QSvgRenderer *m_svg = nullptr; // vector images are drawn sharp at every zoom
	QMovie *m_movie = nullptr;     // animated images
	bool m_spaceUsed = false;      // Space was held for panning, so releasing it doesn't pause
};
