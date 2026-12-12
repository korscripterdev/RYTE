#pragma once

#include <QHash>
#include <QSet>
#include <QString>

#include <memory>
#include <vector>

// A small maths expression: numbers, names (x, t and parameters), + - * / ^ (power, right to
// left), unary minus, ( ) and functions sin cos tan asin acos atan atan2 sqrt abs exp ln log
// log10 floor ceil round min max pow sign, constants pi and e. Compiled once, evaluated many
// times for a plot. Trig works in radians.
class Expr
{
public:
	bool parse(const QString &text, QString *error);
	double eval(const QHash<QString, double> &vars) const; // NaN for unknown names or bad input
	QSet<QString> names() const { return m_names; }		   // variables it uses (not functions or constants)

private:
	struct Node
	{
		enum Kind { Num, Var, Neg, Bin, Call } kind = Num;
		double value = 0;
		QString name;
		QChar op;
		std::vector<std::unique_ptr<Node>> args;
	};
	static double evalNode(const Node &n, const QHash<QString, double> &vars);
	std::shared_ptr<Node> m_root;
	QSet<QString> m_names;
	friend class ExprParser;
};
