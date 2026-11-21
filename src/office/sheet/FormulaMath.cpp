// The formula engine › maths functions (SUM, ROUND, MOD, POWER, trigonometry…).
#include "office/sheet/FormulaEngine.h"

#include <QRandomGenerator>
#include <QtMath>

namespace Sheets::Calc {

void addMathFunctions(QHash<QString, Builtin> &f)
{
	const auto math = [&f](const char *name, double (*fn)(double)) { f.insert(QString::fromLatin1(name), [fn](Engine &e, const std::vector<Node> &a) { return numberFn(e, a, fn); }); };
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
}

} // namespace Sheets::Calc
