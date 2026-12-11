#pragma once

#include <QBitArray>
#include <QDateTime>
#include <QList>
#include <QString>

// Cron schedules: the five fields (minute hour day-of-month month day-of-week, with lists,
// ranges, steps and jan / mon names) and @hourly … @reboot, when they run next, and what they
// mean in words. A crontab is read and written back line by line, keeping comments.
namespace Cron {

struct Schedule
{
	QBitArray minutes { 60 }, hours { 24 }, days { 32 }, months { 13 }, weekdays { 7 };
	bool anyDay = true, anyWeekday = true; // "*": the other day field alone decides
	bool reboot = false;
	QString error;
	bool valid() const { return error.isEmpty(); }
};

Schedule parse(const QString &expression);
// The next `count` times after `from` (seconds dropped); none for @reboot or within 5 years.
QList<QDateTime> next(const Schedule &s, const QDateTime &from, int count);
QString describe(const Schedule &s);

struct Line
{
	QString text;     // the line as written
	bool entry = false;
	QString schedule; // "*/5 * * * *" or "@daily"
	QString command;
};

QList<Line> parseCrontab(const QString &text);
QString writeCrontab(const QList<Line> &lines);
// An entry line from its parts.
Line entry(const QString &schedule, const QString &command);

} // namespace Cron
