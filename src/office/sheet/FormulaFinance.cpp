// The formula engine › finance (PMT, FV, PV, NPV, IRR…).
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

void addFinanceFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
