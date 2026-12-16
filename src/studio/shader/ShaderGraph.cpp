#include "studio/shader/ShaderGraph.h"
#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <functional>
#include <cmath>
#include <limits>

namespace ShaderGraph {
namespace {

// GLSL component count of a type (1=float .. 4=vec4). 0 means "unknown/error".
int dim(const QString &ty) { return ty==QLatin1String("float")?1:ty==QLatin1String("vec2")?2:ty==QLatin1String("vec3")?3:ty==QLatin1String("vec4")?4:0; }
QString tyName(int d) { return d==1?QStringLiteral("float"):QStringLiteral("vec%1").arg(d); }

// A GLSL float literal always needs a '.' or exponent, or the driver reads it as an int.
QString lit(double v) { QString s=QString::number(v,'g',7); if(!s.contains('.')&&!s.contains('e')&&!s.contains(QLatin1String("inf"))&&!s.contains(QLatin1String("nan"))) s+=QStringLiteral(".0"); return s; }

struct Val { QString expr; int d=0; };

Val zero(int d) { return { d==1?QStringLiteral("0.0"):QStringLiteral("%1(0.0)").arg(tyName(d)), d }; }

// Reshape a value to d components: broadcast a float, pad shorter vecs (alpha→1), swizzle longer ones.
Val cast(const Val &v, int d)
{
	if (v.d==d || d==0 || v.d==0) return { v.expr, d?d:v.d };
	if (v.d==1) return { QStringLiteral("%1(%2)").arg(tyName(d), v.expr), d };           // float broadcast
	if (v.d>d)  return { QStringLiteral("(%1).%2").arg(v.expr, QString(QLatin1String("xyzw")).left(d)), d }; // swizzle down
	QStringList pad; for (int i=v.d;i<d;++i) pad << (i==3?QStringLiteral("1.0"):QStringLiteral("0.0"));      // pad up (alpha→1)
	return { QStringLiteral("%1(%2, %3)").arg(tyName(d), v.expr, pad.join(QLatin1String(", "))), d };
}

struct Def { QStringList ins; };
const QHash<QString,Def> &defs()
{
	static const QHash<QString,Def> d {
		{ QStringLiteral("uv"),         {} },
		{ QStringLiteral("time"),       {} },
		{ QStringLiteral("resolution"), {} },
		{ QStringLiteral("float"),      {} },
		{ QStringLiteral("color"),      {} },
		{ QStringLiteral("add"),        { { QStringLiteral("a"), QStringLiteral("b") } } },
		{ QStringLiteral("mul"),        { { QStringLiteral("a"), QStringLiteral("b") } } },
		{ QStringLiteral("mix"),        { { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("t") } } },
		{ QStringLiteral("sin"),        { { QStringLiteral("x") } } },
		{ QStringLiteral("fract"),      { { QStringLiteral("x") } } },
		{ QStringLiteral("length"),     { { QStringLiteral("v") } } },
		{ QStringLiteral("output"),     { { QStringLiteral("color") } } },
	};
	return d;
}

} // namespace

QStringList nodeTypes() { auto result = defs().keys(); result.sort(); return result; }
QStringList inputPorts(const QString &type) { return defs().value(type).ins; }

QString validate(const QJsonObject &graph, bool requireOutput)
{
	if (!graph.value("nodes").isArray() || !graph.value("links").isArray()) return QStringLiteral("nodes and links must be arrays");
	const auto nodes = graph.value("nodes").toArray(), links = graph.value("links").toArray();
	if (nodes.size() > 512 || links.size() > 2048) return QStringLiteral("graph limit exceeded (512 nodes, 2048 links)");
	QHash<QString,QString> types;
	int outputs = 0;
	for (const auto &v : nodes) {
		const auto node = v.toObject(); const auto id = node.value("id").toString(), type = node.value("type").toString();
		if (id.isEmpty() || id.size() > 256 || types.contains(id)) return QStringLiteral("empty or duplicate node id");
		if (!defs().contains(type)) return QStringLiteral("unknown node type: %1").arg(type);
		types[id] = type; outputs += type == QLatin1String("output");
		auto finiteFloat = [](const QJsonValue &value) { return value.isDouble() && std::isfinite(value.toDouble()) && std::abs(value.toDouble()) <= std::numeric_limits<float>::max(); };
		if (type == QLatin1String("float") && node.contains("v") && !finiteFloat(node.value("v"))) return QStringLiteral("invalid float value");
		if (type == QLatin1String("color") && node.contains("rgba")) {
			const auto color = node.value("rgba").toArray();
			if (!node.value("rgba").isArray() || color.size() != 4) return QStringLiteral("color needs four finite components");
			for (const auto &c : color) if (!finiteFloat(c)) return QStringLiteral("invalid color component");
		}
	}
	// An editor document can retain incomplete connections while the user fixes it.
	if (!requireOutput) return {};
	if (outputs > 1) return QStringLiteral("more than one output node");
	if (requireOutput && !outputs) return QStringLiteral("no output node");
	QHash<QString,QSet<QString>> inputs;
	QHash<QString,QStringList> children;
	for (const auto &v : links) {
		const auto link = v.toObject();
		const auto from = link.value("from").toString(), to = link.value("to").toString(), port = link.value("toPort").toString();
		if (!types.contains(from) || !types.contains(to) || types.value(from) == QLatin1String("output") || !inputPorts(types.value(to)).contains(port)) return QStringLiteral("invalid link endpoint or input port");
		if (inputs[to].contains(port)) return QStringLiteral("more than one wire on an input");
		inputs[to].insert(port); children[from].append(to);
	}
	QSet<QString> active, done;
	std::function<bool(const QString &)> visit = [&](const QString &id) {
		if (active.contains(id)) return false;
		if (done.contains(id)) return true;
		active.insert(id);
		for (const auto &child : children.value(id)) if (!visit(child)) return false;
		active.remove(id); done.insert(id); return true;
	};
	for (auto it = types.begin(); it != types.end(); ++it) if (!visit(it.key())) return QStringLiteral("the graph has a loop");
	return {};
}

QString vertexShader()
{
	return QStringLiteral(
		"attribute vec2 aPos;\n"
		"varying vec2 vUv;\n"
		"void main(){ vUv = aPos*0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n");
}

Result generate(const QJsonObject &graph)
{
	const auto invalid = validate(graph);
	if (!invalid.isEmpty()) return {{}, invalid};
	QHash<QString,QJsonObject> node;
	QHash<QString,int> indices;
	for (const QJsonValue &v : graph.value(QLatin1String("nodes")).toArray()) {
		const QJsonObject n=v.toObject();
		if (!defs().contains(n.value(QLatin1String("type")).toString())) return { {}, QStringLiteral("unknown node type: %1").arg(n.value(QLatin1String("type")).toString()) };
		indices.insert(n.value("id").toString(), indices.size());
		node.insert(n.value(QLatin1String("id")).toString(), n);
	}
	// input (toId,toPort) -> source node id
	QHash<QString,QString> src;
	for (const QJsonValue &v : graph.value(QLatin1String("links")).toArray()) {
		const QJsonObject l=v.toObject();
		src.insert(l.value(QLatin1String("to")).toString()+QLatin1Char('\n')+l.value(QLatin1String("toPort")).toString(), l.value(QLatin1String("from")).toString());
	}

	QString out;            // an output node's id
	for (auto it=node.constBegin(); it!=node.constEnd(); ++it)
		if (it.value().value(QLatin1String("type")).toString()==QLatin1String("output")) { if(!out.isEmpty()) return { {}, QStringLiteral("more than one output node") }; out=it.key(); }
	if (out.isEmpty()) return { {}, QStringLiteral("no output node") };

	QStringList body;
	QHash<QString,Val> done;
	QSet<QString> stack;
	QString err;

	std::function<Val(const QString &)> visit = [&](const QString &id) -> Val {
		if (done.contains(id)) return done.value(id);
		if (stack.contains(id)) { if(err.isEmpty()) err=QStringLiteral("the graph has a loop"); return zero(1); }
		stack.insert(id);
		const QJsonObject n=node.value(id);
		const QString type=n.value(QLatin1String("type")).toString();
		const QStringList ports=defs().value(type).ins;
		QHash<QString,Val> in;
		for (const QString &p : ports) {
			const QString s=src.value(id+QLatin1Char('\n')+p);
			in.insert(p, s.isEmpty()||!node.contains(s) ? Val{} : visit(s));
		}
		Val r;
		if (type==QLatin1String("uv"))              r={ QStringLiteral("vUv"), 2 };
		else if (type==QLatin1String("time"))       r={ QStringLiteral("iTime"), 1 };
		else if (type==QLatin1String("resolution")) r={ QStringLiteral("iResolution"), 2 };
		else if (type==QLatin1String("float"))      r={ lit(n.value(QLatin1String("v")).toDouble()), 1 };
		else if (type==QLatin1String("color")) {
			const QJsonArray c=n.value(QLatin1String("rgba")).toArray();
			r={ QStringLiteral("vec4(%1, %2, %3, %4)").arg(lit(c.at(0).toDouble(1)),lit(c.at(1).toDouble(1)),lit(c.at(2).toDouble(1)),lit(c.at(3).toDouble(1))), 4 };
		}
		else if (type==QLatin1String("add") || type==QLatin1String("mul")) {
			const QChar op = type==QLatin1String("add") ? QLatin1Char('+') : QLatin1Char('*');
			Val a=in.value(QStringLiteral("a")), b=in.value(QStringLiteral("b"));
			if (!a.d) a=zero(b.d?b.d:1); if (!b.d) b=zero(a.d);
			const int d = a.d>=b.d ? a.d : b.d;    // a scalar broadcasts over a vector; two unequal vectors reshape to the larger
			if (a.d>1 && a.d!=d) a=cast(a,d);
			if (b.d>1 && b.d!=d) b=cast(b,d);
			r={ QStringLiteral("(%1 %2 %3)").arg(a.expr, QString(op), b.expr), d };
		}
		else if (type==QLatin1String("mix")) {
			Val a=in.value(QStringLiteral("a")), b=in.value(QStringLiteral("b")), t=in.value(QStringLiteral("t"));
			const int d=qMax(1,qMax(a.d,b.d)); a=cast(a.d?a:zero(d),d); b=cast(b.d?b:zero(d), d); t=cast(t.d?t:zero(1), 1);
			r={ QStringLiteral("mix(%1, %2, %3)").arg(a.expr, b.expr, t.expr), d };
		}
		else if (type==QLatin1String("sin") || type==QLatin1String("fract")) {
			Val x=in.value(QStringLiteral("x")); if(!x.d) x=zero(1);
			r={ QStringLiteral("%1(%2)").arg(type, x.expr), x.d };
		}
		else if (type==QLatin1String("length")) {
			Val v=in.value(QStringLiteral("v")); if(!v.d) v=zero(1);
			r={ v.d==1 ? QStringLiteral("abs(%1)").arg(v.expr) : QStringLiteral("length(%1)").arg(v.expr), 1 };
		}
		else if (type==QLatin1String("output")) {
			Val c=in.value(QStringLiteral("color"));
			if (!c.d) { if(err.isEmpty()) err=QStringLiteral("the output node has nothing connected"); c=zero(4); }
			r=cast(c, 4);
		}
		const QString var=QStringLiteral("n_%1").arg(indices.value(id));
		body << QStringLiteral("\t%1 %2 = %3;").arg(tyName(r.d), var, r.expr);
		r.expr=var;
		done.insert(id, r);
		stack.remove(id);
		return r;
	};

	const Val result=visit(out);
	if (!err.isEmpty()) return { {}, err };

	return { QStringLiteral(
		"#ifdef GL_ES\nprecision mediump float;\n#endif\n"
		"varying vec2 vUv;\n"
		"uniform float iTime;\n"
		"uniform vec2 iResolution;\n"
		"void main(){\n%1\n\tgl_FragColor = %2;\n}\n").arg(body.join(QLatin1Char('\n')), result.expr), {} };
}

} // namespace ShaderGraph
