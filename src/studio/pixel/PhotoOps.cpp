#include "studio/pixel/PhotoOps.h"

#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QtMath>

#include <algorithm>
#include <functional>
#include <cmath>
#include <vector>

namespace PhotoOps {

namespace {

// The region as a per-pixel mask over its bounding box (clipped to the image).
struct Mask {
	QRect rect;
	QImage bits; // Grayscale8, rect-sized; 255 inside
	bool in(int x, int y) const { return bits.constScanLine(y - rect.top())[x - rect.left()] != 0; }
};

Mask maskOf(const QImage &image, const QRegion &area)
{
	Mask m;
	const QRegion clipped = area.intersected(image.rect());
	m.rect = clipped.boundingRect();
	if (m.rect.isEmpty()) {
		return m;
	}
	m.bits = QImage(m.rect.size(), QImage::Format_Grayscale8);
	m.bits.fill(0);
	for (const QRect &r : clipped) {
		const QRect local = r.translated(-m.rect.topLeft());
		for (int y = local.top(); y <= local.bottom(); ++y) {
			memset(m.bits.scanLine(y) + local.left(), 255, size_t(local.width()));
		}
	}
	return m;
}

QImage &argb(QImage &image)
{
	if (image.format() != QImage::Format_ARGB32) {
		image = image.convertToFormat(QImage::Format_ARGB32);
	}
	return image;
}

// Per-pixel colour change through a function of (r, g, b) → (r, g, b); alpha stays.
template<typename F>
void mapPixels(QImage &image, const QRegion &area, F f)
{
	argb(image);
	const Mask m = maskOf(image, area);
	for (int y = m.rect.top(); y <= m.rect.bottom(); ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = m.rect.left(); x <= m.rect.right(); ++x) {
			if (!m.in(x, y)) continue;
			const QRgb p = line[x];
			int r = qRed(p), g = qGreen(p), b = qBlue(p);
			f(r, g, b);
			line[x] = qRgba(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255), qAlpha(p));
		}
	}
}

// A filtered copy of the whole image written back only inside the region.
void writeBack(QImage &image, const QImage &filtered, const QRegion &area)
{
	const Mask m = maskOf(image, area);
	const QImage f = filtered.format() == QImage::Format_ARGB32 ? filtered : filtered.convertToFormat(QImage::Format_ARGB32);
	for (int y = m.rect.top(); y <= m.rect.bottom(); ++y) {
		QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(y));
		const QRgb *src = reinterpret_cast<const QRgb *>(f.constScanLine(y));
		for (int x = m.rect.left(); x <= m.rect.right(); ++x) {
			if (m.in(x, y)) dst[x] = src[x];
		}
	}
}

int luma(int r, int g, int b)
{
	return (r * 299 + g * 587 + b * 114) / 1000;
}

// Gaussian blur of a premultiplied image, two passes (rows then columns).
QImage blurred(const QImage &src, double sigma)
{
	QImage img = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	if (sigma <= 0.05) {
		return img;
	}
	const int radius = qMax(1, int(std::ceil(sigma * 3)));
	std::vector<double> k(static_cast<size_t>(2 * radius + 1));
	double sum = 0;
	for (int i = -radius; i <= radius; ++i) {
		k[size_t(i + radius)] = std::exp(-(i * i) / (2 * sigma * sigma));
		sum += k[size_t(i + radius)];
	}
	for (double &v : k) v /= sum;
	const int w = img.width(), h = img.height();
	QImage tmp(img.size(), QImage::Format_ARGB32_Premultiplied);
	for (int pass = 0; pass < 2; ++pass) {
		const QImage &in = pass == 0 ? img : tmp;
		QImage &out = pass == 0 ? tmp : img;
		QImage source = in.copy();
		for (int y = 0; y < h; ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			for (int x = 0; x < w; ++x) {
				double a = 0, r = 0, g = 0, b = 0;
				for (int i = -radius; i <= radius; ++i) {
					const int sx = pass == 0 ? qBound(0, x + i, w - 1) : x;
					const int sy = pass == 0 ? y : qBound(0, y + i, h - 1);
					const QRgb p = reinterpret_cast<const QRgb *>(source.constScanLine(sy))[sx];
					const double c = k[size_t(i + radius)];
					a += qAlpha(p) * c;
					r += qRed(p) * c;
					g += qGreen(p) * c;
					b += qBlue(p) * c;
				}
				o[x] = qRgba(int(r + 0.5), int(g + 0.5), int(b + 0.5), int(a + 0.5));
			}
		}
	}
	return img.convertToFormat(QImage::Format_ARGB32);
}

// The part of the image a filter needs: the region's box grown by `margin`.
QRect workRect(const QImage &image, const QRegion &area, int margin)
{
	return area.intersected(image.rect()).boundingRect().adjusted(-margin, -margin, margin, margin).intersected(image.rect());
}

QImage filteredPart(const QImage &image, const QRegion &area, int margin, const std::function<QImage(const QImage &)> &filter, QPoint *offset)
{
	const QRect r = workRect(image, area, margin);
	*offset = r.topLeft();
	return filter(image.copy(r));
}

void applyPart(QImage &image, const QRegion &area, int margin, const std::function<QImage(const QImage &)> &filter)
{
	argb(image);
	QPoint off;
	const QImage part = filteredPart(image, area, margin, filter, &off);
	if (part.isNull()) return;
	QImage full = image.copy();
	QPainter p(&full);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.drawImage(off, part);
	p.end();
	writeBack(image, full, area);
}

} // namespace

void gaussianBlur(QImage &image, const QRegion &area, double sigma)
{
	applyPart(image, area, int(std::ceil(sigma * 3)) + 1, [sigma](const QImage &part) { return blurred(part, sigma); });
}

void unsharpMask(QImage &image, const QRegion &area, double amount, double radius, int thresholdValue)
{
	applyPart(image, area, int(std::ceil(radius * 3)) + 1, [=](const QImage &part) {
		const QImage soft = blurred(part, radius);
		QImage out = part.convertToFormat(QImage::Format_ARGB32);
		for (int y = 0; y < out.height(); ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			const QRgb *s = reinterpret_cast<const QRgb *>(soft.constScanLine(y));
			for (int x = 0; x < out.width(); ++x) {
				const QRgb a = o[x], b = s[x];
				int c[3] = { qRed(a), qGreen(a), qBlue(a) };
				const int d[3] = { qRed(a) - qRed(b), qGreen(a) - qGreen(b), qBlue(a) - qBlue(b) };
				if (std::abs(luma(d[0], d[1], d[2])) < thresholdValue) continue;
				for (int i = 0; i < 3; ++i) c[i] = qBound(0, int(c[i] + d[i] * amount), 255);
				o[x] = qRgba(c[0], c[1], c[2], qAlpha(a));
			}
		}
		return out;
	});
}

void addNoise(QImage &image, const QRegion &area, int amount, bool monochrome, quint32 seed)
{
	QRandomGenerator rng(seed);
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		const auto n = [&] { return int((rng.generateDouble() * 2 - 1) * amount); };
		if (monochrome) {
			const int v = n();
			r += v;
			g += v;
			b += v;
		} else {
			r += n();
			g += n();
			b += n();
		}
	});
}

void median(QImage &image, const QRegion &area, int radius)
{
	radius = qBound(1, radius, 8);
	applyPart(image, area, radius, [radius](const QImage &part) {
		const QImage src = part.convertToFormat(QImage::Format_ARGB32);
		QImage out = src;
		std::vector<int> rs, gs, bs;
		for (int y = 0; y < src.height(); ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			for (int x = 0; x < src.width(); ++x) {
				rs.clear();
				gs.clear();
				bs.clear();
				for (int dy = -radius; dy <= radius; ++dy) {
					const QRgb *line = reinterpret_cast<const QRgb *>(src.constScanLine(qBound(0, y + dy, src.height() - 1)));
					for (int dx = -radius; dx <= radius; ++dx) {
						const QRgb p = line[qBound(0, x + dx, src.width() - 1)];
						rs.push_back(qRed(p));
						gs.push_back(qGreen(p));
						bs.push_back(qBlue(p));
					}
				}
				const size_t mid = rs.size() / 2;
				std::nth_element(rs.begin(), rs.begin() + long(mid), rs.end());
				std::nth_element(gs.begin(), gs.begin() + long(mid), gs.end());
				std::nth_element(bs.begin(), bs.begin() + long(mid), bs.end());
				o[x] = qRgba(rs[mid], gs[mid], bs[mid], qAlpha(o[x]));
			}
		}
		return out;
	});
}

namespace {

QImage convolve3(const QImage &part, const int k[9], int divisor, int offset, bool gray)
{
	const QImage src = part.convertToFormat(QImage::Format_ARGB32);
	QImage out = src;
	for (int y = 0; y < src.height(); ++y) {
		QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
		for (int x = 0; x < src.width(); ++x) {
			int s[3] = { 0, 0, 0 };
			for (int dy = -1; dy <= 1; ++dy) {
				const QRgb *line = reinterpret_cast<const QRgb *>(src.constScanLine(qBound(0, y + dy, src.height() - 1)));
				for (int dx = -1; dx <= 1; ++dx) {
					const QRgb p = line[qBound(0, x + dx, src.width() - 1)];
					const int c = k[(dy + 1) * 3 + dx + 1];
					if (gray) {
						s[0] += luma(qRed(p), qGreen(p), qBlue(p)) * c;
					} else {
						s[0] += qRed(p) * c;
						s[1] += qGreen(p) * c;
						s[2] += qBlue(p) * c;
					}
				}
			}
			if (gray) {
				const int v = qBound(0, s[0] / divisor + offset, 255);
				o[x] = qRgba(v, v, v, qAlpha(o[x]));
			} else {
				o[x] = qRgba(qBound(0, s[0] / divisor + offset, 255), qBound(0, s[1] / divisor + offset, 255), qBound(0, s[2] / divisor + offset, 255), qAlpha(o[x]));
			}
		}
	}
	return out;
}

} // namespace

void emboss(QImage &image, const QRegion &area)
{
	static const int k[9] = { -2, -1, 0, -1, 1, 1, 0, 1, 2 };
	applyPart(image, area, 1, [](const QImage &part) { return convolve3(part, k, 1, 128, true); });
}

void edges(QImage &image, const QRegion &area)
{
	applyPart(image, area, 1, [](const QImage &part) {
		const QImage src = part.convertToFormat(QImage::Format_ARGB32);
		QImage out = src;
		const auto L = [&](int x, int y) {
			const QRgb p = reinterpret_cast<const QRgb *>(src.constScanLine(qBound(0, y, src.height() - 1)))[qBound(0, x, src.width() - 1)];
			return luma(qRed(p), qGreen(p), qBlue(p));
		};
		for (int y = 0; y < src.height(); ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			for (int x = 0; x < src.width(); ++x) {
				const int gx = -L(x - 1, y - 1) - 2 * L(x - 1, y) - L(x - 1, y + 1) + L(x + 1, y - 1) + 2 * L(x + 1, y) + L(x + 1, y + 1);
				const int gy = -L(x - 1, y - 1) - 2 * L(x, y - 1) - L(x + 1, y - 1) + L(x - 1, y + 1) + 2 * L(x, y + 1) + L(x + 1, y + 1);
				const int v = qBound(0, int(std::sqrt(double(gx * gx + gy * gy))), 255);
				o[x] = qRgba(v, v, v, qAlpha(o[x]));
			}
		}
		return out;
	});
}

void pixelate(QImage &image, const QRegion &area, int cell)
{
	cell = qMax(2, cell);
	argb(image);
	const Mask m = maskOf(image, area);
	for (int by = m.rect.top(); by <= m.rect.bottom(); by += cell) {
		for (int bx = m.rect.left(); bx <= m.rect.right(); bx += cell) {
			long r = 0, g = 0, b = 0, a = 0, n = 0;
			for (int y = by; y < qMin(by + cell, m.rect.bottom() + 1); ++y) {
				const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
				for (int x = bx; x < qMin(bx + cell, m.rect.right() + 1); ++x) {
					r += qRed(line[x]); g += qGreen(line[x]); b += qBlue(line[x]); a += qAlpha(line[x]); ++n;
				}
			}
			if (!n) continue;
			const QRgb avg = qRgba(int(r / n), int(g / n), int(b / n), int(a / n));
			for (int y = by; y < qMin(by + cell, m.rect.bottom() + 1); ++y) {
				QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
				for (int x = bx; x < qMin(bx + cell, m.rect.right() + 1); ++x) {
					if (m.in(x, y)) line[x] = avg;
				}
			}
		}
	}
}

void vignette(QImage &image, const QRegion &area, double amount, double size)
{
	argb(image);
	const Mask m = maskOf(image, area);
	const QPointF c = QRectF(m.rect).center();
	const double maxD = std::hypot(m.rect.width() / 2.0, m.rect.height() / 2.0);
	const double inner = qBound(0.0, size, 1.0);
	for (int y = m.rect.top(); y <= m.rect.bottom(); ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = m.rect.left(); x <= m.rect.right(); ++x) {
			if (!m.in(x, y)) continue;
			const double d = std::hypot(x - c.x(), y - c.y()) / qMax(1.0, maxD);
			double t = qBound(0.0, (d - inner) / qMax(0.01, 1 - inner), 1.0);
			t = t * t * (3 - 2 * t);
			const double f = amount >= 0 ? 1 - amount * t : 1;
			const double lift = amount < 0 ? -amount * t * 255 : 0;
			const QRgb p = line[x];
			line[x] = qRgba(qBound(0, int(qRed(p) * f + lift), 255), qBound(0, int(qGreen(p) * f + lift), 255), qBound(0, int(qBlue(p) * f + lift), 255), qAlpha(p));
		}
	}
}

void motionBlur(QImage &image, const QRegion &area, double angle, int distance)
{
	distance = qBound(1, distance, 200);
	const double dx = std::cos(qDegreesToRadians(angle)), dy = std::sin(qDegreesToRadians(angle));
	applyPart(image, area, distance, [=](const QImage &part) {
		const QImage src = part.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
		for (int y = 0; y < src.height(); ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			for (int x = 0; x < src.width(); ++x) {
				int r = 0, g = 0, b = 0, a = 0, n = 0;
				for (int i = -distance / 2; i <= distance / 2; ++i) {
					const int sx = qBound(0, int(std::lround(x + i * dx)), src.width() - 1), sy = qBound(0, int(std::lround(y + i * dy)), src.height() - 1);
					const QRgb p = reinterpret_cast<const QRgb *>(src.constScanLine(sy))[sx];
					r += qRed(p); g += qGreen(p); b += qBlue(p); a += qAlpha(p); ++n;
				}
				o[x] = qRgba(r / n, g / n, b / n, a / n);
			}
		}
		return out.convertToFormat(QImage::Format_ARGB32);
	});
}

void oilPaint(QImage &image, const QRegion &area, int radius, int levelsCount)
{
	radius = qBound(1, radius, 10);
	levelsCount = qBound(2, levelsCount, 64);
	applyPart(image, area, radius, [=](const QImage &part) {
		const QImage src = part.convertToFormat(QImage::Format_ARGB32);
		QImage out = src;
		std::vector<int> count(static_cast<size_t>(levelsCount)), sr(static_cast<size_t>(levelsCount)), sg(static_cast<size_t>(levelsCount)), sb(static_cast<size_t>(levelsCount));
		for (int y = 0; y < src.height(); ++y) {
			QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
			for (int x = 0; x < src.width(); ++x) {
				std::fill(count.begin(), count.end(), 0);
				std::fill(sr.begin(), sr.end(), 0);
				std::fill(sg.begin(), sg.end(), 0);
				std::fill(sb.begin(), sb.end(), 0);
				for (int dy = -radius; dy <= radius; ++dy) {
					const QRgb *line = reinterpret_cast<const QRgb *>(src.constScanLine(qBound(0, y + dy, src.height() - 1)));
					for (int dx = -radius; dx <= radius; ++dx) {
						const QRgb p = line[qBound(0, x + dx, src.width() - 1)];
						const int l = luma(qRed(p), qGreen(p), qBlue(p)) * (levelsCount - 1) / 255;
						++count[size_t(l)];
						sr[size_t(l)] += qRed(p);
						sg[size_t(l)] += qGreen(p);
						sb[size_t(l)] += qBlue(p);
					}
				}
				const size_t best = size_t(std::max_element(count.begin(), count.end()) - count.begin());
				const int n = qMax(1, count[best]);
				o[x] = qRgba(sr[best] / n, sg[best] / n, sb[best] / n, qAlpha(o[x]));
			}
		}
		return out;
	});
}

// ---- Tone and colour --------------------------------------------------------------------------

void levels(QImage &image, const QRegion &area, int inBlack, int inWhite, double gamma, int outBlack, int outWhite)
{
	inWhite = qMax(inBlack + 1, inWhite);
	gamma = qBound(0.1, gamma, 9.99);
	int lut[256];
	for (int i = 0; i < 256; ++i) {
		const double t = qBound(0.0, double(i - inBlack) / (inWhite - inBlack), 1.0);
		lut[i] = qBound(0, int(std::lround(outBlack + std::pow(t, 1.0 / gamma) * (outWhite - outBlack))), 255);
	}
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = lut[r];
		g = lut[g];
		b = lut[b];
	});
}

QList<int> curveTable(const QList<QPointF> &input)
{
	// Monotone cubic (Fritsch–Carlson) through the points, sorted, with the ends at 0 and 255.
	QList<QPointF> pts = input;
	std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
	if (pts.isEmpty() || pts.first().x() > 0) pts.prepend(QPointF(0, pts.isEmpty() ? 0 : pts.first().y() * 0));
	if (pts.last().x() < 255) pts.append(QPointF(255, pts.size() == 1 ? 255 : 255));
	const int n = int(pts.size());
	std::vector<double> d(static_cast<size_t>(n - 1)), m(static_cast<size_t>(n));
	for (int i = 0; i < n - 1; ++i) {
		const double dx = qMax(1e-9, pts[i + 1].x() - pts[i].x());
		d[size_t(i)] = (pts[i + 1].y() - pts[i].y()) / dx;
	}
	m[0] = d[0];
	m[size_t(n - 1)] = d[size_t(n - 2)];
	for (int i = 1; i < n - 1; ++i) {
		m[size_t(i)] = (d[size_t(i - 1)] * d[size_t(i)] <= 0) ? 0 : (d[size_t(i - 1)] + d[size_t(i)]) / 2;
	}
	for (int i = 0; i < n - 1; ++i) {
		if (d[size_t(i)] == 0) {
			m[size_t(i)] = m[size_t(i + 1)] = 0;
			continue;
		}
		const double a = m[size_t(i)] / d[size_t(i)], b = m[size_t(i + 1)] / d[size_t(i)];
		const double s = a * a + b * b;
		if (s > 9) {
			const double t = 3 / std::sqrt(s);
			m[size_t(i)] = t * a * d[size_t(i)];
			m[size_t(i + 1)] = t * b * d[size_t(i)];
		}
	}
	QList<int> table(256);
	int seg = 0;
	for (int x = 0; x < 256; ++x) {
		while (seg < n - 2 && x > pts[seg + 1].x()) ++seg;
		const double x0 = pts[seg].x(), x1 = pts[seg + 1].x();
		const double h = qMax(1e-9, x1 - x0), t = qBound(0.0, (x - x0) / h, 1.0);
		const double t2 = t * t, t3 = t2 * t;
		const double y = (2 * t3 - 3 * t2 + 1) * pts[seg].y() + (t3 - 2 * t2 + t) * h * m[size_t(seg)] + (-2 * t3 + 3 * t2) * pts[seg + 1].y()
			+ (t3 - t2) * h * m[size_t(seg + 1)];
		table[x] = qBound(0, int(std::lround(y)), 255);
	}
	return table;
}

void curves(QImage &image, const QRegion &area, const QList<QPointF> &points)
{
	const QList<int> t = curveTable(points);
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = t[r];
		g = t[g];
		b = t[b];
	});
}

void hueSaturation(QImage &image, const QRegion &area, int hue, int saturation, int lightness)
{
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		QColor c(r, g, b);
		float h, s, l;
		c.getHslF(&h, &s, &l);
		if (h < 0) h = 0;
		h = float(std::fmod(h + hue / 360.0 + 1.0, 1.0));
		s = float(qBound(0.0, s * (1 + saturation / 100.0), 1.0));
		l = float(lightness >= 0 ? l + (1 - l) * lightness / 100.0 : l * (1 + lightness / 100.0));
		c.setHslF(h, s, qBound(0.f, l, 1.f));
		r = c.red();
		g = c.green();
		b = c.blue();
	});
}

void colorBalance(QImage &image, const QRegion &area, int cyanRed, int magentaGreen, int yellowBlue)
{
	// Mostly on the midtones: the shift fades towards black and white.
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		const double l = luma(r, g, b) / 255.0;
		const double w = 4 * l * (1 - l);
		r = int(r + cyanRed * 0.6 * w);
		g = int(g + magentaGreen * 0.6 * w);
		b = int(b + yellowBlue * 0.6 * w);
	});
}

void exposure(QImage &image, const QRegion &area, double stops)
{
	// In linear light: decode sRGB, scale, encode.
	int lut[256];
	const double k = std::pow(2.0, stops);
	for (int i = 0; i < 256; ++i) {
		const double c = i / 255.0;
		const double lin = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
		const double out = qMin(1.0, lin * k);
		const double s = out <= 0.0031308 ? out * 12.92 : 1.055 * std::pow(out, 1 / 2.4) - 0.055;
		lut[i] = qBound(0, int(std::lround(s * 255)), 255);
	}
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = lut[r];
		g = lut[g];
		b = lut[b];
	});
}

void vibrance(QImage &image, const QRegion &area, int amount)
{
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		const int mx = qMax(r, qMax(g, b)), mn = qMin(r, qMin(g, b));
		const double sat = mx > 0 ? double(mx - mn) / mx : 0;
		const double k = amount / 100.0 * (1 - sat); // less on colours already saturated
		const double avg = (r + g + b) / 3.0;
		r = int(r + (r - avg) * k);
		g = int(g + (g - avg) * k);
		b = int(b + (b - avg) * k);
	});
}

void temperature(QImage &image, const QRegion &area, int warmth, int tint)
{
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = int(r + warmth * 0.5);
		b = int(b - warmth * 0.5);
		g = int(g + tint * 0.5);
	});
}

void threshold(QImage &image, const QRegion &area, int level)
{
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		const int v = luma(r, g, b) >= level ? 255 : 0;
		r = g = b = v;
	});
}

void posterize(QImage &image, const QRegion &area, int levelCount)
{
	levelCount = qBound(2, levelCount, 255);
	const auto q = [levelCount](int v) { return int(std::lround(std::round(v / 255.0 * (levelCount - 1)) * 255.0 / (levelCount - 1))); };
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = q(r);
		g = q(g);
		b = q(b);
	});
}

void sepia(QImage &image, const QRegion &area)
{
	mapPixels(image, area, [](int &r, int &g, int &b) {
		const int nr = int(r * 0.393 + g * 0.769 + b * 0.189), ng = int(r * 0.349 + g * 0.686 + b * 0.168), nb = int(r * 0.272 + g * 0.534 + b * 0.131);
		r = nr;
		g = ng;
		b = nb;
	});
}

QList<QList<int>> histogram(const QImage &image, const QRegion &area)
{
	QList<QList<int>> h(3, QList<int>(256, 0));
	const QImage img = image.convertToFormat(QImage::Format_ARGB32);
	const Mask m = maskOf(img, area);
	for (int y = m.rect.top(); y <= m.rect.bottom(); ++y) {
		const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = m.rect.left(); x <= m.rect.right(); ++x) {
			if (!m.in(x, y) || qAlpha(line[x]) == 0) continue;
			++h[0][qRed(line[x])];
			++h[1][qGreen(line[x])];
			++h[2][qBlue(line[x])];
		}
	}
	return h;
}

void autoLevels(QImage &image, const QRegion &area)
{
	const QList<QList<int>> h = histogram(image, area);
	int lo[3], hi[3];
	for (int c = 0; c < 3; ++c) {
		long total = 0;
		for (int v : h[c]) total += v;
		const long clip = total / 200; // 0.5 %
		long acc = 0;
		lo[c] = 0;
		for (int i = 0; i < 256; ++i) {
			acc += h[c][i];
			if (acc > clip) { lo[c] = i; break; }
		}
		acc = 0;
		hi[c] = 255;
		for (int i = 255; i >= 0; --i) {
			acc += h[c][i];
			if (acc > clip) { hi[c] = i; break; }
		}
		if (hi[c] <= lo[c]) { lo[c] = 0; hi[c] = 255; }
	}
	mapPixels(image, area, [&](int &r, int &g, int &b) {
		r = (r - lo[0]) * 255 / (hi[0] - lo[0]);
		g = (g - lo[1]) * 255 / (hi[1] - lo[1]);
		b = (b - lo[2]) * 255 / (hi[2] - lo[2]);
	});
}

// ---- Painting ---------------------------------------------------------------------------------

void gradient(QImage &image, const QRegion &area, const QColor &from, const QColor &to, double angle, bool radial)
{
	argb(image);
	const Mask m = maskOf(image, area);
	if (m.rect.isEmpty()) return;
	const QPointF c = QRectF(m.rect).center();
	const double a = qDegreesToRadians(angle);
	const QPointF dir(std::cos(a), std::sin(a));
	// The projection of the box's corners onto the direction gives the gradient's length.
	double lo = 1e300, hi = -1e300;
	for (const QPointF &corner : { QPointF(m.rect.topLeft()), QPointF(m.rect.topRight()), QPointF(m.rect.bottomLeft()), QPointF(m.rect.bottomRight()) }) {
		const double p = QPointF::dotProduct(corner - c, dir);
		lo = qMin(lo, p);
		hi = qMax(hi, p);
	}
	const double maxR = std::hypot(m.rect.width() / 2.0, m.rect.height() / 2.0);
	for (int y = m.rect.top(); y <= m.rect.bottom(); ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = m.rect.left(); x <= m.rect.right(); ++x) {
			if (!m.in(x, y)) continue;
			const QPointF p(x - c.x(), y - c.y());
			const double t = radial ? qBound(0.0, std::hypot(p.x(), p.y()) / qMax(1.0, maxR), 1.0)
									: qBound(0.0, (QPointF::dotProduct(p, dir) - lo) / qMax(1e-9, hi - lo), 1.0);
			const auto mix = [t](int u, int v) { return int(std::lround(u + (v - u) * t)); };
			// Painted over what is there, by the gradient's own alpha.
			const int sa = mix(from.alpha(), to.alpha());
			const QRgb old = line[x];
			const double k = sa / 255.0;
			const int r = int(qRed(old) * (1 - k) + mix(from.red(), to.red()) * k);
			const int g = int(qGreen(old) * (1 - k) + mix(from.green(), to.green()) * k);
			const int b = int(qBlue(old) * (1 - k) + mix(from.blue(), to.blue()) * k);
			const int na = qMax(qAlpha(old), sa);
			line[x] = qRgba(r, g, b, na);
		}
	}
}

void heal(QImage &image, const QRegion &area)
{
	argb(image);
	const Mask m = maskOf(image, area);
	if (m.rect.isEmpty()) return;
	// Start from the border's average, then relax: each masked pixel becomes the mean of its
	// neighbours until the fill matches its surroundings (a membrane / Laplace fill).
	const QRect box = m.rect.adjusted(-1, -1, 1, 1).intersected(image.rect());
	const int w = box.width(), h = box.height();
	std::vector<float> ch[4];
	for (auto &v : ch) v.assign(size_t(w * h), 0.f);
	std::vector<char> inside(size_t(w * h), 0);
	double sum[4] = { 0, 0, 0, 0 };
	int border = 0;
	for (int y = 0; y < h; ++y) {
		const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(box.top() + y));
		for (int x = 0; x < w; ++x) {
			const int ix = box.left() + x, iy = box.top() + y;
			const bool in = m.rect.contains(ix, iy) && m.in(ix, iy);
			inside[size_t(y * w + x)] = in;
			const QRgb p = line[ix];
			const float v[4] = { float(qRed(p)), float(qGreen(p)), float(qBlue(p)), float(qAlpha(p)) };
			for (int c = 0; c < 4; ++c) ch[c][size_t(y * w + x)] = v[c];
			if (!in) {
				for (int c = 0; c < 4; ++c) sum[c] += v[c];
				++border;
			}
		}
	}
	for (int c = 0; c < 4 && border; ++c) {
		for (size_t i = 0; i < inside.size(); ++i) {
			if (inside[i]) ch[c][i] = float(sum[c] / border);
		}
	}
	const int iterations = qMin(4000, 40 + qMax(w, h) * 4);
	for (int it = 0; it < iterations; ++it) {
		for (int c = 0; c < 4; ++c) {
			auto &v = ch[c];
			for (int y = 1; y < h - 1; ++y) {
				for (int x = 1; x < w - 1; ++x) {
					const size_t i = size_t(y * w + x);
					if (!inside[i]) continue;
					// Over-relaxed Gauss–Seidel converges much faster than plain averaging.
					const float avg = (v[i - 1] + v[i + 1] + v[i - size_t(w)] + v[i + size_t(w)]) * 0.25f;
					v[i] += 1.8f * (avg - v[i]);
				}
			}
		}
	}
	for (int y = 0; y < h; ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(box.top() + y));
		for (int x = 0; x < w; ++x) {
			const size_t i = size_t(y * w + x);
			if (!inside[i]) continue;
			line[box.left() + x] = qRgba(qBound(0, int(ch[0][i]), 255), qBound(0, int(ch[1][i]), 255), qBound(0, int(ch[2][i]), 255), qBound(0, int(ch[3][i]), 255));
		}
	}
}

QImage renderText(const QString &text, const QFont &font, const QColor &color, bool shadow)
{
	const QFontMetrics fm(font);
	const QRect bounds = fm.boundingRect(QRect(0, 0, 100000, 100000), Qt::AlignLeft | Qt::AlignTop, text);
	const int pad = shadow ? qMax(2, fm.height() / 12) + 2 : 2;
	QImage img(qMax(1, bounds.width() + pad * 2), qMax(1, bounds.height() + pad * 2), QImage::Format_ARGB32);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::TextAntialiasing);
	p.setFont(font);
	if (shadow) {
		p.setPen(QColor(0, 0, 0, 140));
		p.drawText(QRect(pad + pad / 2, pad + pad / 2, bounds.width(), bounds.height()), Qt::AlignLeft | Qt::AlignTop, text);
	}
	p.setPen(color);
	p.drawText(QRect(pad, pad, bounds.width(), bounds.height()), Qt::AlignLeft | Qt::AlignTop, text);
	p.end();
	return img;
}

QImage resized(const QImage &image, int width, int height, bool smooth)
{
	width = qMax(1, width);
	height = qMax(1, height);
	if (!smooth) {
		return image.scaled(width, height, Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32);
	}
	// Halving steps before the last smooth scale keep shrinking from aliasing.
	QImage img = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	while (img.width() / 2 >= width && img.height() / 2 >= height) {
		img = img.scaled(img.width() / 2, img.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	return img.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
}

} // namespace PhotoOps
