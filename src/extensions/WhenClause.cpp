#include "extensions/WhenClause.h"

#include <QRegularExpression>
#include <QStringList>

namespace WhenClause {
namespace {

struct Token {
	enum Kind { End, Name, String, Number, Regex, Op, LParen, RParen } kind = End;
	QString text;
};

class Parser
{
public:
	Parser(const QString &text, const Context &context)
		: m_text(text)
		, m_context(context)
	{
		next();
	}

	bool parse()
	{
		if (m_token.kind == Token::End) {
			return true;
		}
		return truthy(parseOr());
	}

private:
	static bool truthy(const QVariant &v)
	{
		if (!v.isValid() || v.isNull()) {
			return false;
		}
		if (v.typeId() == QMetaType::Bool) {
			return v.toBool();
		}
		if (v.typeId() == QMetaType::QString) {
			return !v.toString().isEmpty();
		}
		if (v.canConvert<double>() && v.typeId() != QMetaType::QStringList) {
			return v.toDouble() != 0;
		}
		if (v.typeId() == QMetaType::QStringList) {
			return !v.toStringList().isEmpty();
		}
		return true;
	}

	void next()
	{
		while (m_pos < m_text.size() && m_text.at(m_pos).isSpace()) {
			++m_pos;
		}
		if (m_pos >= m_text.size()) {
			m_token = { Token::End, QString() };
			return;
		}
		const QChar c = m_text.at(m_pos);
		const auto two = m_text.mid(m_pos, 2);
		if (two == QLatin1String("&&") || two == QLatin1String("||") || two == QLatin1String("==") || two == QLatin1String("!=")
			|| two == QLatin1String("=~") || two == QLatin1String("<=") || two == QLatin1String(">=")) {
			m_pos += 2;
			if ((two == QLatin1String("==") || two == QLatin1String("!=")) && m_pos < m_text.size() && m_text.at(m_pos) == QLatin1Char('=')) {
				++m_pos; // === and !==
			}
			m_token = { Token::Op, two };
			return;
		}
		if (c == QLatin1Char('!') || c == QLatin1Char('<') || c == QLatin1Char('>')) {
			++m_pos;
			m_token = { Token::Op, QString(c) };
			return;
		}
		if (c == QLatin1Char('(')) {
			++m_pos;
			m_token = { Token::LParen, QString() };
			return;
		}
		if (c == QLatin1Char(')')) {
			++m_pos;
			m_token = { Token::RParen, QString() };
			return;
		}
		if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
			const qsizetype end = m_text.indexOf(c, m_pos + 1);
			const qsizetype stop = end < 0 ? m_text.size() : end;
			m_token = { Token::String, m_text.mid(m_pos + 1, stop - m_pos - 1) };
			m_pos = end < 0 ? m_text.size() : end + 1;
			return;
		}
		if (c == QLatin1Char('/') && m_lastWasMatch) {
			// /regex/flags after =~
			qsizetype i = m_pos + 1;
			QString body;
			while (i < m_text.size() && m_text.at(i) != QLatin1Char('/')) {
				if (m_text.at(i) == QLatin1Char('\\') && i + 1 < m_text.size()) {
					body += m_text.at(i);
					++i;
				}
				body += m_text.at(i);
				++i;
			}
			++i;
			QString flags;
			while (i < m_text.size() && m_text.at(i).isLetter()) {
				flags += m_text.at(i++);
			}
			m_pos = i;
			m_token = { Token::Regex, body + QLatin1Char('\x01') + flags };
			return;
		}
		// A bare word: name, number, true/false, or an unquoted string value (editorLangId == python).
		qsizetype start = m_pos;
		while (m_pos < m_text.size()) {
			const QChar ch = m_text.at(m_pos);
			if (ch.isSpace() || ch == QLatin1Char('(') || ch == QLatin1Char(')') || ch == QLatin1Char('!') || ch == QLatin1Char('=')
				|| ch == QLatin1Char('&') || ch == QLatin1Char('|') || ch == QLatin1Char('<') || ch == QLatin1Char('>')) {
				break;
			}
			++m_pos;
		}
		if (m_pos == start) {
			++m_pos; // unknown character: skip it
			next();
			return;
		}
		const QString word = m_text.mid(start, m_pos - start);
		bool isNumber = false;
		word.toDouble(&isNumber);
		m_token = { isNumber ? Token::Number : Token::Name, word };
	}

	bool isOp(const char *op) const { return m_token.kind == Token::Op && m_token.text == QLatin1String(op); }

	QVariant parseOr()
	{
		bool value = truthy(parseAnd());
		while (isOp("||")) {
			next();
			const bool rhs = truthy(parseAnd());
			value = value || rhs;
		}
		return value;
	}

	QVariant parseAnd()
	{
		bool value = truthy(parseUnary());
		while (isOp("&&")) {
			next();
			const bool rhs = truthy(parseUnary());
			value = value && rhs;
		}
		return value;
	}

	QVariant parseUnary()
	{
		if (isOp("!")) {
			next();
			return !truthy(parseUnary());
		}
		return parseComparison();
	}

	// Right-hand values of comparisons are literals (unquoted words included).
	QVariant literal()
	{
		const Token t = m_token;
		next();
		switch (t.kind) {
		case Token::String:
			return t.text;
		case Token::Number:
			return t.text.toDouble();
		case Token::Name:
			if (t.text == QLatin1String("true")) {
				return true;
			}
			if (t.text == QLatin1String("false")) {
				return false;
			}
			return t.text;
		default:
			return QVariant();
		}
	}

	QVariant primary()
	{
		if (m_token.kind == Token::LParen) {
			next();
			const QVariant v = parseOr();
			if (m_token.kind == Token::RParen) {
				next();
			}
			return v;
		}
		const Token t = m_token;
		next();
		switch (t.kind) {
		case Token::String:
			return t.text;
		case Token::Number:
			return t.text.toDouble();
		case Token::Name:
			if (t.text == QLatin1String("true")) {
				return true;
			}
			if (t.text == QLatin1String("false")) {
				return false;
			}
			return m_context ? m_context(t.text) : QVariant();
		default:
			return QVariant();
		}
	}

	QVariant parseComparison()
	{
		const QVariant left = primary();
		if (m_token.kind == Token::Name && m_token.text == QLatin1String("in")) {
			next();
			const QVariant container = primary();
			if (container.typeId() == QMetaType::QStringList) {
				return container.toStringList().contains(left.toString());
			}
			if (container.typeId() == QMetaType::QVariantMap) {
				return container.toMap().contains(left.toString());
			}
			return container.toString().contains(left.toString());
		}
		if (m_token.kind == Token::Name && m_token.text == QLatin1String("not")) {
			next();
			if (m_token.kind == Token::Name && m_token.text == QLatin1String("in")) {
				next();
				const QVariant container = primary();
				return !container.toStringList().contains(left.toString());
			}
		}
		if (m_token.kind != Token::Op || m_token.text == QLatin1String("&&") || m_token.text == QLatin1String("||") || m_token.text == QLatin1String("!")) {
			return left;
		}
		const QString op = m_token.text;
		m_lastWasMatch = op == QLatin1String("=~");
		next();
		m_lastWasMatch = false;
		if (op == QLatin1String("=~")) {
			if (m_token.kind != Token::Regex) {
				next();
				return false;
			}
			const QString pattern = m_token.text.section(QLatin1Char('\x01'), 0, 0);
			const QString flags = m_token.text.section(QLatin1Char('\x01'), 1);
			next();
			QRegularExpression re(pattern, flags.contains(QLatin1Char('i')) ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
			return re.isValid() && re.match(left.toString()).hasMatch();
		}
		const QVariant right = literal();
		const auto equal = [&] {
			if (left.typeId() == QMetaType::Bool || right.typeId() == QMetaType::Bool) {
				return truthy(left) == truthy(right);
			}
			return left.toString() == right.toString();
		};
		if (op == QLatin1String("==")) {
			return equal();
		}
		if (op == QLatin1String("!=")) {
			return !equal();
		}
		const double a = left.toDouble();
		const double b = right.toDouble();
		if (op == QLatin1String("<")) {
			return a < b;
		}
		if (op == QLatin1String("<=")) {
			return a <= b;
		}
		if (op == QLatin1String(">")) {
			return a > b;
		}
		if (op == QLatin1String(">=")) {
			return a >= b;
		}
		return false;
	}

	QString m_text;
	const Context &m_context;
	qsizetype m_pos = 0;
	Token m_token;
	bool m_lastWasMatch = false;
};

} // namespace

bool evaluate(const QString &expression, const Context &context)
{
	if (expression.trimmed().isEmpty()) {
		return true;
	}
	Parser parser(expression, context);
	return parser.parse();
}

}
