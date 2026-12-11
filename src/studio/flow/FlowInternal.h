#pragma once

// Flow's expression parser and value helpers, shared by its files.
#include "studio/flow/Flow.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QUuid>

#include <cfenv>
#include <cmath>

namespace Flow::Internal {

inline bool isInt(const QVariant &v)
{
	return v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Bool;
}
inline bool isNumber(const QVariant &v)
{
	return isInt(v) || v.typeId() == QMetaType::Double;
}
inline bool truthy(const QVariant &v)
{
	if (v.typeId() == QMetaType::QString) {
		return !v.toString().isEmpty();
	}
	if (v.typeId() == QMetaType::Double) {
		return v.toDouble() != 0;
	}
	return v.toLongLong() != 0;
}
inline QString typeName(const QVariant &v)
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

} // namespace Flow::Internal
