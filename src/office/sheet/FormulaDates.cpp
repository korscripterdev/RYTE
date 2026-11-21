// The formula engine › dates and times (DATE, TODAY, EDATE, NETWORKDAYS…).
#include "office/sheet/FormulaEngine.h"

#include <QDateTime>

namespace Sheets::Calc {

void addDateFunctions(QHash<QString, Builtin> &f)
{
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
}

} // namespace Sheets::Calc
