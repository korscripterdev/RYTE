#include "studio/ui/UiDocument.h"
#include "studio/ui/UiDocumentInternal.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

using namespace UiDocument::Internal;

namespace UiDocument {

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
		elements.append(elementToJson(e));
	}
	return QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), kFormatVersion }, { QStringLiteral("title"), doc.title },
							 { QStringLiteral("width"), doc.width }, { QStringLiteral("height"), doc.height },
							 { QStringLiteral("background"), colorText(doc.background) }, { QStringLiteral("elements"), elements },
							 { QStringLiteral("window"), doc.window }, { QStringLiteral("script"), doc.script } })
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
	doc.window = o.value(QStringLiteral("window")).toObject();
	doc.script = o.value(QStringLiteral("script")).toString().left(512 * 1024);
	for (const QJsonValue &v : o.value(QStringLiteral("elements")).toArray()) {
		Element e;
		if (doc.elements.size() < 5000 && elementFromJson(v.toObject(), &e)) {
			doc.elements << e;
		}
	}
	*out = doc;
	return true;
}

QJsonObject elementToJson(const Element &e)
{
	return QJsonObject { { QStringLiteral("id"), e.id }, { QStringLiteral("kind"), kindName(e.kind) }, { QStringLiteral("name"), e.name },
		{ QStringLiteral("x"), e.geometry.x() }, { QStringLiteral("y"), e.geometry.y() }, { QStringLiteral("width"), e.geometry.width() },
		{ QStringLiteral("height"), e.geometry.height() }, { QStringLiteral("text"), e.text }, { QStringLiteral("image"), e.imagePath },
		{ QStringLiteral("color"), colorText(e.foreground) }, { QStringLiteral("background"), colorText(e.background) },
		{ QStringLiteral("borderColor"), colorText(e.border) }, { QStringLiteral("borderWidth"), e.borderWidth },
		{ QStringLiteral("radius"), e.radius }, { QStringLiteral("fontSize"), e.fontSize }, { QStringLiteral("fontWeight"), e.fontWeight },
		{ QStringLiteral("fontFamily"), e.fontFamily }, { QStringLiteral("opacity"), e.opacity }, { QStringLiteral("rotation"), e.rotation },
		{ QStringLiteral("align"), e.align }, { QStringLiteral("gradientTo"), e.gradientTo.isValid() ? colorText(e.gradientTo) : QString() },
		{ QStringLiteral("gradientAngle"), e.gradientAngle }, { QStringLiteral("shadowBlur"), e.shadowBlur },
		{ QStringLiteral("shadowColor"), colorText(e.shadowColor) }, { QStringLiteral("shadowY"), e.shadowY },
		{ QStringLiteral("anchorX"), e.anchorX }, { QStringLiteral("anchorY"), e.anchorY }, { QStringLiteral("parent"), e.parentId },
		{ QStringLiteral("layout"), e.layout }, { QStringLiteral("gap"), e.gap }, { QStringLiteral("padding"), e.padding }, { QStringLiteral("link"), e.link },
		{ QStringLiteral("onClick"), e.onClick } };
}

bool elementFromJson(const QJsonObject &j, Element *out)
{
	Element e;
	if (!kindFromName(j.value(QStringLiteral("kind")).toString(), &e.kind)) {
		return false;
	}
	const Element defaults = make(e.kind, {}, 0);
	const auto num = [&](const char *key, double fallback, double lo, double hi) {
		return qBound(lo, j.value(QLatin1String(key)).toDouble(fallback), hi);
	};
	e.id = j.value(QStringLiteral("id")).toString();
	if (e.id.isEmpty()) {
		e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	e.name = j.value(QStringLiteral("name")).toString(defaults.name).left(200);
	e.geometry = QRectF(num("x", 0, -100000, 100000), num("y", 0, -100000, 100000), num("width", defaults.geometry.width(), 1, 100000),
		num("height", defaults.geometry.height(), 1, 100000));
	e.text = j.value(QStringLiteral("text")).toString(defaults.text).left(100000);
	e.imagePath = j.value(QStringLiteral("image")).toString();
	e.foreground = colorFrom(j.value(QStringLiteral("color")), defaults.foreground);
	e.background = colorFrom(j.value(QStringLiteral("background")), defaults.background);
	e.border = colorFrom(j.value(QStringLiteral("borderColor")), defaults.border);
	e.borderWidth = num("borderWidth", defaults.borderWidth, 0, 100);
	e.radius = num("radius", defaults.radius, 0, 10000);
	e.fontSize = num("fontSize", defaults.fontSize, 1, 1000);
	e.fontWeight = int(num("fontWeight", defaults.fontWeight, 100, 900));
	e.fontFamily = j.value(QStringLiteral("fontFamily")).toString().left(200);
	e.opacity = num("opacity", 1, 0, 1);
	e.rotation = num("rotation", 0, -360, 360);
	const QString align = j.value(QStringLiteral("align")).toString(defaults.align);
	e.align = align == QLatin1String("center") || align == QLatin1String("right") ? align : QStringLiteral("left");
	e.gradientTo = colorFrom(j.value(QStringLiteral("gradientTo")), QColor());
	e.gradientAngle = num("gradientAngle", 180, -360, 360);
	e.shadowBlur = num("shadowBlur", 0, 0, 200);
	e.shadowColor = colorFrom(j.value(QStringLiteral("shadowColor")), e.shadowColor);
	e.shadowY = num("shadowY", 4, -200, 200);
	const QString ax = j.value(QStringLiteral("anchorX")).toString();
	const QString ay = j.value(QStringLiteral("anchorY")).toString();
	e.anchorX = QStringList { QStringLiteral("right"), QStringLiteral("center"), QStringLiteral("stretch") }.contains(ax) ? ax : QStringLiteral("left");
	e.anchorY = QStringList { QStringLiteral("bottom"), QStringLiteral("center"), QStringLiteral("stretch") }.contains(ay) ? ay : QStringLiteral("top");
	e.parentId = j.value(QStringLiteral("parent")).toString().left(100);
	const QString layout = j.value(QStringLiteral("layout")).toString();
	e.layout = QStringList { QStringLiteral("row"), QStringLiteral("column"), QStringLiteral("wrap") }.contains(layout) ? layout : QStringLiteral("none");
	e.gap = num("gap", 8, 0, 1000);
	e.padding = num("padding", 12, 0, 1000);
	// A screen name only: never a path or a URL.
	const QString link = j.value(QStringLiteral("link")).toString();
	static const QRegularExpression safeName(QStringLiteral("^[^/\\\\:*?\"<>|]{1,100}$"));
	e.link = safeName.match(link).hasMatch() && !link.startsWith(QLatin1Char('.')) ? link : QString();
	e.onClick = j.value(QStringLiteral("onClick")).toString().left(64 * 1024);
	*out = e;
	return true;
}

bool applyChanges(Document &doc, const QJsonObject &changes, QStringList *summary, QString *error)
{
	Document next = doc;
	QStringList lines;
	const auto find = [&](const QString &id) {
		for (int i = 0; i < next.elements.size(); ++i) {
			if (next.elements.at(i).id == id || next.elements.at(i).name == id) {
				return i;
			}
		}
		return -1;
	};
	for (const QJsonValue &v : changes.value(QStringLiteral("remove")).toArray()) {
		const int i = find(v.toString());
		if (i < 0) {
			*error = QStringLiteral("No element \"%1\" to remove.").arg(v.toString());
			return false;
		}
		lines << QStringLiteral("Remove %1").arg(next.elements.at(i).name);
		next.elements.removeAt(i);
	}
	for (const QJsonValue &v : changes.value(QStringLiteral("update")).toArray()) {
		const QJsonObject patch = v.toObject();
		const int i = find(patch.value(QStringLiteral("id")).toString());
		if (i < 0) {
			*error = QStringLiteral("No element \"%1\" to update.").arg(patch.value(QStringLiteral("id")).toString());
			return false;
		}
		QJsonObject merged = elementToJson(next.elements.at(i));
		QStringList keys;
		for (auto it = patch.begin(); it != patch.end(); ++it) {
			if (it.key() != QLatin1String("id") && it.key() != QLatin1String("kind")) {
				merged.insert(it.key(), it.value());
				keys << it.key();
			}
		}
		Element e;
		elementFromJson(merged, &e);
		lines << QStringLiteral("Change %1: %2").arg(next.elements.at(i).name, keys.join(QStringLiteral(", ")));
		next.elements[i] = e;
	}
	for (const QJsonValue &v : changes.value(QStringLiteral("add")).toArray()) {
		QJsonObject j = v.toObject();
		j.remove(QStringLiteral("id")); // new elements always get a new id
		Element e;
		if (!elementFromJson(j, &e)) {
			*error = QStringLiteral("Unknown element kind \"%1\" (use text, button, box, input or image).").arg(j.value(QStringLiteral("kind")).toString());
			return false;
		}
		if (!j.contains(QStringLiteral("name"))) {
			e.name = QStringLiteral("%1 %2").arg(kindName(e.kind)).arg(next.elements.size() + 1);
		}
		lines << QStringLiteral("Add %1 \"%2\" at %3, %4 (%5×%6)").arg(kindName(e.kind), e.text.isEmpty() ? e.name : e.text)
					  .arg(e.geometry.x()).arg(e.geometry.y()).arg(e.geometry.width()).arg(e.geometry.height());
		next.elements << e;
	}
	const QJsonObject screen = changes.value(QStringLiteral("screen")).toObject();
	if (!screen.isEmpty()) {
		next.width = qBound(64, screen.value(QStringLiteral("width")).toInt(next.width), 8192);
		next.height = qBound(64, screen.value(QStringLiteral("height")).toInt(next.height), 8192);
		next.background = colorFrom(screen.value(QStringLiteral("background")), next.background);
		lines << QStringLiteral("Screen %1×%2").arg(next.width).arg(next.height);
	}
	if (lines.isEmpty()) {
		*error = QStringLiteral("The change set is empty.");
		return false;
	}
	doc = next;
	*summary = lines;
	return true;
}

} // namespace UiDocument
