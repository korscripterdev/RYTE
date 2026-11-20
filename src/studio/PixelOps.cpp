#include "studio/PixelOps.h"

#include <QList>

namespace PixelOps {

int floodFill(QImage &image, QPoint start, QRgb color)
{
	if (!image.rect().contains(start)) {
		return 0;
	}
	const QRgb target = image.pixel(start);
	if (target == color) {
		return 0;
	}
	int changed = 0;
	QList<QPoint> stack { start };
	while (!stack.isEmpty()) {
		const QPoint p = stack.takeLast();
		if (!image.rect().contains(p) || image.pixel(p) != target) {
			continue;
		}
		image.setPixel(p, color);
		++changed;
		stack << QPoint(p.x() + 1, p.y()) << QPoint(p.x() - 1, p.y()) << QPoint(p.x(), p.y() + 1) << QPoint(p.x(), p.y() - 1);
	}
	return changed;
}

QList<QPoint> line(QPoint a, QPoint b)
{
	QList<QPoint> out;
	int x0 = a.x(), y0 = a.y();
	const int x1 = b.x(), y1 = b.y();
	const int dx = qAbs(x1 - x0), sx = x0 < x1 ? 1 : -1;
	const int dy = -qAbs(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	for (;;) {
		out << QPoint(x0, y0);
		if (x0 == x1 && y0 == y1) {
			break;
		}
		const int e2 = 2 * err;
		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
	return out;
}

void plot(QImage &image, const QList<QPoint> &points, QRgb color, bool mirror)
{
	for (const QPoint &p : points) {
		if (image.rect().contains(p)) {
			image.setPixel(p, color);
		}
		const QPoint m(image.width() - 1 - p.x(), p.y());
		if (mirror && image.rect().contains(m)) {
			image.setPixel(m, color);
		}
	}
}

QImage blank(int width, int height)
{
	QImage image(qBound(1, width, 4096), qBound(1, height, 4096), QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	return image;
}

} // namespace PixelOps
