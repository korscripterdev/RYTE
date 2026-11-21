// Workbooks › number formats: sections, dates and times, thousands, percent, scientific, colours.
#include "office/sheet/Workbook.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <QDate>
#include <QRegularExpression>

#include <algorithm>
#include <climits>
#include <cmath>

namespace Sheets {

namespace {

QStringList sections(const QString &fmt)
{
	QStringList out;
	QString cur;
	bool quoted = false;
	for (int i = 0; i < fmt.size(); ++i) {
		const QChar c = fmt[i];
		if (c == QLatin1Char('"')) {
			quoted = !quoted;
		} else if (c == QLatin1Char('\\') && i + 1 < fmt.size()) {
			cur += c;
			cur += fmt[++i];
			continue;
		} else if (c == QLatin1Char(';') && !quoted) {
			out << cur;
			cur.clear();
			continue;
		}
		cur += c;
	}
	out << cur;
	return out;
}

bool isDateFormat(const QString &f)
{
	bool quoted = false;
	bool placeholder = false, date = false;
	for (int i = 0; i < f.size(); ++i) {
		const QChar c = f[i].toLower();
		if (f[i] == QLatin1Char('"')) {
			quoted = !quoted;
			continue;
		}
		if (quoted) {
			continue;
		}
		if (f[i] == QLatin1Char('\\')) {
			++i;
			continue;
		}
		if (f[i] == QLatin1Char('[')) {
			const int end = int(f.indexOf(QLatin1Char(']'), i));
			if (end > i) {
				const QString inner = f.mid(i + 1, end - i - 1).toLower();
				if (inner == QLatin1String("h") || inner == QLatin1String("hh") || inner == QLatin1String("mm") || inner == QLatin1String("ss")) {
					date = true;
				}
				i = end;
			}
			continue;
		}
		if (c == QLatin1Char('0') || c == QLatin1Char('#') || c == QLatin1Char('?')) {
			placeholder = true;
		}
		if (c == QLatin1Char('y') || c == QLatin1Char('d') || c == QLatin1Char('h') || c == QLatin1Char('s') || c == QLatin1Char('m')) {
			date = true;
		}
	}
	return date && !placeholder;
}

QString formatDate(double serial, const QString &f)
{
	int y, mo, d;
	serialDate(serial, &y, &mo, &d);
	const double frac = serial - std::floor(serial);
	int secs = int(std::round(frac * 86400));
	if (secs >= 86400) {
		secs = 86399;
	}
	const int hh = secs / 3600, mi = secs % 3600 / 60, ss = secs % 60;
	const bool ampm = f.contains(QLatin1String("AM/PM"), Qt::CaseInsensitive);
	QString out;
	bool lastWasHour = false;
	static const QStringList months { QStringLiteral("January"), QStringLiteral("February"), QStringLiteral("March"), QStringLiteral("April"), QStringLiteral("May"),
		QStringLiteral("June"), QStringLiteral("July"), QStringLiteral("August"), QStringLiteral("September"), QStringLiteral("October"), QStringLiteral("November"),
		QStringLiteral("December") };
	static const QStringList days { QStringLiteral("Monday"), QStringLiteral("Tuesday"), QStringLiteral("Wednesday"), QStringLiteral("Thursday"),
		QStringLiteral("Friday"), QStringLiteral("Saturday"), QStringLiteral("Sunday") };
	const QDate date = QDate(y, mo, qMin(d, QDate(y, mo, 1).daysInMonth()));
	for (int i = 0; i < f.size();) {
		const QChar c = f[i];
		const QChar lc = c.toLower();
		int run = 1;
		while (i + run < f.size() && f[i + run].toLower() == lc) {
			++run;
		}
		if (c == QLatin1Char('"')) {
			const int end = int(f.indexOf(QLatin1Char('"'), i + 1));
			out += f.mid(i + 1, (end < 0 ? f.size() : end) - i - 1);
			i = end < 0 ? int(f.size()) : end + 1;
			continue;
		}
		if (c == QLatin1Char('\\') && i + 1 < f.size()) {
			out += f[i + 1];
			i += 2;
			continue;
		}
		if (c == QLatin1Char('[')) {
			const int end = int(f.indexOf(QLatin1Char(']'), i));
			const QString inner = f.mid(i + 1, end - i - 1).toLower();
			if (inner.startsWith(QLatin1Char('h'))) {
				out += QString::number(int(std::floor(serial * 24)));
			} else if (inner.startsWith(QLatin1Char('m'))) {
				out += QString::number(int(std::floor(serial * 1440)));
			}
			i = end < 0 ? int(f.size()) : end + 1;
			continue;
		}
		if (f.mid(i, 5).compare(QLatin1String("AM/PM"), Qt::CaseInsensitive) == 0) {
			out += hh < 12 ? QStringLiteral("AM") : QStringLiteral("PM");
			i += 5;
			continue;
		}
		if (lc == QLatin1Char('y')) {
			out += run <= 2 ? QString::number(y % 100).rightJustified(2, QLatin1Char('0')) : QString::number(y);
		} else if (lc == QLatin1Char('m')) {
			// Minutes right after hours or right before seconds.
			int k = i + run;
			while (k < f.size() && !f[k].isLetter()) {
				++k;
			}
			const bool minutes = lastWasHour || (k < f.size() && f[k].toLower() == QLatin1Char('s'));
			if (minutes) {
				out += run >= 2 ? QString::number(mi).rightJustified(2, QLatin1Char('0')) : QString::number(mi);
			} else if (run >= 4) {
				out += months.value(mo - 1);
			} else if (run == 3) {
				out += months.value(mo - 1).left(3);
			} else {
				out += run == 2 ? QString::number(mo).rightJustified(2, QLatin1Char('0')) : QString::number(mo);
			}
		} else if (lc == QLatin1Char('d')) {
			if (run >= 4) {
				out += days.value(date.dayOfWeek() - 1);
			} else if (run == 3) {
				out += days.value(date.dayOfWeek() - 1).left(3);
			} else {
				out += run == 2 ? QString::number(d).rightJustified(2, QLatin1Char('0')) : QString::number(d);
			}
		} else if (lc == QLatin1Char('h')) {
			const int h = ampm ? (hh % 12 == 0 ? 12 : hh % 12) : hh;
			out += run >= 2 ? QString::number(h).rightJustified(2, QLatin1Char('0')) : QString::number(h);
		} else if (lc == QLatin1Char('s')) {
			out += run >= 2 ? QString::number(ss).rightJustified(2, QLatin1Char('0')) : QString::number(ss);
		} else {
			out += f.mid(i, run);
		}
		if (lc.isLetter()) {
			lastWasHour = lc == QLatin1Char('h');
		}
		i += run;
	}
	return out;
}

QString formatNumber(double v, QString f)
{
	// Literal text before and after the number pattern; the pattern is the 0 # ? , . % E part.
	QString prefix, suffix, pattern;
	bool inPattern = false, done = false;
	for (int i = 0; i < f.size(); ++i) {
		const QChar c = f[i];
		if (c == QLatin1Char('"')) {
			const int end = int(f.indexOf(QLatin1Char('"'), i + 1));
			const QString lit = f.mid(i + 1, (end < 0 ? f.size() : end) - i - 1);
			(inPattern || done ? suffix : prefix) += lit;
			if (inPattern) {
				done = true;
				inPattern = false;
			}
			i = end < 0 ? int(f.size()) : end;
			continue;
		}
		if (c == QLatin1Char('\\') && i + 1 < f.size()) {
			(inPattern || done ? suffix : prefix) += f[++i];
			if (inPattern) {
				done = true;
				inPattern = false;
			}
			continue;
		}
		if (c == QLatin1Char('[')) {
			const int end = int(f.indexOf(QLatin1Char(']'), i));
			const QString inner = f.mid(i + 1, end - i - 1);
			if (inner.startsWith(QLatin1Char('$'))) {
				(inPattern || done ? suffix : prefix) += inner.mid(1).section(QLatin1Char('-'), 0, 0);
			}
			i = end < 0 ? int(f.size()) : end;
			continue;
		}
		if (c == QLatin1Char('_') || c == QLatin1Char('*')) {
			++i; // padding: skip the next character
			continue;
		}
		const bool patternChar = QStringLiteral("0#?,.%").contains(c) || ((c == QLatin1Char('E') || c == QLatin1Char('e')) && inPattern)
			|| ((c == QLatin1Char('+') || c == QLatin1Char('-')) && inPattern && !pattern.isEmpty() && pattern.endsWith(QLatin1Char('E'), Qt::CaseInsensitive));
		if (patternChar && !done) {
			inPattern = true;
			pattern += c;
		} else {
			if (inPattern) {
				done = true;
				inPattern = false;
			}
			(done ? suffix : prefix) += c;
		}
	}
	if (pattern.isEmpty()) {
		return prefix + suffix;
	}
	int percent = int(pattern.count(QLatin1Char('%')));
	for (int i = 0; i < percent; ++i) {
		v *= 100;
	}
	pattern.remove(QLatin1Char('%'));
	const qsizetype ePos = pattern.indexOf(QLatin1Char('E'), 0, Qt::CaseInsensitive);
	QString mantissa = ePos >= 0 ? pattern.left(ePos) : pattern;
	// Commas at the end of the integer part divide by 1000 each.
	while (mantissa.endsWith(QLatin1Char(',')) || (mantissa.contains(QLatin1Char('.')) && mantissa.section(QLatin1Char('.'), 0, 0).endsWith(QLatin1Char(',')))) {
		if (mantissa.endsWith(QLatin1Char(','))) {
			mantissa.chop(1);
		} else {
			const qsizetype dot = mantissa.indexOf(QLatin1Char('.'));
			mantissa.remove(dot - 1, 1);
		}
		v /= 1000;
	}
	const qsizetype dot = mantissa.indexOf(QLatin1Char('.'));
	const QString intPart = dot >= 0 ? mantissa.left(dot) : mantissa;
	const QString fracPart = dot >= 0 ? mantissa.mid(dot + 1) : QString();
	const bool thousands = intPart.contains(QLatin1Char(','));
	const int minInt = int(intPart.count(QLatin1Char('0')));
	const int minFrac = int(fracPart.count(QLatin1Char('0')));
	const int maxFrac = int(fracPart.size());
	const bool negative = v < 0;
	double a = std::fabs(v);
	QString exponent;
	if (ePos >= 0) {
		int e = a == 0 ? 0 : int(std::floor(std::log10(a)));
		a = a / std::pow(10.0, e);
		if (std::round(a * std::pow(10.0, maxFrac)) / std::pow(10.0, maxFrac) >= 10) {
			a /= 10;
			++e;
		}
		const QString ePattern = pattern.mid(ePos + 1);
		const int eDigits = int(ePattern.count(QLatin1Char('0')));
		exponent = QStringLiteral("E") + (e < 0 ? QStringLiteral("-") : (ePattern.startsWith(QLatin1Char('+')) ? QStringLiteral("+") : QString()))
			+ QString::number(std::abs(e)).rightJustified(qMax(1, eDigits), QLatin1Char('0'));
	}
	QString digits = QString::number(a, 'f', maxFrac);
	QString ip = digits.section(QLatin1Char('.'), 0, 0);
	QString fp = digits.contains(QLatin1Char('.')) ? digits.section(QLatin1Char('.'), 1) : QString();
	while (fp.size() > minFrac && fp.endsWith(QLatin1Char('0'))) {
		fp.chop(1);
	}
	if (ip == QLatin1String("0") && minInt == 0) {
		ip.clear();
	}
	while (ip.size() < minInt) {
		ip.prepend(QLatin1Char('0'));
	}
	if (thousands && ip.size() > 3) {
		QString grouped;
		for (int i = 0; i < ip.size(); ++i) {
			if (i > 0 && (ip.size() - i) % 3 == 0) {
				grouped += QLatin1Char(',');
			}
			grouped += ip[i];
		}
		ip = grouped;
	}
	QString number = ip;
	if (!fp.isEmpty() || (maxFrac > 0 && minFrac > 0)) {
		number += QLatin1Char('.') + fp;
	}
	if (number.isEmpty()) {
		number = QStringLiteral("0");
	}
	number += exponent + QString(percent, QLatin1Char('%'));
	const bool showMinus = negative && number.contains(QRegularExpression(QStringLiteral("[1-9]")));
	return (showMinus ? QStringLiteral("-") : QString()) + prefix + number + suffix;
}

} // namespace

QString format(const Value &value, const QString &numberFormat)
{
	if (value.type != Value::Number) {
		if (value.type == Value::Text) {
			const QStringList s = sections(numberFormat);
			if (s.size() >= 4 && s[3].contains(QLatin1Char('@'))) {
				QString t = s[3];
				t.remove(QLatin1Char('"'));
				return t.replace(QLatin1Char('@'), value.text);
			}
		}
		return valueText(value);
	}
	if (numberFormat.isEmpty() || numberFormat.compare(QLatin1String("General"), Qt::CaseInsensitive) == 0 || numberFormat == QLatin1String("@")) {
		return valueText(value);
	}
	const QStringList s = sections(numberFormat);
	double v = value.number;
	QString f = s.value(0);
	bool explicitNegative = false;
	if (v < 0 && s.size() >= 2) {
		f = s[1];
		v = -v;
		explicitNegative = true;
	} else if (v == 0 && s.size() >= 3) {
		f = s[2];
	}
	// Conditions and colours in brackets ([Red], [>100]) are dropped.
	static const QRegularExpression colour(QStringLiteral("\\[(?:Red|Blue|Green|Black|White|Yellow|Magenta|Cyan|Color\\s*\\d+|[<>=]+[^\\]]*)\\]"),
		QRegularExpression::CaseInsensitiveOption);
	f.remove(colour);
	if (isDateFormat(f)) {
		return v < 0 ? QStringLiteral("#####") : formatDate(v, f);
	}
	QString out = formatNumber(v, f);
	Q_UNUSED(explicitNegative);
	return out;
}

} // namespace Sheets
