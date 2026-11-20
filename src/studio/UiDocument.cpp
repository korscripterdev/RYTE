#include "studio/UiDocument.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

namespace UiDocument {

namespace {

const QList<QPair<Kind, QString>> &kinds()
{
	static const QList<QPair<Kind, QString>> k { { Kind::Text, QStringLiteral("text") }, { Kind::Button, QStringLiteral("button") },
		{ Kind::Box, QStringLiteral("box") }, { Kind::Input, QStringLiteral("input") }, { Kind::Image, QStringLiteral("image") } };
	return k;
}

QString colorText(const QColor &c)
{
	return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
}

QColor colorFrom(const QJsonValue &v, const QColor &fallback)
{
	const QColor c = QColor::fromString(v.toString());
	return c.isValid() ? c : fallback;
}

QString cssColor(const QColor &c)
{
	return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alphaF(), 0, 'f', 3);
}

} // namespace

QString kindName(Kind kind)
{
	for (const auto &k : kinds()) {
		if (k.first == kind) {
			return k.second;
		}
	}
	return QString();
}

bool kindFromName(const QString &name, Kind *kind)
{
	for (const auto &k : kinds()) {
		if (k.second == name) {
			*kind = k.first;
			return true;
		}
	}
	return false;
}

Element make(Kind kind, const QPointF &at, int serial)
{
	Element e;
	e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	e.kind = kind;
	e.name = QStringLiteral("%1 %2").arg(kindName(kind)).arg(serial);
	e.geometry.moveTopLeft(at);
	switch (kind) {
	case Kind::Text:
		e.text = QStringLiteral("Text");
		e.background = Qt::transparent;
		e.geometry.setSize({ 200, 32 });
		break;
	case Kind::Button:
		e.text = QStringLiteral("Button");
		e.foreground = Qt::white;
		e.background = QColor(0x3d, 0x6d, 0xf2);
		e.radius = 8;
		e.align = QStringLiteral("center");
		e.fontWeight = 600;
		e.geometry.setSize({ 140, 44 });
		break;
	case Kind::Input:
		e.text = QStringLiteral("Type here");
		e.foreground = QColor(0x88, 0x88, 0x88);
		e.borderWidth = 1;
		e.radius = 6;
		e.geometry.setSize({ 240, 40 });
		break;
	case Kind::Image:
		e.background = QColor(0xdd, 0xdd, 0xe2);
		e.geometry.setSize({ 160, 120 });
		break;
	case Kind::Box:
		e.background = QColor(0xff, 0xff, 0xff);
		e.borderWidth = 1;
		e.radius = 12;
		e.geometry.setSize({ 220, 140 });
		break;
	}
	return e;
}

QByteArray toJson(const Document &doc)
{
	QJsonArray elements;
	for (const Element &e : doc.elements) {
		elements.append(QJsonObject {
			{ QStringLiteral("id"), e.id }, { QStringLiteral("kind"), kindName(e.kind) }, { QStringLiteral("name"), e.name },
			{ QStringLiteral("x"), e.geometry.x() }, { QStringLiteral("y"), e.geometry.y() }, { QStringLiteral("width"), e.geometry.width() },
			{ QStringLiteral("height"), e.geometry.height() }, { QStringLiteral("text"), e.text }, { QStringLiteral("image"), e.imagePath },
			{ QStringLiteral("color"), colorText(e.foreground) }, { QStringLiteral("background"), colorText(e.background) },
			{ QStringLiteral("borderColor"), colorText(e.border) }, { QStringLiteral("borderWidth"), e.borderWidth },
			{ QStringLiteral("radius"), e.radius }, { QStringLiteral("fontSize"), e.fontSize }, { QStringLiteral("fontWeight"), e.fontWeight },
			{ QStringLiteral("fontFamily"), e.fontFamily }, { QStringLiteral("opacity"), e.opacity }, { QStringLiteral("rotation"), e.rotation },
			{ QStringLiteral("align"), e.align } });
	}
	return QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), kFormatVersion }, { QStringLiteral("title"), doc.title },
							 { QStringLiteral("width"), doc.width }, { QStringLiteral("height"), doc.height },
							 { QStringLiteral("background"), colorText(doc.background) }, { QStringLiteral("elements"), elements } })
		.toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, Document *out, QString *error)
{
	if (json.size() > kMaxBytes) {
		*error = QStringLiteral("The file is larger than %1 MB.").arg(kMaxBytes / 1024 / 1024);
		return false;
	}
	QJsonParseError parseError;
	const QJsonDocument d = QJsonDocument::fromJson(json, &parseError);
	if (parseError.error != QJsonParseError::NoError || !d.isObject()) {
		*error = QStringLiteral("Not a valid UI file (%1).").arg(parseError.errorString());
		return false;
	}
	const QJsonObject o = d.object();
	if (o.value(QStringLiteral("formatVersion")).toInt(kFormatVersion) > kFormatVersion) {
		*error = QStringLiteral("This UI file was made by a newer RYTE.");
		return false;
	}
	Document doc;
	doc.title = o.value(QStringLiteral("title")).toString(doc.title).left(200);
	doc.width = qBound(64, o.value(QStringLiteral("width")).toInt(doc.width), 8192);
	doc.height = qBound(64, o.value(QStringLiteral("height")).toInt(doc.height), 8192);
	doc.background = colorFrom(o.value(QStringLiteral("background")), doc.background);
	for (const QJsonValue &v : o.value(QStringLiteral("elements")).toArray()) {
		const QJsonObject j = v.toObject();
		Element e;
		if (!kindFromName(j.value(QStringLiteral("kind")).toString(), &e.kind) || doc.elements.size() >= 5000) {
			continue;
		}
		const auto num = [&](const char *key, double fallback, double lo, double hi) {
			return qBound(lo, j.value(QLatin1String(key)).toDouble(fallback), hi);
		};
		e.id = j.value(QStringLiteral("id")).toString();
		if (e.id.isEmpty()) {
			e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		}
		e.name = j.value(QStringLiteral("name")).toString().left(200);
		e.geometry = QRectF(num("x", 0, -100000, 100000), num("y", 0, -100000, 100000), num("width", 100, 1, 100000), num("height", 40, 1, 100000));
		e.text = j.value(QStringLiteral("text")).toString().left(100000);
		e.imagePath = j.value(QStringLiteral("image")).toString();
		e.foreground = colorFrom(j.value(QStringLiteral("color")), e.foreground);
		e.background = colorFrom(j.value(QStringLiteral("background")), e.background);
		e.border = colorFrom(j.value(QStringLiteral("borderColor")), e.border);
		e.borderWidth = num("borderWidth", 0, 0, 100);
		e.radius = num("radius", 0, 0, 10000);
		e.fontSize = num("fontSize", 16, 1, 1000);
		e.fontWeight = int(num("fontWeight", 400, 100, 900));
		e.fontFamily = j.value(QStringLiteral("fontFamily")).toString().left(200);
		e.opacity = num("opacity", 1, 0, 1);
		e.rotation = num("rotation", 0, -360, 360);
		const QString align = j.value(QStringLiteral("align")).toString();
		e.align = align == QLatin1String("center") || align == QLatin1String("right") ? align : QStringLiteral("left");
		doc.elements << e;
	}
	*out = doc;
	return true;
}

QString toHtml(const Document &doc)
{
	QString body;
	for (const Element &e : doc.elements) {
		QString style = QStringLiteral("position:absolute;left:%1px;top:%2px;width:%3px;height:%4px;box-sizing:border-box;"
									   "color:%5;background:%6;border:%7px solid %8;border-radius:%9px;font-size:%10px;font-weight:%11;"
									   "opacity:%12;transform:rotate(%13deg);text-align:%14;display:flex;align-items:center;padding:0 10px;overflow:hidden;")
							.arg(e.geometry.x()).arg(e.geometry.y()).arg(e.geometry.width()).arg(e.geometry.height())
							.arg(cssColor(e.foreground), cssColor(e.background)).arg(e.borderWidth).arg(cssColor(e.border)).arg(e.radius)
							.arg(e.fontSize).arg(e.fontWeight).arg(e.opacity).arg(e.rotation).arg(e.align);
		if (!e.fontFamily.isEmpty()) {
			style += QStringLiteral("font-family:'%1';").arg(QString(e.fontFamily).remove(QLatin1Char('\'')).toHtmlEscaped());
		}
		style += QStringLiteral("justify-content:%1;").arg(e.align == QLatin1String("center") ? QStringLiteral("center")
															   : e.align == QLatin1String("right") ? QStringLiteral("flex-end") : QStringLiteral("flex-start"));
		const QString text = e.text.toHtmlEscaped();
		switch (e.kind) {
		case Kind::Button:
			body += QStringLiteral("<button style=\"%1\">%2</button>\n").arg(style, text);
			break;
		case Kind::Input:
			body += QStringLiteral("<input style=\"%1\" placeholder=\"%2\">\n").arg(style, text);
			break;
		case Kind::Image:
			body += QStringLiteral("<img style=\"%1;padding:0;object-fit:cover\" src=\"%2\" alt=\"%3\">\n").arg(style, e.imagePath.toHtmlEscaped(), e.name.toHtmlEscaped());
			break;
		default:
			body += QStringLiteral("<div style=\"%1\">%2</div>\n").arg(style, text);
		}
	}
	return QStringLiteral("<!doctype html>\n<html><head><meta charset=\"utf-8\"><title>%1</title>\n<style>body{margin:0;font-family:system-ui,sans-serif}"
						  "#screen{position:relative;width:%2px;height:%3px;background:%4;margin:24px auto;box-shadow:0 8px 30px rgba(0,0,0,.25)}"
						  "button,input{font:inherit}</style></head>\n<body><div id=\"screen\">\n%5</div></body></html>\n")
		.arg(doc.title.toHtmlEscaped()).arg(doc.width).arg(doc.height).arg(cssColor(doc.background), body);
}

} // namespace UiDocument
