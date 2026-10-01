#include "editor/ImageViewer.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QFileInfo>
#include <QPainter>
#include <QWheelEvent>

ImageViewer::ImageViewer(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
{
	reload();
}

QString ImageViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void ImageViewer::reload()
{
	m_image = QPixmap(m_path);
	m_zoom = Settings::boolValue("imageViewer.fitOnOpen") ? -1 : 1.0;
	update();
}

void ImageViewer::wheelEvent(QWheelEvent *event)
{
	if (m_image.isNull()) {
		return;
	}
	const qreal fit = qMin(1.0, qMin((width() - 40.0) / m_image.width(), (height() - 60.0) / m_image.height()));
	qreal zoom = m_zoom <= 0 ? fit : m_zoom;
	zoom *= event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
	m_zoom = qBound(0.05, zoom, 32.0);
	update();
}

void ImageViewer::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::SmoothPixmapTransform, Settings::boolValue("imageViewer.smoothScaling"));
	if (m_image.isNull()) {
		p.setPen(t.color("textMuted"));
		p.drawText(rect(), Qt::AlignCenter, tr("Cannot display this image"));
		return;
	}
	const qreal fit = qMin(1.0, qMin((width() - 40.0) / m_image.width(), (height() - 60.0) / m_image.height()));
	const qreal zoom = m_zoom <= 0 ? fit : m_zoom;
	const QSizeF size = QSizeF(m_image.size()) * zoom;
	const QRectF target(QPointF((width() - size.width()) / 2, (height() - 30 - size.height()) / 2), size);

	// Checkerboard for transparency.
	const int cell = 10;
	const bool checker = Settings::boolValue("imageViewer.checkerboard");
	p.save();
	p.setClipRect(target);
	for (int y = int(target.top()); checker && y < target.bottom(); y += cell) {
		for (int x = int(target.left()); x < target.right(); x += cell) {
			const bool dark = ((x - int(target.left())) / cell + (y - int(target.top())) / cell) % 2;
			p.fillRect(QRect(x, y, cell, cell), dark ? t.color("surfaceAlt") : t.color("hover"));
		}
	}
	p.restore();
	p.drawPixmap(target.toRect(), m_image);

	p.setPen(t.color("textMuted"));
	p.drawText(QRect(0, height() - 28, width(), 24), Qt::AlignCenter,
		QStringLiteral("%1 × %2  ·  %3%").arg(m_image.width()).arg(m_image.height()).arg(qRound(zoom * 100)));
}
