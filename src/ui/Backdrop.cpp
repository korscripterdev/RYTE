#include "ui/Backdrop.h"

#include "theme/ThemeManager.h"

#include <QPainter>

Backdrop::Backdrop(QWidget *parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("Backdrop"));
	setAttribute(Qt::WA_StyledBackground, false);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &Backdrop::reload);
	reload();
}

void Backdrop::reload()
{
	const QString path = RYTE_THEME.theme().backgroundImage;
	if (path != m_imagePath) {
		m_imagePath = path;
		m_image = path.isEmpty() ? QPixmap() : QPixmap(path);
	}
	update();
}

void Backdrop::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.fillRect(rect(), t.color("background"));
	if (m_image.isNull() || t.backgroundOpacity <= 0.0) {
		return;
	}
	p.setOpacity(t.backgroundOpacity);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	const QSizeF img = m_image.size();
	const QSizeF area = size();
	if (t.backgroundMode == QLatin1String("tile")) {
		p.drawTiledPixmap(rect(), m_image);
		return;
	}
	QSizeF target = img;
	if (t.backgroundMode == QLatin1String("cover")) {
		target = img.scaled(area, Qt::KeepAspectRatioByExpanding);
	} else if (t.backgroundMode == QLatin1String("contain")) {
		target = img.scaled(area, Qt::KeepAspectRatio);
	} else if (t.backgroundMode == QLatin1String("stretch")) {
		target = area;
	}
	const QRectF r(QPointF((area.width() - target.width()) / 2, (area.height() - target.height()) / 2), target);
	p.drawPixmap(r, m_image, QRectF(QPointF(0, 0), img));
}
