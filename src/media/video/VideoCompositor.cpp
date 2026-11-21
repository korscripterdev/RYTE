#include "media/video/VideoCompositor.h"

#include "studio/pixel/PhotoOps.h"

#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace VideoCompositor {

bool drawsPicture(const Project &p, const Clip &c, const VideoProject::MediaInfo &info)
{
	if (c.track < 0 || c.track >= p.tracks.size()) return false;
	const VideoProject::Track &track = p.tracks[c.track];
	if (track.kind != VideoProject::Track::Video || track.hidden) return false;
	if (c.kind == Clip::Media) return info.hasVideo || info.isImage;
	return true;
}

double sourceTime(const Clip &c, double t)
{
	return c.in + (t - c.start) * c.speed;
}

double fadeFactor(const Clip &c, double t)
{
	double f = 1;
	const double into = t - c.start, left = c.end() - t;
	if (c.fadeIn > 0 && into < c.fadeIn) f *= qBound(0.0, into / c.fadeIn, 1.0);
	if (c.fadeOut > 0 && left < c.fadeOut) f *= qBound(0.0, left / c.fadeOut, 1.0);
	return f;
}

QImage titlePicture(const Clip &c, QSize projectSize)
{
	// A full-frame transparent picture with the text centred; QPainter draws every script.
	QImage img(projectSize, QImage::Format_ARGB32_Premultiplied);
	img.fill(c.background);
	QPainter p(&img);
	p.setRenderHint(QPainter::TextAntialiasing);
	QFont f;
	f.setPixelSize(qMax(4, int(c.fontSize)));
	f.setBold(true);
	p.setFont(f);
	p.setPen(QColor(0, 0, 0, 120));
	p.drawText(img.rect().translated(2, 3), Qt::AlignCenter | Qt::TextWordWrap, c.text);
	p.setPen(c.color);
	p.drawText(img.rect(), Qt::AlignCenter | Qt::TextWordWrap, c.text);
	return img;
}

void correct(QImage &img, const Clip &c)
{
	const bool eq = c.brightness != 0 || c.contrast != 1 || c.saturation != 1 || c.grayscale;
	if (eq) {
		if (img.format() != QImage::Format_ARGB32_Premultiplied) img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		const double sat = c.grayscale ? 0.0 : c.saturation;
		for (int y = 0; y < img.height(); ++y) {
			QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const int a = qAlpha(line[x]);
				if (a == 0) continue;
				// Work on straight (not premultiplied) 0–1 values.
				double r = qRed(line[x]) / double(a), g = qGreen(line[x]) / double(a), b = qBlue(line[x]) / double(a);
				const double luma = 0.299 * r + 0.587 * g + 0.114 * b;
				r = luma + (r - luma) * sat;
				g = luma + (g - luma) * sat;
				b = luma + (b - luma) * sat;
				r = (r - 0.5) * c.contrast + 0.5 + c.brightness;
				g = (g - 0.5) * c.contrast + 0.5 + c.brightness;
				b = (b - 0.5) * c.contrast + 0.5 + c.brightness;
				const auto to = [a](double v) { return qBound(0, int(std::lround(qBound(0.0, v, 1.0) * a)), a); };
				line[x] = qRgba(to(r), to(g), to(b), a);
			}
		}
	}
	if (c.blur > 0) {
		if (img.format() != QImage::Format_ARGB32) img = img.convertToFormat(QImage::Format_ARGB32);
		PhotoOps::gaussianBlur(img, QRegion(img.rect()), c.blur);
	}
}

QImage compose(const Project &p, double t, QSize size, const SourcePicture &source, const QHash<QString, VideoProject::MediaInfo> &infos)
{
	QImage frame(size, QImage::Format_ARGB32_Premultiplied);
	frame.fill(p.background);
	if (p.width <= 0 || p.height <= 0 || size.isEmpty()) return frame;
	QList<int> order;
	for (int i = 0; i < p.clips.size(); ++i) {
		const Clip &c = p.clips[i];
		if (t >= c.start && t < c.end() && drawsPicture(p, c, infos.value(c.source))) order << i;
	}
	std::stable_sort(order.begin(), order.end(), [&p](int a, int b) {
		return p.clips[a].track != p.clips[b].track ? p.clips[a].track < p.clips[b].track : p.clips[a].start < p.clips[b].start;
	});
	QPainter painter(&frame);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.scale(double(size.width()) / p.width, double(size.height()) / p.height); // project pixels from here on
	const QSizeF canvas(p.width, p.height);
	for (int i : order) {
		const Clip &c = p.clips[i];
		const double opacity = qBound(0.0, c.opacity * fadeFactor(c, t), 1.0);
		if (opacity <= 0) continue;
		QImage picture;
		if (c.kind == Clip::Color) {
			picture = QImage(QSize(p.width, p.height), QImage::Format_ARGB32_Premultiplied);
			picture.fill(c.color);
		} else if (c.kind == Clip::Title) {
			picture = titlePicture(c, QSize(p.width, p.height));
		} else if (source) {
			picture = source(c, sourceTime(c, t));
		}
		if (picture.isNull()) continue;
		correct(picture, c);
		// Fit inside the frame (keeping the picture's shape), then the clip's own scale.
		QSizeF fitted = QSizeF(picture.size()).scaled(canvas * qMax(0.01, c.scale), Qt::KeepAspectRatio);
		if (c.kind == Clip::Color || c.kind == Clip::Title) fitted = canvas * qMax(0.01, c.scale);
		painter.save();
		painter.translate(canvas.width() / 2 + c.x, canvas.height() / 2 + c.y);
		if (c.rotation != 0) painter.rotate(c.rotation);
		painter.setOpacity(opacity);
		painter.drawImage(QRectF(QPointF(-fitted.width() / 2, -fitted.height() / 2), fitted), picture);
		painter.restore();
	}
	return frame;
}

} // namespace VideoCompositor
