#include "plot/Expr.h"

#include <QCoreApplication>

#include <cmath>
#include <limits>

class ExprParser
{
public:
	ExprParser(const QString &s, QSet<QString> *names) : m_s(s), m_names(names) {}
	using Node = Expr::Node;
	using Ptr = std::unique_ptr<Node>;
	QString error;

	Ptr parseAll()
	{
		Ptr n = sum();
		skip();
		if (error.isEmpty() && m_i < m_s.size()) fail(QCoreApplication::translate("Expr", "Unexpected \"%1\"").arg(m_s.mid(m_i, 8)));
		return error.isEmpty() ? std::move(n) : nullptr;
	}

private:
	void skip()
	{
		while (m_i < m_s.size() && m_s[m_i].isSpace()) ++m_i;
	}
	bool eat(QChar c)
	{
		skip();
		if (m_i < m_s.size() && m_s[m_i] == c) {
			++m_i;
			return true;
		}
		return false;
	}
	void fail(const QString &e)
	{
		if (error.isEmpty()) error = e;
	}
	static Ptr bin(QChar op, Ptr a, Ptr b)
	{
		auto n = std::make_unique<Node>();
		n->kind = Node::Bin;
		n->op = op;
		n->args.push_back(std::move(a));
		n->args.push_back(std::move(b));
		return n;
	}
	Ptr sum()
	{
		Ptr a = product();
		while (error.isEmpty()) {
			if (eat(QLatin1Char('+'))) a = bin(QLatin1Char('+'), std::move(a), product());
			else if (eat(QLatin1Char('-'))) a = bin(QLatin1Char('-'), std::move(a), product());
			else break;
		}
		return a;
	}
	Ptr product()
	{
		Ptr a = unary();
		while (error.isEmpty()) {
			if (eat(QLatin1Char('*'))) a = bin(QLatin1Char('*'), std::move(a), unary());
			else if (eat(QLatin1Char('/'))) a = bin(QLatin1Char('/'), std::move(a), unary());
			else break;
		}
		return a;
	}
	Ptr unary()
	{
		if (eat(QLatin1Char('-'))) {
			auto n = std::make_unique<Node>();
			n->kind = Node::Neg;
			n->args.push_back(unary());
			return n;
		}
		if (eat(QLatin1Char('+'))) return unary();
		return power();
	}
	Ptr power()
	{
		Ptr base = atom();
		if (eat(QLatin1Char('^'))) return bin(QLatin1Char('^'), std::move(base), unary()); // 2^-1, right to left
		return base;
	}
	Ptr atom()
	{
		skip();
		auto n = std::make_unique<Node>();
		if (m_i >= m_s.size()) {
			fail(QCoreApplication::translate("Expr", "The expression ends too early"));
			return n;
		}
		const QChar c = m_s[m_i];
		if (c.isDigit() || c == QLatin1Char('.')) {
			const int start = m_i;
			while (m_i < m_s.size() && (m_s[m_i].isDigit() || m_s[m_i] == QLatin1Char('.'))) ++m_i;
			if (m_i < m_s.size() && (m_s[m_i] == QLatin1Char('e') || m_s[m_i] == QLatin1Char('E')) && m_i + 1 < m_s.size()
				&& (m_s[m_i + 1].isDigit() || ((m_s[m_i + 1] == QLatin1Char('-') || m_s[m_i + 1] == QLatin1Char('+')) && m_i + 2 < m_s.size() && m_s[m_i + 2].isDigit()))) {
				m_i += 2;
				while (m_i < m_s.size() && m_s[m_i].isDigit()) ++m_i;
			}
			bool ok = false;
			n->value = m_s.mid(start, m_i - start).toDouble(&ok);
			if (!ok) fail(QCoreApplication::translate("Expr", "Bad number \"%1\"").arg(m_s.mid(start, m_i - start)));
			return n;
		}
		if (c.isLetter() || c == QLatin1Char('_')) {
			const int start = m_i;
			while (m_i < m_s.size() && (m_s[m_i].isLetterOrNumber() || m_s[m_i] == QLatin1Char('_'))) ++m_i;
			const QString name = m_s.mid(start, m_i - start);
			if (eat(QLatin1Char('('))) {
				n->kind = Node::Call;
				n->name = name;
				if (!eat(QLatin1Char(')'))) {
					do {
						n->args.push_back(sum());
					} while (error.isEmpty() && eat(QLatin1Char(',')));
					if (!eat(QLatin1Char(')'))) fail(QCoreApplication::translate("Expr", "Missing ) after %1(").arg(name));
				}
				static const QHash<QString, int> arity { { "sin", 1 }, { "cos", 1 }, { "tan", 1 }, { "asin", 1 }, { "acos", 1 }, { "atan", 1 }, { "sqrt", 1 }, { "abs", 1 },
					{ "exp", 1 }, { "ln", 1 }, { "log", 1 }, { "log10", 1 }, { "floor", 1 }, { "ceil", 1 }, { "round", 1 }, { "sign", 1 }, { "bezier", 5 }, { "length3", 3 }, { "dot3", 6 }, { "raySphere", 10 }, { "rayPlane", 10 }, { "atan2", 2 }, { "pow", 2 },
					{ "min", 2 }, { "max", 2 } };
				const auto it = arity.constFind(name);
				if (it == arity.constEnd()) fail(QCoreApplication::translate("Expr", "No function %1()").arg(name));
				else if (int(n->args.size()) != it.value()) fail(QCoreApplication::translate("Expr", "%1() takes %2 value(s)").arg(name).arg(it.value()));
				return n;
			}
			if (name == QLatin1String("pi")) {
				n->value = M_PI;
			} else if (name == QLatin1String("e")) {
				n->value = M_E;
			} else {
				n->kind = Node::Var;
				n->name = name;
				m_names->insert(name);
			}
			return n;
		}
		if (eat(QLatin1Char('('))) {
			Ptr inner = sum();
			if (!eat(QLatin1Char(')'))) fail(QCoreApplication::translate("Expr", "Missing )"));
			return inner;
		}
		fail(QCoreApplication::translate("Expr", "Unexpected \"%1\"").arg(c));
		return n;
	}

	QString m_s;
	int m_i = 0;
	QSet<QString> *m_names;
};

bool Expr::parse(const QString &text, QString *error)
{
	m_names.clear();
	ExprParser p(text, &m_names);
	std::unique_ptr<Node> root = p.parseAll();
	if (!root) {
		if (error) *error = p.error;
		m_root.reset();
		return false;
	}
	m_root = std::shared_ptr<Node>(std::move(root));
	return true;
}

double Expr::eval(const QHash<QString, double> &vars) const
{
	return m_root ? evalNode(*m_root, vars) : std::numeric_limits<double>::quiet_NaN();
}

double Expr::evalNode(const Node &n, const QHash<QString, double> &vars)
{
	switch (n.kind) {
	case Node::Num: return n.value;
	case Node::Var: return vars.value(n.name, std::numeric_limits<double>::quiet_NaN());
	case Node::Neg: return -evalNode(*n.args[0], vars);
	case Node::Bin: {
		const double a = evalNode(*n.args[0], vars), b = evalNode(*n.args[1], vars);
		switch (n.op.unicode()) {
		case '+': return a + b;
		case '-': return a - b;
		case '*': return a * b;
		case '/': return a / b;
		default: return std::pow(a, b);
		}
	}
	case Node::Call: {
		const double a = evalNode(*n.args[0], vars), b = n.args.size() > 1 ? evalNode(*n.args[1], vars) : 0;
		const QString &f = n.name;
		if (f == QLatin1String("sin")) return std::sin(a);
		if (f == QLatin1String("cos")) return std::cos(a);
		if (f == QLatin1String("tan")) return std::tan(a);
		if (f == QLatin1String("asin")) return std::asin(a);
		if (f == QLatin1String("acos")) return std::acos(a);
		if (f == QLatin1String("atan")) return std::atan(a);
		if (f == QLatin1String("atan2")) return std::atan2(a, b);
		if (f == QLatin1String("sqrt")) return std::sqrt(a);
		if (f == QLatin1String("abs")) return std::fabs(a);
		if (f == QLatin1String("exp")) return std::exp(a);
		if (f == QLatin1String("ln") || f == QLatin1String("log")) return std::log(a);
		if (f == QLatin1String("log10")) return std::log10(a);
		if (f == QLatin1String("floor")) return std::floor(a);
		if (f == QLatin1String("ceil")) return std::ceil(a);
		if (f == QLatin1String("round")) return std::round(a);
		if (f == QLatin1String("sign")) return a > 0 ? 1 : a < 0 ? -1 : 0;
		if (f == QLatin1String("length3")) {const double c=evalNode(*n.args[2],vars);return std::sqrt(a*a+b*b+c*c);}
		if (f == QLatin1String("dot3")) return a*evalNode(*n.args[3],vars)+b*evalNode(*n.args[4],vars)+evalNode(*n.args[2],vars)*evalNode(*n.args[5],vars);
		if (f == QLatin1String("raySphere") || f == QLatin1String("rayPlane")) {
			double v[10];for(int i=0;i<10;++i)v[i]=evalNode(*n.args[i],vars);
			if(f==QLatin1String("rayPlane")){const double denominator=v[3]*v[6]+v[4]*v[7]+v[5]*v[8];if(std::fabs(denominator)<1e-12)return std::numeric_limits<double>::quiet_NaN();const double distance=-(v[0]*v[6]+v[1]*v[7]+v[2]*v[8]+v[9])/denominator;return distance>=0?distance:std::numeric_limits<double>::quiet_NaN();}
			const double x=v[0]-v[6],y=v[1]-v[7],z=v[2]-v[8],aa=v[3]*v[3]+v[4]*v[4]+v[5]*v[5],bb=2*(x*v[3]+y*v[4]+z*v[5]),cc=x*x+y*y+z*z-v[9]*v[9];
			if(v[9]<0||aa<=0)return std::numeric_limits<double>::quiet_NaN();if(cc<=0)return 0;const double disc=bb*bb-4*aa*cc;if(disc<0)return std::numeric_limits<double>::quiet_NaN();const double distance=(-bb-std::sqrt(disc))/(2*aa);return distance>=0?distance:std::numeric_limits<double>::quiet_NaN();
		}
		if (f == QLatin1String("bezier")) { const double c=evalNode(*n.args[2],vars), d=evalNode(*n.args[3],vars), e=evalNode(*n.args[4],vars), u=1-a; return u*u*u*b+3*u*u*a*c+3*u*a*a*d+a*a*a*e; }
		if (f == QLatin1String("pow")) return std::pow(a, b);
		if (f == QLatin1String("min")) return std::min(a, b);
		if (f == QLatin1String("max")) return std::max(a, b);
		return std::numeric_limits<double>::quiet_NaN();
	}
	}
	return std::numeric_limits<double>::quiet_NaN();
}
