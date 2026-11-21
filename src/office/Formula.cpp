#include "office/Workbook.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

// The formula engine: a tokenizer shared by evaluation and reference rewriting, a recursive-descent
// parser with Excel's precedence (: , unary -, %, ^, * /, + -, &, comparisons), arrays for range
// arithmetic (SUMPRODUCT((A1:A9>2)*B1:B9)), and the functions.
namespace Sheets {

QString columnName(int col)
{
	QString s;
	for (int c = col + 1; c > 0; c = (c - 1) / 26) {
		s.prepend(QChar(char16_t('A' + (c - 1) % 26)));
	}
	return s;
}

int columnIndex(const QString &letters)
{
	if (letters.isEmpty() || letters.size() > 3) {
		return -1;
	}
	int n = 0;
	for (const QChar ch : letters) {
		const QChar c = ch.toUpper();
		if (c < QLatin1Char('A') || c > QLatin1Char('Z')) {
			return -1;
		}
		n = n * 26 + (c.unicode() - 'A' + 1);
	}
	return n - 1 < kMaxCols ? n - 1 : -1;
}

QString cellName(int row, int col)
{
	return columnName(col) + QString::number(row + 1);
}

bool parseCell(const QString &text, int *row, int *col)
{
	static const QRegularExpression re(QStringLiteral("^\\$?([A-Za-z]{1,3})\\$?(\\d{1,7})$"));
	const auto m = re.match(text.trimmed());
	if (!m.hasMatch()) {
		return false;
	}
	const int c = columnIndex(m.captured(1));
	const int r = m.captured(2).toInt() - 1;
	if (c < 0 || r < 0 || r >= kMaxRows) {
		return false;
	}
	*row = r;
	*col = c;
	return true;
}

bool parseRange(const QString &text, QRect *range)
{
	const QStringList parts = text.trimmed().split(QLatin1Char(':'));
	int r1, c1, r2, c2;
	if (parts.size() == 1 && parseCell(parts[0], &r1, &c1)) {
		*range = QRect(c1, r1, 1, 1);
		return true;
	}
	if (parts.size() != 2) {
		return false;
	}
	if (parseCell(parts[0], &r1, &c1) && parseCell(parts[1], &r2, &c2)) {
		*range = QRect(QPoint(qMin(c1, c2), qMin(r1, r2)), QPoint(qMax(c1, c2), qMax(r1, r2)));
		return true;
	}
	QString a = parts[0], b = parts[1];
	a.remove(QLatin1Char('$'));
	b.remove(QLatin1Char('$'));
	const int ca = columnIndex(a), cb = columnIndex(b);
	if (ca >= 0 && cb >= 0) {
		*range = QRect(QPoint(qMin(ca, cb), 0), QPoint(qMax(ca, cb), kMaxRows - 1));
		return true;
	}
	bool okA = false, okB = false;
	const int ra = a.toInt(&okA) - 1, rb = b.toInt(&okB) - 1;
	if (okA && okB && ra >= 0 && rb >= 0) {
		*range = QRect(QPoint(0, qMin(ra, rb)), QPoint(kMaxCols - 1, qMax(ra, rb)));
		return true;
	}
	return false;
}

QString rangeName(const QRect &r)
{
	if (r.width() == 1 && r.height() == 1) {
		return cellName(r.top(), r.left());
	}
	return cellName(r.top(), r.left()) + QLatin1Char(':') + cellName(r.bottom(), r.right());
}

// ---- Dates ------------------------------------------------------------------------------------

double dateSerial(int year, int month, int day)
{
	// Month and day may overflow (DATE(2024, 14, 1) is February 2025), as in Excel.
	year += (month - 1) / 12;
	month = (month - 1) % 12 + 1;
	if (month <= 0) {
		month += 12;
		year -= 1;
	}
	const QDate first(year, month, 1);
	if (!first.isValid()) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	const QDate d = first.addDays(day - 1);
	if (d < QDate(1900, 3, 1)) {
		return QDate(1899, 12, 31).daysTo(d);
	}
	return QDate(1899, 12, 30).daysTo(d);
}

void serialDate(double serial, int *year, int *month, int *day)
{
	const qint64 s = qint64(std::floor(serial));
	QDate d;
	if (s == 60) {
		*year = 1900;
		*month = 2;
		*day = 29;
		return;
	}
	d = s < 60 ? QDate(1899, 12, 31).addDays(s) : QDate(1899, 12, 30).addDays(s);
	*year = d.year();
	*month = d.month();
	*day = d.day();
}

namespace {

QDate toDate(double serial)
{
	int y, m, d;
	serialDate(serial, &y, &m, &d);
	return QDate(y, m, d == 29 && m == 2 && y == 1900 ? 28 : d);
}

double fromDate(const QDate &d)
{
	return dateSerial(d.year(), d.month(), d.day());
}

// ---- Tokens -----------------------------------------------------------------------------------

struct Token {
	enum Kind { Number, String, Ref, Name, Op, LParen, RParen, Sep, Bool, Error, End } kind = End;
	QString text; // as written (for rewriting)
	int start = 0, end = 0;
	double number = 0;
	// Ref: sheet prefix and the cell
	QString sheet;
	bool hasSheet = false;
	int row = 0, col = 0;
	bool absRow = false, absCol = false;
	QString refText; // the part after "!"
};

bool isNameChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.') || c == QLatin1Char('$');
}

QList<Token> tokenize(const QString &f, QString *error)
{
	QList<Token> out;
	int i = 0;
	const int n = int(f.size());
	while (i < n) {
		const QChar c = f[i];
		if (c.isSpace()) {
			++i;
			continue;
		}
		Token t;
		t.start = i;
		if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < n && f[i + 1].isDigit())) {
			int j = i;
			while (j < n && (f[j].isDigit() || f[j] == QLatin1Char('.'))) {
				++j;
			}
			if (j < n && (f[j] == QLatin1Char('e') || f[j] == QLatin1Char('E')) && j + 1 < n
				&& (f[j + 1].isDigit() || ((f[j + 1] == QLatin1Char('+') || f[j + 1] == QLatin1Char('-')) && j + 2 < n && f[j + 2].isDigit()))) {
				j += 2;
				while (j < n && f[j].isDigit()) {
					++j;
				}
			}
			// "1:3" whole rows: a number directly followed by ":" and a number is a reference.
			t.kind = Token::Number;
			t.text = f.mid(i, j - i);
			t.number = t.text.toDouble();
			i = j;
		} else if (c == QLatin1Char('"')) {
			QString s;
			int j = i + 1;
			while (j < n) {
				if (f[j] == QLatin1Char('"')) {
					if (j + 1 < n && f[j + 1] == QLatin1Char('"')) {
						s += QLatin1Char('"');
						j += 2;
						continue;
					}
					break;
				}
				s += f[j++];
			}
			if (j >= n) {
				*error = QStringLiteral("A text in quotes is not closed");
				return {};
			}
			t.kind = Token::String;
			t.text = s;
			i = j + 1;
		} else if (c == QLatin1Char('#')) {
			static const QStringList codes { QStringLiteral("#DIV/0!"), QStringLiteral("#N/A"), QStringLiteral("#NAME?"), QStringLiteral("#NULL!"),
				QStringLiteral("#NUM!"), QStringLiteral("#REF!"), QStringLiteral("#VALUE!") };
			bool found = false;
			for (const QString &code : codes) {
				if (f.mid(i, code.size()).compare(code, Qt::CaseInsensitive) == 0) {
					t.kind = Token::Error;
					t.text = code;
					i += int(code.size());
					found = true;
					break;
				}
			}
			if (!found) {
				*error = QStringLiteral("Unknown error value");
				return {};
			}
		} else if (c == QLatin1Char('\'') || isNameChar(c)) {
			QString sheet;
			bool hasSheet = false;
			int j = i;
			if (c == QLatin1Char('\'')) {
				++j;
				while (j < n) {
					if (f[j] == QLatin1Char('\'')) {
						if (j + 1 < n && f[j + 1] == QLatin1Char('\'')) {
							sheet += QLatin1Char('\'');
							j += 2;
							continue;
						}
						break;
					}
					sheet += f[j++];
				}
				if (j + 1 >= n || f[j + 1] != QLatin1Char('!')) {
					*error = QStringLiteral("A quoted sheet name must be followed by !");
					return {};
				}
				j += 2;
				hasSheet = true;
			} else {
				int k = j;
				while (k < n && (isNameChar(f[k]) || f[k] == QLatin1Char(' ')) && !(f[k] == QLatin1Char(' ') && (k + 1 >= n || !isNameChar(f[k + 1])))) {
					if (f[k] == QLatin1Char(' ')) {
						// Spaces only inside a sheet name, which then needs "!" right after.
						int m = k;
						while (m < n && (isNameChar(f[m]) || f[m] == QLatin1Char(' '))) {
							++m;
						}
						if (m >= n || f[m] != QLatin1Char('!')) {
							break;
						}
					}
					++k;
				}
				if (k < n && f[k] == QLatin1Char('!')) {
					sheet = f.mid(j, k - j);
					hasSheet = true;
					j = k + 1;
				}
			}
			int k = j;
			while (k < n && isNameChar(f[k])) {
				++k;
			}
			const QString word = f.mid(j, k - j);
			t.text = f.mid(i, k - i);
			t.refText = word;
			t.sheet = sheet;
			t.hasSheet = hasSheet;
			i = k;
			static const QRegularExpression cellRe(QStringLiteral("^(\\$?)([A-Za-z]{1,3})(\\$?)(\\d{1,7})$"));
			const auto m = cellRe.match(word);
			int nextNonSpace = i;
			while (nextNonSpace < n && f[nextNonSpace].isSpace()) {
				++nextNonSpace;
			}
			const bool callNext = nextNonSpace < n && f[nextNonSpace] == QLatin1Char('(');
			if (m.hasMatch() && !callNext && columnIndex(m.captured(2)) >= 0) {
				t.kind = Token::Ref;
				t.absCol = !m.captured(1).isEmpty();
				t.col = columnIndex(m.captured(2));
				t.absRow = !m.captured(3).isEmpty();
				t.row = m.captured(4).toInt() - 1;
			} else if (!hasSheet && (word.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0 || word.compare(QLatin1String("FALSE"), Qt::CaseInsensitive) == 0) && !callNext) {
				t.kind = Token::Bool;
				t.number = word.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0 ? 1 : 0;
			} else if (word.isEmpty()) {
				*error = QStringLiteral("A sheet name must be followed by a reference");
				return {};
			} else {
				t.kind = Token::Name; // a function, a column ("A" in A:A) or a row ("3" in 3:3)
			}
		} else if (c == QLatin1Char('(')) {
			t.kind = Token::LParen;
			t.text = c;
			++i;
		} else if (c == QLatin1Char(')')) {
			t.kind = Token::RParen;
			t.text = c;
			++i;
		} else if (c == QLatin1Char(',') || c == QLatin1Char(';')) {
			t.kind = Token::Sep;
			t.text = c;
			++i;
		} else {
			static const QStringList two { QStringLiteral("<="), QStringLiteral(">="), QStringLiteral("<>") };
			const QString pair = f.mid(i, 2);
			if (two.contains(pair)) {
				t.kind = Token::Op;
				t.text = pair;
				i += 2;
			} else if (QStringLiteral("+-*/^&=<>%:").contains(c)) {
				t.kind = Token::Op;
				t.text = c;
				++i;
			} else {
				*error = QStringLiteral("Unexpected character '%1'").arg(c);
				return {};
			}
		}
		t.end = i;
		out << t;
	}
	Token end;
	end.kind = Token::End;
	end.start = end.end = n;
	out << end;
	return out;
}

// ---- Syntax tree ------------------------------------------------------------------------------

struct Node {
	enum Kind { Num, Str, Bool, Err, Ref, Range, Unary, Binary, Percent, Call } kind = Num;
	double num = 0;
	QString str; // text, error code, operator or function name
	QString sheet;
	bool hasSheet = false;
	QRect range; // Ref: 1×1
	std::vector<Node> kids;
};

class Parser
{
public:
	Parser(const QList<Token> &tokens) : m_t(tokens) { }
	bool parse(Node *out, QString *error)
	{
		*out = comparison();
		if (!m_error.isEmpty()) {
			*error = m_error;
			return false;
		}
		if (peek().kind != Token::End) {
			*error = QStringLiteral("Unexpected \"%1\"").arg(peek().text);
			return false;
		}
		return true;
	}

private:
	const Token &peek(int ahead = 0) const { return m_t[qMin(m_pos + ahead, int(m_t.size()) - 1)]; }
	Token take() { return m_t[qMin(m_pos++, int(m_t.size()) - 1)]; }
	bool isOp(const char *op) const { return peek().kind == Token::Op && peek().text == QLatin1String(op); }
	void fail(const QString &e)
	{
		if (m_error.isEmpty()) {
			m_error = e;
		}
	}

	Node binary(const QString &op, Node a, Node b)
	{
		Node n;
		n.kind = Node::Binary;
		n.str = op;
		n.kids.push_back(std::move(a));
		n.kids.push_back(std::move(b));
		return n;
	}
	Node comparison()
	{
		Node left = concat();
		while (peek().kind == Token::Op && (peek().text == QLatin1String("=") || peek().text == QLatin1String("<>") || peek().text == QLatin1String("<")
				   || peek().text == QLatin1String(">") || peek().text == QLatin1String("<=") || peek().text == QLatin1String(">="))) {
			const QString op = take().text;
			left = binary(op, std::move(left), concat());
		}
		return left;
	}
	Node concat()
	{
		Node left = additive();
		while (isOp("&")) {
			take();
			left = binary(QStringLiteral("&"), std::move(left), additive());
		}
		return left;
	}
	Node additive()
	{
		Node left = term();
		while (isOp("+") || isOp("-")) {
			const QString op = take().text;
			left = binary(op, std::move(left), term());
		}
		return left;
	}
	Node term()
	{
		Node left = power();
		while (isOp("*") || isOp("/")) {
			const QString op = take().text;
			left = binary(op, std::move(left), power());
		}
		return left;
	}
	Node power()
	{
		Node left = unary();
		while (isOp("^")) {
			take();
			left = binary(QStringLiteral("^"), std::move(left), unary());
		}
		return left;
	}
	Node unary()
	{
		if (isOp("-") || isOp("+")) {
			const QString op = take().text;
			Node n;
			n.kind = Node::Unary;
			n.str = op;
			n.kids.push_back(unary());
			return n;
		}
		return percent();
	}
	Node percent()
	{
		Node n = rangeExpr();
		while (isOp("%")) {
			take();
			Node p;
			p.kind = Node::Percent;
			p.kids.push_back(std::move(n));
			n = std::move(p);
		}
		return n;
	}
	Node rangeExpr()
	{
		// A1:B2, A:A, 1:3, Sheet!A1:B2
		const Token &a = peek();
		if ((a.kind == Token::Ref || a.kind == Token::Name || a.kind == Token::Number) && peek(1).kind == Token::Op && peek(1).text == QLatin1String(":")) {
			const Token first = take();
			take(); // ':'
			const Token second = take();
			Node n;
			n.kind = Node::Range;
			n.sheet = first.sheet;
			n.hasSheet = first.hasSheet;
			QString aText = first.kind == Token::Number ? first.text : first.refText;
			QString bText = second.kind == Token::Number ? second.text : second.refText;
			QRect r;
			if (!parseRange(aText + QLatin1Char(':') + bText, &r)) {
				fail(QStringLiteral("\"%1:%2\" is not a range").arg(aText, bText));
				return n;
			}
			n.range = r;
			return n;
		}
		return primary();
	}
	Node primary()
	{
		const Token t = take();
		Node n;
		switch (t.kind) {
		case Token::Number:
			n.kind = Node::Num;
			n.num = t.number;
			return n;
		case Token::String:
			n.kind = Node::Str;
			n.str = t.text;
			return n;
		case Token::Bool:
			n.kind = Node::Bool;
			n.num = t.number;
			return n;
		case Token::Error:
			n.kind = Node::Err;
			n.str = t.text;
			return n;
		case Token::Ref:
			n.kind = Node::Ref;
			n.sheet = t.sheet;
			n.hasSheet = t.hasSheet;
			n.range = QRect(t.col, t.row, 1, 1);
			return n;
		case Token::Name: {
			if (peek().kind != Token::LParen) {
				n.kind = Node::Err;
				n.str = QStringLiteral("#NAME?");
				return n;
			}
			take();
			n.kind = Node::Call;
			n.str = t.refText.toUpper();
			if (n.str.startsWith(QLatin1String("_XLFN."))) {
				n.str = n.str.mid(6);
			}
			if (peek().kind == Token::RParen) {
				take();
				return n;
			}
			while (true) {
				if (peek().kind == Token::Sep || peek().kind == Token::RParen) {
					Node empty; // an omitted argument: f(a,,b)
					empty.kind = Node::Str;
					empty.num = -1;
					n.kids.push_back(empty);
				} else {
					n.kids.push_back(comparison());
				}
				if (peek().kind == Token::Sep) {
					take();
					continue;
				}
				if (peek().kind == Token::RParen) {
					take();
					break;
				}
				fail(QStringLiteral("Missing ) after the arguments of %1").arg(n.str));
				break;
			}
			return n;
		}
		case Token::LParen: {
			Node inner = comparison();
			if (peek().kind != Token::RParen) {
				fail(QStringLiteral("Missing )"));
			} else {
				take();
			}
			return inner;
		}
		default:
			fail(t.kind == Token::End ? QStringLiteral("The formula ends too early") : QStringLiteral("Unexpected \"%1\"").arg(t.text));
			n.kind = Node::Err;
			n.str = QStringLiteral("#NAME?");
			return n;
		}
	}

	const QList<Token> &m_t;
	int m_pos = 0;
	QString m_error;
};

// ---- Values and arrays ------------------------------------------------------------------------

struct Val {
	bool array = false;
	Value v;			   // scalar
	int rows = 1, cols = 1; // array
	QList<Value> items;	   // row-major
	bool isRef = false;	   // came straight from a reference (for ROW, COLUMN, aggregates' rules)
	int sheet = -1;
	QRect range;
	static Val of(const Value &v)
	{
		Val r;
		r.v = v;
		return r;
	}
	Value at(int r, int c) const
	{
		if (!array) {
			return v;
		}
		// A row or a column stretches over the other dimension, as Excel broadcasts.
		const int rr = rows == 1 ? 0 : r, cc = cols == 1 ? 0 : c;
		if (rr >= rows || cc >= cols) {
			return Value::error(QStringLiteral("#N/A"));
		}
		return items[rr * cols + cc];
	}
	Value first() const { return array ? (items.isEmpty() ? Value() : items.first()) : v; }
};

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

// COUNTIF-style criteria: ">5", "<>x", "a*", 7, "".
struct Criteria {
	QString op = QStringLiteral("=");
	Value target;
	QRegularExpression wildcard;
	bool useWildcard = false;
	bool matches(const Value &v) const
	{
		if (target.type == Value::Number) {
			double n;
			if (v.type == Value::Number) {
				n = v.number;
			} else if (v.type == Value::Text && op == QLatin1String("=")) {
				const Value p = parseInput(v.text);
				if (p.type != Value::Number) {
					return false;
				}
				n = p.number;
			} else {
				return op == QLatin1String("<>");
			}
			const double t = target.number;
			if (op == QLatin1String("=")) return n == t;
			if (op == QLatin1String("<>")) return n != t;
			if (op == QLatin1String("<")) return n < t;
			if (op == QLatin1String(">")) return n > t;
			if (op == QLatin1String("<=")) return n <= t;
			if (op == QLatin1String(">=")) return n >= t;
			return false;
		}
		if (target.type == Value::Bool) {
			const bool eq = v.type == Value::Bool && v.number == target.number;
			return op == QLatin1String("<>") ? !eq : eq;
		}
		const QString text = v.type == Value::Empty ? QString() : toText(v);
		if (op == QLatin1String("=") || op == QLatin1String("<>")) {
			bool eq;
			if (target.text.isEmpty()) {
				eq = v.type == Value::Empty || (v.type == Value::Text && v.text.isEmpty());
			} else if (useWildcard) {
				eq = v.type == Value::Text && wildcard.match(text).hasMatch();
			} else {
				eq = v.type != Value::Empty && text.compare(target.text, Qt::CaseInsensitive) == 0;
			}
			return op == QLatin1String("=") ? eq : !eq;
		}
		if (v.type != Value::Text) {
			return false;
		}
		const int c = QString::compare(text, target.text, Qt::CaseInsensitive);
		if (op == QLatin1String("<")) return c < 0;
		if (op == QLatin1String(">")) return c > 0;
		if (op == QLatin1String("<=")) return c <= 0;
		return c >= 0;
	}
};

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

// ---- Evaluation ------------------------------------------------------------------------------

class Engine;
using Builtin = std::function<Val(Engine &, const std::vector<Node> &)>;
QHash<QString, Builtin> &builtins();

class Engine
{
public:
	Engine(Workbook *mutableWb, const Workbook *wb, int sheet) : m_mut(mutableWb), m_wb(wb), m_sheet(sheet) { }

	int sheet() const { return m_sheet; }
	const Workbook &workbook() const { return *m_wb; }

	int sheetOf(const Node &n) const
	{
		return n.hasSheet ? m_wb->sheetIndex(n.sheet) : m_sheet;
	}

	// A cell's value; with a mutable workbook, formula cells are computed first (once per recalc).
	Value cellValue(int sheet, int row, int col)
	{
		if (sheet < 0 || sheet >= m_wb->sheets.size()) {
			return err("#REF!");
		}
		const Cell *c = m_wb->sheets[sheet].cell(row, col);
		if (!c) {
			return Value();
		}
		if (m_mut && c->isFormula()) {
			return compute(sheet, row, col);
		}
		return c->value;
	}

	Value compute(int sheet, int row, int col)
	{
		const quint64 id = (quint64(sheet) << 52) ^ key(row, col);
		const int state = m_state.value(id, 0);
		Cell &cell = m_mut->sheets[sheet].cells[key(row, col)];
		if (state == 2) {
			return cell.value;
		}
		if (state == 1) {
			return err("#CIRC!");
		}
		if (m_depth > 400) {
			++m_staleReads; // too deep for the stack: this value is finished in another pass
			return cell.value;
		}
		m_state.insert(id, 1);
		++m_depth;
		const int saved = m_sheet;
		const int staleBefore = m_staleReads;
		m_sheet = sheet;
		const Value v = evaluateFormula(cell.input.mid(1));
		m_sheet = saved;
		--m_depth;
		cell.value = v;
		// Done only when nothing it read was stale; otherwise the next pass computes it again.
		if (m_staleReads == staleBefore) {
			m_state.insert(id, 2);
		} else {
			m_state.remove(id);
		}
		return v;
	}

	Value evaluateFormula(const QString &text)
	{
		auto it = m_cache.find(text);
		if (it == m_cache.end()) {
			QString error;
			const QList<Token> tokens = tokenize(text, &error);
			auto node = std::make_shared<Node>();
			if (!error.isEmpty() || !Parser(tokens).parse(node.get(), &error)) {
				node->kind = Node::Err;
				node->str = error.contains(QLatin1String("#NAME")) ? QStringLiteral("#NAME?") : QStringLiteral("#ERROR!");
			}
			it = m_cache.insert(text, node);
		}
		const Val v = eval(*it.value());
		Value out = v.array ? v.at(0, 0) : v.v;
		if (out.type == Value::Empty && v.isRef) {
			out = Value::num(0); // =A1 of an empty cell shows 0
		}
		return out;
	}

	Val rangeVal(int sheet, const QRect &r)
	{
		Val out;
		out.isRef = true;
		out.sheet = sheet;
		out.range = r;
		if (sheet < 0 || sheet >= m_wb->sheets.size()) {
			return Val::of(err("#REF!"));
		}
		// Whole columns and rows: only the used part holds values.
		const QRect used = m_wb->sheets[sheet].usedRange();
		QRect clip = r;
		if (r.height() > 100000 || r.width() > 1000) {
			clip = QRect(r.topLeft(), QPoint(qMin(r.right(), qMax(r.left(), used.right())), qMin(r.bottom(), qMax(r.top(), used.bottom()))));
		}
		if (r.width() == 1 && r.height() == 1) {
			out.v = cellValue(sheet, r.top(), r.left());
			return out;
		}
		out.array = true;
		out.rows = clip.height();
		out.cols = clip.width();
		if (qint64(out.rows) * out.cols > 5'000'000) {
			return Val::of(err("#NUM!"));
		}
		out.items.reserve(out.rows * out.cols);
		for (int row = clip.top(); row <= clip.bottom(); ++row) {
			for (int col = clip.left(); col <= clip.right(); ++col) {
				out.items << cellValue(sheet, row, col);
			}
		}
		return out;
	}

	Val eval(const Node &n)
	{
		switch (n.kind) {
		case Node::Num: return Val::of(Value::num(n.num));
		case Node::Str: return Val::of(n.num < 0 ? Value() : Value::str(n.str));
		case Node::Bool: return Val::of(Value::boolean(n.num != 0));
		case Node::Err: return Val::of(Value::error(n.str));
		case Node::Ref:
		case Node::Range: {
			const int s = sheetOf(n);
			if (s < 0) {
				return Val::of(err("#REF!"));
			}
			return rangeVal(s, n.range);
		}
		case Node::Unary: {
			const Val x = eval(n.kids[0]);
			return map1(x, [&](const Value &v) {
				double d;
				Value e;
				if (!toNumber(v, &d, &e)) {
					return e;
				}
				return Value::num(n.str == QLatin1String("-") ? -d : d);
			});
		}
		case Node::Percent: {
			const Val x = eval(n.kids[0]);
			return map1(x, [](const Value &v) {
				double d;
				Value e;
				if (!toNumber(v, &d, &e)) {
					return e;
				}
				return Value::num(d / 100);
			});
		}
		case Node::Binary: {
			const Val a = eval(n.kids[0]);
			const Val b = eval(n.kids[1]);
			const QString op = n.str;
			return map2(a, b, [&op](const Value &x, const Value &y) { return binaryOp(op, x, y); });
		}
		case Node::Call: {
			const auto &table = builtins();
			auto it = table.constFind(n.str);
			if (it != table.cend()) {
				return it.value()(*this, n.kids);
			}
			const auto &ext = extensionFunctions();
			auto e = ext.constFind(n.str);
			if (e != ext.cend()) {
				QList<Value> args;
				for (const Node &k : n.kids) {
					args << scalar(k);
				}
				return Val::of(e.value()(args));
			}
			return Val::of(err("#NAME?"));
		}
		}
		return Val::of(err("#VALUE!"));
	}

	static Value binaryOp(const QString &op, const Value &x, const Value &y)
	{
		if (x.isError()) {
			return x;
		}
		if (y.isError()) {
			return y;
		}
		if (op == QLatin1String("&")) {
			return Value::str(toText(x) + toText(y));
		}
		if (op == QLatin1String("=") || op == QLatin1String("<>") || op == QLatin1String("<") || op == QLatin1String(">") || op == QLatin1String("<=")
			|| op == QLatin1String(">=")) {
			const int c = compare(x, y);
			bool r = false;
			if (op == QLatin1String("=")) r = c == 0;
			else if (op == QLatin1String("<>")) r = c != 0;
			else if (op == QLatin1String("<")) r = c < 0;
			else if (op == QLatin1String(">")) r = c > 0;
			else if (op == QLatin1String("<=")) r = c <= 0;
			else r = c >= 0;
			return Value::boolean(r);
		}
		double a, b;
		Value e;
		if (!toNumber(x, &a, &e) || !toNumber(y, &b, &e)) {
			return e;
		}
		double r = 0;
		if (op == QLatin1String("+")) r = a + b;
		else if (op == QLatin1String("-")) r = a - b;
		else if (op == QLatin1String("*")) r = a * b;
		else if (op == QLatin1String("/")) {
			if (b == 0) {
				return err("#DIV/0!");
			}
			r = a / b;
		} else if (op == QLatin1String("^")) {
			r = std::pow(a, b);
		}
		if (!std::isfinite(r)) {
			return err("#NUM!");
		}
		return Value::num(r);
	}

	template<typename F>
	static Val map1(const Val &x, F f)
	{
		if (!x.array) {
			return Val::of(f(x.v));
		}
		Val out;
		out.array = true;
		out.rows = x.rows;
		out.cols = x.cols;
		out.items.reserve(x.items.size());
		for (const Value &v : x.items) {
			out.items << f(v);
		}
		return out;
	}

	template<typename F>
	static Val map2(const Val &a, const Val &b, F f)
	{
		if (!a.array && !b.array) {
			return Val::of(f(a.v, b.v));
		}
		Val out;
		out.array = true;
		out.rows = qMax(a.array ? a.rows : 1, b.array ? b.rows : 1);
		out.cols = qMax(a.array ? a.cols : 1, b.array ? b.cols : 1);
		out.items.reserve(out.rows * out.cols);
		for (int r = 0; r < out.rows; ++r) {
			for (int c = 0; c < out.cols; ++c) {
				out.items << f(a.at(r, c), b.at(r, c));
			}
		}
		return out;
	}

	Value scalar(const Node &n)
	{
		const Val v = eval(n);
		return v.array ? v.at(0, 0) : v.v;
	}

	double number(const Node &n, Value *error)
	{
		const Value v = scalar(n);
		double d = 0;
		if (!toNumber(v, &d, error)) {
			return std::numeric_limits<double>::quiet_NaN();
		}
		return d;
	}

	// Every value of the arguments: references and arrays give all their items, a value its own.
	// Aggregates skip text and booleans inside references, as Excel does (`countAll` keeps them).
	bool numbers(const std::vector<Node> &args, QList<double> *out, Value *error, bool countAll = false)
	{
		for (const Node &a : args) {
			const Val v = eval(a);
			if (v.array || v.isRef) {
				const QList<Value> items = v.array ? v.items : QList<Value> { v.v };
				for (const Value &x : items) {
					if (x.type == Value::Error) {
						*error = x;
						return false;
					}
					if (x.type == Value::Number || (countAll && x.type == Value::Bool)) {
						*out << x.number;
					} else if (countAll && x.type == Value::Text) {
						*out << 0;
					}
				}
			} else {
				if (v.v.type == Value::Empty && a.kind == Node::Str && a.num < 0) {
					continue;
				}
				double d;
				if (!toNumber(v.v, &d, error)) {
					return false;
				}
				*out << d;
			}
		}
		return true;
	}

	static QList<Value> flatten(const Val &v) { return v.array ? v.items : QList<Value> { v.v }; }

	// Results of the last formula pass.
	bool deferred() const { return m_staleReads > 0; }
	// A new pass keeps the cells already finished.
	void resetPass() { m_staleReads = 0; }

private:
	Workbook *m_mut;
	const Workbook *m_wb;
	int m_sheet;
	QHash<quint64, int> m_state;
	QHash<QString, std::shared_ptr<Node>> m_cache;
	int m_depth = 0;
	int m_staleReads = 0;
};

// ---- Functions --------------------------------------------------------------------------------

#define ARGS_AT_LEAST(n)                                \
	if (int(a.size()) < (n)) {                       \
		return Val::of(err("#VALUE!"));                 \
	}

Val numberFn(Engine &e, const std::vector<Node> &a, double (*f)(double))
{
	ARGS_AT_LEAST(1)
	const Val v = e.eval(a[0]);
	return Engine::map1(v, [f](const Value &x) {
		double d;
		Value er;
		if (!toNumber(x, &d, &er)) {
			return er;
		}
		const double r = f(d);
		return std::isfinite(r) ? Value::num(r) : err("#NUM!");
	});
}

Val aggregate(Engine &e, const std::vector<Node> &args, const std::function<Value(const QList<double> &)> &f, bool countAll = false)
{
	QList<double> v;
	Value error;
	if (!e.numbers(args, &v, &error, countAll)) {
		return Val::of(error);
	}
	return Val::of(f(v));
}

double roundTo(double v, int digits, int mode) // mode 0 half away, 1 up (away), -1 down (toward 0)
{
	const double m = std::pow(10.0, digits);
	const double x = v * m;
	double r;
	if (mode == 0) {
		r = std::round(x + (x > 0 ? 1e-9 : -1e-9) * std::fabs(x) * 1e-6);
	} else if (mode > 0) {
		r = x > 0 ? std::ceil(x - 1e-9) : std::floor(x + 1e-9);
	} else {
		r = std::trunc(x);
	}
	return r / m;
}

double variance(const QList<double> &v, bool sample)
{
	if (v.size() < (sample ? 2 : 1)) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	double mean = 0;
	for (double x : v) {
		mean += x;
	}
	mean /= v.size();
	double s = 0;
	for (double x : v) {
		s += (x - mean) * (x - mean);
	}
	return s / (v.size() - (sample ? 1 : 0));
}

Value numOrError(double v)
{
	return std::isfinite(v) ? Value::num(v) : err("#NUM!");
}

// SUMIF / COUNTIF / AVERAGEIF and their -IFS forms. `pairs` start after the sum range (if any).
Val conditional(Engine &e, const std::vector<Node> &a, const QString &kind)
{
	const bool multi = kind.endsWith(QLatin1String("IFS"));
	const bool counting = kind.startsWith(QLatin1String("COUNT"));
	Val target;
	QList<QPair<Val, Criteria>> conds;
	if (multi) {
		int first = counting ? 0 : 1;
		if (!counting) {
			ARGS_AT_LEAST(3)
			target = e.eval(a[0]);
		}
		if ((int(a.size()) - first) % 2 != 0 || int(a.size()) - first < 2) {
			return Val::of(err("#VALUE!"));
		}
		for (int i = first; i + 1 < int(a.size()); i += 2) {
			conds << qMakePair(e.eval(a[i]), criteria(e.scalar(a[i + 1])));
		}
		if (counting) {
			target = conds.first().first;
		}
	} else {
		ARGS_AT_LEAST(2)
		const Val range = e.eval(a[0]);
		conds << qMakePair(range, criteria(e.scalar(a[1])));
		target = a.size() > 2 ? e.eval(a[2]) : range;
	}
	const int rows = conds.first().first.array ? conds.first().first.rows : 1;
	const int cols = conds.first().first.array ? conds.first().first.cols : 1;
	double sum = 0, extreme = std::numeric_limits<double>::quiet_NaN();
	int count = 0;
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			bool all = true;
			for (const auto &cond : conds) {
				if (!cond.second.matches(cond.first.at(r, c))) {
					all = false;
					break;
				}
			}
			if (!all) {
				continue;
			}
			if (counting) {
				++count;
				continue;
			}
			const Value v = target.at(r, c);
			if (v.type == Value::Number) {
				sum += v.number;
				++count;
				if (kind == QLatin1String("MAXIFS")) {
					extreme = std::isnan(extreme) ? v.number : qMax(extreme, v.number);
				} else if (kind == QLatin1String("MINIFS")) {
					extreme = std::isnan(extreme) ? v.number : qMin(extreme, v.number);
				}
			}
		}
	}
	if (counting) {
		return Val::of(Value::num(count));
	}
	if (kind.startsWith(QLatin1String("AVERAGE"))) {
		return Val::of(count ? Value::num(sum / count) : err("#DIV/0!"));
	}
	if (kind == QLatin1String("MAXIFS") || kind == QLatin1String("MINIFS")) {
		return Val::of(Value::num(std::isnan(extreme) ? 0 : extreme));
	}
	return Val::of(Value::num(sum));
}

// MATCH-style lookup in a list: exact (0), largest ≤ (1, sorted ascending) or smallest ≥ (-1).
int lookupIndex(const QList<Value> &list, const Value &target, int mode)
{
	if (mode == 0) {
		const Criteria c = criteria(target.type == Value::Text ? Value::str(QStringLiteral("=") + target.text) : target);
		for (int i = 0; i < list.size(); ++i) {
			if (target.type == Value::Text ? c.matches(list[i]) : compare(list[i], target) == 0) {
				return i;
			}
		}
		return -1;
	}
	int best = -1;
	for (int i = 0; i < list.size(); ++i) {
		if (list[i].type == Value::Empty) {
			continue;
		}
		const int c = compare(list[i], target);
		if (mode > 0 ? c <= 0 : c >= 0) {
			best = i;
		} else if (mode > 0) {
			break;
		}
	}
	return best;
}

QHash<QString, Builtin> makeBuiltins()
{
	QHash<QString, Builtin> f;
	const auto math = [&f](const char *name, double (*fn)(double)) { f.insert(QString::fromLatin1(name), [fn](Engine &e, const std::vector<Node> &a) { return numberFn(e, a, fn); }); };

	// Math
	f.insert(QStringLiteral("SUM"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) { double s = 0; for (double x : v) s += x; return Value::num(s); });
	});
	f.insert(QStringLiteral("PRODUCT"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) { double s = 1; for (double x : v) s *= x; return Value::num(v.isEmpty() ? 0 : s); });
	});
	f.insert(QStringLiteral("SUMSQ"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) { double s = 0; for (double x : v) s += x * x; return Value::num(s); });
	});
	f.insert(QStringLiteral("AVERAGE"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) {
			if (v.isEmpty()) return err("#DIV/0!");
			double s = 0; for (double x : v) s += x; return Value::num(s / v.size());
		});
	});
	f.insert(QStringLiteral("AVERAGEA"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) {
			if (v.isEmpty()) return err("#DIV/0!");
			double s = 0; for (double x : v) s += x; return Value::num(s / v.size());
		}, true);
	});
	f.insert(QStringLiteral("MIN"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) { return Value::num(v.isEmpty() ? 0 : *std::min_element(v.begin(), v.end())); });
	});
	f.insert(QStringLiteral("MAX"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) { return Value::num(v.isEmpty() ? 0 : *std::max_element(v.begin(), v.end())); });
	});
	f.insert(QStringLiteral("COUNT"), [](Engine &e, const std::vector<Node> &a) {
		int n = 0;
		for (const Node &x : a) {
			const Val v = e.eval(x);
			for (const Value &i : Engine::flatten(v)) {
				if (i.type == Value::Number || (!v.isRef && !v.array && i.type == Value::Text && parseInput(i.text).type == Value::Number)) {
					++n;
				}
			}
		}
		return Val::of(Value::num(n));
	});
	f.insert(QStringLiteral("COUNTA"), [](Engine &e, const std::vector<Node> &a) {
		int n = 0;
		for (const Node &x : a) {
			for (const Value &i : Engine::flatten(e.eval(x))) {
				n += i.type != Value::Empty;
			}
		}
		return Val::of(Value::num(n));
	});
	f.insert(QStringLiteral("COUNTBLANK"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		int n = 0;
		const Val v = e.eval(a[0]);
		const qint64 total = v.isRef ? qint64(v.range.width()) * v.range.height() : 1;
		int filled = 0;
		for (const Value &i : Engine::flatten(v)) {
			if (i.type == Value::Empty || (i.type == Value::Text && i.text.isEmpty())) {
				++n;
			} else {
				++filled;
			}
		}
		return Val::of(Value::num(v.isRef ? double(total - filled) : n));
	});
	math("ABS", [](double x) { return std::fabs(x); });
	math("SQRT", [](double x) { return x < 0 ? std::numeric_limits<double>::quiet_NaN() : std::sqrt(x); });
	math("EXP", [](double x) { return std::exp(x); });
	math("LN", [](double x) { return x <= 0 ? std::numeric_limits<double>::quiet_NaN() : std::log(x); });
	math("LOG10", [](double x) { return x <= 0 ? std::numeric_limits<double>::quiet_NaN() : std::log10(x); });
	math("SIN", [](double x) { return std::sin(x); });
	math("COS", [](double x) { return std::cos(x); });
	math("TAN", [](double x) { return std::tan(x); });
	math("ASIN", [](double x) { return std::asin(x); });
	math("ACOS", [](double x) { return std::acos(x); });
	math("ATAN", [](double x) { return std::atan(x); });
	math("SINH", [](double x) { return std::sinh(x); });
	math("COSH", [](double x) { return std::cosh(x); });
	math("TANH", [](double x) { return std::tanh(x); });
	math("DEGREES", [](double x) { return x * 180 / M_PI; });
	math("RADIANS", [](double x) { return x * M_PI / 180; });
	math("INT", [](double x) { return std::floor(x); });
	math("SIGN", [](double x) { return double((x > 0) - (x < 0)); });
	math("EVEN", [](double x) { const double c = std::ceil(std::fabs(x) / 2) * 2; return x < 0 ? -c : c; });
	math("ODD", [](double x) { double c = std::ceil(std::fabs(x)); if (std::fmod(c, 2) == 0) c += 1; return x < 0 ? -c : c; });
	math("FACT", [](double x) {
		if (x < 0) return std::numeric_limits<double>::quiet_NaN();
		double r = 1; for (int i = 2; i <= int(x); ++i) r *= i; return r;
	});
	f.insert(QStringLiteral("PI"), [](Engine &, const std::vector<Node> &) { return Val::of(Value::num(M_PI)); });
	f.insert(QStringLiteral("RAND"), [](Engine &, const std::vector<Node> &) { return Val::of(Value::num(QRandomGenerator::global()->generateDouble())); });
	f.insert(QStringLiteral("RANDBETWEEN"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double lo = std::ceil(e.number(a[0], &er)), hi = std::floor(e.number(a[1], &er));
		if (er.isError()) return Val::of(er);
		if (hi < lo) return Val::of(err("#NUM!"));
		return Val::of(Value::num(lo + std::floor(QRandomGenerator::global()->generateDouble() * (hi - lo + 1))));
	});
	const auto rounder = [&f](const char *name, int mode) {
		f.insert(QString::fromLatin1(name), [mode](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(1)
			Value er;
			const double v = e.number(a[0], &er);
			const double d = a.size() > 1 ? e.number(a[1], &er) : 0;
			if (er.isError()) return Val::of(er);
			return Val::of(numOrError(roundTo(v, int(d), mode)));
		});
	};
	rounder("ROUND", 0);
	rounder("ROUNDUP", 1);
	rounder("ROUNDDOWN", -1);
	rounder("TRUNC", -1);
	f.insert(QStringLiteral("MOD"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double x = e.number(a[0], &er), y = e.number(a[1], &er);
		if (er.isError()) return Val::of(er);
		if (y == 0) return Val::of(err("#DIV/0!"));
		return Val::of(Value::num(x - y * std::floor(x / y)));
	});
	f.insert(QStringLiteral("POWER"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double x = e.number(a[0], &er), y = e.number(a[1], &er);
		if (er.isError()) return Val::of(er);
		return Val::of(numOrError(std::pow(x, y)));
	});
	f.insert(QStringLiteral("LOG"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const double x = e.number(a[0], &er), base = a.size() > 1 ? e.number(a[1], &er) : 10;
		if (er.isError()) return Val::of(er);
		if (x <= 0 || base <= 0 || base == 1) return Val::of(err("#NUM!"));
		return Val::of(Value::num(std::log(x) / std::log(base)));
	});
	f.insert(QStringLiteral("ATAN2"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double x = e.number(a[0], &er), y = e.number(a[1], &er);
		if (er.isError()) return Val::of(er);
		if (x == 0 && y == 0) return Val::of(err("#DIV/0!"));
		return Val::of(Value::num(std::atan2(y, x)));
	});
	const auto ceilFloor = [&f](const char *name, bool up) {
		f.insert(QString::fromLatin1(name), [up](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(1)
			Value er;
			const double x = e.number(a[0], &er);
			const double s = a.size() > 1 ? e.number(a[1], &er) : 1;
			if (er.isError()) return Val::of(er);
			if (s == 0) return Val::of(Value::num(0));
			return Val::of(Value::num((up ? std::ceil(x / s - 1e-12) : std::floor(x / s + 1e-12)) * s));
		});
	};
	ceilFloor("CEILING", true);
	ceilFloor("CEILING.MATH", true);
	ceilFloor("FLOOR", false);
	ceilFloor("FLOOR.MATH", false);
	f.insert(QStringLiteral("MROUND"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double x = e.number(a[0], &er), m = e.number(a[1], &er);
		if (er.isError()) return Val::of(er);
		if (m == 0) return Val::of(Value::num(0));
		return Val::of(Value::num(std::round(x / m) * m));
	});
	f.insert(QStringLiteral("GCD"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) {
			qint64 g = 0; for (double x : v) { qint64 y = qint64(std::fabs(x)); while (y) { const qint64 t = g % y; g = y; y = t; } } return Value::num(double(g));
		});
	});
	f.insert(QStringLiteral("LCM"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) {
			qint64 l = 1;
			for (double x : v) { qint64 y = qint64(std::fabs(x)); if (!y) return Value::num(0); qint64 g = l, h = y; while (h) { const qint64 t = g % h; g = h; h = t; } l = l / g * y; }
			return Value::num(double(l));
		});
	});
	f.insert(QStringLiteral("SUMPRODUCT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		QList<Val> arrays;
		for (const Node &n : a) {
			arrays << e.eval(n);
		}
		const int rows = arrays.first().array ? arrays.first().rows : 1, cols = arrays.first().array ? arrays.first().cols : 1;
		double s = 0;
		for (int r = 0; r < rows; ++r) {
			for (int c = 0; c < cols; ++c) {
				double p = 1;
				for (const Val &v : arrays) {
					const Value x = v.at(r, c);
					if (x.isError()) return Val::of(x);
					p *= (x.type == Value::Number || x.type == Value::Bool) ? x.number : 0;
				}
				s += p;
			}
		}
		return Val::of(Value::num(s));
	});
	// Statistics
	f.insert(QStringLiteral("MEDIAN"), [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](QList<double> v) {
			if (v.isEmpty()) return err("#NUM!");
			std::sort(v.begin(), v.end());
			const int n = int(v.size());
			return Value::num(n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2);
		});
	});
	const auto modeFn = [](Engine &e, const std::vector<Node> &a) {
		return aggregate(e, a, [](const QList<double> &v) {
			QHash<double, int> counts;
			int best = 0;
			double value = 0;
			for (double x : v) {
				const int c = ++counts[x];
				if (c > best) { best = c; value = x; }
			}
			return best > 1 ? Value::num(value) : err("#N/A");
		});
	};
	f.insert(QStringLiteral("MODE"), modeFn);
	f.insert(QStringLiteral("MODE.SNGL"), modeFn);
	for (const auto &[name, sample, root] : { std::tuple { "STDEV", true, true }, std::tuple { "STDEV.S", true, true }, std::tuple { "STDEVP", false, true },
			 std::tuple { "STDEV.P", false, true }, std::tuple { "VAR", true, false }, std::tuple { "VAR.S", true, false }, std::tuple { "VARP", false, false },
			 std::tuple { "VAR.P", false, false } }) {
		const bool s = sample, r = root;
		f.insert(QString::fromLatin1(name), [s, r](Engine &e, const std::vector<Node> &a) {
			return aggregate(e, a, [s, r](const QList<double> &v) {
				const double var = variance(v, s);
				if (std::isnan(var)) return err("#DIV/0!");
				return Value::num(r ? std::sqrt(var) : var);
			});
		});
	}
	const auto kth = [&f](const char *name, bool large) {
		f.insert(QString::fromLatin1(name), [large](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(2)
			QList<double> v;
			Value er;
			if (!e.numbers({ a[0] }, &v, &er)) return Val::of(er);
			const int k = int(e.number(a[1], &er));
			if (er.isError()) return Val::of(er);
			if (k < 1 || k > v.size()) return Val::of(err("#NUM!"));
			std::sort(v.begin(), v.end());
			return Val::of(Value::num(large ? v[v.size() - k] : v[k - 1]));
		});
	};
	kth("LARGE", true);
	kth("SMALL", false);
	const auto rankFn = [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double x = e.number(a[0], &er);
		QList<double> v;
		if (er.isError() || !e.numbers({ a[1] }, &v, &er)) return Val::of(er);
		const bool ascending = a.size() > 2 && e.number(a[2], &er) != 0;
		if (!v.contains(x)) return Val::of(err("#N/A"));
		int rank = 1;
		for (double y : v) {
			if (ascending ? y < x : y > x) ++rank;
		}
		return Val::of(Value::num(rank));
	};
	f.insert(QStringLiteral("RANK"), rankFn);
	f.insert(QStringLiteral("RANK.EQ"), rankFn);
	const auto percentile = [](Engine &e, const std::vector<Node> &a, double p) {
		QList<double> v;
		Value er;
		if (!e.numbers({ a[0] }, &v, &er)) return Val::of(er);
		if (v.isEmpty() || p < 0 || p > 1) return Val::of(err("#NUM!"));
		std::sort(v.begin(), v.end());
		const double pos = p * (v.size() - 1);
		const int lo = int(std::floor(pos));
		const int hi = qMin(int(v.size()) - 1, lo + 1);
		return Val::of(Value::num(v[lo] + (v[hi] - v[lo]) * (pos - lo)));
	};
	f.insert(QStringLiteral("PERCENTILE"), [percentile](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double p = e.number(a[1], &er);
		return er.isError() ? Val::of(er) : percentile(e, a, p);
	});
	f.insert(QStringLiteral("PERCENTILE.INC"), f.value(QStringLiteral("PERCENTILE")));
	f.insert(QStringLiteral("QUARTILE"), [percentile](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double q = e.number(a[1], &er);
		return er.isError() ? Val::of(er) : percentile(e, a, q / 4);
	});
	f.insert(QStringLiteral("QUARTILE.INC"), f.value(QStringLiteral("QUARTILE")));
	f.insert(QStringLiteral("CORREL"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const QList<Value> x = Engine::flatten(e.eval(a[0])), y = Engine::flatten(e.eval(a[1]));
		if (x.size() != y.size()) return Val::of(err("#N/A"));
		double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
		int n = 0;
		for (int i = 0; i < x.size(); ++i) {
			if (x[i].type != Value::Number || y[i].type != Value::Number) continue;
			sx += x[i].number; sy += y[i].number; sxx += x[i].number * x[i].number; syy += y[i].number * y[i].number; sxy += x[i].number * y[i].number; ++n;
		}
		const double d = std::sqrt((n * sxx - sx * sx) * (n * syy - sy * sy));
		return Val::of(d == 0 ? err("#DIV/0!") : Value::num((n * sxy - sx * sy) / d));
	});
	for (const char *name : { "SUMIF", "SUMIFS", "COUNTIF", "COUNTIFS", "AVERAGEIF", "AVERAGEIFS", "MAXIFS", "MINIFS" }) {
		const QString kind = QString::fromLatin1(name);
		f.insert(kind, [kind](Engine &e, const std::vector<Node> &a) { return conditional(e, a, kind); });
	}

	// Logic
	f.insert(QStringLiteral("IF"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Val c = e.eval(a[0]);
		if (c.array) {
			// Array IF: each element picks its branch.
			const Val t = e.eval(a[1]);
			const Val f = a.size() > 2 ? e.eval(a[2]) : Val::of(Value::boolean(false));
			Val out;
			out.array = true;
			out.rows = c.rows;
			out.cols = c.cols;
			for (int r = 0; r < c.rows; ++r) {
				for (int col = 0; col < c.cols; ++col) {
					bool b = false;
					Value er;
					const Value cv = c.at(r, col);
					out.items << (!toBool(cv, &b, &er) ? er : b ? t.at(r, col) : f.at(r, col));
				}
			}
			return out;
		}
		bool b = false;
		Value er;
		if (!toBool(c.v, &b, &er)) return Val::of(er);
		if (b) return e.eval(a[1]);
		return a.size() > 2 ? e.eval(a[2]) : Val::of(Value::boolean(false));
	});
	f.insert(QStringLiteral("IFS"), [](Engine &e, const std::vector<Node> &a) {
		for (size_t i = 0; i + 1 < a.size(); i += 2) {
			bool b = false;
			Value er;
			if (!toBool(e.scalar(a[i]), &b, &er)) return Val::of(er);
			if (b) return e.eval(a[i + 1]);
		}
		return Val::of(err("#N/A"));
	});
	f.insert(QStringLiteral("IFERROR"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Val v = e.eval(a[0]);
		return (v.array ? v.at(0, 0) : v.v).isError() ? e.eval(a[1]) : v;
	});
	f.insert(QStringLiteral("IFNA"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Val v = e.eval(a[0]);
		const Value x = v.array ? v.at(0, 0) : v.v;
		return x.isError() && x.text == QLatin1String("#N/A") ? e.eval(a[1]) : v;
	});
	const auto logic = [&f](const char *name, int kind) { // 0 and, 1 or, 2 xor
		f.insert(QString::fromLatin1(name), [kind](Engine &e, const std::vector<Node> &a) {
			int trues = 0, total = 0;
			for (const Node &n : a) {
				for (const Value &v : Engine::flatten(e.eval(n))) {
					if (v.type == Value::Error) return Val::of(v);
					if (v.type == Value::Empty || v.type == Value::Text) continue;
					++total;
					trues += v.number != 0;
				}
			}
			if (!total) return Val::of(err("#VALUE!"));
			return Val::of(Value::boolean(kind == 0 ? trues == total : kind == 1 ? trues > 0 : trues % 2 == 1));
		});
	};
	logic("AND", 0);
	logic("OR", 1);
	logic("XOR", 2);
	f.insert(QStringLiteral("NOT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		bool b = false;
		Value er;
		if (!toBool(e.scalar(a[0]), &b, &er)) return Val::of(er);
		return Val::of(Value::boolean(!b));
	});
	f.insert(QStringLiteral("TRUE"), [](Engine &, const std::vector<Node> &) { return Val::of(Value::boolean(true)); });
	f.insert(QStringLiteral("FALSE"), [](Engine &, const std::vector<Node> &) { return Val::of(Value::boolean(false)); });
	f.insert(QStringLiteral("NA"), [](Engine &, const std::vector<Node> &) { return Val::of(err("#N/A")); });
	f.insert(QStringLiteral("CHOOSE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const int i = int(e.number(a[0], &er));
		if (er.isError()) return Val::of(er);
		if (i < 1 || i >= int(a.size())) return Val::of(err("#VALUE!"));
		return e.eval(a[i]);
	});
	f.insert(QStringLiteral("SWITCH"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		const Value x = e.scalar(a[0]);
		size_t i = 1;
		for (; i + 1 < a.size(); i += 2) {
			if (compare(x, e.scalar(a[i])) == 0) return e.eval(a[i + 1]);
		}
		return i < a.size() ? e.eval(a[i]) : Val::of(err("#N/A"));
	});

	// Lookup
	f.insert(QStringLiteral("ROW"), [](Engine &e, const std::vector<Node> &a) {
		if (a.empty()) return Val::of(Value::num(-1)); // filled in by the caller's cell, see below
		const Val v = e.eval(a[0]);
		return Val::of(v.isRef ? Value::num(v.range.top() + 1) : err("#VALUE!"));
	});
	f.insert(QStringLiteral("COLUMN"), [](Engine &e, const std::vector<Node> &a) {
		if (a.empty()) return Val::of(Value::num(-1));
		const Val v = e.eval(a[0]);
		return Val::of(v.isRef ? Value::num(v.range.left() + 1) : err("#VALUE!"));
	});
	f.insert(QStringLiteral("ROWS"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Val v = e.eval(a[0]);
		return Val::of(Value::num(v.isRef ? v.range.height() : v.array ? v.rows : 1));
	});
	f.insert(QStringLiteral("COLUMNS"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Val v = e.eval(a[0]);
		return Val::of(Value::num(v.isRef ? v.range.width() : v.array ? v.cols : 1));
	});
	f.insert(QStringLiteral("INDEX"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Val v = e.eval(a[0]);
		Value er;
		int row = int(e.number(a[1], &er));
		int col = a.size() > 2 ? int(e.number(a[2], &er)) : 1;
		if (er.isError()) return Val::of(er);
		const int rows = v.isRef ? v.range.height() : v.rows, cols = v.isRef ? v.range.width() : v.cols;
		if (rows == 1 && a.size() == 2) {
			col = row;
			row = 1;
		}
		if (row < 0 || col < 0 || row > rows || col > cols) return Val::of(err("#REF!"));
		if (v.isRef) {
			return e.rangeVal(v.sheet, QRect(v.range.left() + qMax(0, col - 1), v.range.top() + qMax(0, row - 1), col == 0 ? v.range.width() : 1, row == 0 ? v.range.height() : 1));
		}
		return Val::of(v.at(qMax(0, row - 1), qMax(0, col - 1)));
	});
	f.insert(QStringLiteral("MATCH"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Value target = e.scalar(a[0]);
		const QList<Value> list = Engine::flatten(e.eval(a[1]));
		Value er;
		const int mode = a.size() > 2 ? int(e.number(a[2], &er)) : 1;
		if (er.isError()) return Val::of(er);
		const int i = lookupIndex(list, target, mode > 0 ? 1 : mode < 0 ? -1 : 0);
		return Val::of(i < 0 ? err("#N/A") : Value::num(i + 1));
	});
	const auto vh = [&f](const char *name, bool vertical) {
		f.insert(QString::fromLatin1(name), [vertical](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(3)
			const Value target = e.scalar(a[0]);
			const Val table = e.eval(a[1]);
			Value er;
			const int index = int(e.number(a[2], &er));
			bool approx = true;
			if (a.size() > 3) {
				const Value m = e.scalar(a[3]);
				approx = !(m.type == Value::Empty ? false : (m.number == 0 && m.type != Value::Text));
				if (m.type == Value::Empty) approx = false;
			}
			if (er.isError()) return Val::of(er);
			const int rows = table.array ? table.rows : 1, cols = table.array ? table.cols : 1;
			if (index < 1 || index > (vertical ? cols : rows)) return Val::of(err("#REF!"));
			QList<Value> keys;
			for (int i = 0; i < (vertical ? rows : cols); ++i) {
				keys << (vertical ? table.at(i, 0) : table.at(0, i));
			}
			const int i = lookupIndex(keys, target, approx ? 1 : 0);
			if (i < 0) return Val::of(err("#N/A"));
			return Val::of(vertical ? table.at(i, index - 1) : table.at(index - 1, i));
		});
	};
	vh("VLOOKUP", true);
	vh("HLOOKUP", false);
	f.insert(QStringLiteral("XLOOKUP"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		const Value target = e.scalar(a[0]);
		const QList<Value> keys = Engine::flatten(e.eval(a[1]));
		const Val results = e.eval(a[2]);
		Value er;
		const int mode = a.size() > 4 ? int(e.number(a[4], &er)) : 0;
		int i = -1;
		if (mode == 0 || mode == 2) {
			i = lookupIndex(keys, target, 0);
		} else {
			// -1: exact or next smaller, 1: exact or next larger (no sorting needed).
			for (int k = 0; k < keys.size(); ++k) {
				const int c = compare(keys[k], target);
				if (c == 0) { i = k; break; }
				if (mode < 0 && c < 0 && (i < 0 || compare(keys[k], keys[i]) > 0)) i = k;
				if (mode > 0 && c > 0 && (i < 0 || compare(keys[k], keys[i]) < 0)) i = k;
			}
		}
		if (i < 0) return a.size() > 3 && !(a[3].kind == Node::Str && a[3].num < 0) ? e.eval(a[3]) : Val::of(err("#N/A"));
		const bool column = !results.array || results.cols == 1 || results.rows == int(keys.size());
		return Val::of(column ? results.at(i, 0) : results.at(0, i));
	});
	f.insert(QStringLiteral("LOOKUP"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		const Value target = e.scalar(a[0]);
		const QList<Value> keys = Engine::flatten(e.eval(a[1]));
		const QList<Value> results = a.size() > 2 ? Engine::flatten(e.eval(a[2])) : keys;
		const int i = lookupIndex(keys, target, 1);
		return Val::of(i < 0 || i >= results.size() ? err("#N/A") : results[i]);
	});
	f.insert(QStringLiteral("INDIRECT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		QString ref = toText(e.scalar(a[0]));
		int sheet = e.sheet();
		const int bang = ref.lastIndexOf(QLatin1Char('!'));
		if (bang > 0) {
			QString name = ref.left(bang);
			if (name.startsWith(QLatin1Char('\'')) && name.endsWith(QLatin1Char('\''))) name = name.mid(1, name.size() - 2);
			sheet = e.workbook().sheetIndex(name);
			ref = ref.mid(bang + 1);
		}
		QRect r;
		if (sheet < 0 || !parseRange(ref.remove(QLatin1Char('$')), &r)) return Val::of(err("#REF!"));
		return e.rangeVal(sheet, r);
	});

	// Text
	f.insert(QStringLiteral("LEN"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		return Engine::map1(e.eval(a[0]), [](const Value &v) { return v.isError() ? v : Value::num(toText(v).size()); });
	});
	const auto textFn = [&f](const char *name, QString (*fn)(const QString &)) {
		f.insert(QString::fromLatin1(name), [fn](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(1)
			return Engine::map1(e.eval(a[0]), [fn](const Value &v) { return v.isError() ? v : Value::str(fn(toText(v))); });
		});
	};
	textFn("UPPER", [](const QString &s) { return s.toUpper(); });
	textFn("LOWER", [](const QString &s) { return s.toLower(); });
	textFn("TRIM", [](const QString &s) { return s.simplified(); });
	textFn("CLEAN", [](const QString &s) { QString o; for (QChar c : s) if (c.unicode() >= 32) o += c; return o; });
	textFn("PROPER", [](const QString &s) {
		QString o = s.toLower();
		bool start = true;
		for (QChar &c : o) {
			if (c.isLetter()) { if (start) c = c.toUpper(); start = false; } else start = true;
		}
		return o;
	});
	f.insert(QStringLiteral("LEFT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const QString s = toText(e.scalar(a[0]));
		const int n = a.size() > 1 ? int(e.number(a[1], &er)) : 1;
		if (er.isError()) return Val::of(er);
		return Val::of(n < 0 ? err("#VALUE!") : Value::str(s.left(n)));
	});
	f.insert(QStringLiteral("RIGHT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const QString s = toText(e.scalar(a[0]));
		const int n = a.size() > 1 ? int(e.number(a[1], &er)) : 1;
		if (er.isError()) return Val::of(er);
		return Val::of(n < 0 ? err("#VALUE!") : Value::str(s.right(n)));
	});
	f.insert(QStringLiteral("MID"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const QString s = toText(e.scalar(a[0]));
		const int start = int(e.number(a[1], &er)), n = int(e.number(a[2], &er));
		if (er.isError()) return Val::of(er);
		if (start < 1 || n < 0) return Val::of(err("#VALUE!"));
		return Val::of(Value::str(s.mid(start - 1, n)));
	});
	const auto joinFn = [](Engine &e, const std::vector<Node> &a) {
		QString out;
		for (const Node &n : a) {
			for (const Value &v : Engine::flatten(e.eval(n))) {
				if (v.isError()) return Val::of(v);
				out += toText(v);
			}
		}
		return Val::of(Value::str(out));
	};
	f.insert(QStringLiteral("CONCAT"), joinFn);
	f.insert(QStringLiteral("CONCATENATE"), joinFn);
	f.insert(QStringLiteral("TEXTJOIN"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		const QString sep = toText(e.scalar(a[0]));
		bool skip = true;
		Value er;
		if (!toBool(e.scalar(a[1]), &skip, &er)) return Val::of(er);
		QStringList parts;
		for (size_t i = 2; i < a.size(); ++i) {
			for (const Value &v : Engine::flatten(e.eval(a[i]))) {
				if (v.isError()) return Val::of(v);
				const QString t = toText(v);
				if (!skip || !t.isEmpty()) parts << t;
			}
		}
		return Val::of(Value::str(parts.join(sep)));
	});
	f.insert(QStringLiteral("SUBSTITUTE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		QString s = toText(e.scalar(a[0]));
		const QString from = toText(e.scalar(a[1])), to = toText(e.scalar(a[2]));
		if (from.isEmpty()) return Val::of(Value::str(s));
		if (a.size() > 3) {
			Value er;
			const int which = int(e.number(a[3], &er));
			if (er.isError()) return Val::of(er);
			int at = -1;
			for (int k = 0; k < which; ++k) {
				at = int(s.indexOf(from, at + 1));
				if (at < 0) return Val::of(Value::str(s));
			}
			return Val::of(Value::str(s.replace(at, from.size(), to)));
		}
		return Val::of(Value::str(s.replace(from, to)));
	});
	f.insert(QStringLiteral("REPLACE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(4)
		Value er;
		QString s = toText(e.scalar(a[0]));
		const int start = int(e.number(a[1], &er)), n = int(e.number(a[2], &er));
		if (er.isError()) return Val::of(er);
		if (start < 1 || n < 0) return Val::of(err("#VALUE!"));
		return Val::of(Value::str(s.replace(start - 1, n, toText(e.scalar(a[3])))));
	});
	const auto findFn = [&f](const char *name, bool caseSensitive) {
		f.insert(QString::fromLatin1(name), [caseSensitive](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(2)
			Value er;
			const QString needle = toText(e.scalar(a[0])), hay = toText(e.scalar(a[1]));
			const int start = a.size() > 2 ? int(e.number(a[2], &er)) : 1;
			if (er.isError()) return Val::of(er);
			int at;
			if (!caseSensitive && (needle.contains(QLatin1Char('*')) || needle.contains(QLatin1Char('?')))) {
				const Criteria c = criteria(Value::str(needle + QStringLiteral("*")));
				at = -1;
				for (int i = start - 1; i < hay.size(); ++i) {
					if (c.matches(Value::str(hay.mid(i)))) { at = i; break; }
				}
			} else {
				at = int(hay.indexOf(needle, start - 1, caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive));
			}
			return Val::of(at < 0 ? err("#VALUE!") : Value::num(at + 1));
		});
	};
	findFn("FIND", true);
	findFn("SEARCH", false);
	f.insert(QStringLiteral("REPT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const int n = int(e.number(a[1], &er));
		if (er.isError()) return Val::of(er);
		if (n < 0 || n > 32767) return Val::of(err("#VALUE!"));
		return Val::of(Value::str(toText(e.scalar(a[0])).repeated(n)));
	});
	f.insert(QStringLiteral("EXACT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		return Val::of(Value::boolean(toText(e.scalar(a[0])) == toText(e.scalar(a[1]))));
	});
	f.insert(QStringLiteral("VALUE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Value v = e.scalar(a[0]);
		if (v.type == Value::Number) return Val::of(v);
		const Value p = parseInput(toText(v));
		return Val::of(p.type == Value::Number ? p : err("#VALUE!"));
	});
	f.insert(QStringLiteral("TEXT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value v = e.scalar(a[0]);
		if (v.type == Value::Text) {
			const Value p = parseInput(v.text);
			if (p.type == Value::Number) v = p;
		}
		return Val::of(v.isError() ? v : Value::str(format(v, toText(e.scalar(a[1])))));
	});
	f.insert(QStringLiteral("FIXED"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const double v = e.number(a[0], &er);
		const int d = a.size() > 1 ? int(e.number(a[1], &er)) : 2;
		if (er.isError()) return Val::of(er);
		const bool noCommas = a.size() > 2 && e.number(a[2], &er) != 0;
		QString pattern = noCommas ? QStringLiteral("0") : QStringLiteral("#,##0");
		if (d > 0) pattern += QLatin1Char('.') + QString(d, QLatin1Char('0'));
		return Val::of(Value::str(format(Value::num(roundTo(v, d, 0)), pattern)));
	});
	f.insert(QStringLiteral("CHAR"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const int c = int(e.number(a[0], &er));
		if (er.isError()) return Val::of(er);
		return Val::of(c < 1 || c > 0x10FFFF ? err("#VALUE!") : Value::str(QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1)));
	});
	f.insert(QStringLiteral("UNICHAR"), f.value(QStringLiteral("CHAR")));
	f.insert(QStringLiteral("CODE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const QString s = toText(e.scalar(a[0]));
		return Val::of(s.isEmpty() ? err("#VALUE!") : Value::num(s.toUcs4().value(0)));
	});
	f.insert(QStringLiteral("UNICODE"), f.value(QStringLiteral("CODE")));
	f.insert(QStringLiteral("T"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Value v = e.scalar(a[0]);
		return Val::of(v.type == Value::Text ? v : Value::str(QString()));
	});
	f.insert(QStringLiteral("N"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Value v = e.scalar(a[0]);
		return Val::of(v.type == Value::Number || v.type == Value::Bool ? Value::num(v.number) : v.isError() ? v : Value::num(0));
	});

	// Information
	const auto is = [&f](const char *name, bool (*test)(const Value &)) {
		f.insert(QString::fromLatin1(name), [test](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(1)
			return Val::of(Value::boolean(test(e.scalar(a[0]))));
		});
	};
	is("ISBLANK", [](const Value &v) { return v.type == Value::Empty; });
	is("ISNUMBER", [](const Value &v) { return v.type == Value::Number; });
	is("ISTEXT", [](const Value &v) { return v.type == Value::Text; });
	is("ISNONTEXT", [](const Value &v) { return v.type != Value::Text; });
	is("ISLOGICAL", [](const Value &v) { return v.type == Value::Bool; });
	is("ISERROR", [](const Value &v) { return v.type == Value::Error; });
	is("ISERR", [](const Value &v) { return v.type == Value::Error && v.text != QLatin1String("#N/A"); });
	is("ISNA", [](const Value &v) { return v.type == Value::Error && v.text == QLatin1String("#N/A"); });
	is("ISEVEN", [](const Value &v) { return v.type == Value::Number && qint64(std::trunc(v.number)) % 2 == 0; });
	is("ISODD", [](const Value &v) { return v.type == Value::Number && qint64(std::trunc(v.number)) % 2 != 0; });

	// Dates and times
	f.insert(QStringLiteral("TODAY"), [](Engine &, const std::vector<Node> &) { return Val::of(Value::num(fromDate(QDate::currentDate()))); });
	f.insert(QStringLiteral("NOW"), [](Engine &, const std::vector<Node> &) {
		const QDateTime now = QDateTime::currentDateTime();
		return Val::of(Value::num(fromDate(now.date()) + now.time().msecsSinceStartOfDay() / 86400000.0));
	});
	f.insert(QStringLiteral("DATE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		int y = int(e.number(a[0], &er));
		const int m = int(e.number(a[1], &er)), d = int(e.number(a[2], &er));
		if (er.isError()) return Val::of(er);
		if (y < 1900) y += 1900;
		const double s = dateSerial(y, m, d);
		return Val::of(std::isnan(s) || s < 0 ? err("#NUM!") : Value::num(s));
	});
	f.insert(QStringLiteral("TIME"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const double h = e.number(a[0], &er), m = e.number(a[1], &er), s = e.number(a[2], &er);
		if (er.isError()) return Val::of(er);
		const double t = (h * 3600 + m * 60 + s) / 86400.0;
		return Val::of(Value::num(t - std::floor(t)));
	});
	const auto datePart = [&f](const char *name, int part) {
		f.insert(QString::fromLatin1(name), [part](Engine &e, const std::vector<Node> &a) {
			ARGS_AT_LEAST(1)
			Value er;
			Value v = e.scalar(a[0]);
			if (v.type == Value::Text) v = parseInput(v.text);
			double s = 0;
			if (!toNumber(v, &s, &er)) return Val::of(er);
			if (s < 0) return Val::of(err("#NUM!"));
			int y, m, d;
			serialDate(s, &y, &m, &d);
			const double secs = std::round((s - std::floor(s)) * 86400);
			switch (part) {
			case 0: return Val::of(Value::num(y));
			case 1: return Val::of(Value::num(m));
			case 2: return Val::of(Value::num(d));
			case 3: return Val::of(Value::num(std::floor(secs / 3600)));
			case 4: return Val::of(Value::num(std::floor(std::fmod(secs, 3600) / 60)));
			default: return Val::of(Value::num(std::fmod(secs, 60)));
			}
		});
	};
	datePart("YEAR", 0);
	datePart("MONTH", 1);
	datePart("DAY", 2);
	datePart("HOUR", 3);
	datePart("MINUTE", 4);
	datePart("SECOND", 5);
	f.insert(QStringLiteral("WEEKDAY"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const double s = e.number(a[0], &er);
		const int type = a.size() > 1 ? int(e.number(a[1], &er)) : 1;
		if (er.isError()) return Val::of(er);
		const int iso = toDate(s).dayOfWeek(); // 1 Monday … 7 Sunday
		const int r = type == 2 ? iso : type == 3 ? iso - 1 : iso % 7 + 1;
		return Val::of(Value::num(r));
	});
	f.insert(QStringLiteral("WEEKNUM"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const QDate d = toDate(e.number(a[0], &er));
		if (er.isError()) return Val::of(er);
		const QDate jan1(d.year(), 1, 1);
		return Val::of(Value::num((jan1.daysTo(d) + (jan1.dayOfWeek() % 7)) / 7 + 1));
	});
	f.insert(QStringLiteral("ISOWEEKNUM"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		Value er;
		const QDate d = toDate(e.number(a[0], &er));
		return er.isError() ? Val::of(er) : Val::of(Value::num(d.weekNumber()));
	});
	f.insert(QStringLiteral("EDATE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const QDate d = toDate(e.number(a[0], &er)).addMonths(int(e.number(a[1], &er)));
		return er.isError() ? Val::of(er) : Val::of(Value::num(fromDate(d)));
	});
	f.insert(QStringLiteral("EOMONTH"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		QDate d = toDate(e.number(a[0], &er)).addMonths(int(e.number(a[1], &er)));
		d = QDate(d.year(), d.month(), d.daysInMonth());
		return er.isError() ? Val::of(er) : Val::of(Value::num(fromDate(d)));
	});
	f.insert(QStringLiteral("DAYS"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double end = e.number(a[0], &er), start = e.number(a[1], &er);
		return er.isError() ? Val::of(er) : Val::of(Value::num(std::floor(end) - std::floor(start)));
	});
	f.insert(QStringLiteral("DATEDIF"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const QDate s = toDate(e.number(a[0], &er)), t = toDate(e.number(a[1], &er));
		if (er.isError()) return Val::of(er);
		if (t < s) return Val::of(err("#NUM!"));
		const QString unit = toText(e.scalar(a[2])).toUpper();
		int months = (t.year() - s.year()) * 12 + t.month() - s.month();
		if (t.day() < s.day()) --months;
		if (unit == QLatin1String("Y")) return Val::of(Value::num(months / 12));
		if (unit == QLatin1String("M")) return Val::of(Value::num(months));
		if (unit == QLatin1String("D")) return Val::of(Value::num(s.daysTo(t)));
		if (unit == QLatin1String("YM")) return Val::of(Value::num(months % 12));
		if (unit == QLatin1String("MD")) return Val::of(Value::num(s.addMonths(months).daysTo(t)));
		if (unit == QLatin1String("YD")) return Val::of(Value::num(s.addYears(months / 12).daysTo(t)));
		return Val::of(err("#NUM!"));
	});
	f.insert(QStringLiteral("NETWORKDAYS"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		QDate s = toDate(e.number(a[0], &er)), t = toDate(e.number(a[1], &er));
		if (er.isError()) return Val::of(er);
		QSet<qint64> holidays;
		if (a.size() > 2) {
			for (const Value &v : Engine::flatten(e.eval(a[2]))) {
				if (v.type == Value::Number) holidays.insert(qint64(v.number));
			}
		}
		const int sign = s <= t ? 1 : -1;
		if (sign < 0) std::swap(s, t);
		int n = 0;
		for (QDate d = s; d <= t && n < 1000000; d = d.addDays(1)) {
			if (d.dayOfWeek() < 6 && !holidays.contains(qint64(fromDate(d)))) ++n;
		}
		return Val::of(Value::num(n * sign));
	});
	f.insert(QStringLiteral("DATEVALUE"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		const Value p = parseInput(toText(e.scalar(a[0])));
		return Val::of(p.type == Value::Number ? Value::num(std::floor(p.number)) : err("#VALUE!"));
	});

	// Finance
	f.insert(QStringLiteral("PMT"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const double r = e.number(a[0], &er), n = e.number(a[1], &er), pv = e.number(a[2], &er);
		const double fv = a.size() > 3 ? e.number(a[3], &er) : 0, type = a.size() > 4 ? e.number(a[4], &er) : 0;
		if (er.isError()) return Val::of(er);
		if (n == 0) return Val::of(err("#NUM!"));
		if (r == 0) return Val::of(Value::num(-(pv + fv) / n));
		const double p = std::pow(1 + r, n);
		return Val::of(numOrError(-(r * (pv * p + fv)) / ((1 + r * type) * (p - 1))));
	});
	f.insert(QStringLiteral("FV"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const double r = e.number(a[0], &er), n = e.number(a[1], &er), pmt = e.number(a[2], &er);
		const double pv = a.size() > 3 ? e.number(a[3], &er) : 0, type = a.size() > 4 ? e.number(a[4], &er) : 0;
		if (er.isError()) return Val::of(er);
		if (r == 0) return Val::of(Value::num(-(pv + pmt * n)));
		const double p = std::pow(1 + r, n);
		return Val::of(numOrError(-(pv * p + pmt * (1 + r * type) * (p - 1) / r)));
	});
	f.insert(QStringLiteral("PV"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(3)
		Value er;
		const double r = e.number(a[0], &er), n = e.number(a[1], &er), pmt = e.number(a[2], &er);
		const double fv = a.size() > 3 ? e.number(a[3], &er) : 0, type = a.size() > 4 ? e.number(a[4], &er) : 0;
		if (er.isError()) return Val::of(er);
		if (r == 0) return Val::of(Value::num(-(fv + pmt * n)));
		const double p = std::pow(1 + r, n);
		return Val::of(numOrError(-(fv + pmt * (1 + r * type) * (p - 1) / r) / p));
	});
	f.insert(QStringLiteral("NPV"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(2)
		Value er;
		const double r = e.number(a[0], &er);
		QList<double> v;
		if (er.isError() || !e.numbers(std::vector<Node>(a.begin() + 1, a.end()), &v, &er)) return Val::of(er);
		double s = 0;
		for (int i = 0; i < v.size(); ++i) s += v[i] / std::pow(1 + r, i + 1);
		return Val::of(numOrError(s));
	});
	f.insert(QStringLiteral("IRR"), [](Engine &e, const std::vector<Node> &a) {
		ARGS_AT_LEAST(1)
		QList<double> v;
		Value er;
		if (!e.numbers({ a[0] }, &v, &er)) return Val::of(er);
		double r = a.size() > 1 ? e.number(a[1], &er) : 0.1;
		for (int it = 0; it < 100; ++it) {
			double f0 = 0, f1 = 0;
			for (int i = 0; i < v.size(); ++i) {
				f0 += v[i] / std::pow(1 + r, i);
				f1 -= i * v[i] / std::pow(1 + r, i + 1);
			}
			if (f1 == 0) break;
			const double next = r - f0 / f1;
			if (std::fabs(next - r) < 1e-10) return Val::of(Value::num(next));
			r = next;
		}
		return Val::of(err("#NUM!"));
	});
	return f;
}

QHash<QString, Builtin> &builtins()
{
	static QHash<QString, Builtin> table = makeBuiltins();
	return table;
}

// ROW() and COLUMN() without arguments need the formula's own cell: rewritten before evaluation.
QString withOwnCell(const QString &formula, int row, int col)
{
	static const QRegularExpression rowRe(QStringLiteral("\\bROW\\(\\s*\\)"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression colRe(QStringLiteral("\\bCOLUMN\\(\\s*\\)"), QRegularExpression::CaseInsensitiveOption);
	QString f = formula;
	if (f.contains(QLatin1String("ROW("), Qt::CaseInsensitive)) {
		f.replace(rowRe, QString::number(row + 1));
	}
	if (f.contains(QLatin1String("COLUMN("), Qt::CaseInsensitive)) {
		f.replace(colRe, QString::number(col + 1));
	}
	return f;
}

} // namespace

QStringList functionNames()
{
	QStringList out = builtins().keys();
	out += extensionFunctions().keys();
	out.sort();
	return out;
}

void registerFunction(const QString &name, Function fn)
{
	extensionFunctions().insert(name.toUpper(), std::move(fn));
}

void unregisterFunction(const QString &name)
{
	extensionFunctions().remove(name.toUpper());
}

void recalculate(Workbook &wb)
{
	// Formulas with ROW()/COLUMN() get their cell written in; the input is kept as typed.
	QList<std::tuple<int, quint64, QString>> restore;
	for (int s = 0; s < wb.sheets.size(); ++s) {
		for (auto it = wb.sheets[s].cells.begin(); it != wb.sheets[s].cells.end(); ++it) {
			if (it->isFormula() && (it->input.contains(QLatin1String("ROW("), Qt::CaseInsensitive) || it->input.contains(QLatin1String("COLUMN("), Qt::CaseInsensitive))) {
				restore << std::make_tuple(s, it.key(), it->input);
				it->input = withOwnCell(it->input, int(it.key() >> 32), int(it.key() & 0xffffffff));
			}
		}
	}
	Engine engine(&wb, &wb, 0);
	for (int pass = 0; pass < 200; ++pass) {
		engine.resetPass();
		for (int s = 0; s < wb.sheets.size(); ++s) {
			const QList<quint64> keys = wb.sheets[s].cells.keys();
			for (quint64 k : keys) {
				const Cell &c = wb.sheets[s].cells[k];
				if (c.isFormula()) {
					engine.compute(s, int(k >> 32), int(k & 0xffffffff));
				}
			}
		}
		if (!engine.deferred()) {
			break;
		}
	}
	for (const auto &[s, k, input] : restore) {
		wb.sheets[s].cells[k].input = input;
	}
}

Value evaluate(const Workbook &wb, int sheet, const QString &formula)
{
	Engine engine(nullptr, &wb, sheet);
	return engine.evaluateFormula(formula.startsWith(QLatin1Char('=')) ? formula.mid(1) : formula);
}

// ---- Rewriting references ---------------------------------------------------------------------

namespace {

// Calls `edit` for every cell reference of a formula (with whether it starts or ends a range) and
// rebuilds the text; `edit` returns false to turn the reference into #REF!.
enum class RangePart { Single, Start, End };
QString rewrite(const QString &formula, const std::function<bool(Token &, RangePart)> &edit)
{
	const bool eq = formula.startsWith(QLatin1Char('='));
	const QString body = eq ? formula.mid(1) : formula;
	QString error;
	QList<Token> tokens = tokenize(body, &error);
	if (!error.isEmpty()) {
		return formula;
	}
	QString out;
	int last = 0;
	for (int i = 0; i < tokens.size(); ++i) {
		Token &t = tokens[i];
		if (t.kind != Token::Ref) {
			continue;
		}
		const bool endOfRange = i >= 2 && tokens[i - 1].kind == Token::Op && tokens[i - 1].text == QLatin1String(":") && tokens[i - 2].kind == Token::Ref;
		const bool startOfRange = i + 2 < tokens.size() && tokens[i + 1].kind == Token::Op && tokens[i + 1].text == QLatin1String(":") && tokens[i + 2].kind == Token::Ref;
		out += body.mid(last, t.start - last);
		Token copy = t;
		if (!edit(copy, endOfRange ? RangePart::End : startOfRange ? RangePart::Start : RangePart::Single)) {
			out += QStringLiteral("#REF!");
		} else {
			QString prefix = t.text.left(t.text.size() - t.refText.size());
			out += prefix + (copy.absCol ? QStringLiteral("$") : QString()) + columnName(copy.col) + (copy.absRow ? QStringLiteral("$") : QString())
				+ QString::number(copy.row + 1);
		}
		last = t.end;
	}
	out += body.mid(last);
	return eq ? QLatin1Char('=') + out : out;
}

} // namespace

QString shiftFormula(const QString &formula, int rows, int cols)
{
	return rewrite(formula, [rows, cols](Token &t, RangePart) {
		if (!t.absRow) {
			t.row += rows;
		}
		if (!t.absCol) {
			t.col += cols;
		}
		return t.row >= 0 && t.col >= 0 && t.row < kMaxRows && t.col < kMaxCols;
	});
}

void adjustReferences(Workbook &wb, const QString &sheetName, bool rows, int at, int count)
{
	for (Sheet &s : wb.sheets) {
		for (Cell &c : s.cells) {
			if (!c.isFormula()) {
				continue;
			}
			const bool sameSheet = s.name.compare(sheetName, Qt::CaseInsensitive) == 0;
			c.input = rewrite(c.input, [&](Token &t, RangePart part) {
				const bool targets = t.hasSheet ? t.sheet.compare(sheetName, Qt::CaseInsensitive) == 0 : sameSheet;
				if (!targets) {
					return true;
				}
				int &v = rows ? t.row : t.col;
				if (v < at) {
					return true;
				}
				if (count > 0) {
					v += count;
					return true;
				}
				const int removed = -count;
				if (v >= at + removed) {
					v -= removed;
					return true;
				}
				// Inside the deleted part: a range end moves to the last row kept before it, a start to
				// the first row after it; a single reference is gone.
				if (part == RangePart::End) {
					v = at - 1;
					return v >= 0;
				}
				v = at;
				return part == RangePart::Start;
			});
		}
	}
}

} // namespace Sheets
