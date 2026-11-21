// The formula engine › the function table, and the helpers functions of several subjects share.
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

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

Val aggregate(Engine &e, const std::vector<Node> &args, const std::function<Value(const QList<double> &)> &f, bool countAll)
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

namespace {

QHash<QString, Builtin> makeBuiltins()
{
	QHash<QString, Builtin> f;
	addMathFunctions(f);
	addStatisticsFunctions(f);
	addLogicFunctions(f);
	addLookupFunctions(f);
	addTextFunctions(f);
	addDateFunctions(f);
	addFinanceFunctions(f);
	return f;
}

} // namespace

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

} // namespace Sheets::Calc
