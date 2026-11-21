#include "studio/Flow.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QUuid>

#include <cfenv>
#include <cmath>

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

namespace {

bool isInt(const QVariant &v)
{
	return v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Bool;
}
bool isNumber(const QVariant &v)
{
	return isInt(v) || v.typeId() == QMetaType::Double;
}
bool truthy(const QVariant &v)
{
	if (v.typeId() == QMetaType::QString) {
		return !v.toString().isEmpty();
	}
	if (v.typeId() == QMetaType::Double) {
		return v.toDouble() != 0;
	}
	return v.toLongLong() != 0;
}
QString typeName(const QVariant &v)
{
	switch (v.typeId()) {
	case QMetaType::QString: return QStringLiteral("str");
	case QMetaType::Double: return QStringLiteral("float");
	case QMetaType::Bool: return QStringLiteral("bool");
	default: return QStringLiteral("int");
	}
}

struct Token {
	enum Kind { End, Number, String, Name, Op } kind = End;
	QString text;
	QVariant value;
};

class Parser
{
public:
	Parser(const QString &src, const QVariantMap &vars)
		: m_src(src)
		, m_vars(vars)
	{
		advance();
	}
	QVariant parse()
	{
		const QVariant v = orExpr();
		if (m_error.isEmpty() && m_tok.kind != Token::End) {
			fail(QStringLiteral("unexpected '%1'").arg(m_tok.text));
		}
		return v;
	}
	QString error() const { return m_error; }

private:
	void fail(const QString &message)
	{
		if (m_error.isEmpty()) {
			m_error = message;
		}
	}
	void advance()
	{
		while (m_pos < m_src.size() && m_src.at(m_pos).isSpace()) {
			++m_pos;
		}
		m_tok = Token();
		if (m_pos >= m_src.size()) {
			return;
		}
		const QChar c = m_src.at(m_pos);
		if (c.isDigit() || (c == QLatin1Char('.') && m_pos + 1 < m_src.size() && m_src.at(m_pos + 1).isDigit())) {
			const int from = m_pos;
			bool real = false;
			while (m_pos < m_src.size() && (m_src.at(m_pos).isDigit() || m_src.at(m_pos) == QLatin1Char('.') || m_src.at(m_pos) == QLatin1Char('_'))) {
				real = real || m_src.at(m_pos) == QLatin1Char('.');
				++m_pos;
			}
			const QString text = m_src.mid(from, m_pos - from).remove(QLatin1Char('_'));
			m_tok = { Token::Number, text, real ? QVariant(text.toDouble()) : QVariant(text.toLongLong()) };
			return;
		}
		if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
			QString text;
			++m_pos;
			while (m_pos < m_src.size() && m_src.at(m_pos) != c) {
				if (m_src.at(m_pos) == QLatin1Char('\\') && m_pos + 1 < m_src.size()) {
					const QChar e = m_src.at(++m_pos);
					text += e == QLatin1Char('n') ? QChar(QLatin1Char('\n')) : e == QLatin1Char('t') ? QChar(QLatin1Char('\t')) : e;
				} else {
					text += m_src.at(m_pos);
				}
				++m_pos;
			}
			if (m_pos >= m_src.size()) {
				fail(QStringLiteral("text without its closing quote"));
			}
			++m_pos;
			m_tok = { Token::String, text, text };
			return;
		}
		if (c.isLetter() || c == QLatin1Char('_')) {
			const int from = m_pos;
			while (m_pos < m_src.size() && (m_src.at(m_pos).isLetterOrNumber() || m_src.at(m_pos) == QLatin1Char('_'))) {
				++m_pos;
			}
			m_tok = { Token::Name, m_src.mid(from, m_pos - from), {} };
			return;
		}
		for (const char *op : { "//", "==", "!=", "<=", ">=", "+", "-", "*", "/", "%", "<", ">", "(", ")", "," }) {
			const QString o = QString::fromLatin1(op);
			if (m_src.mid(m_pos, o.size()) == o) {
				m_pos += int(o.size());
				m_tok = { Token::Op, o, {} };
				return;
			}
		}
		fail(QStringLiteral("unexpected '%1'").arg(c));
		m_pos = int(m_src.size());
	}
	bool isOp(const char *op) const { return m_tok.kind == Token::Op && m_tok.text == QLatin1String(op); }
	bool isWord(const char *w) const { return m_tok.kind == Token::Name && m_tok.text == QLatin1String(w); }

	QVariant orExpr()
	{
		QVariant left = andExpr();
		while (m_error.isEmpty() && isWord("or")) {
			advance();
			const QVariant right = andExpr();
			left = truthy(left) ? left : right;
		}
		return left;
	}
	QVariant andExpr()
	{
		QVariant left = notExpr();
		while (m_error.isEmpty() && isWord("and")) {
			advance();
			const QVariant right = notExpr();
			left = truthy(left) ? right : left;
		}
		return left;
	}
	QVariant notExpr()
	{
		if (isWord("not")) {
			advance();
			return QVariant(!truthy(notExpr()));
		}
		return comparison();
	}
	QVariant comparison()
	{
		QVariant left = sum();
		while (m_error.isEmpty() && (isOp("==") || isOp("!=") || isOp("<") || isOp(">") || isOp("<=") || isOp(">="))) {
			const QString op = m_tok.text;
			advance();
			const QVariant right = sum();
			bool result = false;
			if (isNumber(left) && isNumber(right)) {
				const double a = left.toDouble(), b = right.toDouble();
				result = op == QLatin1String("==") ? a == b : op == QLatin1String("!=") ? a != b : op == QLatin1String("<") ? a < b
					: op == QLatin1String(">")																					? a > b
					: op == QLatin1String("<=")																					? a <= b
																																: a >= b;
			} else if (left.typeId() == QMetaType::QString && right.typeId() == QMetaType::QString) {
				const int c = QString::compare(left.toString(), right.toString());
				result = op == QLatin1String("==") ? c == 0 : op == QLatin1String("!=") ? c != 0 : op == QLatin1String("<") ? c < 0
					: op == QLatin1String(">")																					? c > 0
					: op == QLatin1String("<=")																					? c <= 0
																																: c >= 0;
			} else if (op == QLatin1String("==") || op == QLatin1String("!=")) {
				result = op == QLatin1String("!="); // different kinds are never equal
			} else {
				fail(QStringLiteral("'%1' not supported between %2 and %3").arg(op, typeName(left), typeName(right)));
			}
			left = result;
		}
		return left;
	}
	QVariant sum()
	{
		QVariant left = product();
		while (m_error.isEmpty() && (isOp("+") || isOp("-"))) {
			const QString op = m_tok.text;
			advance();
			left = arith(op, left, product());
		}
		return left;
	}
	QVariant product()
	{
		QVariant left = unary();
		while (m_error.isEmpty() && (isOp("*") || isOp("/") || isOp("//") || isOp("%"))) {
			const QString op = m_tok.text;
			advance();
			left = arith(op, left, unary());
		}
		return left;
	}
	QVariant unary()
	{
		if (isOp("-")) {
			advance();
			return arith(QStringLiteral("-"), QVariant(qlonglong(0)), unary());
		}
		if (isOp("+")) {
			advance();
			return unary();
		}
		return atom();
	}
	QVariant arith(const QString &op, const QVariant &a, const QVariant &b)
	{
		if (!m_error.isEmpty()) {
			return {};
		}
		if (op == QLatin1String("+") && a.typeId() == QMetaType::QString && b.typeId() == QMetaType::QString) {
			return a.toString() + b.toString();
		}
		if (op == QLatin1String("*") && a.typeId() == QMetaType::QString && isInt(b)) {
			return a.toString().repeated(qMax(0LL, qMin(b.toLongLong(), 100000LL)));
		}
		if (!isNumber(a) || !isNumber(b)) {
			fail(QStringLiteral("unsupported operand types for %1: %2 and %3").arg(op, typeName(a), typeName(b)));
			return {};
		}
		if (isInt(a) && isInt(b) && op != QLatin1String("/")) {
			const qlonglong x = a.toLongLong(), y = b.toLongLong();
			if ((op == QLatin1String("//") || op == QLatin1String("%")) && y == 0) {
				fail(QStringLiteral("division by zero"));
				return {};
			}
			if (op == QLatin1String("+")) return x + y;
			if (op == QLatin1String("-")) return x - y;
			if (op == QLatin1String("*")) return x * y;
			// Python floors: -7 // 2 == -4, -7 % 2 == 1.
			qlonglong q = x / y;
			if ((x % y != 0) && ((x < 0) != (y < 0))) {
				--q;
			}
			return op == QLatin1String("//") ? QVariant(q) : QVariant(x - q * y);
		}
		const double x = a.toDouble(), y = b.toDouble();
		if ((op == QLatin1String("/") || op == QLatin1String("//") || op == QLatin1String("%")) && y == 0) {
			fail(QStringLiteral("division by zero"));
			return {};
		}
		if (op == QLatin1String("+")) return x + y;
		if (op == QLatin1String("-")) return x - y;
		if (op == QLatin1String("*")) return x * y;
		if (op == QLatin1String("/")) return x / y;
		if (op == QLatin1String("//")) return std::floor(x / y);
		return x - std::floor(x / y) * y;
	}
	QVariant atom()
	{
		if (!m_error.isEmpty()) {
			return {};
		}
		if (m_tok.kind == Token::Number || m_tok.kind == Token::String) {
			const QVariant v = m_tok.value;
			advance();
			return v;
		}
		if (isOp("(")) {
			advance();
			const QVariant v = orExpr();
			if (!isOp(")")) {
				fail(QStringLiteral("missing ')'"));
			}
			advance();
			return v;
		}
		if (m_tok.kind == Token::Name) {
			const QString name = m_tok.text;
			advance();
			if (name == QLatin1String("True") || name == QLatin1String("False")) {
				return QVariant(name == QLatin1String("True"));
			}
			if (isOp("(")) {
				advance();
				QVariantList args;
				while (m_error.isEmpty() && !isOp(")")) {
					args << orExpr();
					if (isOp(",")) {
						advance();
					} else if (!isOp(")")) {
						fail(QStringLiteral("missing ')'"));
					}
				}
				advance();
				return call(name, args);
			}
			if (!m_vars.contains(name)) {
				fail(QStringLiteral("name '%1' is not defined").arg(name));
				return {};
			}
			return m_vars.value(name);
		}
		fail(m_tok.kind == Token::End ? QStringLiteral("the expression ends too early") : QStringLiteral("unexpected '%1'").arg(m_tok.text));
		return {};
	}
	QVariant call(const QString &name, const QVariantList &args)
	{
		if (!m_error.isEmpty()) {
			return {};
		}
		const auto need = [&](int n) {
			if (args.size() != n) {
				fail(QStringLiteral("%1() takes %2 argument(s)").arg(name).arg(n));
				return false;
			}
			return true;
		};
		if (name == QLatin1String("len") && need(1)) {
			if (args[0].typeId() != QMetaType::QString) {
				fail(QStringLiteral("object of type '%1' has no len()").arg(typeName(args[0])));
				return {};
			}
			return qlonglong(args[0].toString().size());
		}
		if (name == QLatin1String("str") && need(1)) {
			return display(args[0]);
		}
		if (name == QLatin1String("int") && need(1)) {
			if (args[0].typeId() == QMetaType::QString) {
				bool ok = false;
				const qlonglong v = args[0].toString().trimmed().toLongLong(&ok);
				if (!ok) {
					fail(QStringLiteral("invalid literal for int(): '%1'").arg(args[0].toString()));
				}
				return v;
			}
			return qlonglong(std::trunc(args[0].toDouble()));
		}
		if (name == QLatin1String("float") && need(1)) {
			bool ok = true;
			const double v = args[0].typeId() == QMetaType::QString ? args[0].toString().trimmed().toDouble(&ok) : args[0].toDouble();
			if (!ok) {
				fail(QStringLiteral("could not convert string to float: '%1'").arg(args[0].toString()));
			}
			return v;
		}
		if (name == QLatin1String("abs") && need(1)) {
			return isInt(args[0]) ? QVariant(qAbs(args[0].toLongLong())) : QVariant(std::fabs(args[0].toDouble()));
		}
		if (name == QLatin1String("round")) {
			if (args.size() == 1) {
				std::fesetround(FE_TONEAREST); // Python rounds half to even
				return qlonglong(std::nearbyint(args[0].toDouble()));
			}
			if (need(2)) {
				const double f = std::pow(10.0, double(args[1].toLongLong()));
				return std::nearbyint(args[0].toDouble() * f) / f;
			}
			return {};
		}
		if (name == QLatin1String("min") || name == QLatin1String("max")) {
			if (args.size() < 2) {
				fail(QStringLiteral("%1() needs two or more arguments").arg(name));
				return {};
			}
			QVariant best = args[0];
			for (const QVariant &a : args) {
				if (!isNumber(a)) {
					fail(QStringLiteral("%1() takes numbers").arg(name));
					return {};
				}
				if (name == QLatin1String("min") ? a.toDouble() < best.toDouble() : a.toDouble() > best.toDouble()) {
					best = a;
				}
			}
			return best;
		}
		if (m_error.isEmpty()) {
			fail(QStringLiteral("unknown function %1()").arg(name));
		}
		return {};
	}

	QString m_src;
	const QVariantMap &m_vars;
	int m_pos = 0;
	Token m_tok;
	QString m_error;
};

} // namespace

QVariant evaluate(const QString &expression, const QVariantMap &variables, QString *error)
{
	if (expression.trimmed().isEmpty()) {
		*error = QStringLiteral("empty expression");
		return {};
	}
	Parser p(expression, variables);
	const QVariant v = p.parse();
	*error = p.error();
	return v;
}

QString display(const QVariant &v)
{
	switch (v.typeId()) {
	case QMetaType::Bool: return v.toBool() ? QStringLiteral("True") : QStringLiteral("False");
	case QMetaType::Double: {
		const double d = v.toDouble();
		if (std::isnan(d)) {
			return QStringLiteral("nan");
		}
		if (std::isinf(d)) {
			return d > 0 ? QStringLiteral("inf") : QStringLiteral("-inf");
		}
		QString s = QString::number(d, 'g', QLocale::FloatingPointShortest);
		// Python writes 1e+16 and 3.0 where Qt writes 1e+16 and 3.
		if (!s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char('e'))) {
			s += QStringLiteral(".0");
		}
		return s;
	}
	case QMetaType::QString: return v.toString();
	default: return QString::number(v.toLongLong());
	}
}

bool isValidName(const QString &name)
{
	static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]{0,63}$"));
	static const QStringList keywords { QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("not"), QStringLiteral("if"), QStringLiteral("else"),
		QStringLiteral("while"), QStringLiteral("for"), QStringLiteral("def"), QStringLiteral("return"), QStringLiteral("True"), QStringLiteral("False"),
		QStringLiteral("None"), QStringLiteral("import"), QStringLiteral("class"), QStringLiteral("in"), QStringLiteral("is"), QStringLiteral("pass"),
		QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("lambda"), QStringLiteral("print"), QStringLiteral("main") };
	return re.match(name).hasMatch() && !keywords.contains(name);
}

// ---------------------------------------------------------------------------
// Runner
// ---------------------------------------------------------------------------

Runner::Runner(const Graph &graph)
	: m_graph(graph)
	, m_current(graph.startId())
{
}

void Runner::fail(const QString &message)
{
	m_error = message;
	m_errorNode = m_current;
	m_current.clear();
}

bool Runner::step()
{
	if (m_current.isEmpty()) {
		return false;
	}
	const int i = m_graph.indexOf(m_current);
	if (i < 0) {
		fail(QStringLiteral("missing step"));
		return false;
	}
	const Node &n = m_graph.nodes.at(i);
	++m_steps;
	QString error;
	QString port = QStringLiteral("next");
	if (n.type == QLatin1String("print")) {
		const QVariant v = evaluate(n.props.value(QStringLiteral("text")), m_variables, &error);
		if (error.isEmpty()) {
			m_output << display(v);
		}
	} else if (n.type == QLatin1String("set")) {
		const QString name = n.props.value(QStringLiteral("variable")).trimmed();
		if (!isValidName(name)) {
			error = QStringLiteral("'%1' is not a variable name (letters, digits and _, not starting with a digit)").arg(name);
		} else {
			const QVariant v = evaluate(n.props.value(QStringLiteral("value")), m_variables, &error);
			if (error.isEmpty()) {
				m_variables.insert(name, v);
			}
		}
	} else if (n.type == QLatin1String("if") || n.type == QLatin1String("while")) {
		const QVariant v = evaluate(n.props.value(QStringLiteral("condition")), m_variables, &error);
		const bool yes = error.isEmpty() && truthy(v);
		port = n.type == QLatin1String("if") ? (yes ? QStringLiteral("then") : QStringLiteral("else")) : (yes ? QStringLiteral("loop") : QStringLiteral("done"));
	} else if (n.type == QLatin1String("end")) {
		m_current.clear();
		return false;
	}
	if (!error.isEmpty()) {
		fail(error);
		return false;
	}
	m_current = m_graph.next(n.id, port);
	return !m_current.isEmpty();
}

void Runner::run(const QSet<QString> &breakpoints, int maxSteps)
{
	const int limit = m_steps + maxSteps;
	while (step()) {
		if (breakpoints.contains(m_current)) {
			return;
		}
		if (m_steps >= limit) {
			fail(QStringLiteral("stopped after %1 steps; is there a loop that never ends?").arg(maxSteps));
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// Structure: blocks and code
// ---------------------------------------------------------------------------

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
