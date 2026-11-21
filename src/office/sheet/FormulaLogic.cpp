// The formula engine › logic (IF, AND, IFS, SWITCH…) and information (ISNUMBER, ISBLANK…).
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

void addLogicFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
