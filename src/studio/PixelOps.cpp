#include "studio/PixelOps.h"

#include <QList>
#include <QPainter>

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

QList<QPoint> brush(const QList<QPoint> &points, int size)
{
	if (size <= 1) {
		return points;
	}
	QList<QPoint> out;
	out.reserve(points.size() * size * size);
	const int from = -(size - 1) / 2;
	for (const QPoint &p : points) {
		for (int dy = 0; dy < size; ++dy) {
			for (int dx = 0; dx < size; ++dx) {
				out << QPoint(p.x() + from + dx, p.y() + from + dy);
			}
		}
	}
	return out;
}

void clear(QImage &image, QRect area)
{
	area &= image.rect();
	for (int y = area.top(); y <= area.bottom(); ++y) {
		for (int x = area.left(); x <= area.right(); ++x) {
			image.setPixel(x, y, qRgba(0, 0, 0, 0));
		}
	}
}

void flip(QImage &image, QRect area, bool horizontal)
{
	area &= image.rect();
	const QImage part = image.copy(area); // by hand: QImage::flipped needs Qt 6.9, RYTE builds with 6.7
	for (int y = 0; y < part.height(); ++y) {
		for (int x = 0; x < part.width(); ++x) {
			const int sx = horizontal ? part.width() - 1 - x : x;
			const int sy = horizontal ? y : part.height() - 1 - y;
			image.setPixel(area.left() + x, area.top() + y, part.pixel(sx, sy));
		}
	}
}

bool rotate90(QImage &image, QRect area)
{
	area &= image.rect();
	if (area.isEmpty() || area.width() != area.height()) {
		return false;
	}
	const QImage part = image.copy(area);
	const int n = area.width();
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			// Clockwise: the left column becomes the top row.
			image.setPixel(area.left() + n - 1 - y, area.top() + x, part.pixel(x, y));
		}
	}
	return true;
}

void stamp(QImage &image, const QImage &source, QPoint at)
{
	QPainter p(&image);
	p.drawImage(at, source);
}

} // namespace PixelOps
