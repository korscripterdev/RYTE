#include "office/cad/Dxf.h"

#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSet>

#include <cmath>

namespace Dxf {

namespace {

struct Pair {
	int code;
	QString value;
};

QList<Pair> pairs(const QByteArray &data, QString *error)
{
	QList<Pair> out;
	const QList<QByteArray> lines = data.split('\n');
	for (qsizetype i = 0; i + 1 < lines.size(); i += 2) {
		bool ok = false;
		const int code = lines.at(i).trimmed().toInt(&ok);
		if (!ok) {
			*error = QStringLiteral("Line %1 is not a group code: is this a binary DXF?").arg(i + 1);
			return {};
		}
		QByteArray value = lines.at(i + 1);
		if (value.endsWith('\r')) {
			value.chop(1);
		}
		out << Pair { code, QString::fromUtf8(value) };
	}
	return out;
}

// MTEXT formatting codes: \P new paragraph, {\fArial;...} fonts, \~ space, %%c ⌀ …
QString plainText(QString t)
{
	t.replace(QStringLiteral("\\P"), QStringLiteral("\n")).replace(QStringLiteral("\\~"), QStringLiteral(" "));
	t.replace(QStringLiteral("%%c"), QStringLiteral("⌀"), Qt::CaseInsensitive).replace(QStringLiteral("%%d"), QStringLiteral("°"), Qt::CaseInsensitive)
		.replace(QStringLiteral("%%p"), QStringLiteral("±"), Qt::CaseInsensitive);
	static const QRegularExpression codes(QStringLiteral(R"(\\[A-Za-z][^;\\{}]*;|\\[LlOoKk]|[{}])"));
	return t.remove(codes);
}

} // namespace

bool parse(const QByteArray &data, Drawing *out, QString *error)
{
	const QList<Pair> all = pairs(data, error);
	if (all.isEmpty()) {
		if (error->isEmpty()) {
			*error = QStringLiteral("Empty file");
		}
		return false;
	}
	Drawing d;
	QString section;
	QString table;
	for (qsizetype i = 0; i < all.size(); ++i) {
		const Pair &p = all.at(i);
		if (p.code == 0 && p.value == QLatin1String("SECTION") && i + 1 < all.size()) {
			section = all.at(i + 1).value;
			continue;
		}
		if (p.code == 0 && p.value == QLatin1String("ENDSEC")) {
			section.clear();
			continue;
		}
		if (section == QLatin1String("TABLES") && p.code == 0 && p.value == QLatin1String("LAYER")) {
			// One layer: name (2) and colour (62).
			QString name;
			int color = 7;
			for (qsizetype j = i + 1; j < all.size() && all.at(j).code != 0; ++j) {
				if (all.at(j).code == 2) name = all.at(j).value.trimmed();
				if (all.at(j).code == 62) color = all.at(j).value.trimmed().toInt();
			}
			if (!name.isEmpty()) {
				d.layerColors.insert(name, qAbs(color)); // negative: layer turned off, same colour
			}
			continue;
		}
		if ((section != QLatin1String("ENTITIES") && section != QLatin1String("BLOCKS")) || p.code != 0) {
			continue;
		}
		if (section == QLatin1String("BLOCKS")) {
			continue; // block definitions are drawn only through INSERT, which is skipped
		}
		const QString type = p.value.trimmed();
		// The entity's group codes, up to the next 0.
		QList<Pair> g;
		qsizetype j = i + 1;
		for (; j < all.size() && all.at(j).code != 0; ++j) {
			g << all.at(j);
		}
		const auto num = [&](int code, double fallback = 0) {
			for (const Pair &q : g) {
				if (q.code == code) {
					return q.value.trimmed().toDouble();
				}
			}
			return fallback;
		};
		const auto str = [&](int code) {
			for (const Pair &q : g) {
				if (q.code == code) {
					return q.value;
				}
			}
			return QString();
		};
		Entity e;
		e.layer = str(8).trimmed();
		e.color = int(num(62, 256));
		if (type == QLatin1String("LINE")) {
			e.kind = Entity::Line;
			e.points = { QPointF(num(10), num(20)), QPointF(num(11), num(21)) };
		} else if (type == QLatin1String("CIRCLE")) {
			e.kind = Entity::Circle;
			e.center = QPointF(num(10), num(20));
			e.radius = num(40);
		} else if (type == QLatin1String("ARC")) {
			e.kind = Entity::Arc;
			e.center = QPointF(num(10), num(20));
			e.radius = num(40);
			e.startAngle = num(50);
			e.endAngle = num(51);
		} else if (type == QLatin1String("ELLIPSE")) {
			e.kind = Entity::Ellipse;
			e.center = QPointF(num(10), num(20));
			e.majorAxis = QPointF(num(11), num(21));
			e.ratio = num(40, 1);
			e.startAngle = num(41) * 180 / M_PI;
			e.endAngle = num(42, 2 * M_PI) * 180 / M_PI;
		} else if (type == QLatin1String("LWPOLYLINE")) {
			e.kind = Entity::Polyline;
			e.closed = int(num(70)) & 1;
			double x = 0;
			for (const Pair &q : g) {
				if (q.code == 10) {
					x = q.value.trimmed().toDouble();
				} else if (q.code == 20) {
					e.points << QPointF(x, q.value.trimmed().toDouble());
				}
			}
		} else if (type == QLatin1String("POLYLINE")) {
			e.kind = Entity::Polyline;
			e.closed = int(num(70)) & 1;
			// Its VERTEX entities follow until SEQEND.
			while (j < all.size() && all.at(j).code == 0 && all.at(j).value.trimmed() == QLatin1String("VERTEX")) {
				double vx = 0, vy = 0;
				for (++j; j < all.size() && all.at(j).code != 0; ++j) {
					if (all.at(j).code == 10) vx = all.at(j).value.trimmed().toDouble();
					if (all.at(j).code == 20) vy = all.at(j).value.trimmed().toDouble();
				}
				e.points << QPointF(vx, vy);
			}
		} else if (type == QLatin1String("TEXT") || type == QLatin1String("MTEXT")) {
			e.kind = Entity::Text;
			e.points = { QPointF(num(10), num(20)) };
			e.height = num(40, 1);
			QString text;
			for (const Pair &q : g) {
				if (q.code == 3) {
					text += q.value; // MTEXT continues long text in 3s before the final 1
				}
			}
			text += str(1);
			e.text = plainText(text);
		} else if (type == QLatin1String("POINT")) {
			e.kind = Entity::Point;
			e.points = { QPointF(num(10), num(20)) };
		} else {
			if (type != QLatin1String("SEQEND") && type != QLatin1String("VERTEX") && type != QLatin1String("EOF")) {
				d.skipped[type] += 1;
			}
			continue;
		}
		if (!e.layer.isEmpty() && !d.layers.contains(e.layer)) {
			d.layers << e.layer;
		}
		// Bounds.
		QRectF r;
		if (e.kind == Entity::Circle || e.kind == Entity::Arc) {
			r = QRectF(e.center - QPointF(e.radius, e.radius), QSizeF(2 * e.radius, 2 * e.radius));
		} else if (e.kind == Entity::Ellipse) {
			const double major = std::hypot(e.majorAxis.x(), e.majorAxis.y());
			r = QRectF(e.center - QPointF(major, major), QSizeF(2 * major, 2 * major));
		} else {
			for (const QPointF &pt : std::as_const(e.points)) {
				r = r.isNull() ? QRectF(pt, QSizeF(1e-9, 1e-9)) : r.united(QRectF(pt, QSizeF(1e-9, 1e-9)));
			}
		}
		d.bounds = d.bounds.isNull() ? r : d.bounds.united(r);
		d.entities << e;
		if (d.entities.size() > 2'000'000) {
			*error = QStringLiteral("More than two million entities");
			return false;
		}
	}
	if (d.entities.isEmpty()) {
		*error = d.skipped.isEmpty() ? QStringLiteral("No drawing entities found") : QStringLiteral("Only entities RYTE does not draw were found");
		return false;
	}
	d.layers.sort();
	*out = d;
	return true;
}

bool load(const QString &path, Drawing *drawing, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	if (f.size() > 512LL * 1024 * 1024) {
		*error = QStringLiteral("The file is larger than 512 MB");
		return false;
	}
	return parse(f.readAll(), drawing, error);
}

QColor aciColor(int index, const QColor &foreground)
{
	switch (index) {
	case 1: return QColor(255, 0, 0);
	case 2: return QColor(255, 255, 0);
	case 3: return QColor(0, 255, 0);
	case 4: return QColor(0, 255, 255);
	case 5: return QColor(0, 0, 255);
	case 6: return QColor(255, 0, 255);
	case 8: return QColor(128, 128, 128);
	case 9: return QColor(192, 192, 192);
	default:
		if (index > 9 && index < 250) {
			// The colour wheel: 24 hues, 10 shades each.
			const int hue = ((index - 10) / 10) * 15;
			const int step = (index - 10) % 10;
			return QColor::fromHsv(hue % 360, step % 2 ? 128 : 255, 255 - (step / 2) * 40);
		}
		if (index >= 250 && index <= 255) {
			const int v = 51 + (index - 250) * 41;
			return QColor(v, v, v);
		}
		return foreground; // 7 (white on black, black on white), BYLAYER without a layer colour
	}
}

void paint(QPainter &p, const Drawing &d, const QSet<QString> &hidden, const QColor &foreground, double pixelSize)
{
	for (const Entity &e : d.entities) {
		if (hidden.contains(e.layer)) {
			continue;
		}
		const int index = e.color == 256 || e.color == 0 ? d.layerColors.value(e.layer, 7) : e.color;
		QPen pen(aciColor(index, foreground), 0); // cosmetic: one pixel at any zoom
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		switch (e.kind) {
		case Entity::Line:
			p.drawLine(e.points.at(0), e.points.at(1));
			break;
		case Entity::Circle:
			p.drawEllipse(e.center, e.radius, e.radius);
			break;
		case Entity::Arc: {
			QPainterPath path;
			const QRectF r(e.center - QPointF(e.radius, e.radius), QSizeF(2 * e.radius, 2 * e.radius));
			double sweep = e.endAngle - e.startAngle;
			if (sweep <= 0) {
				sweep += 360;
			}
			// y is flipped by the caller, so Qt's counter-clockwise angles become clockwise: negate.
			path.arcMoveTo(r, -e.startAngle);
			path.arcTo(r, -e.startAngle, -sweep);
			p.drawPath(path);
			break;
		}
		case Entity::Ellipse: {
			const double major = std::hypot(e.majorAxis.x(), e.majorAxis.y());
			const double angle = std::atan2(e.majorAxis.y(), e.majorAxis.x());
			QPainterPath path;
			double sweep = e.endAngle - e.startAngle;
			if (sweep <= 0) {
				sweep += 360;
			}
			const int steps = 96;
			for (int i = 0; i <= steps; ++i) {
				const double t = (e.startAngle + sweep * i / steps) * M_PI / 180;
				const double x = major * std::cos(t), y = major * e.ratio * std::sin(t);
				const QPointF pt = e.center + QPointF(x * std::cos(angle) - y * std::sin(angle), x * std::sin(angle) + y * std::cos(angle));
				i == 0 ? path.moveTo(pt) : path.lineTo(pt);
			}
			p.drawPath(path);
			break;
		}
		case Entity::Polyline:
			if (e.closed) {
				p.drawPolygon(QPolygonF(e.points));
			} else {
				p.drawPolyline(QPolygonF(e.points));
			}
			break;
		case Entity::Point:
			p.drawEllipse(e.points.at(0), pixelSize * 1.5, pixelSize * 1.5);
			break;
		case Entity::Text: {
			// Text reads upright: undo the y flip around its anchor.
			p.save();
			p.translate(e.points.at(0));
			p.scale(1, -1);
			QFont f = p.font();
			f.setPixelSize(qMax(1, int(e.height / pixelSize)));
			p.scale(pixelSize, pixelSize);
			p.setFont(f);
			int line = 0;
			for (const QString &t : e.text.split(QLatin1Char('\n'))) {
				p.drawText(QPointF(0, line++ * f.pixelSize() * 1.3), t);
			}
			p.restore();
			break;
		}
		}
	}
}

} // namespace Dxf
