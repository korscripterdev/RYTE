// The formula engine › text (LEFT, MID, TEXT, SUBSTITUTE, TEXTJOIN…).
#include "office/sheet/FormulaEngine.h"

namespace Sheets::Calc {

void addTextFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
