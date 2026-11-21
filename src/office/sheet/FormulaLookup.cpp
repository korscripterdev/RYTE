// The formula engine › lookup and reference (VLOOKUP, XLOOKUP, INDEX, MATCH…).
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

void addLookupFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
