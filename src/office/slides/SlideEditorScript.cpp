// Presentation editor › extensions and the AI (Scriptable, kind "slides").
#include "office/slides/SlideEditor.h"

#include "office/common/EditorKit.h"
#include "office/slides/SlideEditorParts.h"

#include <QJsonArray>

#include <cmath>

using namespace Slides;
using namespace SlideParts;

QJsonObject SlideEditor::scriptState(const QJsonObject &) const
{
	QJsonArray slides;
	for (const Slide &s : m_doc.slides) {
		QJsonArray elements;
		for (const Element &e : s.elements) {
			elements.append(QJsonObject { { "kind", e.kind == Element::Text ? "text" : e.kind == Element::Shape ? "shape" : "image" }, { "shape", e.shape },
				{ "role", e.role }, { "text", e.plain() }, { "x", e.rect.x() }, { "y", e.rect.y() }, { "width", e.rect.width() }, { "height", e.rect.height() },
				{ "fill", e.fill.isValid() ? e.fill.name() : QString() }, { "size", e.defaultSize } });
		}
		slides.append(QJsonObject { { "elements", elements }, { "background", s.background.name() }, { "notes", s.notes }, { "transition", s.transition } });
	}
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "width", m_doc.size.width() }, { "height", m_doc.size.height() }, { "current", m_current },
		{ "slides", slides } };
}

// Operations: { "op": "addSlide", "layout"?, "at"? }, { "op": "deleteSlide", "slide" }, { "op": "addText", "slide", "text", "x", "y", "width", "height", "size"? },
// { "op": "addShape", "slide", "shape", "x", "y", "width", "height", "fill"? }, { "op": "setText", "slide", "element", "text" },
// { "op": "move", "slide", "element", "x", "y", "width"?, "height"? }, { "op": "remove", "slide", "element" }, { "op": "notes", "slide", "text" },
// { "op": "background", "slide", "color" }, { "op": "theme", "id" }
bool SlideEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Presentation p = m_doc;
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		const int s = o.value(QStringLiteral("slide")).toInt(m_current);
		const bool needsSlide = op != QLatin1String("addSlide") && op != QLatin1String("theme");
		if (needsSlide && (s < 0 || s >= p.slides.size())) {
			*error = QStringLiteral("No slide %1").arg(s);
			return false;
		}
		const int el = o.value(QStringLiteral("element")).toInt(-1);
		const bool needsElement = op == QLatin1String("setText") || op == QLatin1String("move") || op == QLatin1String("remove");
		if (needsElement && (el < 0 || el >= p.slides[s].elements.size())) {
			*error = QStringLiteral("No element %1 on slide %2").arg(el).arg(s);
			return false;
		}
		const QRectF rect(o.value(QStringLiteral("x")).toDouble(100), o.value(QStringLiteral("y")).toDouble(100), o.value(QStringLiteral("width")).toDouble(400),
			o.value(QStringLiteral("height")).toDouble(100));
		if (op == QLatin1String("addSlide")) {
			const QString layout = o.value(QStringLiteral("layout")).toString(QStringLiteral("titleContent"));
			p.slides.insert(qBound(0, o.value(QStringLiteral("at")).toInt(int(p.slides.size())), int(p.slides.size())),
				makeSlide(layoutIds().contains(layout) ? layout : QStringLiteral("blank"), p.size));
		} else if (op == QLatin1String("deleteSlide")) {
			p.slides.removeAt(s);
		} else if (op == QLatin1String("addText")) {
			Element e;
			e.rect = rect;
			e.defaultSize = o.value(QStringLiteral("size")).toDouble(24);
			e.setPlain(o.value(QStringLiteral("text")).toString());
			p.slides[s].elements << e;
		} else if (op == QLatin1String("addShape")) {
			Element e;
			e.kind = Element::Shape;
			e.shape = o.value(QStringLiteral("shape")).toString(QStringLiteral("rect"));
			e.rect = rect;
			e.fill = QColor(o.value(QStringLiteral("fill")).toString(QStringLiteral("#4372c4")));
			e.setPlain(o.value(QStringLiteral("text")).toString());
			p.slides[s].elements << e;
		} else if (op == QLatin1String("setText")) {
			p.slides[s].elements[el].setPlain(o.value(QStringLiteral("text")).toString());
		} else if (op == QLatin1String("move")) {
			QRectF r = p.slides[s].elements[el].rect;
			r.moveTo(o.value(QStringLiteral("x")).toDouble(r.x()), o.value(QStringLiteral("y")).toDouble(r.y()));
			r.setWidth(o.value(QStringLiteral("width")).toDouble(r.width()));
			r.setHeight(o.value(QStringLiteral("height")).toDouble(r.height()));
			p.slides[s].elements[el].rect = r;
		} else if (op == QLatin1String("remove")) {
			p.slides[s].elements.removeAt(el);
		} else if (op == QLatin1String("notes")) {
			p.slides[s].notes = o.value(QStringLiteral("text")).toString();
		} else if (op == QLatin1String("background")) {
			p.slides[s].background = QColor(o.value(QStringLiteral("color")).toString());
		} else if (op == QLatin1String("theme")) {
			bool found = false;
			for (const Theme &t : themes()) {
				if (t.id == o.value(QStringLiteral("id")).toString()) {
					applyTheme(p, t);
					found = true;
				}
			}
			if (!found) {
				*error = QStringLiteral("No theme \"%1\"").arg(o.value(QStringLiteral("id")).toString());
				return false;
			}
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&p](Presentation &target) { target = p; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
