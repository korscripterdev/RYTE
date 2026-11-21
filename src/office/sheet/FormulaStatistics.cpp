// The formula engine › statistics (AVERAGE, MEDIAN, STDEV, PERCENTILE, RANK…).
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

void addStatisticsFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
