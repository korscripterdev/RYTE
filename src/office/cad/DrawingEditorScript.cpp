// CAD editor › extensions and the AI (Scriptable, kind "drawing").
#include "office/cad/DrawingEditor.h"

#include "core/Settings.h"
#include "office/cad/DrawingEditorParts.h"
#include "office/common/EditorKit.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;
using namespace CadParts;

QJsonObject DrawingEditor::scriptState(const QJsonObject &) const
{
	QJsonArray entities;
	static const char *kinds[] = { "line", "circle", "arc", "polyline", "ellipse", "text", "point" };
	for (const Entity &e : m_drawing.entities) {
		QJsonArray pts;
		for (const QPointF &p : e.points) pts.append(QJsonArray { p.x(), p.y() });
		entities.append(QJsonObject { { "kind", kinds[int(e.kind)] }, { "layer", e.layer }, { "points", pts }, { "center", QJsonArray { e.center.x(), e.center.y() } },
			{ "radius", e.radius }, { "start", e.startAngle }, { "end", e.endAngle }, { "closed", e.closed }, { "text", e.text } });
	}
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "layers", QJsonArray::fromStringList(m_drawing.layers) }, { "entities", entities } };
}

// Operations: { "op": "line", "from": [x, y], "to": [x, y] }, { "op": "polyline", "points": [[x, y]…], "closed"? },
// { "op": "circle", "center", "radius" }, { "op": "arc", "center", "radius", "start", "end" }, { "op": "text", "at", "text", "height"? },
// { "op": "layer", "name", "color"? } (adds or recolours), { "op": "remove", "entity" }, { "op": "move", "entity", "by": [dx, dy] }.
// Shapes go on "layer" or the current layer.
bool DrawingEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Dxf::Drawing d = m_drawing;
	const auto pt = [](const QJsonValue &v) {
		const QJsonArray a = v.toArray();
		return QPointF(a.size() > 0 ? a.at(0).toDouble() : 0, a.size() > 1 ? a.at(1).toDouble() : 0);
	};
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		Entity e;
		e.layer = o.value(QStringLiteral("layer")).toString(m_layer);
		if (!d.layers.contains(e.layer)) d.layers << e.layer;
		if (op == QLatin1String("line")) {
			e.kind = Entity::Line;
			e.points = { pt(o.value(QStringLiteral("from"))), pt(o.value(QStringLiteral("to"))) };
			d.entities << e;
		} else if (op == QLatin1String("polyline")) {
			e.kind = Entity::Polyline;
			for (const QJsonValue &p : o.value(QStringLiteral("points")).toArray()) e.points << pt(p);
			e.closed = o.value(QStringLiteral("closed")).toBool();
			if (e.points.size() < 2) {
				*error = QStringLiteral("A polyline needs two points or more");
				return false;
			}
			d.entities << e;
		} else if (op == QLatin1String("circle") || op == QLatin1String("arc")) {
			e.kind = op == QLatin1String("circle") ? Entity::Circle : Entity::Arc;
			e.center = pt(o.value(QStringLiteral("center")));
			e.radius = o.value(QStringLiteral("radius")).toDouble();
			e.startAngle = o.value(QStringLiteral("start")).toDouble(0);
			e.endAngle = o.value(QStringLiteral("end")).toDouble(360);
			if (e.radius <= 0) {
				*error = QStringLiteral("The radius must be more than 0");
				return false;
			}
			d.entities << e;
		} else if (op == QLatin1String("text")) {
			e.kind = Entity::Text;
			e.points = { pt(o.value(QStringLiteral("at"))) };
			e.text = o.value(QStringLiteral("text")).toString();
			e.height = o.value(QStringLiteral("height")).toDouble(2.5);
			d.entities << e;
		} else if (op == QLatin1String("layer")) {
			const QString name = o.value(QStringLiteral("name")).toString();
			if (name.isEmpty()) {
				*error = QStringLiteral("A layer needs a name");
				return false;
			}
			if (!d.layers.contains(name)) d.layers << name;
			d.layerColors.insert(name, qBound(1, o.value(QStringLiteral("color")).toInt(d.layerColors.value(name, 7)), 255));
		} else if (op == QLatin1String("remove") || op == QLatin1String("move")) {
			const int i = o.value(QStringLiteral("entity")).toInt(-1);
			if (i < 0 || i >= d.entities.size()) {
				*error = QStringLiteral("No entity %1").arg(i);
				return false;
			}
			if (op == QLatin1String("remove")) d.entities.removeAt(i); else Dxf::translate(d.entities[i], pt(o.value(QStringLiteral("by"))));
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&d](Dxf::Drawing &target) { target = d; });
	refreshLayers();
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
