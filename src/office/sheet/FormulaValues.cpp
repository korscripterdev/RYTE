// The formula engine › values: conversions, Excel's order across types, COUNTIF-style criteria
// and the functions extensions register.
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

Value err(const char *code)
{
	return Value::error(QString::fromLatin1(code));
}

bool toNumber(const Value &v, double *out, Value *error)
{
	switch (v.type) {
	case Value::Number:
	case Value::Bool:
		*out = v.number;
		return true;
	case Value::Empty:
		*out = 0;
		return true;
	case Value::Text: {
		const Value parsed = parseInput(v.text);
		if (parsed.type == Value::Number) {
			*out = parsed.number;
			return true;
		}
		*error = err("#VALUE!");
		return false;
	}
	case Value::Error:
		*error = v;
		return false;
	}
	return false;
}

QString toText(const Value &v)
{
	switch (v.type) {
	case Value::Number: return valueText(v);
	case Value::Bool: return v.number ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
	case Value::Text: return v.text;
	case Value::Error: return v.text;
	case Value::Empty: return QString();
	}
	return QString();
}

bool toBool(const Value &v, bool *out, Value *error)
{
	switch (v.type) {
	case Value::Number:
	case Value::Bool:
		*out = v.number != 0;
		return true;
	case Value::Empty:
		*out = false;
		return true;
	case Value::Text:
		if (v.text.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0) {
			*out = true;
			return true;
		}
		if (v.text.compare(QLatin1String("FALSE"), Qt::CaseInsensitive) == 0) {
			*out = false;
			return true;
		}
		*error = err("#VALUE!");
		return false;
	case Value::Error:
		*error = v;
		return false;
	}
	return false;
}

// Excel's order across types: numbers < text < booleans; text ignores case.
int compare(const Value &a, const Value &b)
{
	const auto rank = [](const Value &v) { return v.type == Value::Number || v.type == Value::Empty ? 0 : v.type == Value::Text ? 1 : 2; };
	Value x = a, y = b;
	if (x.type == Value::Empty) {
		x = y.type == Value::Text ? Value::str(QString()) : y.type == Value::Bool ? Value::boolean(false) : Value::num(0);
	}
	if (y.type == Value::Empty) {
		y = x.type == Value::Text ? Value::str(QString()) : x.type == Value::Bool ? Value::boolean(false) : Value::num(0);
	}
	if (rank(x) != rank(y)) {
		return rank(x) < rank(y) ? -1 : 1;
	}
	if (x.type == Value::Text) {
		return QString::compare(x.text, y.text, Qt::CaseInsensitive);
	}
	return x.number < y.number ? -1 : x.number > y.number ? 1 : 0;
}

Criteria criteria(const Value &v)
{
	Criteria c;
	if (v.type == Value::Number || v.type == Value::Bool) {
		c.target = v;
		return c;
	}
	QString s = toText(v);
	for (const char *op : { "<=", ">=", "<>", "<", ">", "=" }) {
		if (s.startsWith(QLatin1String(op))) {
			c.op = QString::fromLatin1(op);
			s = s.mid(int(qstrlen(op)));
			break;
		}
	}
	const Value parsed = parseInput(s);
	if (parsed.type == Value::Number || parsed.type == Value::Bool) {
		c.target = parsed;
		return c;
	}
	c.target = Value::str(s);
	if (s.contains(QLatin1Char('*')) || s.contains(QLatin1Char('?'))) {
		QString re;
		for (int i = 0; i < s.size(); ++i) {
			const QChar ch = s[i];
			if (ch == QLatin1Char('~') && i + 1 < s.size()) {
				re += QRegularExpression::escape(QString(s[++i]));
			} else if (ch == QLatin1Char('*')) {
				re += QStringLiteral(".*");
			} else if (ch == QLatin1Char('?')) {
				re += QLatin1Char('.');
			} else {
				re += QRegularExpression::escape(QString(ch));
			}
		}
		c.wildcard = QRegularExpression(QLatin1Char('^') + re + QLatin1Char('$'), QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
		c.useWildcard = true;
	}
	return c;
}

QHash<QString, Function> &extensionFunctions()
{
	static QHash<QString, Function> functions;
	return functions;
}

} // namespace Sheets::Calc
