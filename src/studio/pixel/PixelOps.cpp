#include "studio/pixel/PixelOps.h"

#include <QList>
#include <QPainter>
#include <QRadialGradient>
#include <QTransform>

#include <cmath>
#include <functional>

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

namespace {

// Runs a pixel function over the region, writing back only the region's pixels.
void inRegion(QImage &image, const QRegion &area, const std::function<void(QImage &)> &edit)
{
	const QRegion region = area & image.rect();
	if (region.isEmpty()) {
		return;
	}
	const QRect box = region.boundingRect();
	QImage part = image.copy(box);
	edit(part);
	for (const QRect &r : region) {
		for (int y = r.top(); y <= r.bottom(); ++y) {
			for (int x = r.left(); x <= r.right(); ++x) {
				image.setPixel(x, y, part.pixel(x - box.left(), y - box.top()));
			}
		}
	}
}

QImage flipped(const QImage &part, bool horizontal)
{
	// By hand: QImage::flipped needs Qt 6.9, RYTE builds with 6.7.
	QImage out(part.size(), part.format());
	for (int y = 0; y < part.height(); ++y) {
		for (int x = 0; x < part.width(); ++x) {
			out.setPixel(x, y, part.pixel(horizontal ? part.width() - 1 - x : x, horizontal ? y : part.height() - 1 - y));
		}
	}
	return out;
}

// Lift the region off, change it, put it back centred where it was.
QRect replaceRegion(QImage &image, const QRegion &area, const std::function<QImage(const QImage &)> &change)
{
	const QRegion region = area & image.rect();
	if (region.isEmpty()) {
		return QRect();
	}
	const QRect box = region.boundingRect();
	const QImage changed = change(extract(image, region));
	clear(image, region);
	// Centred on the old box (an odd difference leans to the top-left).
	const QPoint corner = box.topLeft() + QPoint((box.width() - changed.width()) / 2, (box.height() - changed.height()) / 2);
	stamp(image, changed, corner);
	return QRect(corner, changed.size()) & image.rect();
}

} // namespace

void clear(QImage &image, const QRegion &area)
{
	for (const QRect &r : area & image.rect()) {
		for (int y = r.top(); y <= r.bottom(); ++y) {
			for (int x = r.left(); x <= r.right(); ++x) {
				image.setPixel(x, y, qRgba(0, 0, 0, 0));
			}
		}
	}
}

QImage extract(const QImage &image, const QRegion &area)
{
	const QRegion region = area & image.rect();
	const QRect box = region.boundingRect();
	QImage out = blank(box.width(), box.height());
	for (const QRect &r : region) {
		for (int y = r.top(); y <= r.bottom(); ++y) {
			for (int x = r.left(); x <= r.right(); ++x) {
				out.setPixel(x - box.left(), y - box.top(), image.pixel(x, y));
			}
		}
	}
	return out;
}

void flip(QImage &image, const QRegion &area, bool horizontal)
{
	replaceRegion(image, area, [horizontal](const QImage &part) { return flipped(part, horizontal); });
}

void rotate90(QImage &image, const QRegion &area)
{
	replaceRegion(image, area, [](const QImage &part) {
		QImage out = blank(part.height(), part.width());
		for (int y = 0; y < part.height(); ++y) {
			for (int x = 0; x < part.width(); ++x) {
				out.setPixel(part.height() - 1 - y, x, part.pixel(x, y)); // clockwise: the left column becomes the top row
			}
		}
		return out;
	});
}

QRect transform(QImage &image, const QRegion &area, double scale, double angle, bool smooth)
{
	scale = qBound(0.01, scale, 20.0);
	return replaceRegion(image, area, [=](const QImage &part) {
		QTransform t;
		t.rotate(angle);
		t.scale(scale, scale);
		return part.transformed(t, smooth ? Qt::SmoothTransformation : Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32);
	});
}

void stamp(QImage &image, const QImage &source, QPoint at)
{
	QPainter p(&image);
	p.drawImage(at, source);
}

QRegion colorRegion(const QImage &image, QPoint start, int tolerance, bool contiguous)
{
	if (!image.rect().contains(start)) {
		return QRegion();
	}
	const QRgb seed = image.pixel(start);
	const auto like = [&](QRgb c) {
		return qAbs(qRed(c) - qRed(seed)) <= tolerance && qAbs(qGreen(c) - qGreen(seed)) <= tolerance && qAbs(qBlue(c) - qBlue(seed)) <= tolerance
			&& qAbs(qAlpha(c) - qAlpha(seed)) <= tolerance;
	};
	QList<bool> mask(qsizetype(image.width()) * image.height(), false);
	const auto at = [&](int x, int y) -> bool & { return mask[qsizetype(y) * image.width() + x]; };
	if (contiguous) {
		QList<QPoint> stack { start };
		while (!stack.isEmpty()) {
			const QPoint p = stack.takeLast();
			if (!image.rect().contains(p) || at(p.x(), p.y()) || !like(image.pixel(p))) {
				continue;
			}
			at(p.x(), p.y()) = true;
			stack << QPoint(p.x() + 1, p.y()) << QPoint(p.x() - 1, p.y()) << QPoint(p.x(), p.y() + 1) << QPoint(p.x(), p.y() - 1);
		}
	} else {
		for (int y = 0; y < image.height(); ++y) {
			for (int x = 0; x < image.width(); ++x) {
				at(x, y) = like(image.pixel(x, y));
			}
		}
	}
	// One rectangle per run of a row: already in the y-x banded order QRegion wants.
	QList<QRect> runs;
	for (int y = 0; y < image.height(); ++y) {
		for (int x = 0; x < image.width();) {
			if (!at(x, y)) {
				++x;
				continue;
			}
			const int from = x;
			while (x < image.width() && at(x, y)) {
				++x;
			}
			runs << QRect(from, y, x - from, 1);
		}
	}
	QRegion region;
	region.setRects(runs.constData(), int(runs.size()));
	return region;
}

void softLine(QImage &image, QPointF a, QPointF b, double diameter, const QColor &color, double hardness)
{
	const double radius = qMax(0.5, diameter / 2);
	QPainter p(&image);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	QColor edge = color;
	edge.setAlpha(0);
	// Dabs a quarter of the radius apart: a smooth line without stacking up too much paint.
	const double length = std::hypot(b.x() - a.x(), b.y() - a.y());
	const int steps = qMax(1, int(length / qMax(0.5, radius / 2)));
	for (int i = 0; i <= steps; ++i) {
		const QPointF c = a + (b - a) * (double(i) / steps) + QPointF(0.5, 0.5);
		QRadialGradient g(c, radius);
		g.setColorAt(0, color);
		g.setColorAt(qBound(0.0, hardness, 0.99), color);
		g.setColorAt(1, edge);
		p.setBrush(g);
		p.drawEllipse(c, radius, radius);
	}
}

void adjust(QImage &image, const QRegion &area, int brightness, int contrast, int saturation)
{
	const double c = (100.0 + qBound(-100, contrast, 100)) / 100.0;
	const double factor = c * c; // gentle near 0, strong at the ends
	const int b = qBound(-100, brightness, 100) * 255 / 100;
	const double s = (100.0 + qBound(-100, saturation, 100)) / 100.0;
	inRegion(image, area, [=](QImage &part) {
		for (int y = 0; y < part.height(); ++y) {
			for (int x = 0; x < part.width(); ++x) {
				const QRgb px = part.pixel(x, y);
				double rgb[3] = { double(qRed(px)), double(qGreen(px)), double(qBlue(px)) };
				const double gray = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
				for (double &v : rgb) {
					v = gray + (v - gray) * s;			  // saturation
					v = (v - 127.5) * factor + 127.5 + b; // contrast, brightness
				}
				part.setPixel(x, y, qRgba(qBound(0, qRound(rgb[0]), 255), qBound(0, qRound(rgb[1]), 255), qBound(0, qRound(rgb[2]), 255), qAlpha(px)));
			}
		}
	});
}

void invert(QImage &image, const QRegion &area)
{
	inRegion(image, area, [](QImage &part) {
		for (int y = 0; y < part.height(); ++y) {
			for (int x = 0; x < part.width(); ++x) {
				const QRgb px = part.pixel(x, y);
				part.setPixel(x, y, qRgba(255 - qRed(px), 255 - qGreen(px), 255 - qBlue(px), qAlpha(px)));
			}
		}
	});
}

void grayscale(QImage &image, const QRegion &area)
{
	adjust(image, area, 0, 0, -100);
}

void blur(QImage &image, const QRegion &area, int radius)
{
	radius = qBound(1, radius, 32);
	// Read from the whole image so the edge of the region blends with what is around it.
	const QImage source = image;
	const QRect box = (area & image.rect()).boundingRect();
	inRegion(image, area, [&](QImage &part) {
		for (int y = 0; y < part.height(); ++y) {
			for (int x = 0; x < part.width(); ++x) {
				long sum[4] = { 0, 0, 0, 0 };
				int n = 0;
				for (int dy = -radius; dy <= radius; ++dy) {
					for (int dx = -radius; dx <= radius; ++dx) {
						const QPoint q(box.left() + x + dx, box.top() + y + dy);
						if (!source.rect().contains(q)) {
							continue;
						}
						const QRgb px = source.pixel(q);
						sum[0] += qRed(px);
						sum[1] += qGreen(px);
						sum[2] += qBlue(px);
						sum[3] += qAlpha(px);
						++n;
					}
				}
				part.setPixel(x, y, qRgba(int(sum[0] / n), int(sum[1] / n), int(sum[2] / n), int(sum[3] / n)));
			}
		}
	});
}

} // namespace PixelOps
