#include "cron/Cron.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

#include <functional>

namespace Cron {

namespace {

int nameValue(const QString &s, bool weekday)
{
	static const QStringList months { QStringLiteral("jan"), QStringLiteral("feb"), QStringLiteral("mar"), QStringLiteral("apr"), QStringLiteral("may"), QStringLiteral("jun"),
		QStringLiteral("jul"), QStringLiteral("aug"), QStringLiteral("sep"), QStringLiteral("oct"), QStringLiteral("nov"), QStringLiteral("dec") };
	static const QStringList days { QStringLiteral("sun"), QStringLiteral("mon"), QStringLiteral("tue"), QStringLiteral("wed"), QStringLiteral("thu"), QStringLiteral("fri"), QStringLiteral("sat") };
	bool ok = false;
	const int n = s.toInt(&ok);
	if (ok) {
		return n;
	}
	const int i = (weekday ? days : months).indexOf(s.left(3).toLower());
	return i < 0 ? -1 : (weekday ? i : i + 1);
}

// One field into bits [lo, hi]; false with a reason when it cannot be read.
bool field(const QString &text, int lo, int hi, bool weekday, QBitArray *bits, bool *star, QString *error)
{
	*star = text == QLatin1String("*") || text == QLatin1String("?");
	for (const QString &part : text.split(QLatin1Char(','))) {
		QString range = part.section(QLatin1Char('/'), 0, 0);
		int step = 1;
		if (part.contains(QLatin1Char('/'))) {
			bool ok = false;
			step = part.section(QLatin1Char('/'), 1).toInt(&ok);
			if (!ok || step < 1) {
				*error = QCoreApplication::translate("Cron", "Bad step in \"%1\"").arg(part);
				return false;
			}
		}
		int a = lo, b = hi;
		if (range != QLatin1String("*") && range != QLatin1String("?")) {
			a = nameValue(range.section(QLatin1Char('-'), 0, 0), weekday);
			b = range.contains(QLatin1Char('-')) ? nameValue(range.section(QLatin1Char('-'), 1), weekday) : (part.contains(QLatin1Char('/')) ? hi : a);
		}
		if (a < lo || b > hi || a > b) {
			*error = QCoreApplication::translate("Cron", "\"%1\" is out of range (%2–%3)").arg(part).arg(lo).arg(hi);
			return false;
		}
		for (int v = a; v <= b; v += step) {
			bits->setBit(v);
		}
	}
	return true;
}

QList<int> values(const QBitArray &bits, int lo, int hi)
{
	QList<int> out;
	for (int i = lo; i <= hi; ++i) {
		if (bits.testBit(i)) {
			out << i;
		}
	}
	return out;
}

bool all(const QBitArray &bits, int lo, int hi)
{
	return values(bits, lo, hi).size() == hi - lo + 1;
}

// The step when the values are lo, lo+n, lo+2n … up to the end; 0 otherwise.
int stepOf(const QList<int> &v, int lo, int hi)
{
	if (v.size() < 2 || v.first() != lo) {
		return 0;
	}
	const int n = v.at(1) - v.at(0);
	for (int i = 1; i < v.size(); ++i) {
		if (v.at(i) - v.at(i - 1) != n) {
			return 0;
		}
	}
	return v.last() + n > hi ? n : 0;
}

QString join(const QList<int> &v, const std::function<QString(int)> &name)
{
	QStringList parts;
	for (int x : v) {
		parts << name(x);
	}
	return QLocale().createSeparatedList(parts);
}

QString two(int n)
{
	return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0'));
}

} // namespace

Schedule parse(const QString &expression)
{
	Schedule s;
	QString e = expression.simplified().toLower();
	static const QList<QPair<QString, QString>> macros {
		{ QStringLiteral("@yearly"), QStringLiteral("0 0 1 1 *") }, { QStringLiteral("@annually"), QStringLiteral("0 0 1 1 *") },
		{ QStringLiteral("@monthly"), QStringLiteral("0 0 1 * *") }, { QStringLiteral("@weekly"), QStringLiteral("0 0 * * 0") },
		{ QStringLiteral("@daily"), QStringLiteral("0 0 * * *") }, { QStringLiteral("@midnight"), QStringLiteral("0 0 * * *") },
		{ QStringLiteral("@hourly"), QStringLiteral("0 * * * *") },
	};
	if (e == QLatin1String("@reboot")) {
		s.reboot = true;
		return s;
	}
	for (const auto &m : macros) {
		if (e == m.first) {
			e = m.second;
		}
	}
	const QStringList f = e.split(QLatin1Char(' '));
	if (f.size() != 5) {
		s.error = QCoreApplication::translate("Cron", "A schedule has five fields: minute hour day month weekday");
		return s;
	}
	bool star = false;
	QBitArray weekdays(8);
	if (!field(f.at(0), 0, 59, false, &s.minutes, &star, &s.error) || !field(f.at(1), 0, 23, false, &s.hours, &star, &s.error)
		|| !field(f.at(2), 1, 31, false, &s.days, &s.anyDay, &s.error) || !field(f.at(3), 1, 12, false, &s.months, &star, &s.error)
		|| !field(f.at(4), 0, 7, true, &weekdays, &s.anyWeekday, &s.error)) {
		return s;
	}
	for (int i = 0; i < 7; ++i) {
		s.weekdays.setBit(i, weekdays.testBit(i));
	}
	if (weekdays.testBit(7)) { // 7 is Sunday too
		s.weekdays.setBit(0);
	}
	return s;
}

QList<QDateTime> next(const Schedule &s, const QDateTime &from, int count)
{
	QList<QDateTime> out;
	if (!s.valid() || s.reboot) {
		return out;
	}
	QDateTime t(from.date(), QTime(from.time().hour(), from.time().minute()));
	t = t.addSecs(60);
	const QDateTime limit = from.addYears(5);
	auto dayMatches = [&s](const QDate &d) {
		const bool dom = s.days.testBit(d.day());
		const bool dow = s.weekdays.testBit(d.dayOfWeek() % 7);
		if (s.anyDay || s.anyWeekday) {
			return dom && dow;
		}
		return dom || dow;
	};
	while (out.size() < count && t < limit) {
		const QDate d = t.date();
		if (!s.months.testBit(d.month())) {
			t = QDateTime(QDate(d.year(), d.month(), 1).addMonths(1), QTime(0, 0));
			continue;
		}
		if (!dayMatches(d)) {
			t = QDateTime(d.addDays(1), QTime(0, 0));
			continue;
		}
		if (!s.hours.testBit(t.time().hour())) {
			t = QDateTime(d, QTime(t.time().hour(), 0)).addSecs(3600);
			continue;
		}
		if (!s.minutes.testBit(t.time().minute())) {
			t = t.addSecs(60);
			continue;
		}
		out << t;
		t = t.addSecs(60);
	}
	return out;
}

QString describe(const Schedule &s)
{
	if (!s.valid()) {
		return s.error;
	}
	if (s.reboot) {
		return QCoreApplication::translate("Cron", "When the computer starts");
	}
	const QLocale locale;
	const QList<int> mins = values(s.minutes, 0, 59), hrs = values(s.hours, 0, 23);
	QString time;
	const int minuteStep = stepOf(mins, 0, 59), hourStep = stepOf(hrs, 0, 23);
	if (all(s.minutes, 0, 59) && all(s.hours, 0, 23)) {
		time = QCoreApplication::translate("Cron", "Every minute");
	} else if (minuteStep && all(s.hours, 0, 23)) {
		time = QCoreApplication::translate("Cron", "Every %n minute(s)", nullptr, minuteStep);
	} else if (mins.size() == 1 && all(s.hours, 0, 23)) {
		time = QCoreApplication::translate("Cron", "At minute %1 of every hour").arg(mins.first());
	} else if (mins.size() == 1 && hourStep) {
		time = QCoreApplication::translate("Cron", "Every %n hour(s) at minute %1", nullptr, hourStep).arg(mins.first());
	} else if (mins.size() * hrs.size() <= 6) {
		QStringList times;
		for (int h : hrs) {
			for (int m : mins) {
				times << two(h) + QLatin1Char(':') + two(m);
			}
		}
		time = QCoreApplication::translate("Cron", "At %1").arg(locale.createSeparatedList(times));
	} else {
		time = QCoreApplication::translate("Cron", "At minute %1 past hour %2").arg(join(mins, [](int v) { return QString::number(v); }), join(hrs, [](int v) { return QString::number(v); }));
	}
	QStringList parts { time };
	const QString days = join(values(s.days, 1, 31), [](int v) { return QString::number(v); });
	const QString weekdays = join(values(s.weekdays, 0, 6), [&locale](int v) { return locale.dayName(v == 0 ? 7 : v); });
	if (!s.anyDay && !s.anyWeekday) {
		parts << QCoreApplication::translate("Cron", "on day %1 of the month or on %2").arg(days, weekdays);
	} else if (!s.anyDay) {
		parts << QCoreApplication::translate("Cron", "on day %1 of the month").arg(days);
	} else if (!s.anyWeekday) {
		parts << QCoreApplication::translate("Cron", "on %1").arg(weekdays);
	}
	if (!all(s.months, 1, 12)) {
		parts << QCoreApplication::translate("Cron", "in %1").arg(join(values(s.months, 1, 12), [&locale](int v) { return locale.monthName(v); }));
	}
	return parts.join(QStringLiteral(", "));
}

QList<Line> parseCrontab(const QString &text)
{
	QList<Line> lines;
	static const QRegularExpression env(QStringLiteral("^\\s*[A-Za-z_][A-Za-z0-9_]*\\s*="));
	for (const QString &l : text.split(QLatin1Char('\n'))) {
		Line line;
		line.text = l;
		const QString t = l.trimmed();
		if (!t.isEmpty() && !t.startsWith(QLatin1Char('#')) && !env.match(t).hasMatch()) {
			const QStringList words = t.split(QRegularExpression(QStringLiteral("\\s+")));
			const int fields = t.startsWith(QLatin1Char('@')) ? 1 : 5;
			if (words.size() > fields) {
				line.entry = true;
				line.schedule = words.mid(0, fields).join(QLatin1Char(' '));
				// The command keeps its own spacing.
				int pos = 0;
				for (int i = 0; i < fields; ++i) {
					pos = t.indexOf(words.at(i), pos) + words.at(i).size();
				}
				line.command = t.mid(pos).trimmed();
			}
		}
		lines << line;
	}
	if (!lines.isEmpty() && lines.last().text.isEmpty()) {
		lines.removeLast();
	}
	return lines;
}

Line entry(const QString &schedule, const QString &command)
{
	Line l;
	l.entry = true;
	l.schedule = schedule.simplified();
	l.command = command.trimmed();
	l.text = l.schedule + QLatin1Char(' ') + l.command;
	return l;
}

QString writeCrontab(const QList<Line> &lines)
{
	QStringList out;
	for (const Line &l : lines) {
		out << (l.entry ? l.schedule + QLatin1Char(' ') + l.command : l.text);
	}
	return out.join(QLatin1Char('\n')) + QLatin1Char('\n'); // crontab needs the last newline
}

} // namespace Cron
