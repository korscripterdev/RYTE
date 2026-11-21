// Presentations › drawing slides: shapes, text and pictures with QPainter.
#include "office/slides/Presentation.h"

#include "core/Zip.h"
#include "office/slides/PresentationInternal.h"
#include "office/viewers/OfficeDoc.h"

#include <QPainter>
#include <QTextDocument>

#include <cmath>

using namespace Slides::Internal;

namespace Slides {

QPainterPath shapePath(const QString &shape, const QRectF &r)
{
	QPainterPath path;
	if (shape == QLatin1String("ellipse")) {
		path.addEllipse(r);
	} else if (shape == QLatin1String("roundRect")) {
		const double rad = qMin(r.width(), r.height()) * 0.16;
		path.addRoundedRect(r, rad, rad);
	} else if (shape == QLatin1String("triangle")) {
		path.moveTo(r.center().x(), r.top());
		path.lineTo(r.bottomRight());
		path.lineTo(r.bottomLeft());
		path.closeSubpath();
	} else if (shape == QLatin1String("diamond")) {
		path.moveTo(r.center().x(), r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.center().x(), r.bottom());
		path.lineTo(r.left(), r.center().y());
		path.closeSubpath();
	} else if (shape == QLatin1String("hexagon")) {
		const double d = r.width() * 0.25;
		path.moveTo(r.left() + d, r.top());
		path.lineTo(r.right() - d, r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.right() - d, r.bottom());
		path.lineTo(r.left() + d, r.bottom());
		path.lineTo(r.left(), r.center().y());
		path.closeSubpath();
	} else if (shape == QLatin1String("rightArrow")) {
		const double head = qMin(r.width() * 0.4, r.height());
		const double shaft = r.height() * 0.25;
		path.moveTo(r.left(), r.top() + shaft);
		path.lineTo(r.right() - head, r.top() + shaft);
		path.lineTo(r.right() - head, r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.right() - head, r.bottom());
		path.lineTo(r.right() - head, r.bottom() - shaft);
		path.lineTo(r.left(), r.bottom() - shaft);
		path.closeSubpath();
	} else if (shape == QLatin1String("star5")) {
		const QPointF c = r.center();
		for (int i = 0; i < 10; ++i) {
			const double a = -M_PI / 2 + i * M_PI / 5;
			const double rx = (i % 2 ? 0.38 : 1.0) * r.width() / 2, ry = (i % 2 ? 0.38 : 1.0) * r.height() / 2;
			const QPointF pt(c.x() + rx * std::cos(a), c.y() + ry * std::sin(a));
			i == 0 ? path.moveTo(pt) : path.lineTo(pt);
		}
		path.closeSubpath();
	} else if (shape == QLatin1String("line")) {
		path.moveTo(r.topLeft());
		path.lineTo(r.bottomRight());
	} else {
		path.addRect(r);
	}
	return path;
}

void paint(QPainter &p, const Slide &slide, const QSize &size, int hide)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillRect(QRectF(QPointF(0, 0), QSizeF(size)), slide.background.isValid() ? slide.background : QColor(Qt::white));
	for (int i = 0; i < slide.elements.size(); ++i) {
		if (i == hide) {
			continue;
		}
		const Element &e = slide.elements[i];
		p.save();
		if (e.rotation != 0) {
			p.translate(e.rect.center());
			p.rotate(e.rotation);
			p.translate(-e.rect.center());
		}
		if (e.kind == Element::Image) {
			QImage img;
			img.loadFromData(e.image);
			if (!img.isNull()) {
				p.drawImage(e.rect, img);
			} else {
				p.setPen(QPen(Qt::gray, 1, Qt::DashLine));
				p.drawRect(e.rect);
			}
		} else {
			if (e.kind == Element::Shape || e.fill.isValid() || e.line.isValid()) {
				const QPainterPath path = shapePath(e.kind == Element::Shape ? e.shape : QStringLiteral("rect"), e.rect);
				if (e.fill.isValid() && e.shape != QLatin1String("line")) {
					p.fillPath(path, e.fill);
				}
				if (e.line.isValid()) {
					p.strokePath(path, QPen(e.line, e.lineWidth));
				}
			}
			if (!e.paragraphs.isEmpty() && !e.plain().isEmpty()) {
				QTextDocument doc;
				toTextDocument(e, &doc);
				doc.setTextWidth(e.rect.width());
				const double h = doc.size().height();
				double y = e.rect.top();
				if (e.valign == 1) y += (e.rect.height() - h) / 2;
				else if (e.valign == 2) y += e.rect.height() - h;
				p.translate(e.rect.left(), y);
				doc.drawContents(&p, QRectF(0, qMin(0.0, e.rect.top() - y), e.rect.width(), qMax(h, e.rect.height())));
			}
		}
		p.restore();
	}
	p.restore();
}

QImage render(const Slide &slide, const QSize &size, int width)
{
	const double scale = double(width) / size.width();
	QImage img(width, qRound(size.height() * scale), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::white);
	QPainter p(&img);
	p.scale(scale, scale);
	paint(p, slide, size);
	return img;
}

} // namespace Slides
