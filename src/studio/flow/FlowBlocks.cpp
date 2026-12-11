// Flows › the same flow as nested blocks, and Python export.
#include "studio/flow/Flow.h"

#include "studio/flow/FlowInternal.h"

#include <cmath>

using namespace Flow::Internal;

namespace Flow {

namespace {

QSet<QString> reach(const Graph &g, const QString &from, const QSet<QString> &stop)
{
	QSet<QString> seen;
	QList<QString> queue;
	if (!from.isEmpty()) {
		queue << from;
	}
	while (!queue.isEmpty()) {
		const QString id = queue.takeFirst();
		if (id.isEmpty() || seen.contains(id) || stop.contains(id)) {
			continue;
		}
		seen.insert(id);
		const int i = g.indexOf(id);
		if (i < 0) {
			continue;
		}
		for (const QString &port : outputPorts(g.nodes.at(i).type)) {
			queue << g.next(id, port);
		}
	}
	return seen;
}

class Structurer
{
public:
	explicit Structurer(const Graph &g)
		: m_g(g)
	{
	}
	QString error;

	// Blocks from `id` until the program ends or a step in `stop`; `exit` says which.
	QList<Block> walk(QString id, const QSet<QString> &stop, QString *exit)
	{
		QList<Block> out;
		while (error.isEmpty() && !id.isEmpty() && !stop.contains(id)) {
			if (m_placed.contains(id)) {
				error = QStringLiteral("a step is reached from two places that do not join like an if or a loop");
				break;
			}
			m_placed.insert(id);
			const int i = m_g.indexOf(id);
			const Node &n = m_g.nodes.at(i);
			if (n.type == QLatin1String("if")) {
				const QString thenStart = m_g.next(id, QStringLiteral("then"));
				const QString elseStart = m_g.next(id, QStringLiteral("else"));
				const QSet<QString> fromThen = reach(m_g, thenStart, stop);
				// Where the two branches meet: the first step after the else branch starts that the then branch also reaches.
				QString join;
				QList<QString> queue { elseStart };
				QSet<QString> seen;
				while (!queue.isEmpty() && join.isEmpty()) {
					const QString c = queue.takeFirst();
					if (c.isEmpty() || seen.contains(c) || stop.contains(c)) {
						continue;
					}
					seen.insert(c);
					if (fromThen.contains(c)) {
						join = c;
						break;
					}
					const int ci = m_g.indexOf(c);
					for (const QString &port : outputPorts(m_g.nodes.at(ci).type)) {
						queue << m_g.next(c, port);
					}
				}
				QSet<QString> inner = stop;
				if (!join.isEmpty()) {
					inner.insert(join);
				}
				QString thenExit, elseExit;
				Block b { id, summary(n), {} };
				Block thenBlock { QString(), QStringLiteral("then"), walk(thenStart, inner, &thenExit) };
				Block elseBlock { QString(), QStringLiteral("else"), walk(elseStart, inner, &elseExit) };
				b.children << thenBlock;
				if (!elseBlock.children.isEmpty()) {
					b.children << elseBlock;
				}
				out << b;
				id = join;
				continue;
			}
			if (n.type == QLatin1String("while")) {
				QSet<QString> inner = stop;
				inner.insert(id);
				QString bodyExit;
				Block b { id, summary(n), walk(m_g.next(id, QStringLiteral("loop")), inner, &bodyExit) };
				if (error.isEmpty() && bodyExit != id && !b.children.isEmpty()) {
					error = QStringLiteral("the steps of a loop must lead back to its while step");
				}
				out << b;
				id = m_g.next(id, QStringLiteral("done"));
				continue;
			}
			if (n.type != QLatin1String("start")) {
				out << Block { id, summary(n), {} };
			}
			if (n.type == QLatin1String("end")) {
				id.clear();
				break;
			}
			id = m_g.next(id, QStringLiteral("next"));
		}
		*exit = id;
		return out;
	}

private:
	const Graph &m_g;
	QSet<QString> m_placed;
};

void emitPython(const Graph &g, const QList<Block> &blocks, int depth, QStringList &lines)
{
	const QString indent(depth * 4, QLatin1Char(' '));
	if (blocks.isEmpty()) {
		lines << indent + QStringLiteral("pass");
		return;
	}
	for (const Block &b : blocks) {
		const Node &n = g.nodes.at(g.indexOf(b.nodeId));
		const auto p = [&](const char *key) { return n.props.value(QString::fromLatin1(key)).trimmed(); };
		if (n.type == QLatin1String("print")) {
			lines << indent + QStringLiteral("print(%1)").arg(p("text"));
		} else if (n.type == QLatin1String("set")) {
			lines << indent + QStringLiteral("%1 = %2").arg(p("variable"), p("value"));
		} else if (n.type == QLatin1String("end")) {
			lines << indent + QStringLiteral("return");
		} else if (n.type == QLatin1String("while")) {
			lines << indent + QStringLiteral("while %1:").arg(p("condition"));
			emitPython(g, b.children, depth + 1, lines);
		} else if (n.type == QLatin1String("if")) {
			lines << indent + QStringLiteral("if %1:").arg(p("condition"));
			emitPython(g, b.children.value(0).children, depth + 1, lines);
			if (b.children.size() > 1) {
				lines << indent + QStringLiteral("else:");
				emitPython(g, b.children.at(1).children, depth + 1, lines);
			}
		}
	}
}

} // namespace

bool blocks(const Graph &graph, QList<Block> *out, QString *error)
{
	Structurer s(graph);
	QString exit;
	*out = s.walk(graph.startId(), {}, &exit);
	*error = s.error;
	return s.error.isEmpty();
}

bool toPython(const Graph &graph, QString *code, QString *error)
{
	QList<Block> list;
	if (!blocks(graph, &list, error)) {
		return false;
	}
	// Every expression is checked here, so the exported file never holds something RYTE cannot run.
	for (const Node &n : graph.nodes) {
		if (n.type == QLatin1String("set") && !isValidName(n.props.value(QStringLiteral("variable")).trimmed())) {
			*error = QStringLiteral("'%1' is not a variable name").arg(n.props.value(QStringLiteral("variable")));
			return false;
		}
		for (const QString &name : propNames(n.type)) {
			if (name == QLatin1String("variable")) {
				continue;
			}
			if (n.props.value(name).contains(QLatin1Char('\n')) || n.props.value(name).trimmed().isEmpty()) {
				*error = QStringLiteral("the step \"%1\" has an empty or multi-line %2").arg(summary(n), name);
				return false;
			}
		}
	}
	QStringList lines { QStringLiteral("# Made with RYTE Dev Studio from a flow (.ryflow)."), QString(), QStringLiteral("def main():") };
	emitPython(graph, list, 1, lines);
	lines << QString() << QString() << QStringLiteral("if __name__ == \"__main__\":") << QStringLiteral("    main()") << QString();
	*code = lines.join(QLatin1Char('\n'));
	return true;
}

} // namespace Flow
