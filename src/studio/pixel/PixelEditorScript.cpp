// Pixel Studio for extensions and the AI (Scriptable, kind "image"): the picture's layers and
// frames as JSON, pixels on request, and changes as operations. A whole apply is one undo step.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PhotoOps.h"

#include <QBuffer>
#include <QFont>
#include <QJsonArray>
#include <QPainter>

namespace {

QRect rectOf(const QJsonObject &o, const QSize &size)
{
	if (!o.contains(QStringLiteral("x")) && !o.contains(QStringLiteral("w"))) return QRect(QPoint(0, 0), size);
	const QRect r(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt(), o.value(QStringLiteral("w")).toInt(size.width()),
		o.value(QStringLiteral("h")).toInt(size.height()));
	return r.intersected(QRect(QPoint(0, 0), size));
}

QByteArray pngBase64(const QImage &image)
{
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "PNG");
	return bytes.toBase64();
}

QColor colorOf(const QJsonValue &v, const QColor &fallback = Qt::black)
{
	const QColor c(v.toString());
	return c.isValid() ? c : fallback;
}

double num(const QJsonObject &o, const char *key, double fallback)
{
	const QJsonValue v = o.value(QLatin1String(key));
	return v.isDouble() ? v.toDouble() : fallback;
}

// Photo filters by name, with their numbers from the operation (defaults as in the Photo menu).
bool runFilter(const QString &name, const QJsonObject &o, QImage &img, const QRegion &area, QString *error)
{
	if (name == QLatin1String("blur")) PhotoOps::gaussianBlur(img, area, num(o, "radius", 2));
	else if (name == QLatin1String("sharpen")) PhotoOps::unsharpMask(img, area, num(o, "amount", 1), num(o, "radius", 1.5), int(num(o, "threshold", 0)));
	else if (name == QLatin1String("noise")) PhotoOps::addNoise(img, area, int(num(o, "amount", 20)), o.value(QStringLiteral("monochrome")).toBool());
	else if (name == QLatin1String("median")) PhotoOps::median(img, area, int(num(o, "radius", 1)));
	else if (name == QLatin1String("emboss")) PhotoOps::emboss(img, area);
	else if (name == QLatin1String("edges")) PhotoOps::edges(img, area);
	else if (name == QLatin1String("pixelate")) PhotoOps::pixelate(img, area, int(num(o, "cell", 4)));
	else if (name == QLatin1String("vignette")) PhotoOps::vignette(img, area, num(o, "amount", 0.5), num(o, "size", 0.6));
	else if (name == QLatin1String("motionBlur")) PhotoOps::motionBlur(img, area, num(o, "angle", 0), int(num(o, "distance", 8)));
	else if (name == QLatin1String("oilPaint")) PhotoOps::oilPaint(img, area, int(num(o, "radius", 3)), int(num(o, "levels", 20)));
	else if (name == QLatin1String("levels")) PhotoOps::levels(img, area, int(num(o, "inBlack", 0)), int(num(o, "inWhite", 255)), num(o, "gamma", 1), int(num(o, "outBlack", 0)), int(num(o, "outWhite", 255)));
	else if (name == QLatin1String("hueSaturation")) PhotoOps::hueSaturation(img, area, int(num(o, "hue", 0)), int(num(o, "saturation", 0)), int(num(o, "lightness", 0)));
	else if (name == QLatin1String("colorBalance")) PhotoOps::colorBalance(img, area, int(num(o, "cyanRed", 0)), int(num(o, "magentaGreen", 0)), int(num(o, "yellowBlue", 0)));
	else if (name == QLatin1String("exposure")) PhotoOps::exposure(img, area, num(o, "stops", 0));
	else if (name == QLatin1String("vibrance")) PhotoOps::vibrance(img, area, int(num(o, "amount", 0)));
	else if (name == QLatin1String("temperature")) PhotoOps::temperature(img, area, int(num(o, "warmth", 0)), int(num(o, "tint", 0)));
	else if (name == QLatin1String("threshold")) PhotoOps::threshold(img, area, int(num(o, "level", 128)));
	else if (name == QLatin1String("posterize")) PhotoOps::posterize(img, area, int(num(o, "levels", 4)));
	else if (name == QLatin1String("sepia")) PhotoOps::sepia(img, area);
	else if (name == QLatin1String("autoLevels")) PhotoOps::autoLevels(img, area);
	else if (name == QLatin1String("heal")) PhotoOps::heal(img, area);
	else if (name == QLatin1String("curves")) {
		QList<QPointF> points;
		for (const QJsonValue &p : o.value(QStringLiteral("points")).toArray()) points << QPointF(p.toArray().at(0).toDouble(), p.toArray().at(1).toDouble());
		if (points.size() < 2) points = { { 0, 0 }, { 255, 255 } };
		PhotoOps::curves(img, area, points);
	} else {
		*error = QStringLiteral("unknown filter \"%1\"").arg(name);
		return false;
	}
	return true;
}

} // namespace

QJsonObject PixelEditor::scriptState(const QJsonObject &query) const
{
	QJsonArray layers;
	for (const PixelDoc::Layer &l : m_doc.layers) {
		layers.append(QJsonObject { { "name", l.name }, { "visible", l.visible }, { "opacity", l.opacity }, { "blend", l.blend } });
	}
	QJsonObject state { { "width", m_doc.width }, { "height", m_doc.height }, { "fps", m_doc.fps }, { "frames", int(m_doc.frames.size()) },
		{ "layers", layers }, { "frame", m_frame }, { "layer", m_layer }, { "path", m_path } };
	const int frame = qBound(0, query.value(QStringLiteral("frame")).toInt(m_frame), int(m_doc.frames.size()) - 1);
	// "pixels": hex colours (#aarrggbb) of a region of one layer, row by row (at most 256×256).
	if (query.value(QStringLiteral("pixels")).toBool()) {
		const int layer = qBound(0, query.value(QStringLiteral("layer")).toInt(m_layer), int(m_doc.layers.size()) - 1);
		const QImage &img = m_doc.frames.at(frame).at(layer);
		QRect r = rectOf(query, img.size());
		r.setSize(r.size().boundedTo(QSize(256, 256)));
		QJsonArray rows;
		for (int y = r.top(); y <= r.bottom(); ++y) {
			QJsonArray row;
			for (int x = r.left(); x <= r.right(); ++x) row.append(QColor::fromRgba(img.pixel(x, y)).name(QColor::HexArgb));
			rows.append(row);
		}
		state.insert(QStringLiteral("pixels"), QJsonObject { { "x", r.x() }, { "y", r.y() }, { "rows", rows } });
	}
	// "png": the frame as seen (every visible layer), base64.
	if (query.value(QStringLiteral("png")).toBool()) state.insert(QStringLiteral("png"), QString::fromLatin1(pngBase64(PixelDoc::composite(m_doc, frame))));
	return state;
}

bool PixelEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	QString err;
	int frame = m_frame, layer = m_layer, done = 0;
	const bool ok = editDoc([&](PixelDoc::Document &d) {
		for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
			const QJsonObject o = v.toObject();
			const QString op = o.value(QStringLiteral("op")).toString();
			const int f = qBound(0, o.value(QStringLiteral("frame")).toInt(frame), int(d.frames.size()) - 1);
			const int l = qBound(0, o.value(QStringLiteral("layer")).toInt(layer), int(d.layers.size()) - 1);
			QImage &img = d.frames[f][l];
			const QSize size(d.width, d.height);
			if (op == QLatin1String("setPixels")) {
				// { pixels: [{ x, y, color }] }
				for (const QJsonValue &p : o.value(QStringLiteral("pixels")).toArray()) {
					const QJsonObject px = p.toObject();
					const int x = px.value(QStringLiteral("x")).toInt(-1), y = px.value(QStringLiteral("y")).toInt(-1);
					if (x >= 0 && y >= 0 && x < d.width && y < d.height) img.setPixel(x, y, colorOf(px.value(QStringLiteral("color"))).rgba());
				}
			} else if (op == QLatin1String("fillRect") || op == QLatin1String("clear")) {
				const QRect r = rectOf(o, size);
				QPainter painter(&img);
				painter.setCompositionMode(QPainter::CompositionMode_Source);
				painter.fillRect(r, op == QLatin1String("clear") ? QColor(Qt::transparent) : colorOf(o.value(QStringLiteral("color"))));
			} else if (op == QLatin1String("filter")) {
				if (!runFilter(o.value(QStringLiteral("name")).toString(), o, img, QRegion(rectOf(o, size)), &err)) return false;
			} else if (op == QLatin1String("gradient")) {
				PhotoOps::gradient(img, QRegion(rectOf(o, size)), colorOf(o.value(QStringLiteral("from"))), colorOf(o.value(QStringLiteral("to")), Qt::white),
					num(o, "angle", 90), o.value(QStringLiteral("radial")).toBool());
			} else if (op == QLatin1String("text")) {
				QFont font(o.value(QStringLiteral("font")).toString());
				font.setPixelSize(qBound(4, int(num(o, "size", 16)), 1000));
				font.setBold(o.value(QStringLiteral("bold")).toBool());
				const QImage t = PhotoOps::renderText(o.value(QStringLiteral("text")).toString(), font, colorOf(o.value(QStringLiteral("color"))), o.value(QStringLiteral("shadow")).toBool());
				QPainter(&img).drawImage(QPoint(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt()), t);
			} else if (op == QLatin1String("drawImage")) {
				// { png: base64, x, y, w?, h? }
				QImage picture;
				if (!picture.loadFromData(QByteArray::fromBase64(o.value(QStringLiteral("png")).toString().toLatin1()))) {
					err = QStringLiteral("drawImage: not a picture");
					return false;
				}
				const QRect r(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt(), o.value(QStringLiteral("w")).toInt(picture.width()),
					o.value(QStringLiteral("h")).toInt(picture.height()));
				QPainter(&img).drawImage(r, picture);
			} else if (op == QLatin1String("addLayer")) {
				if (!PixelDoc::addLayer(d, l, o.value(QStringLiteral("name")).toString(QStringLiteral("Layer %1").arg(d.layers.size() + 1)))) {
					err = QStringLiteral("addLayer: the picture is too big for another layer");
					return false;
				}
				layer = l + 1;
			} else if (op == QLatin1String("removeLayer")) {
				if (!PixelDoc::removeLayer(d, l)) {
					err = QStringLiteral("removeLayer: the last layer stays");
					return false;
				}
				layer = qMax(0, l - 1);
			} else if (op == QLatin1String("setLayer")) {
				PixelDoc::Layer &lay = d.layers[l];
				if (o.contains(QStringLiteral("name"))) lay.name = o.value(QStringLiteral("name")).toString();
				if (o.contains(QStringLiteral("visible"))) lay.visible = o.value(QStringLiteral("visible")).toBool();
				if (o.contains(QStringLiteral("opacity"))) lay.opacity = qBound(0, o.value(QStringLiteral("opacity")).toInt(), 100);
				if (o.contains(QStringLiteral("blend"))) {
					const QString blend = o.value(QStringLiteral("blend")).toString();
					if (!PixelDoc::blendModes().contains(blend)) {
						err = QStringLiteral("setLayer: unknown blend \"%1\"").arg(blend);
						return false;
					}
					lay.blend = blend;
				}
			} else if (op == QLatin1String("addFrame")) {
				if (!PixelDoc::addFrame(d, f, o.value(QStringLiteral("copy")).toBool(true))) {
					err = QStringLiteral("addFrame: the picture is too big for another frame");
					return false;
				}
				frame = f + 1;
			} else if (op == QLatin1String("removeFrame")) {
				if (!PixelDoc::removeFrame(d, f)) {
					err = QStringLiteral("removeFrame: the last frame stays");
					return false;
				}
				frame = qMax(0, f - 1);
			} else if (op == QLatin1String("resizeCanvas")) {
				if (!PixelDoc::resizeCanvas(d, o.value(QStringLiteral("width")).toInt(d.width), o.value(QStringLiteral("height")).toInt(d.height), o.value(QStringLiteral("centre")).toBool())) {
					err = QStringLiteral("resizeCanvas: size out of range");
					return false;
				}
			} else if (op == QLatin1String("setFps")) {
				d.fps = qBound(1, o.value(QStringLiteral("fps")).toInt(d.fps), 60);
			} else if (op == QLatin1String("select")) {
				frame = f;
				layer = l;
			} else {
				err = QStringLiteral("unknown operation \"%1\"").arg(op);
				return false;
			}
			++done;
		}
		return done > 0;
	}, frame, layer);
	// The current frame and layer follow the last operation (editDoc took them before they changed).
	if (ok) setCurrent(frame, layer);
	if (!ok && err.isEmpty() && done == 0) err = QStringLiteral("no operations");
	if (!err.isEmpty()) {
		if (error) *error = err;
		return false;
	}
	if (result) *result = QJsonObject { { "applied", done } };
	return true;
}
