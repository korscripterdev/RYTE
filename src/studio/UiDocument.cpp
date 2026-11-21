#include "studio/UiDocument.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUuid>

#include <algorithm>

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

namespace {

// The CSS of one element: position from its anchors, then its look.
QString elementCss(const Document &doc, const Element &e)
{
	const QRectF g = e.geometry;
	// Position from the anchors: the page then reflows like the designer does when the screen changes.
	QString position;
	if (e.anchorX == QLatin1String("right")) {
		position += QStringLiteral("right:%1px;width:%2px;").arg(doc.width - g.right()).arg(g.width());
	} else if (e.anchorX == QLatin1String("center")) {
		position += QStringLiteral("left:calc(50% + %1px);width:%2px;").arg(g.x() - doc.width / 2.0).arg(g.width());
	} else if (e.anchorX == QLatin1String("stretch")) {
		position += QStringLiteral("left:%1px;right:%2px;").arg(g.x()).arg(doc.width - g.right());
	} else {
		position += QStringLiteral("left:%1px;width:%2px;").arg(g.x()).arg(g.width());
	}
	if (e.anchorY == QLatin1String("bottom")) {
		position += QStringLiteral("bottom:%1px;height:%2px;").arg(doc.height - g.bottom()).arg(g.height());
	} else if (e.anchorY == QLatin1String("center")) {
		position += QStringLiteral("top:calc(50% + %1px);height:%2px;").arg(g.y() - doc.height / 2.0).arg(g.height());
	} else if (e.anchorY == QLatin1String("stretch")) {
		position += QStringLiteral("top:%1px;bottom:%2px;").arg(g.y()).arg(doc.height - g.bottom());
	} else {
		position += QStringLiteral("top:%1px;height:%2px;").arg(g.y()).arg(g.height());
	}
	QString style = QStringLiteral("position:absolute;%1box-sizing:border-box;"
								   "color:%2;background:%3;border:%4px solid %5;border-radius:%6px;font-size:%7px;font-weight:%8;"
								   "opacity:%9;transform:rotate(%10deg);text-align:%11;display:flex;align-items:center;padding:0 10px;overflow:hidden;")
						.arg(position, cssColor(e.foreground), cssColor(e.background)).arg(e.borderWidth).arg(cssColor(e.border)).arg(e.radius)
						.arg(e.fontSize).arg(e.fontWeight).arg(e.opacity).arg(e.rotation).arg(e.align);
	if (e.gradientTo.isValid()) {
		style += QStringLiteral("background:linear-gradient(%1deg,%2,%3);").arg(e.gradientAngle).arg(cssColor(e.background), cssColor(e.gradientTo));
	}
	if (e.shadowBlur > 0) {
		style += QStringLiteral("box-shadow:0 %1px %2px %3;").arg(e.shadowY).arg(e.shadowBlur).arg(cssColor(e.shadowColor));
	}
	if (!e.fontFamily.isEmpty()) {
		style += QStringLiteral("font-family:'%1';").arg(QString(e.fontFamily).remove(QLatin1Char('\'')).toHtmlEscaped());
	}
	style += QStringLiteral("justify-content:%1;").arg(e.align == QLatin1String("center") ? QStringLiteral("center")
														   : e.align == QLatin1String("right") ? QStringLiteral("flex-end") : QStringLiteral("flex-start"));
	return style;
}

bool anchored(const Document &doc)
{
	return std::any_of(doc.elements.cbegin(), doc.elements.cend(), [](const Element &e) { return e.anchorX != QLatin1String("left") || e.anchorY != QLatin1String("top"); });
}

} // namespace

QString toHtml(const Document &doc)
{
	QString body;
	const bool responsive = anchored(doc);
	for (const Element &e : doc.elements) {
		const QString style = elementCss(doc, e);
		const QString text = e.text.toHtmlEscaped();
		// A link opens the other screen's exported page.
		const QString click = e.link.isEmpty() ? QString()
											   : QStringLiteral(" onclick=\"location.href='%1.html'\"").arg(QString::fromUtf8(QUrl::toPercentEncoding(e.link)).toHtmlEscaped());
		switch (e.kind) {
		case Kind::Button:
			body += QStringLiteral("<button style=\"%1%3\"%4>%2</button>\n").arg(style, text, click.isEmpty() ? QString() : QStringLiteral("cursor:pointer;"), click);
			break;
		case Kind::Input:
			body += QStringLiteral("<input style=\"%1\" placeholder=\"%2\">\n").arg(style, text);
			break;
		case Kind::Image:
			body += QStringLiteral("<img style=\"%1;padding:0;object-fit:cover\" src=\"%2\" alt=\"%3\">\n").arg(style, e.imagePath.toHtmlEscaped(), e.name.toHtmlEscaped());
			break;
		default:
			body += QStringLiteral("<div style=\"%1%3\"%4>%2</div>\n").arg(style, text, click.isEmpty() ? QString() : QStringLiteral("cursor:pointer;"), click);
		}
	}
	// With anchors the screen is the browser window, so resizing it shows how the layout adapts.
	const QString screen = responsive ? QStringLiteral("#screen{position:relative;width:100vw;height:100vh;min-width:64px;min-height:64px;background:%1}")
											.arg(cssColor(doc.background))
									  : QStringLiteral("#screen{position:relative;width:%1px;height:%2px;background:%3;margin:24px auto;box-shadow:0 8px 30px rgba(0,0,0,.25)}")
											.arg(doc.width).arg(doc.height).arg(cssColor(doc.background));
	return QStringLiteral("<!doctype html>\n<html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>%1</title>\n"
						  "<style>body{margin:0;font-family:system-ui,sans-serif}%2button,input{font:inherit}</style></head>\n<body><div id=\"screen\">\n%3</div></body></html>\n")
		.arg(doc.title.toHtmlEscaped(), screen, body);
}

namespace {

QString qmlString(const QString &text)
{
	QString out = text;
	out.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\"")).replace(QLatin1Char('\n'), QStringLiteral("\\n"));
	return QLatin1Char('"') + out + QLatin1Char('"');
}

QString qmlColor(const QColor &c)
{
	return QLatin1Char('"') + c.name(QColor::HexArgb) + QLatin1Char('"');
}

QString qmlId(const Element &e, int index)
{
	// A QML id: lower-case start, letters, digits and _ only.
	QString id;
	for (const QChar ch : e.name) {
		if (ch.isLetterOrNumber() && ch.unicode() < 128) {
			id += id.isEmpty() ? ch.toLower() : ch;
		} else if (!id.isEmpty() && !id.endsWith(QLatin1Char('_'))) {
			id += QLatin1Char('_');
		}
	}
	while (id.endsWith(QLatin1Char('_'))) {
		id.chop(1);
	}
	if (id.isEmpty() || id.at(0).isDigit()) {
		id.prepend(QStringLiteral("item"));
	}
	return id + QLatin1Char('_') + QString::number(index + 1);
}

} // namespace

QString toQml(const Document &doc)
{
	QString out = QStringLiteral("// Made with RYTE Dev Studio. Run with: qml <this file> (Qt 6.2 or newer)\n"
								 "import QtQuick\n%5\n"
								 "Window {\n    id: root\n    signal navigate(string screen) // a link was clicked: load that screen's file\n    width: %1\n    height: %2\n    visible: true\n    title: %3\n    color: %4\n")
					  .arg(QString::number(doc.width), QString::number(doc.height), qmlString(doc.title), qmlColor(doc.background),
						  // Only the modules the screen uses, so the file lints clean.
						  std::any_of(doc.elements.cbegin(), doc.elements.cend(), [](const Element &e) { return e.kind == Kind::Input; })
							  ? QStringLiteral("import QtQuick.Controls\n") : QString());
	for (int i = 0; i < doc.elements.size(); ++i) {
		const Element &e = doc.elements.at(i);
		const QRectF g = e.geometry;
		const QString id = qmlId(e, i);
		QStringList lines;
		// Anchors, as in the designer.
		if (e.anchorX == QLatin1String("right")) {
			lines << QStringLiteral("anchors.right: parent.right") << QStringLiteral("anchors.rightMargin: %1").arg(doc.width - g.right()) << QStringLiteral("width: %1").arg(g.width());
		} else if (e.anchorX == QLatin1String("center")) {
			lines << QStringLiteral("anchors.horizontalCenter: parent.horizontalCenter")
				  << QStringLiteral("anchors.horizontalCenterOffset: %1").arg(g.center().x() - doc.width / 2.0) << QStringLiteral("width: %1").arg(g.width());
		} else if (e.anchorX == QLatin1String("stretch")) {
			lines << QStringLiteral("anchors.left: parent.left") << QStringLiteral("anchors.leftMargin: %1").arg(g.x()) << QStringLiteral("anchors.right: parent.right")
				  << QStringLiteral("anchors.rightMargin: %1").arg(doc.width - g.right());
		} else {
			lines << QStringLiteral("x: %1").arg(g.x()) << QStringLiteral("width: %1").arg(g.width());
		}
		if (e.anchorY == QLatin1String("bottom")) {
			lines << QStringLiteral("anchors.bottom: parent.bottom") << QStringLiteral("anchors.bottomMargin: %1").arg(doc.height - g.bottom()) << QStringLiteral("height: %1").arg(g.height());
		} else if (e.anchorY == QLatin1String("center")) {
			lines << QStringLiteral("anchors.verticalCenter: parent.verticalCenter")
				  << QStringLiteral("anchors.verticalCenterOffset: %1").arg(g.center().y() - doc.height / 2.0) << QStringLiteral("height: %1").arg(g.height());
		} else if (e.anchorY == QLatin1String("stretch")) {
			lines << QStringLiteral("anchors.top: parent.top") << QStringLiteral("anchors.topMargin: %1").arg(g.y()) << QStringLiteral("anchors.bottom: parent.bottom")
				  << QStringLiteral("anchors.bottomMargin: %1").arg(doc.height - g.bottom());
		} else {
			lines << QStringLiteral("y: %1").arg(g.y()) << QStringLiteral("height: %1").arg(g.height());
		}
		lines << QStringLiteral("radius: %1").arg(e.radius) << QStringLiteral("opacity: %1").arg(e.opacity) << QStringLiteral("rotation: %1").arg(e.rotation)
			  << QStringLiteral("border.width: %1").arg(e.borderWidth) << QStringLiteral("border.color: %1").arg(qmlColor(e.border));
		if (e.gradientTo.isValid()) {
			// QML gradients run along one axis: the CSS angle is rounded to the nearest of the four.
			const int a = ((qRound(e.gradientAngle / 90.0) * 90) % 360 + 360) % 360;
			const bool horizontal = a == 90 || a == 270;
			const bool reversed = a == 0 || a == 270;
			lines << QStringLiteral("gradient: Gradient { orientation: %1; GradientStop { position: 0; color: %2 } GradientStop { position: 1; color: %3 } }")
						 .arg(horizontal ? QStringLiteral("Gradient.Horizontal") : QStringLiteral("Gradient.Vertical"), qmlColor(reversed ? e.gradientTo : e.background),
							 qmlColor(reversed ? e.background : e.gradientTo));
		} else {
			lines << QStringLiteral("color: %1").arg(qmlColor(e.kind == Kind::Text ? QColor(Qt::transparent) : e.background));
		}
		if (e.shadowBlur > 0) {
			// The designer's soft shadow: widening translucent copies below the element (z -1). Plain
			// rectangles render everywhere, unlike shader effects.
			const QColor c = e.shadowColor;
			lines << QStringLiteral("Repeater { model: 6; Rectangle { required property int index; readonly property real grow: %1 * (6 - index) / 12; z: -1; "
									"x: -grow; y: -grow + %2; width: parent.width + 2 * grow; height: parent.height + 2 * grow; radius: %3 + grow; "
									"color: Qt.rgba(%4, %5, %6, %7) } }")
						 .arg(e.shadowBlur).arg(e.shadowY).arg(e.radius).arg(c.redF(), 0, 'f', 3).arg(c.greenF(), 0, 'f', 3).arg(c.blueF(), 0, 'f', 3)
						 .arg(c.alphaF() / 6, 0, 'f', 4);
		}
		const QString hAlign = e.align == QLatin1String("center") ? QStringLiteral("Text.AlignHCenter")
			: e.align == QLatin1String("right")					   ? QStringLiteral("Text.AlignRight")
																   : QStringLiteral("Text.AlignLeft");
		const QString font = QStringLiteral("font.pixelSize: %1; font.weight: %2%3").arg(e.fontSize).arg(e.fontWeight)
								 .arg(e.fontFamily.isEmpty() ? QString() : QStringLiteral("; font.family: %1").arg(qmlString(e.fontFamily)));
		switch (e.kind) {
		case Kind::Input:
			lines << QStringLiteral("TextField { anchors.fill: parent; anchors.margins: %1; placeholderText: %2; color: %3; %4; horizontalAlignment: %5; background: null }")
						 .arg(qMax(2.0, e.borderWidth)).arg(qmlString(e.text), qmlColor(e.foreground), font, hAlign);
			break;
		case Kind::Image:
			lines << QStringLiteral("Image { anchors.fill: parent; source: %1; fillMode: Image.PreserveAspectCrop; clip: true }").arg(qmlString(e.imagePath));
			break;
		default:
			lines << QStringLiteral("Text { anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; text: %1; color: %2; %3; "
									"horizontalAlignment: %4; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }")
						 .arg(qmlString(e.text), qmlColor(e.foreground), font, hAlign);
			if (!e.link.isEmpty()) {
				lines << QStringLiteral("MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.navigate(%1) }").arg(qmlString(e.link));
			} else if (e.kind == Kind::Button) {
				lines << QStringLiteral("MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: console.log(%1) }").arg(qmlString(e.name + QStringLiteral(" clicked")));
			}
		}
		out += QStringLiteral("\n    Rectangle {\n        id: %1\n").arg(id);
		for (const QString &line : lines) {
			out += QStringLiteral("        ") + line + QLatin1Char('\n');
		}
		out += QStringLiteral("    }\n");
	}
	return out + QStringLiteral("}\n");
}

void resizeScreen(Document &doc, int width, int height)
{
	width = qBound(64, width, 8192);
	height = qBound(64, height, 8192);
	const double dw = width - doc.width;
	const double dh = height - doc.height;
	for (Element &e : doc.elements) {
		QRectF &g = e.geometry;
		if (e.anchorX == QLatin1String("right")) {
			g.translate(dw, 0);
		} else if (e.anchorX == QLatin1String("center")) {
			g.translate(dw / 2, 0);
		} else if (e.anchorX == QLatin1String("stretch")) {
			g.setWidth(qMax(1.0, g.width() + dw));
		}
		if (e.anchorY == QLatin1String("bottom")) {
			g.translate(0, dh);
		} else if (e.anchorY == QLatin1String("center")) {
			g.translate(0, dh / 2);
		} else if (e.anchorY == QLatin1String("stretch")) {
			g.setHeight(qMax(1.0, g.height() + dh));
		}
	}
	doc.width = width;
	doc.height = height;
}

namespace {

QList<int> indexes(const Document &doc, const QStringList &ids)
{
	QList<int> out;
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (ids.contains(doc.elements.at(i).id)) {
			out << i;
		}
	}
	return out;
}

} // namespace

void align(Document &doc, const QStringList &ids, Align how)
{
	const QList<int> list = indexes(doc, ids);
	if (list.isEmpty()) {
		return;
	}
	QRectF box(0, 0, doc.width, doc.height);
	if (list.size() > 1) {
		box = QRectF();
		for (int i : list) {
			box = box.isNull() ? doc.elements.at(i).geometry : box.united(doc.elements.at(i).geometry);
		}
	}
	for (int i : list) {
		QRectF &g = doc.elements[i].geometry;
		switch (how) {
		case Align::Left: g.moveLeft(box.left()); break;
		case Align::HCenter: g.moveLeft(box.center().x() - g.width() / 2); break;
		case Align::Right: g.moveRight(box.right()); break;
		case Align::Top: g.moveTop(box.top()); break;
		case Align::VCenter: g.moveTop(box.center().y() - g.height() / 2); break;
		case Align::Bottom: g.moveBottom(box.bottom()); break;
		}
	}
}

bool distribute(Document &doc, const QStringList &ids, bool horizontal)
{
	QList<int> list = indexes(doc, ids);
	if (list.size() < 3) {
		return false;
	}
	const auto start = [&](int i) { return horizontal ? doc.elements.at(i).geometry.left() : doc.elements.at(i).geometry.top(); };
	const auto size = [&](int i) { return horizontal ? doc.elements.at(i).geometry.width() : doc.elements.at(i).geometry.height(); };
	std::sort(list.begin(), list.end(), [&](int a, int b) { return start(a) < start(b); });
	double total = 0;
	for (int i : list) {
		total += size(i);
	}
	const double span = start(list.last()) + size(list.last()) - start(list.first());
	const double gap = (span - total) / (list.size() - 1);
	double at = start(list.first());
	for (int i : list) {
		QRectF &g = doc.elements[i].geometry;
		horizontal ? g.moveLeft(at) : g.moveTop(at);
		at += size(i) + gap;
	}
	return true;
}

void arrange(Document &doc, const QStringList &ids, Arrange how, double gap, int columns)
{
	QList<int> list = indexes(doc, ids);
	if (list.isEmpty()) {
		return;
	}
	// Reading order: top to bottom, then left to right.
	std::sort(list.begin(), list.end(), [&](int a, int b) {
		const QRectF ga = doc.elements.at(a).geometry;
		const QRectF gb = doc.elements.at(b).geometry;
		return qFuzzyCompare(ga.top() + 1, gb.top() + 1) ? ga.left() < gb.left() : ga.top() < gb.top();
	});
	double left = doc.elements.at(list.first()).geometry.left();
	double top = doc.elements.at(list.first()).geometry.top();
	for (int i : list) {
		left = qMin(left, doc.elements.at(i).geometry.left());
		top = qMin(top, doc.elements.at(i).geometry.top());
	}
	columns = how == Arrange::Row ? int(list.size()) : how == Arrange::Column ? 1 : qMax(1, columns);
	// Grid cells are as large as the largest element, so rows and columns line up.
	double cellW = 0;
	double cellH = 0;
	for (int i : list) {
		cellW = qMax(cellW, doc.elements.at(i).geometry.width());
		cellH = qMax(cellH, doc.elements.at(i).geometry.height());
	}
	double x = left;
	double y = top;
	for (int n = 0; n < list.size(); ++n) {
		QRectF &g = doc.elements[list.at(n)].geometry;
		const int col = n % columns;
		const int row = n / columns;
		if (how == Arrange::Grid) {
			g.moveTopLeft(QPointF(left + col * (cellW + gap), top + row * (cellH + gap)));
		} else {
			g.moveTopLeft(QPointF(x, y));
			(how == Arrange::Row ? x : y) += (how == Arrange::Row ? g.width() : g.height()) + gap;
		}
	}
}

namespace {

QString jsString(const QString &text)
{
	QString out = text;
	out.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\"")).replace(QLatin1Char('\n'), QStringLiteral("\\n"))
		.replace(QLatin1Char('<'), QStringLiteral("\\u003c"));
	return QLatin1Char('"') + out + QLatin1Char('"');
}

// "left:4px;font-size:16px" → { left: "4px", fontSize: "16px" }
QString cssToJsx(const QString &css)
{
	QStringList entries;
	for (const QString &decl : css.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
		const int colon = decl.indexOf(QLatin1Char(':'));
		if (colon <= 0) {
			continue;
		}
		QString key;
		bool upper = false;
		for (const QChar c : decl.left(colon).trimmed()) {
			if (c == QLatin1Char('-')) {
				upper = true;
			} else {
				key += upper ? c.toUpper() : c;
				upper = false;
			}
		}
		entries << QStringLiteral("%1: %2").arg(key, jsString(decl.mid(colon + 1).trimmed()));
	}
	return QStringLiteral("{ ") + entries.join(QStringLiteral(", ")) + QStringLiteral(" }");
}

int indexOfId(const Document &doc, const QString &id)
{
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (doc.elements.at(i).id == id) {
			return i;
		}
	}
	return -1;
}

} // namespace

QString toReact(const Document &doc, const QString &componentName)
{
	QString name;
	for (const QChar c : componentName) {
		if (c.isLetterOrNumber() && c.unicode() < 128) {
			name += name.isEmpty() ? c.toUpper() : c;
		}
	}
	if (name.isEmpty() || name.at(0).isDigit()) {
		name.prepend(QStringLiteral("Screen"));
	}
	const bool responsive = anchored(doc);
	QString body;
	for (const Element &e : doc.elements) {
		const QString style = cssToJsx(elementCss(doc, e) + (e.link.isEmpty() ? QString() : QStringLiteral("cursor:pointer;")));
		// createElement calls: plain JavaScript, so the file runs without a JSX build step.
		const QString click = e.link.isEmpty() ? QString() : QStringLiteral(", onClick: () => onNavigate(%1)").arg(jsString(e.link));
		const QString text = e.text.isEmpty() ? QString() : QStringLiteral(", %1").arg(jsString(e.text));
		switch (e.kind) {
		case Kind::Button:
			body += QStringLiteral("    h(\"button\", { style: %1%2 }%3),\n").arg(style, click, text);
			break;
		case Kind::Input:
			body += QStringLiteral("    h(\"input\", { style: %1, placeholder: %2 }),\n").arg(style, jsString(e.text));
			break;
		case Kind::Image:
			body += QStringLiteral("    h(\"img\", { style: { ...%1, padding: 0, objectFit: \"cover\" }, src: %2, alt: %3%4 }),\n").arg(style, jsString(e.imagePath), jsString(e.name), click);
			break;
		default:
			body += QStringLiteral("    h(\"div\", { style: %1%2 }%3),\n").arg(style, click, text);
		}
	}
	const QString screen = responsive ? QStringLiteral("{ position: \"relative\", width: \"100vw\", height: \"100vh\", background: %1, fontFamily: \"system-ui, sans-serif\" }")
											.arg(jsString(QStringLiteral("rgba(%1,%2,%3,%4)").arg(doc.background.red()).arg(doc.background.green()).arg(doc.background.blue()).arg(doc.background.alphaF(), 0, 'f', 3)))
									  : QStringLiteral("{ position: \"relative\", width: %1, height: %2, background: %3, fontFamily: \"system-ui, sans-serif\" }")
											.arg(doc.width).arg(doc.height)
											.arg(jsString(QStringLiteral("rgba(%1,%2,%3,%4)").arg(doc.background.red()).arg(doc.background.green()).arg(doc.background.blue()).arg(doc.background.alphaF(), 0, 'f', 3)));
	return QStringLiteral("// Made with RYTE Dev Studio: a React function component. It uses React.createElement,\n"
						  "// so it runs as it is, without a JSX build step.\n"
						  "// onNavigate(screen) is called when an element that links to another screen is clicked.\n\n"
						  "import React from \"react\";\n\nconst h = React.createElement;\n\n"
						  "export default function %1({ onNavigate = () => {} }) {\n  return h(\"div\", { style: %2 },\n%3  );\n}\n")
		.arg(name, screen, body);
}

QStringList descendants(const Document &doc, const QString &id)
{
	QStringList out;
	QStringList queue { id };
	while (!queue.isEmpty()) {
		const QString parent = queue.takeFirst();
		for (const Element &e : doc.elements) {
			if (e.parentId == parent && !out.contains(e.id) && e.id != id) {
				out << e.id;
				queue << e.id;
			}
		}
	}
	return out;
}

void layoutContainers(Document &doc)
{
	// Parents that are gone, or that would put an element inside itself, are dropped.
	for (Element &e : doc.elements) {
		if (e.parentId.isEmpty()) {
			continue;
		}
		QSet<QString> seen { e.id };
		QString p = e.parentId;
		while (!p.isEmpty()) {
			const int i = indexOfId(doc, p);
			if (i < 0 || seen.contains(p)) {
				e.parentId.clear();
				break;
			}
			seen.insert(p);
			p = doc.elements.at(i).parentId;
		}
	}
	// Outer containers first, so a nested container is placed before its own children.
	const auto depth = [&](const Element &e) {
		int d = 0;
		for (QString p = e.parentId; !p.isEmpty() && d < 1000; ++d) {
			p = doc.elements.at(indexOfId(doc, p)).parentId;
		}
		return d;
	};
	QList<int> containers;
	for (int i = 0; i < doc.elements.size(); ++i) {
		if (doc.elements.at(i).layout != QLatin1String("none")) {
			containers << i;
		}
	}
	std::stable_sort(containers.begin(), containers.end(), [&](int a, int b) { return depth(doc.elements.at(a)) < depth(doc.elements.at(b)); });
	for (int c : std::as_const(containers)) {
		const Element box = doc.elements.at(c);
		const QRectF inner = box.geometry.adjusted(box.padding, box.padding, -box.padding, -box.padding);
		double x = inner.left();
		double y = inner.top();
		double lineHeight = 0;
		for (int i = 0; i < doc.elements.size(); ++i) {
			Element &child = doc.elements[i];
			if (child.parentId != box.id) {
				continue;
			}
			const QSizeF size = child.geometry.size();
			if (box.layout == QLatin1String("wrap") && x > inner.left() && x + size.width() > inner.right()) {
				x = inner.left(); // next line
				y += lineHeight + box.gap;
				lineHeight = 0;
			}
			const QPointF from = child.geometry.topLeft();
			child.geometry.moveTopLeft(QPointF(x, y));
			// A container's own children travel with it.
			const QPointF delta = child.geometry.topLeft() - from;
			if (!delta.isNull()) {
				for (const QString &id : descendants(doc, child.id)) {
					doc.elements[indexOfId(doc, id)].geometry.translate(delta);
				}
			}
			if (box.layout == QLatin1String("column")) {
				y += size.height() + box.gap;
			} else {
				x += size.width() + box.gap;
				lineHeight = qMax(lineHeight, size.height());
			}
		}
	}
}

void moveBy(Document &doc, const QStringList &ids, QPointF delta)
{
	QSet<QString> moving;
	for (const QString &id : ids) {
		moving.insert(id);
		for (const QString &d : descendants(doc, id)) {
			moving.insert(d);
		}
	}
	for (Element &e : doc.elements) {
		if (moving.contains(e.id)) {
			e.geometry.translate(delta);
		}
	}
}

QString groupIntoContainer(Document &doc, const QStringList &ids, const QString &layout)
{
	QRectF bounds;
	int first = int(doc.elements.size());
	QString commonParent;
	bool sameParent = true;
	for (int i = 0; i < doc.elements.size(); ++i) {
		const Element &e = doc.elements.at(i);
		if (!ids.contains(e.id)) {
			continue;
		}
		bounds = bounds.isNull() ? e.geometry : bounds.united(e.geometry);
		first = qMin(first, i);
		if (commonParent.isEmpty() && i == first) {
			commonParent = e.parentId;
		}
		sameParent = sameParent && e.parentId == commonParent;
	}
	if (bounds.isNull()) {
		return QString();
	}
	Element box = make(Kind::Box, {}, int(doc.elements.size()) + 1);
	box.name = QStringLiteral("container %1").arg(doc.elements.size() + 1);
	box.layout = layout;
	box.geometry = bounds.adjusted(-box.padding, -box.padding, box.padding, box.padding);
	box.background = QColor(255, 255, 255, 0);
	box.border = QColor(0x99, 0x99, 0xa6);
	box.parentId = sameParent ? commonParent : QString();
	for (Element &e : doc.elements) {
		if (ids.contains(e.id)) {
			e.parentId = box.id;
		}
	}
	doc.elements.insert(first, box); // behind its children
	layoutContainers(doc);
	return box.id;
}

} // namespace UiDocument
