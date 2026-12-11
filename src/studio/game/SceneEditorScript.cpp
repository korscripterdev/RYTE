// Game scene editor › extensions and the AI (Scriptable, kind "scene").
#include "studio/game/SceneEditor.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QJsonArray>
#include <QTimer>
#include <QUuid>

#include <cmath>

using namespace SceneParts;

QJsonObject SceneEditor::scriptState(const QJsonObject &) const
{
	QJsonObject out = m_scene;
	out.insert(QStringLiteral("kind"), scriptKind());
	out.insert(QStringLiteral("path"), m_path);
	out.insert(QStringLiteral("selected"), m_selected);
	out.insert(QStringLiteral("playing"), m_play != nullptr);
	if (m_play) {
		out.insert(QStringLiteral("paused"), m_paused);
		QJsonObject live = m_play->snapshot();
		live.insert(QStringLiteral("errors"), QJsonArray::fromStringList(m_play->errors()));
		out.insert(QStringLiteral("live"), live); // the running game: time, frame, variables, positions, events that ran
	}
	return out;
}

// Operations: { "op": "add", "entity": {…} }, { "op": "set", "id", "entity": {…} } (fields merged),
// { "op": "remove", "id" }, { "op": "scene", "values": {…} } (width, height, gravity, variables…), { "op": "play" }, { "op": "stop" },
// { "op": "pause" }, { "op": "resume" }, { "op": "step", "frames": n } (the running game; step pauses it)
bool SceneEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	QJsonObject s = m_scene;
	int changed = 0;
	QJsonArray created;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		QJsonArray ents = s.value(QStringLiteral("entities")).toArray();
		if (op == QLatin1String("add")) {
			QJsonObject e = o.value(QStringLiteral("entity")).toObject();
			if (e.value(QStringLiteral("id")).toString().isEmpty()) e.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::Id128).left(10));
			ents.append(e);
			created.append(e.value(QStringLiteral("id")));
		} else if (op == QLatin1String("set") || op == QLatin1String("remove")) {
			const QString id = o.value(QStringLiteral("id")).toString();
			int at = -1;
			for (int i = 0; i < ents.size(); ++i) {
				if (ents[i].toObject().value(QStringLiteral("id")).toString() == id) at = i;
			}
			if (at < 0) {
				*error = QStringLiteral("No object \"%1\"").arg(id);
				return false;
			}
			if (op == QLatin1String("remove")) {
				ents.removeAt(at);
			} else {
				QJsonObject e = ents[at].toObject();
				const QJsonObject changes = o.value(QStringLiteral("entity")).toObject();
				for (auto it = changes.begin(); it != changes.end(); ++it) {
					if (it.key() == QLatin1String("components")) {
						QJsonObject c = e.value(QStringLiteral("components")).toObject();
						const QJsonObject nc = it.value().toObject();
						for (auto k = nc.begin(); k != nc.end(); ++k) {
							if (k.value().isNull()) c.remove(k.key()); else c.insert(k.key(), k.value());
						}
						e.insert(QStringLiteral("components"), c);
					} else if (it.key() != QLatin1String("id")) {
						e.insert(it.key(), it.value());
					}
				}
				ents[at] = e;
			}
		} else if (op == QLatin1String("scene")) {
			const QJsonObject values = o.value(QStringLiteral("values")).toObject();
			for (auto it = values.begin(); it != values.end(); ++it) {
				if (it.key() != QLatin1String("entities")) s.insert(it.key(), it.value());
			}
		} else if (op == QLatin1String("play")) {
			QTimer::singleShot(0, this, &SceneEditor::play);
		} else if (op == QLatin1String("stop")) {
			QTimer::singleShot(0, this, &SceneEditor::stop);
		} else if (op == QLatin1String("pause") || op == QLatin1String("resume") || op == QLatin1String("step")) {
			if (!m_play) {
				*error = QStringLiteral("The game is not running: play it first");
				return false;
			}
			if (op == QLatin1String("step")) {
				const int frames = qBound(1, o.value(QStringLiteral("frames")).toInt(1), 600);
				for (int i = 0; i < frames; ++i) {
					if (stepFrame()) break; // a breakpoint
				}
			} else {
				setPaused(op == QLatin1String("pause"));
			}
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		s.insert(QStringLiteral("entities"), ents);
		++changed;
	}
	if (s != m_scene) edit(tr("Extension Change"), [&s](QJsonObject &target) { target = s; }); // play controls change nothing
	refreshTree();
	refreshInspector();
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
		result->insert(QStringLiteral("created"), created);
	}
	return true;
}
