#pragma once

#include <QList>
#include <QMap>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>

// Dev Studio's visual programs (.ryflow): one intermediate form shared by the node editor, the
// block view and the code export. A program is a graph of steps; each step has named outputs
// ("next", "then"/"else", "loop"/"done") wired to the step that follows.
//
// Expressions use a small subset of Python, so exported code runs unchanged: numbers, 'text',
// True/False, variables, + - * / // %, comparisons, and/or/not, ( ), and len str int float round
// abs min max.
namespace Flow {

constexpr int kFormatVersion = 1;
constexpr int kMaxNodes = 2000;

struct Node {
	QString id;
	QString type; // start, print, set, if, while, end
	QPointF pos;
	QMap<QString, QString> props; // print: text · set: variable, value · if/while: condition
};

struct Edge {
	QString from;
	QString port;
	QString to;
};

struct Graph {
	QList<Node> nodes;
	QList<Edge> edges;
	int indexOf(const QString &id) const;
	QString next(const QString &from, const QString &port) const; // "" when not wired
	QString startId() const;
};

QStringList nodeTypes(); // the ones a user can add (not start)
QStringList outputPorts(const QString &type);
QStringList propNames(const QString &type);
QString summary(const Node &node); // one line, as the node shows it

Graph makeNew(); // a start step
QByteArray toJson(const Graph &graph);
// Validates the version, sizes, types, ids and every edge (an edge to a missing step is dropped).
bool fromJson(const QByteArray &json, Graph *graph, QString *error);

// Wires from→to on `port`, replacing what that port had.
void connect(Graph &graph, const QString &from, const QString &port, const QString &to);
QString addNode(Graph &graph, const QString &type, QPointF pos); // returns the new id
void removeNode(Graph &graph, const QString &id);

// Expressions. Values are qlonglong, double, QString or bool, as in Python.
QVariant evaluate(const QString &expression, const QVariantMap &variables, QString *error);
QString display(const QVariant &value); // as Python's print shows it
bool isValidName(const QString &name);	// a variable name that is also a Python name

// Runs a program one step at a time.
class Runner
{
public:
	explicit Runner(const Graph &graph);
	bool finished() const { return m_current.isEmpty(); }
	QString current() const { return m_current; } // the step that runs next
	const QVariantMap &variables() const { return m_variables; }
	const QStringList &output() const { return m_output; }
	QString error() const { return m_error; }
	QString errorNode() const { return m_errorNode; }
	int steps() const { return m_steps; }
	bool step(); // false when finished or failed
	// Until the end, an error, `maxSteps` (an endless loop) or a breakpoint (after the first step).
	void run(const QSet<QString> &breakpoints, int maxSteps = 100000);

private:
	void fail(const QString &message);
	Graph m_graph;
	QString m_current;
	QVariantMap m_variables;
	QStringList m_output;
	QString m_error;
	QString m_errorNode;
	int m_steps = 0;
};

// The program as nested blocks, the way structured code reads: an if holds a Then and an Else
// group, a while its body. Fails for a graph that jumps around (it then has no such shape).
struct Block {
	QString nodeId; // empty for a "Then" / "Else" group
	QString label;
	QList<Block> children;
};
bool blocks(const Graph &graph, QList<Block> *out, QString *error);
// The same program as a Python script.
bool toPython(const Graph &graph, QString *code, QString *error);

} // namespace Flow
