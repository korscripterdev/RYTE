#pragma once

// The formula engine's insides, shared by its files (not for use outside office/sheet):
//   Formula.cpp            the public functions (recalculate, evaluate, references)
//   FormulaLexer.cpp       tokens
//   FormulaValues.cpp      values, conversions, comparison, COUNTIF-style criteria
//   FormulaFunctions.cpp   the function table and helpers the functions share
//   FormulaMath.cpp, FormulaStatistics.cpp, FormulaLogic.cpp, FormulaLookup.cpp, FormulaText.cpp,
//   FormulaDates.cpp, FormulaFinance.cpp   the functions, by subject
// The parser (a recursive descent with Excel's precedence) and the evaluator are classes here.
#include "office/sheet/Workbook.h"

#include <QDate>
#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace Sheets::Calc {

QDate toDate(double serial);
double fromDate(const QDate &d);

// ---- Tokens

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

bool isNameChar(QChar c);
QList<Token> tokenize(const QString &f, QString *error);

// ---- Syntax tree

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

// ---- Values and arrays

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

Value err(const char *code);
bool toNumber(const Value &v, double *out, Value *error);
QString toText(const Value &v);
bool toBool(const Value &v, bool *out, Value *error);
// Excel's order across types: numbers < text < booleans; text ignores case.
int compare(const Value &a, const Value &b);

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

Criteria criteria(const Value &v);
QHash<QString, Function> &extensionFunctions();

// ---- Evaluation

class Engine;
using Builtin = std::function<Val(Engine &, const std::vector<Node> &)>;
QHash<QString, Builtin> &builtins();

Val numberFn(Engine &e, const std::vector<Node> &a, double (*f)(double));
Val aggregate(Engine &e, const std::vector<Node> &args, const std::function<Value(const QList<double> &)> &f, bool countAll = false);
double roundTo(double v, int digits, int mode);
double variance(const QList<double> &v, bool sample);
Value numOrError(double v);
// SUMIF / COUNTIF / AVERAGEIF and their -IFS forms. `pairs` start after the sum range (if any).
Val conditional(Engine &e, const std::vector<Node> &a, const QString &kind);
// MATCH-style lookup in a list: exact (0), largest ≤ (1, sorted ascending) or smallest ≥ (-1).
int lookupIndex(const QList<Value> &list, const Value &target, int mode);
// ROW() and COLUMN() without arguments need the formula's own cell: rewritten before evaluation.
QString withOwnCell(const QString &formula, int row, int col);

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

// ---- Functions, by subject (each adds its functions to the table)

#define ARGS_AT_LEAST(n)                                \
	if (int(a.size()) < (n)) {                       \
		return Val::of(err("#VALUE!"));                 \
	}

void addMathFunctions(QHash<QString, Builtin> &f);
void addStatisticsFunctions(QHash<QString, Builtin> &f);
void addLogicFunctions(QHash<QString, Builtin> &f); // and the information functions (ISNUMBER…)
void addLookupFunctions(QHash<QString, Builtin> &f);
void addTextFunctions(QHash<QString, Builtin> &f);
void addDateFunctions(QHash<QString, Builtin> &f);
void addFinanceFunctions(QHash<QString, Builtin> &f);

} // namespace Sheets::Calc
