// 3D editor › extensions and the AI (Scriptable, kind "model3d").
#include "office/model3d/ModelEditor.h"

#include "office/common/EditorKit.h"
#include "office/model3d/ModelEditorParts.h"

#include <QJsonArray>

#include <algorithm>
#include <functional>
#include <cmath>

using namespace Scene3D;

QJsonObject ModelEditor::scriptState(const QJsonObject &) const
{
	QJsonArray objects;
	for (const Object &o : m_scene.objects) {
		objects.append(QJsonObject { { "name", o.name }, { "visible", o.visible }, { "color", o.color.name() },
			{ "position", QJsonArray { o.position.x(), o.position.y(), o.position.z() } }, { "rotation", QJsonArray { o.rotation.x(), o.rotation.y(), o.rotation.z() } },
			{ "scale", QJsonArray { o.scale.x(), o.scale.y(), o.scale.z() } }, { "vertices", int(o.mesh.vertices.size()) }, { "triangles", int(o.mesh.triangles.size()) } });
	}
	QJsonArray sel;
	for (int i : m_selected) sel.append(i);
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "objects", objects }, { "selection", sel } };
}

// Operations: { "op": "add", "primitive": "cube", "name"?, "position"?, "color"? }, { "op": "set", "object", "position"?, "rotation"?, "scale"?,
// "color"?, "name"?, "visible"? }, { "op": "remove", "object" }, { "op": "duplicate", "object" }
bool ModelEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Scene s = m_scene;
	const auto vec = [](const QJsonValue &v, const QVector3D &fallback) {
		const QJsonArray a = v.toArray();
		return a.size() == 3 ? QVector3D(float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble())) : fallback;
	};
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		const int i = o.value(QStringLiteral("object")).toInt(-1);
		if (op != QLatin1String("add") && (i < 0 || i >= s.objects.size())) {
			*error = QStringLiteral("No object %1").arg(i);
			return false;
		}
		if (op == QLatin1String("add")) {
			const int kind = primitiveNames().indexOf(o.value(QStringLiteral("primitive")).toString(QStringLiteral("cube")));
			if (kind < 0) {
				*error = QStringLiteral("Unknown primitive (use %1)").arg(primitiveNames().join(QStringLiteral(", ")));
				return false;
			}
			Object obj = makePrimitive(Primitive(kind), 32);
			obj.name = o.value(QStringLiteral("name")).toString(obj.name);
			obj.position = vec(o.value(QStringLiteral("position")), QVector3D());
			if (QColor(o.value(QStringLiteral("color")).toString()).isValid()) obj.color = QColor(o.value(QStringLiteral("color")).toString());
			s.objects << obj;
		} else if (op == QLatin1String("set")) {
			Object &obj = s.objects[i];
			obj.position = vec(o.value(QStringLiteral("position")), obj.position);
			obj.rotation = vec(o.value(QStringLiteral("rotation")), obj.rotation);
			obj.scale = vec(o.value(QStringLiteral("scale")), obj.scale);
			if (o.contains(QStringLiteral("name"))) obj.name = o.value(QStringLiteral("name")).toString();
			if (o.contains(QStringLiteral("visible"))) obj.visible = o.value(QStringLiteral("visible")).toBool();
			if (QColor(o.value(QStringLiteral("color")).toString()).isValid()) obj.color = QColor(o.value(QStringLiteral("color")).toString());
		} else if (op == QLatin1String("remove")) {
			s.objects.removeAt(i);
		} else if (op == QLatin1String("duplicate")) {
			s.objects << s.objects[i];
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&s](Scene &target) { target = s; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
