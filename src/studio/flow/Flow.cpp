#include "studio/flow/Flow.h"
#include "studio/flow/FlowInternal.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <cfenv>
#include <cmath>

using namespace Flow::Internal;

namespace Flow {

int Graph::indexOf(const QString &id) const
{
	for (int i = 0; i < nodes.size(); ++i) {
		if (nodes.at(i).id == id) {
			return i;
		}
	}
	return -1;
}

QString Graph::next(const QString &from, const QString &port) const
{
	for (const Edge &e : edges) {
		if (e.from == from && e.port == port) {
			return e.to;
		}
	}
	return QString();
}

QString Graph::startId() const
{
	for (const Node &n : nodes) {
		if (n.type == QLatin1String("start")) {
			return n.id;
		}
	}
	return QString();
}

QStringList nodeTypes()
{
	return { QStringLiteral("print"), QStringLiteral("set"), QStringLiteral("if"), QStringLiteral("while"), QStringLiteral("end") };
}

QStringList outputPorts(const QString &type)
{
	if (type == QLatin1String("if")) {
		return { QStringLiteral("then"), QStringLiteral("else") };
	}
	if (type == QLatin1String("while")) {
		return { QStringLiteral("loop"), QStringLiteral("done") };
	}
	if (type == QLatin1String("end")) {
		return {};
	}
	return { QStringLiteral("next") };
}

QStringList propNames(const QString &type)
{
	if (type == QLatin1String("print")) {
		return { QStringLiteral("text") };
	}
	if (type == QLatin1String("set")) {
		return { QStringLiteral("variable"), QStringLiteral("value") };
	}
	if (type == QLatin1String("if") || type == QLatin1String("while")) {
		return { QStringLiteral("condition") };
	}
	return {};
}

QString summary(const Node &n)
{
	const auto p = [&](const char *key) { return n.props.value(QString::fromLatin1(key)); };
	if (n.type == QLatin1String("print")) {
		return QStringLiteral("print(%1)").arg(p("text"));
	}
	if (n.type == QLatin1String("set")) {
		return QStringLiteral("%1 = %2").arg(p("variable"), p("value"));
	}
	if (n.type == QLatin1String("if")) {
		return QStringLiteral("if %1").arg(p("condition"));
	}
	if (n.type == QLatin1String("while")) {
		return QStringLiteral("while %1").arg(p("condition"));
	}
	return n.type;
}

Graph makeNew()
{
	Graph g;
	g.nodes << Node { QStringLiteral("start"), QStringLiteral("start"), QPointF(40, 40), {} };
	return g;
}

QByteArray toJson(const Graph &g)
{
	QJsonArray nodes;
	for (const Node &n : g.nodes) {
		QJsonObject props;
		for (auto it = n.props.cbegin(); it != n.props.cend(); ++it) {
			props.insert(it.key(), it.value());
		}
		nodes.append(QJsonObject { { QStringLiteral("id"), n.id }, { QStringLiteral("type"), n.type }, { QStringLiteral("x"), n.pos.x() },
			{ QStringLiteral("y"), n.pos.y() }, { QStringLiteral("props"), props } });
	}
	QJsonArray edges;
	for (const Edge &e : g.edges) {
		edges.append(QJsonObject { { QStringLiteral("from"), e.from }, { QStringLiteral("port"), e.port }, { QStringLiteral("to"), e.to } });
	}
	return QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), kFormatVersion }, { QStringLiteral("nodes"), nodes }, { QStringLiteral("edges"), edges } })
		.toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, Graph *out, QString *error)
{
	if (json.size() > 16 * 1024 * 1024) {
		*error = QStringLiteral("The file is too large");
		return false;
	}
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	if (o.isEmpty()) {
		*error = QStringLiteral("Not a flow file");
		return false;
	}
	if (o.value(QStringLiteral("formatVersion")).toInt(kFormatVersion) > kFormatVersion) {
		*error = QStringLiteral("Made by a newer RYTE");
		return false;
	}
	Graph g;
	const QStringList types = nodeTypes() << QStringLiteral("start");
	for (const QJsonValue &v : o.value(QStringLiteral("nodes")).toArray()) {
		const QJsonObject n = v.toObject();
		Node node { n.value(QStringLiteral("id")).toString().left(64), n.value(QStringLiteral("type")).toString(),
			QPointF(qBound(-100000.0, n.value(QStringLiteral("x")).toDouble(), 100000.0), qBound(-100000.0, n.value(QStringLiteral("y")).toDouble(), 100000.0)), {} };
		if (node.id.isEmpty() || !types.contains(node.type) || g.indexOf(node.id) >= 0 || g.nodes.size() >= kMaxNodes) {
			continue;
		}
		const QJsonObject props = n.value(QStringLiteral("props")).toObject();
		for (const QString &name : propNames(node.type)) {
			node.props.insert(name, props.value(name).toString().left(10000));
		}
		g.nodes << node;
	}
	if (g.startId().isEmpty()) {
		g.nodes.prepend(makeNew().nodes.first());
	}
	for (const QJsonValue &v : o.value(QStringLiteral("edges")).toArray()) {
		const QJsonObject e = v.toObject();
		const Edge edge { e.value(QStringLiteral("from")).toString(), e.value(QStringLiteral("port")).toString(), e.value(QStringLiteral("to")).toString() };
		const int from = g.indexOf(edge.from);
		if (from >= 0 && g.indexOf(edge.to) >= 0 && outputPorts(g.nodes.at(from).type).contains(edge.port) && g.next(edge.from, edge.port).isEmpty()) {
			g.edges << edge;
		}
	}
	*out = g;
	return true;
}

void connect(Graph &g, const QString &from, const QString &port, const QString &to)
{
	g.edges.removeIf([&](const Edge &e) { return e.from == from && e.port == port; });
	if (!to.isEmpty()) {
		g.edges << Edge { from, port, to };
	}
}

QString addNode(Graph &g, const QString &type, QPointF pos)
{
	Node n { QUuid::createUuid().toString(QUuid::Id128).left(10), type, pos, {} };
	for (const QString &name : propNames(type)) {
		n.props.insert(name, QString());
	}
	g.nodes << n;
	return n.id;
}

void removeNode(Graph &g, const QString &id)
{
	if (id == g.startId()) {
		return; // every program has its start
	}
	g.nodes.removeIf([&](const Node &n) { return n.id == id; });
	g.edges.removeIf([&](const Edge &e) { return e.from == id || e.to == id; });
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Runner
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Structure: blocks and code
// ---------------------------------------------------------------------------

} // namespace Flow
