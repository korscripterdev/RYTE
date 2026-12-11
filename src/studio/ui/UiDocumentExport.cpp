// UI designs › export: a standalone HTML page, Qt Quick (QML) and React (JSX).
#include "studio/ui/UiDocument.h"

#include "studio/ui/UiDocumentInternal.h"

#include <QUrl>

#include <algorithm>

using namespace UiDocument::Internal;

namespace UiDocument {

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

} // namespace UiDocument
