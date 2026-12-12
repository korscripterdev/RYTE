#include "studio/game/LogicGraph.h"
#include <QJsonArray>
#include <QHash>
#include <QSet>
#include <functional>
QString GameLogic::validate(const QJsonObject &graph)
{
	const auto nodes = graph.value("nodes").toArray();
	if (nodes.size() > 512) return QStringLiteral("too-many-nodes");
	QHash<QString,QJsonObject> index;
	for (const auto &value : nodes) {
		const auto node = value.toObject(); const QString id=node.value("id").toString(), type=node.value("type").toString();
		if (id.isEmpty() || index.contains(id)) return QStringLiteral("duplicate-id");
		if (type != QLatin1String("event") && type != QLatin1String("condition") && type != QLatin1String("action")) return QStringLiteral("unknown-type");
		if (type == QLatin1String("event") && node.value("when").toString().isEmpty()) return QStringLiteral("missing-trigger");
		if (type == QLatin1String("action") && node.value("do").toObject().value("action").toString().isEmpty()) return QStringLiteral("missing-action");
		index.insert(id,node);
	}
	QSet<QString> active, done;
	std::function<QString(const QString &)> visit = [&](const QString &id) -> QString {
		if (active.contains(id)) return QStringLiteral("cycle");
		if (done.contains(id)) return {};
		active.insert(id);
		const auto node = index.value(id);
		for (const char *port : {"next","yes","no"}) {
			const QString target=node.value(QLatin1String(port)).toString(); if (target.isEmpty()) continue;
			if (!index.contains(target) || index[target].value("type") == QLatin1String("event")) return QStringLiteral("invalid-target");
			const QString error=visit(target); if (!error.isEmpty()) return error;
		}
		active.remove(id); done.insert(id); return {};
	};
	for (auto it=index.begin();it!=index.end();++it) { const auto error=visit(it.key()); if(!error.isEmpty()) return error; }
	return {};
}
