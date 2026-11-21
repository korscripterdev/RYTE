#include "office/sheet/FormulaEngine.h"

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

// The formula engine's public side: cell names, dates, recalculation with dependency order, and
// reference rewriting. The tokenizer, parser, evaluator and functions are in Formula*.cpp
// (see FormulaEngine.h).
namespace Sheets {

using namespace Calc;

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
