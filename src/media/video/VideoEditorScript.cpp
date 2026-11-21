// Video editor › extensions and the AI (Scriptable, kind "video").
#include "media/video/VideoEditor.h"

#include "core/Env.h"
#include "office/common/EditorKit.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>

using namespace VideoProject;

QJsonObject VideoEditor::scriptState(const QJsonObject &) const
{
	const QJsonObject doc = QJsonDocument::fromJson(toJson(m_project, QString())).object();
	QJsonObject out = doc;
	out.insert(QStringLiteral("kind"), scriptKind());
	out.insert(QStringLiteral("path"), m_path);
	out.insert(QStringLiteral("playhead"), m_playhead);
	out.insert(QStringLiteral("duration"), m_project.duration());
	out.insert(QStringLiteral("selected"), m_selected);
	return out;
}

// Operations: { "op": "addMedia", "file", "start"?, "track"? }, { "op": "addTitle", "text", "start", "duration" },
// { "op": "set", "clip", properties as in the project file }, { "op": "split", "clip", "at" }, { "op": "remove", "clip" },
// { "op": "playhead", "at" }
bool VideoEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Project p = m_project;
	int changed = 0;
	QJsonArray created;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		if (op == QLatin1String("addMedia")) {
			const QString file = o.value(QStringLiteral("file")).toString();
			if (!QFileInfo::exists(file)) {
				*error = QStringLiteral("No such file: %1").arg(file);
				return false;
			}
			const MediaInfo mi = info(QFileInfo(file).absoluteFilePath());
			Clip c;
			c.id = newId();
			c.source = QFileInfo(file).absoluteFilePath();
			c.start = o.value(QStringLiteral("start")).toDouble(m_playhead);
			c.out = mi.duration > 0 && !mi.isImage ? mi.duration : 5;
			c.track = qBound(0, o.value(QStringLiteral("track")).toInt(mi.hasVideo ? 0 : 2), int(p.tracks.size()) - 1);
			p.clips << c;
			created.append(c.id);
		} else if (op == QLatin1String("addTitle")) {
			Clip c;
			c.id = newId();
			c.kind = Clip::Title;
			c.text = o.value(QStringLiteral("text")).toString();
			c.start = o.value(QStringLiteral("start")).toDouble(m_playhead);
			c.out = qMax(0.1, o.value(QStringLiteral("duration")).toDouble(4));
			c.track = 1;
			p.clips << c;
			created.append(c.id);
		} else if (op == QLatin1String("set") || op == QLatin1String("split") || op == QLatin1String("remove")) {
			const int i = p.clipIndex(o.value(QStringLiteral("clip")).toString());
			if (i < 0) {
				*error = QStringLiteral("No clip \"%1\"").arg(o.value(QStringLiteral("clip")).toString());
				return false;
			}
			if (op == QLatin1String("remove")) {
				p.clips.removeAt(i);
			} else if (op == QLatin1String("split")) {
				QString id;
				if (!split(p, p.clips[i].id, o.value(QStringLiteral("at")).toDouble(), &id)) {
					*error = QStringLiteral("The time is not inside the clip");
					return false;
				}
				created.append(id);
			} else {
				// Through JSON so every property is checked the same way as a file.
				QJsonObject whole = QJsonDocument::fromJson(toJson(p, QString())).object();
				QJsonArray clips = whole.value(QStringLiteral("clips")).toArray();
				QJsonObject c = clips[i].toObject();
				for (auto it = o.begin(); it != o.end(); ++it) {
					if (it.key() != QLatin1String("op") && it.key() != QLatin1String("clip") && it.key() != QLatin1String("id")) c.insert(it.key(), it.value());
				}
				clips[i] = c;
				whole.insert(QStringLiteral("clips"), clips);
				Project checked;
				if (!fromJson(QJsonDocument(whole).toJson(), QString(), &checked, error)) return false;
				p = checked;
			}
		} else if (op == QLatin1String("playhead")) {
			setPlayhead(o.value(QStringLiteral("at")).toDouble());
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&p](Project &target) { target = p; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
		result->insert(QStringLiteral("created"), created);
	}
	return true;
}
