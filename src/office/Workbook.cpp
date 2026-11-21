#include "office/Workbook.h"

#include "core/Zip.h"
#include "office/OfficeDoc.h"

#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTime>
#include <QXmlStreamReader>

#include <algorithm>
#include <climits>
#include <cmath>

namespace Sheets {

bool Style::operator==(const Style &o) const
{
	return bold == o.bold && italic == o.italic && underline == o.underline && strike == o.strike && wrap == o.wrap && foreground == o.foreground
		&& background == o.background && align == o.align && valign == o.valign && fontSize == o.fontSize && fontFamily == o.fontFamily
		&& numberFormat == o.numberFormat && borders == o.borders;
}

const Cell *Sheet::cell(int row, int col) const
{
	auto it = cells.constFind(key(row, col));
	return it == cells.cend() ? nullptr : &it.value();
}

QRect Sheet::usedRange() const
{
	if (cells.isEmpty()) {
		return QRect();
	}
	int r0 = INT_MAX, c0 = INT_MAX, r1 = -1, c1 = -1;
	for (auto it = cells.cbegin(); it != cells.cend(); ++it) {
		if (it->input.isEmpty() && it->style == 0) {
			continue;
		}
		const int r = int(it.key() >> 32), c = int(it.key() & 0xffffffff);
		r0 = qMin(r0, r);
		c0 = qMin(c0, c);
		r1 = qMax(r1, r);
		c1 = qMax(c1, c);
	}
	return r1 < 0 ? QRect() : QRect(QPoint(c0, r0), QPoint(c1, r1));
}

int Workbook::sheetIndex(const QString &name) const
{
	for (int i = 0; i < sheets.size(); ++i) {
		if (sheets[i].name.compare(name, Qt::CaseInsensitive) == 0) {
			return i;
		}
	}
	return -1;
}

int Workbook::styleIndex(const Style &style)
{
	for (int i = 0; i < styles.size(); ++i) {
		if (styles[i] == style) {
			return i;
		}
	}
	styles << style;
	return int(styles.size()) - 1;
}

Workbook makeNew()
{
	Workbook wb;
	Sheet s;
	s.name = QStringLiteral("Sheet1");
	wb.sheets << s;
	return wb;
}

// ---- Input and display ------------------------------------------------------------------------

Value parseInput(const QString &raw, QString *suggested)
{
	const QString input = raw.trimmed();
	if (raw.isEmpty()) {
		return Value();
	}
	if (raw.startsWith(QLatin1Char('\''))) {
		return Value::str(raw.mid(1));
	}
	if (input.compare(QLatin1String("TRUE"), Qt::CaseInsensitive) == 0) {
		return Value::boolean(true);
	}
	if (input.compare(QLatin1String("FALSE"), Qt::CaseInsensitive) == 0) {
		return Value::boolean(false);
	}
	// Numbers: 1234, -1.5, 1,234.5, 1e3, 12%, $1,200, ₩5000, (100) for negative.
	static const QRegularExpression number(QStringLiteral("^([-+]?)\\(?([$€£¥₩]?)\\s*([0-9]{1,3}(?:,[0-9]{3})+|[0-9]*)(\\.[0-9]*)?(?:[eE]([-+]?[0-9]+))?\\)?\\s*(%?)$"));
	const auto m = number.match(input);
	if (m.hasMatch() && (!m.captured(3).isEmpty() || m.captured(4).size() > 1)) {
		QString digits = m.captured(3);
		digits.remove(QLatin1Char(','));
		QString text = digits + m.captured(4);
		if (!m.captured(5).isEmpty()) {
			text += QLatin1Char('e') + m.captured(5);
		}
		bool ok = false;
		double v = text.toDouble(&ok);
		if (ok) {
			if (m.captured(1) == QLatin1String("-") || (input.startsWith(QLatin1Char('(')) && input.endsWith(QLatin1Char(')')))) {
				v = -v;
			}
			if (!m.captured(6).isEmpty()) {
				v /= 100;
				if (suggested) {
					*suggested = m.captured(4).size() > 1 ? QStringLiteral("0.00%") : QStringLiteral("0%");
				}
			} else if (suggested && !m.captured(2).isEmpty()) {
				*suggested = m.captured(2) + QStringLiteral("#,##0") + (m.captured(4).size() > 1 ? QStringLiteral(".00") : QString());
			} else if (suggested && m.captured(3).contains(QLatin1Char(','))) {
				*suggested = QStringLiteral("#,##0") + (m.captured(4).size() > 1 ? QStringLiteral(".00") : QString());
			}
			return Value::num(v);
		}
	}
	// Dates and times: 2024-03-01, 2024/3/1, 3/1/2024, 13:45, 2024-03-01 13:45.
	static const QRegularExpression iso(QStringLiteral("^(\\d{4})[-/.](\\d{1,2})[-/.](\\d{1,2})(?:[ T](\\d{1,2}):(\\d{2})(?::(\\d{2}))?)?$"));
	static const QRegularExpression us(QStringLiteral("^(\\d{1,2})/(\\d{1,2})/(\\d{4})$"));
	static const QRegularExpression time(QStringLiteral("^(\\d{1,2}):(\\d{2})(?::(\\d{2}))?\\s*([AaPp][Mm])?$"));
	auto d = iso.match(input);
	if (d.hasMatch()) {
		const QDate date(d.captured(1).toInt(), d.captured(2).toInt(), d.captured(3).toInt());
		if (date.isValid()) {
			double v = dateSerial(date.year(), date.month(), date.day());
			if (!d.captured(4).isEmpty()) {
				v += (d.captured(4).toInt() * 3600 + d.captured(5).toInt() * 60 + d.captured(6).toInt()) / 86400.0;
				if (suggested) {
					*suggested = QStringLiteral("yyyy-mm-dd hh:mm");
				}
			} else if (suggested) {
				*suggested = QStringLiteral("yyyy-mm-dd");
			}
			return Value::num(v);
		}
	}
	d = us.match(input);
	if (d.hasMatch()) {
		const QDate date(d.captured(3).toInt(), d.captured(1).toInt(), d.captured(2).toInt());
		if (date.isValid()) {
			if (suggested) {
				*suggested = QStringLiteral("m/d/yyyy");
			}
			return Value::num(dateSerial(date.year(), date.month(), date.day()));
		}
	}
	d = time.match(input);
	if (d.hasMatch()) {
		int h = d.captured(1).toInt();
		const QString ampm = d.captured(4).toLower();
		if (ampm == QLatin1String("pm") && h < 12) {
			h += 12;
		} else if (ampm == QLatin1String("am") && h == 12) {
			h = 0;
		}
		if (h < 24 && d.captured(2).toInt() < 60) {
			if (suggested) {
				*suggested = QStringLiteral("hh:mm");
			}
			return Value::num((h * 3600 + d.captured(2).toInt() * 60 + d.captured(3).toInt()) / 86400.0);
		}
	}
	return Value::str(raw);
}

QString valueText(const Value &v)
{
	switch (v.type) {
	case Value::Empty:
		return QString();
	case Value::Text:
	case Value::Error:
		return v.text;
	case Value::Bool:
		return v.number ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
	case Value::Number: {
		const double x = v.number;
		if (x == 0) {
			return QStringLiteral("0");
		}
		if (std::floor(x) == x && std::fabs(x) < 1e15) {
			return QString::number(qint64(x));
		}
		const double a = std::fabs(x);
		if (a >= 1e-4 && a < 1e11) {
			// Up to 10 significant digits, without trailing zeros.
			const int intDigits = a >= 1 ? int(std::floor(std::log10(a))) + 1 : 0;
			QString s = QString::number(x, 'f', qMax(0, 10 - intDigits));
			if (s.contains(QLatin1Char('.'))) {
				while (s.endsWith(QLatin1Char('0'))) {
					s.chop(1);
				}
				if (s.endsWith(QLatin1Char('.'))) {
					s.chop(1);
				}
			}
			return s;
		}
		return QString::number(x, 'E', 5).replace(QStringLiteral("E+0"), QStringLiteral("E+")).replace(QStringLiteral("E-0"), QStringLiteral("E-"));
	}
	}
	return QString();
}

QStringList builtInFormats()
{
	return { QStringLiteral("General"), QStringLiteral("0"), QStringLiteral("0.00"), QStringLiteral("#,##0"), QStringLiteral("#,##0.00"),
		QStringLiteral("0%"), QStringLiteral("0.00%"), QStringLiteral("0.00E+00"), QStringLiteral("$#,##0.00"), QStringLiteral("€#,##0.00"),
		QStringLiteral("₩#,##0"), QStringLiteral("¥#,##0"), QStringLiteral("yyyy-mm-dd"), QStringLiteral("yyyy-mm-dd hh:mm"), QStringLiteral("m/d/yyyy"),
		QStringLiteral("d mmm yyyy"), QStringLiteral("hh:mm"), QStringLiteral("hh:mm:ss"), QStringLiteral("@") };
}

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

// ---- Sorting ----------------------------------------------------------------------------------

void sortRange(Sheet &sheet, const QRect &range, int byColumn, bool ascending, bool hasHeader)
{
	const int first = range.top() + (hasHeader ? 1 : 0);
	if (first > range.bottom()) {
		return;
	}
	struct Row {
		Value key;
		QHash<int, Cell> cells;
		int original;
	};
	QList<Row> rows;
	for (int r = first; r <= range.bottom(); ++r) {
		Row row;
		row.original = r;
		const Cell *k = sheet.cell(r, byColumn);
		row.key = k ? k->value : Value();
		for (int c = range.left(); c <= range.right(); ++c) {
			if (const Cell *cell = sheet.cell(r, c)) {
				row.cells.insert(c, *cell);
			}
		}
		rows << row;
	}
	std::stable_sort(rows.begin(), rows.end(), [ascending](const Row &a, const Row &b) {
		// Blanks last either way; numbers before text before booleans.
		if ((a.key.type == Value::Empty) != (b.key.type == Value::Empty)) {
			return b.key.type == Value::Empty;
		}
		const auto rank = [](const Value &v) { return v.type == Value::Number ? 0 : v.type == Value::Text ? 1 : v.type == Value::Bool ? 2 : 3; };
		if (rank(a.key) != rank(b.key)) {
			return rank(a.key) < rank(b.key);
		}
		int c = 0;
		if (a.key.type == Value::Text) {
			c = QString::localeAwareCompare(a.key.text.toLower(), b.key.text.toLower());
		} else {
			c = a.key.number < b.key.number ? -1 : a.key.number > b.key.number ? 1 : 0;
		}
		return ascending ? c < 0 : c > 0;
	});
	for (int i = 0; i < rows.size(); ++i) {
		const int target = first + i;
		const int shift = target - rows[i].original;
		for (int c = range.left(); c <= range.right(); ++c) {
			sheet.cells.remove(key(target, c));
		}
		for (auto it = rows[i].cells.cbegin(); it != rows[i].cells.cend(); ++it) {
			Cell cell = it.value();
			if (cell.isFormula() && shift != 0) {
				cell.input = shiftFormula(cell.input, shift, 0);
			}
			sheet.cells.insert(key(target, it.key()), cell);
		}
	}
}

// ---- CSV --------------------------------------------------------------------------------------

bool readCsv(const QByteArray &data, QChar sep, Sheet *sheet)
{
	QString text = QString::fromUtf8(data);
	if (text.startsWith(QChar(0xFEFF))) {
		text.remove(0, 1);
	}
	int row = 0, col = 0;
	QString field;
	bool quoted = false, wasQuoted = false;
	const auto put = [&] {
		if (!field.isEmpty()) {
			Cell c;
			c.input = wasQuoted ? field : field;
			c.value = wasQuoted ? (parseInput(field).type == Value::Number ? parseInput(field) : Value::str(field)) : parseInput(field);
			if (c.input.startsWith(QLatin1Char('='))) {
				c.input.prepend(QLatin1Char('\'')); // CSV never runs formulas
				c.value = Value::str(field);
			}
			sheet->cells.insert(key(row, col), c);
		}
		field.clear();
		wasQuoted = false;
	};
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text[i];
		if (quoted) {
			if (c == QLatin1Char('"')) {
				if (i + 1 < text.size() && text[i + 1] == QLatin1Char('"')) {
					field += QLatin1Char('"');
					++i;
				} else {
					quoted = false;
				}
			} else {
				field += c;
			}
			continue;
		}
		if (c == QLatin1Char('"') && field.isEmpty()) {
			quoted = true;
			wasQuoted = true;
		} else if (c == sep) {
			put();
			++col;
		} else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
			if (c == QLatin1Char('\r') && i + 1 < text.size() && text[i + 1] == QLatin1Char('\n')) {
				++i;
			}
			put();
			++row;
			col = 0;
			if (row >= kMaxRows) {
				return false;
			}
		} else {
			field += c;
		}
	}
	put();
	return true;
}

QByteArray toCsv(const Sheet &sheet, QChar sep)
{
	const QRect used = sheet.usedRange();
	QString out;
	for (int r = used.top(); used.isValid() && r <= used.bottom(); ++r) {
		QStringList fields;
		for (int c = 0; c <= used.right(); ++c) {
			const Cell *cell = sheet.cell(r, c);
			QString t = cell ? format(cell->value, QStringLiteral("General")) : QString();
			if (cell && cell->value.type == Value::Number) {
				t = valueText(cell->value);
			}
			if (t.contains(sep) || t.contains(QLatin1Char('"')) || t.contains(QLatin1Char('\n')) || t.contains(QLatin1Char('\r'))) {
				t = QLatin1Char('"') + QString(t).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
			}
			fields << t;
		}
		out += fields.join(sep) + QStringLiteral("\r\n");
	}
	return out.toUtf8();
}

// ---- XLSX -------------------------------------------------------------------------------------

namespace {

QString builtinFormat(int id)
{
	static const QHash<int, QString> f {
		{ 0, QStringLiteral("General") }, { 1, QStringLiteral("0") }, { 2, QStringLiteral("0.00") }, { 3, QStringLiteral("#,##0") }, { 4, QStringLiteral("#,##0.00") },
		{ 9, QStringLiteral("0%") }, { 10, QStringLiteral("0.00%") }, { 11, QStringLiteral("0.00E+00") }, { 12, QStringLiteral("# ?/?") },
		{ 14, QStringLiteral("yyyy-mm-dd") }, { 15, QStringLiteral("d-mmm-yy") }, { 16, QStringLiteral("d-mmm") }, { 17, QStringLiteral("mmm-yy") },
		{ 18, QStringLiteral("h:mm AM/PM") }, { 19, QStringLiteral("h:mm:ss AM/PM") }, { 20, QStringLiteral("h:mm") }, { 21, QStringLiteral("h:mm:ss") },
		{ 22, QStringLiteral("yyyy-mm-dd h:mm") }, { 37, QStringLiteral("#,##0;(#,##0)") }, { 38, QStringLiteral("#,##0;[Red](#,##0)") },
		{ 39, QStringLiteral("#,##0.00;(#,##0.00)") }, { 40, QStringLiteral("#,##0.00;[Red](#,##0.00)") }, { 45, QStringLiteral("mm:ss") },
		{ 46, QStringLiteral("[h]:mm:ss") }, { 47, QStringLiteral("mm:ss.0") }, { 48, QStringLiteral("##0.0E+0") }, { 49, QStringLiteral("@") },
	};
	return f.value(id, QStringLiteral("General"));
}

QColor argb(const QString &v)
{
	if (v.size() == 8) {
		return QColor(QLatin1Char('#') + v.mid(2));
	}
	if (v.size() == 6) {
		return QColor(QLatin1Char('#') + v);
	}
	return QColor();
}

QString escXml(const QString &s)
{
	QString out;
	out.reserve(s.size());
	for (const QChar c : s) {
		switch (c.unicode()) {
		case '&': out += QStringLiteral("&amp;"); break;
		case '<': out += QStringLiteral("&lt;"); break;
		case '>': out += QStringLiteral("&gt;"); break;
		case '"': out += QStringLiteral("&quot;"); break;
		default:
			if (c.unicode() >= 0x20 || c == QLatin1Char('\t') || c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
				out += c;
			}
		}
	}
	return out;
}

QHash<QString, QString> rels(const Zip::Archive &zip, const QString &path, const QString &folder)
{
	QHash<QString, QString> out;
	QString e;
	QXmlStreamReader xml(zip.read(path, &e));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship")) {
			QString t = xml.attributes().value(QStringLiteral("Target")).toString();
			t = t.startsWith(QLatin1Char('/')) ? t.mid(1) : folder + t;
			out.insert(xml.attributes().value(QStringLiteral("Id")).toString(), t);
		}
	}
	return out;
}

} // namespace

bool readXlsx(const QString &path, Workbook *out, QStringList *warnings, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	QString e;
	const QByteArray workbookXml = zip.read(QStringLiteral("xl/workbook.xml"), &e);
	if (workbookXml.isEmpty()) {
		*error = QStringLiteral("Not an Excel workbook (no xl/workbook.xml)");
		return false;
	}
	const QHash<QString, QString> wbRels = rels(zip, QStringLiteral("xl/_rels/workbook.xml.rels"), QStringLiteral("xl/"));
	Workbook wb;
	wb.sheets.clear();

	// Shared strings.
	QStringList shared;
	{
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/sharedStrings.xml"), &e, 256LL * 1024 * 1024));
		QString cur;
		bool inSi = false, inRph = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			if (t == QXmlStreamReader::StartElement) {
				if (xml.name() == QLatin1String("si")) {
					inSi = true;
					cur.clear();
				} else if (xml.name() == QLatin1String("rPh")) {
					inRph = true; // phonetic guides are not part of the text
				} else if (xml.name() == QLatin1String("t") && inSi && !inRph) {
					cur += xml.readElementText();
				}
			} else if (t == QXmlStreamReader::EndElement) {
				if (xml.name() == QLatin1String("si")) {
					shared << cur;
					inSi = false;
				} else if (xml.name() == QLatin1String("rPh")) {
					inRph = false;
				}
			}
		}
	}

	// Styles: number formats, fonts, fills and the cell formats that combine them.
	QList<int> xfToStyle;
	{
		QHash<int, QString> numFmts;
		struct Font {
			bool b = false, i = false, u = false, s = false;
			QColor color;
			double size = 0;
			QString name;
		};
		QList<Font> fonts;
		QList<QColor> fills;
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/styles.xml"), &e));
		QString section;
		Font font;
		QColor fill;
		bool inFill = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			const auto n = xml.name();
			if (t == QXmlStreamReader::StartElement) {
				const auto a = xml.attributes();
				if (n == QLatin1String("numFmt")) {
					numFmts.insert(a.value(QStringLiteral("numFmtId")).toInt(), a.value(QStringLiteral("formatCode")).toString());
				} else if (n == QLatin1String("fonts") || n == QLatin1String("fills") || n == QLatin1String("cellXfs") || n == QLatin1String("cellStyleXfs")
					|| n == QLatin1String("dxfs")) {
					section = n.toString();
				} else if (section == QLatin1String("fonts") && n == QLatin1String("font")) {
					font = Font();
				} else if (section == QLatin1String("fonts")) {
					if (n == QLatin1String("b")) font.b = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("i")) font.i = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("u")) font.u = a.value(QStringLiteral("val")) != QLatin1String("none");
					else if (n == QLatin1String("strike")) font.s = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("sz")) font.size = a.value(QStringLiteral("val")).toDouble();
					else if (n == QLatin1String("name")) font.name = a.value(QStringLiteral("val")).toString();
					else if (n == QLatin1String("color")) font.color = argb(a.value(QStringLiteral("rgb")).toString());
				} else if (section == QLatin1String("fills") && n == QLatin1String("fill")) {
					fill = QColor();
					inFill = true;
				} else if (section == QLatin1String("fills") && inFill && n == QLatin1String("fgColor")) {
					fill = argb(a.value(QStringLiteral("rgb")).toString());
				} else if (section == QLatin1String("cellXfs") && n == QLatin1String("xf")) {
					Style st;
					const int fmt = a.value(QStringLiteral("numFmtId")).toInt();
					st.numberFormat = numFmts.contains(fmt) ? numFmts.value(fmt) : builtinFormat(fmt);
					const Font fo = fonts.value(a.value(QStringLiteral("fontId")).toInt());
					st.bold = fo.b;
					st.italic = fo.i;
					st.underline = fo.u;
					st.strike = fo.s;
					st.foreground = fo.color == QColor(Qt::black) ? QColor() : fo.color;
					st.fontSize = fo.size == 11 ? 0 : fo.size;
					st.fontFamily = (fo.name == QLatin1String("Calibri") || fo.name == QLatin1String("맑은 고딕")) ? QString() : fo.name;
					st.background = fills.value(a.value(QStringLiteral("fillId")).toInt());
					st.borders = a.value(QStringLiteral("borderId")).toInt() > 0;
					// <alignment> follows inside the xf
					xfToStyle << wb.styleIndex(st);
				} else if (section == QLatin1String("cellXfs") && n == QLatin1String("alignment") && !xfToStyle.isEmpty()) {
					Style st = wb.styles[xfToStyle.last()];
					const QString h = a.value(QStringLiteral("horizontal")).toString();
					st.align = h == QLatin1String("left") ? 1 : h == QLatin1String("center") ? 2 : h == QLatin1String("right") ? 3 : 0;
					const QString v = a.value(QStringLiteral("vertical")).toString();
					st.valign = v == QLatin1String("top") ? 0 : v == QLatin1String("center") ? 1 : 2;
					st.wrap = a.value(QStringLiteral("wrapText")) == QLatin1String("1");
					xfToStyle.last() = wb.styleIndex(st);
				}
			} else if (t == QXmlStreamReader::EndElement) {
				if (n == QLatin1String("font") && section == QLatin1String("fonts")) {
					fonts << font;
				} else if (n == QLatin1String("fill") && section == QLatin1String("fills")) {
					fills << fill;
					inFill = false;
				} else if (n == section) {
					section.clear();
				}
			}
		}
	}

	// Sheets in workbook order.
	QXmlStreamReader wx(workbookXml);
	struct Ref {
		QString name, target;
	};
	QList<Ref> refs;
	while (!wx.atEnd()) {
		if (wx.readNext() == QXmlStreamReader::StartElement && wx.name() == QLatin1String("sheet")) {
			const auto a = wx.attributes();
			refs << Ref { a.value(QStringLiteral("name")).toString(), wbRels.value(a.value(QStringLiteral("r:id")).toString()) };
		}
	}
	int formulas = 0;
	for (const Ref &ref : refs) {
		Sheet sheet;
		sheet.name = ref.name;
		const QByteArray data = zip.read(ref.target, &e, 512LL * 1024 * 1024);
		QXmlStreamReader xml(data);
		struct Shared {
			int row, col;
			QString formula;
		};
		QHash<QString, Shared> sharedFormulas;
		int row = 0, col = 0;
		QString type, formula, value, inlineText, sharedId;
		bool sharedFormula = false;
		int style = 0;
		bool inCell = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			const auto n = xml.name();
			if (t == QXmlStreamReader::StartElement) {
				const auto a = xml.attributes();
				if (n == QLatin1String("c")) {
					inCell = true;
					if (!parseCell(a.value(QStringLiteral("r")).toString(), &row, &col)) {
						++col;
					}
					type = a.value(QStringLiteral("t")).toString();
					style = xfToStyle.value(a.value(QStringLiteral("s")).toInt(), 0);
					formula.clear();
					value.clear();
					inlineText.clear();
					sharedFormula = false;
					sharedId.clear();
				} else if (n == QLatin1String("row")) {
					row = a.value(QStringLiteral("r")).toInt() - 1;
					col = -1;
					if (a.value(QStringLiteral("hidden")) == QLatin1String("1")) {
						sheet.hiddenRows.insert(row);
					}
					if (a.value(QStringLiteral("customHeight")) == QLatin1String("1")) {
						sheet.rowHeights.insert(row, qRound(a.value(QStringLiteral("ht")).toDouble() * 96 / 72));
					}
				} else if (inCell && n == QLatin1String("f")) {
					const QString ft = a.value(QStringLiteral("t")).toString();
					sharedId = a.value(QStringLiteral("si")).toString();
					sharedFormula = ft == QLatin1String("shared");
					formula = xml.readElementText();
					if (sharedFormula && !formula.isEmpty()) {
						sharedFormulas.insert(sharedId, Shared { row, col, formula });
					} else if (sharedFormula && sharedFormulas.contains(sharedId)) {
						const Shared s = sharedFormulas.value(sharedId);
						formula = shiftFormula(s.formula, row - s.row, col - s.col);
					}
				} else if (inCell && n == QLatin1String("v")) {
					value = xml.readElementText();
				} else if (inCell && n == QLatin1String("t")) {
					inlineText += xml.readElementText();
				} else if (n == QLatin1String("col")) {
					const int min = a.value(QStringLiteral("min")).toInt() - 1, max = qMin(a.value(QStringLiteral("max")).toInt() - 1, min + 512);
					const double w = a.value(QStringLiteral("width")).toDouble();
					if (a.value(QStringLiteral("customWidth")) == QLatin1String("1") || w > 0) {
						for (int c = min; c <= max; ++c) {
							sheet.colWidths.insert(c, qRound(w * 7 + 5));
						}
					}
				} else if (n == QLatin1String("mergeCell")) {
					QRect r;
					if (parseRange(a.value(QStringLiteral("ref")).toString(), &r)) {
						sheet.merges << r;
					}
				} else if (n == QLatin1String("pane")) {
					if (a.value(QStringLiteral("state")) == QLatin1String("frozen")) {
						sheet.frozenCols = a.value(QStringLiteral("xSplit")).toInt();
						sheet.frozenRows = a.value(QStringLiteral("ySplit")).toInt();
					}
				}
			} else if (t == QXmlStreamReader::EndElement && n == QLatin1String("c")) {
				inCell = false;
				Cell cell;
				cell.style = style;
				if (!formula.isEmpty()) {
					cell.input = QLatin1Char('=') + formula;
					++formulas;
				}
				if (type == QLatin1String("s")) {
					cell.value = Value::str(shared.value(value.toInt()));
				} else if (type == QLatin1String("inlineStr")) {
					cell.value = Value::str(inlineText);
				} else if (type == QLatin1String("str")) {
					cell.value = Value::str(value);
				} else if (type == QLatin1String("b")) {
					cell.value = Value::boolean(value == QLatin1String("1"));
				} else if (type == QLatin1String("e")) {
					cell.value = Value::error(value);
				} else if (!value.isEmpty()) {
					cell.value = Value::num(value.toDouble());
				}
				if (formula.isEmpty()) {
					switch (cell.value.type) {
					case Value::Text: cell.input = cell.value.text.startsWith(QLatin1Char('=')) || parseInput(cell.value.text).type != Value::Text ? QLatin1Char('\'') + cell.value.text : cell.value.text; break;
					case Value::Number: cell.input = valueText(cell.value); break;
					case Value::Bool: cell.input = cell.value.number ? QStringLiteral("TRUE") : QStringLiteral("FALSE"); break;
					case Value::Error: cell.input = cell.value.text; break;
					case Value::Empty: break;
					}
				}
				if (!cell.input.isEmpty() || cell.style != 0) {
					sheet.cells.insert(key(row, col), cell);
				}
			}
		}
		if (xml.hasError()) {
			*warnings << QStringLiteral("Sheet %1 could not be read completely: %2").arg(ref.name, xml.errorString());
		}
		wb.sheets << sheet;
	}
	if (wb.sheets.isEmpty()) {
		*error = QStringLiteral("The workbook has no sheets");
		return false;
	}
	for (const char *part : { "xl/charts/", "xl/pivotTables/", "xl/drawings/", "xl/vbaProject.bin" }) {
		for (const Zip::Entry &en : zip.entries()) {
			if (en.name.startsWith(QLatin1String(part))) {
				*warnings << QStringLiteral("Charts, pictures, pivot tables and macros of the workbook are not kept when it is saved");
				goto warned;
			}
		}
	}
warned:
	Q_UNUSED(formulas);
	recalculate(wb);
	*out = wb;
	return true;
}

QByteArray toXlsx(const Workbook &wb)
{
	Zip::Writer zip;
	QString types = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
								   "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
								   "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
								   "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
								   "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
								   "<Override PartName=\"/xl/sharedStrings.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml\"/>"
								   "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>");
	for (int i = 0; i < wb.sheets.size(); ++i) {
		types += QStringLiteral("<Override PartName=\"/xl/worksheets/sheet%1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>").arg(i + 1);
	}
	types += QStringLiteral("</Types>");
	zip.add(QStringLiteral("[Content_Types].xml"), types.toUtf8());
	zip.add(QStringLiteral("_rels/.rels"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
						  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
						  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
						  "</Relationships>"));
	zip.add(QStringLiteral("docProps/core.xml"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
						  "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:creator>RYTE</dc:creator></cp:coreProperties>"));
	QString workbook = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
									  "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
									  "<bookViews><workbookView activeTab=\"%1\"/></bookViews><sheets>")
							.arg(qBound(0, wb.active, int(wb.sheets.size()) - 1));
	QString workbookRels = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
	for (int i = 0; i < wb.sheets.size(); ++i) {
		workbook += QStringLiteral("<sheet name=\"%1\" sheetId=\"%2\" r:id=\"rId%2\"/>").arg(escXml(wb.sheets[i].name.left(31))).arg(i + 1);
		workbookRels += QStringLiteral("<Relationship Id=\"rId%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet%1.xml\"/>").arg(i + 1);
	}
	workbook += QStringLiteral("</sheets><calcPr calcId=\"191029\" fullCalcOnLoad=\"1\"/></workbook>");
	const int n = int(wb.sheets.size());
	workbookRels += QStringLiteral("<Relationship Id=\"rId%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
								   "<Relationship Id=\"rId%2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/sharedStrings\" Target=\"sharedStrings.xml\"/>"
								   "</Relationships>")
						.arg(n + 1)
						.arg(n + 2);
	zip.add(QStringLiteral("xl/workbook.xml"), workbook.toUtf8());
	zip.add(QStringLiteral("xl/_rels/workbook.xml.rels"), workbookRels.toUtf8());

	// Styles: one font, fill and xf per RYTE style.
	QStringList customFormats;
	QHash<QString, int> formatIds;
	const auto formatId = [&](const QString &f) -> int {
		static const QHash<QString, int> builtin { { QStringLiteral("General"), 0 }, { QStringLiteral("0"), 1 }, { QStringLiteral("0.00"), 2 },
			{ QStringLiteral("#,##0"), 3 }, { QStringLiteral("#,##0.00"), 4 }, { QStringLiteral("0%"), 9 }, { QStringLiteral("0.00%"), 10 },
			{ QStringLiteral("0.00E+00"), 11 }, { QStringLiteral("h:mm"), 20 }, { QStringLiteral("h:mm:ss"), 21 }, { QStringLiteral("@"), 49 } };
		if (builtin.contains(f)) {
			return builtin.value(f);
		}
		if (!formatIds.contains(f)) {
			formatIds.insert(f, 164 + int(customFormats.size()));
			customFormats << f;
		}
		return formatIds.value(f);
	};
	QString fonts, fills = QStringLiteral("<fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"), xfs;
	for (int i = 0; i < wb.styles.size(); ++i) {
		const Style &s = wb.styles[i];
		fonts += QStringLiteral("<font>") + (s.bold ? QStringLiteral("<b/>") : QString()) + (s.italic ? QStringLiteral("<i/>") : QString())
			+ (s.strike ? QStringLiteral("<strike/>") : QString()) + (s.underline ? QStringLiteral("<u/>") : QString())
			+ QStringLiteral("<sz val=\"%1\"/>").arg(s.fontSize > 0 ? s.fontSize : 11)
			+ (s.foreground.isValid() ? QStringLiteral("<color rgb=\"FF%1\"/>").arg(s.foreground.name().mid(1).toUpper()) : QStringLiteral("<color theme=\"1\"/>"))
			+ QStringLiteral("<name val=\"%1\"/></font>").arg(escXml(s.fontFamily.isEmpty() ? QStringLiteral("Calibri") : s.fontFamily));
		int fillId = 0;
		if (s.background.isValid()) {
			fills += QStringLiteral("<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF%1\"/><bgColor indexed=\"64\"/></patternFill></fill>").arg(s.background.name().mid(1).toUpper());
			fillId = 1 + i + 1; // after the two required fills, counted below
		}
		Q_UNUSED(fillId);
	}
	// Fill ids: 0 and 1 are required; styles with a background get theirs in order.
	int nextFill = 2;
	for (int i = 0; i < wb.styles.size(); ++i) {
		const Style &s = wb.styles[i];
		const int fill = s.background.isValid() ? nextFill++ : 0;
		const QString h = s.align == 1 ? QStringLiteral("left") : s.align == 2 ? QStringLiteral("center") : s.align == 3 ? QStringLiteral("right") : QString();
		const QString v = s.valign == 0 ? QStringLiteral("top") : s.valign == 1 ? QStringLiteral("center") : QString();
		QString align;
		if (!h.isEmpty() || !v.isEmpty() || s.wrap) {
			align = QStringLiteral("<alignment") + (h.isEmpty() ? QString() : QStringLiteral(" horizontal=\"%1\"").arg(h))
				+ (v.isEmpty() ? QString() : QStringLiteral(" vertical=\"%1\"").arg(v)) + (s.wrap ? QStringLiteral(" wrapText=\"1\"") : QString()) + QStringLiteral("/>");
		}
		xfs += QStringLiteral("<xf numFmtId=\"%1\" fontId=\"%2\" fillId=\"%3\" borderId=\"%4\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\"%5>%6</xf>")
				   .arg(formatId(s.numberFormat))
				   .arg(i)
				   .arg(fill)
				   .arg(s.borders ? 1 : 0)
				   .arg(align.isEmpty() ? QString() : QStringLiteral(" applyAlignment=\"1\""), align.isEmpty() ? QString() : align);
	}
	QString numFmts;
	for (int i = 0; i < customFormats.size(); ++i) {
		numFmts += QStringLiteral("<numFmt numFmtId=\"%1\" formatCode=\"%2\"/>").arg(164 + i).arg(escXml(customFormats[i]));
	}
	const QString styles = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">")
		+ (customFormats.isEmpty() ? QString() : QStringLiteral("<numFmts count=\"%1\">%2</numFmts>").arg(customFormats.size()).arg(numFmts))
		+ QStringLiteral("<fonts count=\"%1\">%2</fonts>").arg(wb.styles.size()).arg(fonts) + QStringLiteral("<fills count=\"%1\">%2</fills>").arg(nextFill).arg(fills)
		+ QStringLiteral("<borders count=\"2\"><border><left/><right/><top/><bottom/><diagonal/></border>"
						 "<border><left style=\"thin\"><color auto=\"1\"/></left><right style=\"thin\"><color auto=\"1\"/></right><top style=\"thin\"><color auto=\"1\"/></top>"
						 "<bottom style=\"thin\"><color auto=\"1\"/></bottom><diagonal/></border></borders>"
						 "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>")
		+ QStringLiteral("<cellXfs count=\"%1\">%2</cellXfs>").arg(wb.styles.size()).arg(xfs)
		+ QStringLiteral("<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>");
	zip.add(QStringLiteral("xl/styles.xml"), styles.toUtf8());

	QStringList sharedList;
	QHash<QString, int> sharedIndex;
	for (int si = 0; si < wb.sheets.size(); ++si) {
		const Sheet &sheet = wb.sheets[si];
		QList<quint64> keys = sheet.cells.keys();
		std::sort(keys.begin(), keys.end());
		const QRect used = sheet.usedRange();
		QString xml = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
									 "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">");
		xml += QStringLiteral("<dimension ref=\"%1\"/>").arg(used.isValid() ? rangeName(used) : QStringLiteral("A1"));
		xml += QStringLiteral("<sheetViews><sheetView workbookViewId=\"0\"%1>").arg(si == wb.active ? QStringLiteral(" tabSelected=\"1\"") : QString());
		if (sheet.frozenRows > 0 || sheet.frozenCols > 0) {
			xml += QStringLiteral("<pane xSplit=\"%1\" ySplit=\"%2\" topLeftCell=\"%3\" activePane=\"bottomRight\" state=\"frozen\"/>")
					   .arg(sheet.frozenCols)
					   .arg(sheet.frozenRows)
					   .arg(cellName(sheet.frozenRows, sheet.frozenCols));
		}
		xml += QStringLiteral("</sheetView></sheetViews><sheetFormatPr defaultRowHeight=\"15\"/>");
		if (!sheet.colWidths.isEmpty()) {
			QList<int> cols = sheet.colWidths.keys();
			std::sort(cols.begin(), cols.end());
			xml += QStringLiteral("<cols>");
			for (int c : cols) {
				xml += QStringLiteral("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>").arg(c + 1).arg(qMax(0.0, (sheet.colWidths.value(c) - 5) / 7.0), 0, 'f', 2);
			}
			xml += QStringLiteral("</cols>");
		}
		xml += QStringLiteral("<sheetData>");
		int currentRow = -1;
		QSet<int> rowsWithCells;
		for (quint64 k : keys) {
			rowsWithCells.insert(int(k >> 32));
		}
		QList<int> extraRows; // hidden or sized rows without cells
		for (int r : sheet.hiddenRows) {
			if (!rowsWithCells.contains(r)) extraRows << r;
		}
		for (auto it = sheet.rowHeights.cbegin(); it != sheet.rowHeights.cend(); ++it) {
			if (!rowsWithCells.contains(it.key()) && !extraRows.contains(it.key())) extraRows << it.key();
		}
		const auto rowOpen = [&](int r) {
			QString attrs = QStringLiteral(" r=\"%1\"").arg(r + 1);
			if (sheet.hiddenRows.contains(r)) attrs += QStringLiteral(" hidden=\"1\"");
			if (sheet.rowHeights.contains(r)) attrs += QStringLiteral(" ht=\"%1\" customHeight=\"1\"").arg(sheet.rowHeights.value(r) * 72.0 / 96, 0, 'f', 2);
			return QStringLiteral("<row") + attrs + QLatin1Char('>');
		};
		for (quint64 k : keys) {
			const Cell &c = sheet.cells[k];
			if (c.input.isEmpty() && c.style == 0) {
				continue;
			}
			const int r = int(k >> 32), col = int(k & 0xffffffff);
			if (r != currentRow) {
				if (currentRow >= 0) {
					xml += QStringLiteral("</row>");
				}
				xml += rowOpen(r);
				currentRow = r;
			}
			const QString ref = cellName(r, col);
			const QString s = c.style ? QStringLiteral(" s=\"%1\"").arg(c.style) : QString();
			if (c.isFormula()) {
				const QString f = escXml(c.input.mid(1));
				switch (c.value.type) {
				case Value::Number: xml += QStringLiteral("<c r=\"%1\"%2><f>%3</f><v>%4</v></c>").arg(ref, s, f, QString::number(c.value.number, 'g', 17)); break;
				case Value::Text: xml += QStringLiteral("<c r=\"%1\"%2 t=\"str\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, escXml(c.value.text)); break;
				case Value::Bool: xml += QStringLiteral("<c r=\"%1\"%2 t=\"b\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, c.value.number ? QStringLiteral("1") : QStringLiteral("0")); break;
				case Value::Error: xml += QStringLiteral("<c r=\"%1\"%2 t=\"e\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, escXml(c.value.text)); break;
				case Value::Empty: xml += QStringLiteral("<c r=\"%1\"%2><f>%3</f></c>").arg(ref, s, f); break;
				}
				continue;
			}
			switch (c.value.type) {
			case Value::Number:
				xml += QStringLiteral("<c r=\"%1\"%2><v>%3</v></c>").arg(ref, s, QString::number(c.value.number, 'g', 17));
				break;
			case Value::Text: {
				auto it = sharedIndex.find(c.value.text);
				if (it == sharedIndex.end()) {
					it = sharedIndex.insert(c.value.text, int(sharedList.size()));
					sharedList << c.value.text;
				}
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"s\"><v>%3</v></c>").arg(ref, s).arg(it.value());
				break;
			}
			case Value::Bool:
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"b\"><v>%3</v></c>").arg(ref, s, c.value.number ? QStringLiteral("1") : QStringLiteral("0"));
				break;
			case Value::Error:
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"e\"><v>%3</v></c>").arg(ref, s, escXml(c.value.text));
				break;
			case Value::Empty:
				xml += QStringLiteral("<c r=\"%1\"%2/>").arg(ref, s);
				break;
			}
		}
		if (currentRow >= 0) {
			xml += QStringLiteral("</row>");
		}
		std::sort(extraRows.begin(), extraRows.end());
		// Rows must be in order: rebuild when extra rows exist (rare: hidden empty rows).
		if (!extraRows.isEmpty()) {
			QString data = xml.mid(xml.indexOf(QLatin1String("<sheetData>")) + 11);
			xml.truncate(xml.indexOf(QLatin1String("<sheetData>")) + 11);
			static const QRegularExpression rowRe(QStringLiteral("<row r=\"(\\d+)\"[^>]*>.*?</row>"));
			QMap<int, QString> rowsXml;
			auto it = rowRe.globalMatch(data);
			while (it.hasNext()) {
				const auto m = it.next();
				rowsXml.insert(m.captured(1).toInt() - 1, m.captured(0));
			}
			for (int r : extraRows) {
				rowsXml.insert(r, rowOpen(r) + QStringLiteral("</row>"));
			}
			for (const QString &rx : rowsXml) {
				xml += rx;
			}
		}
		xml += QStringLiteral("</sheetData>");
		if (!sheet.merges.isEmpty()) {
			xml += QStringLiteral("<mergeCells count=\"%1\">").arg(sheet.merges.size());
			for (const QRect &m : sheet.merges) {
				xml += QStringLiteral("<mergeCell ref=\"%1\"/>").arg(rangeName(m));
			}
			xml += QStringLiteral("</mergeCells>");
		}
		xml += QStringLiteral("<pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/></worksheet>");
		zip.add(QStringLiteral("xl/worksheets/sheet%1.xml").arg(si + 1), xml.toUtf8());
	}
	QString sst = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<sst xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" count=\"%1\" uniqueCount=\"%1\">")
					  .arg(sharedList.size());
	for (const QString &s : sharedList) {
		const bool space = s.startsWith(QLatin1Char(' ')) || s.endsWith(QLatin1Char(' ')) || s.contains(QLatin1Char('\n'));
		sst += QStringLiteral("<si><t%1>%2</t></si>").arg(space ? QStringLiteral(" xml:space=\"preserve\"") : QString(), escXml(s));
	}
	sst += QStringLiteral("</sst>");
	zip.add(QStringLiteral("xl/sharedStrings.xml"), sst.toUtf8());
	return zip.finish();
}

bool open(const QString &path, Workbook *wb, QStringList *warnings, bool *nativeSave, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	*nativeSave = false;
	if (suffix == QLatin1String("xlsx") || suffix == QLatin1String("xlsm")) {
		*nativeSave = suffix == QLatin1String("xlsx");
		if (suffix == QLatin1String("xlsm")) {
			*warnings << QStringLiteral("Macros are not run and are not kept");
		}
		return readXlsx(path, wb, warnings, error);
	}
	if (suffix == QLatin1String("xls")) {
		QList<Office::Sheet> sheets;
		if (!Office::readXls(path, &sheets, error)) {
			return false;
		}
		Workbook out;
		out.sheets.clear();
		for (const Office::Sheet &s : sheets) {
			Sheet sheet;
			sheet.name = s.name;
			for (int r = 0; r < s.rows.size(); ++r) {
				for (int c = 0; c < s.rows[r].size(); ++c) {
					if (!s.rows[r][c].isEmpty()) {
						Cell cell;
						cell.value = parseInput(s.rows[r][c]);
						cell.input = cell.value.type == Value::Text && parseInput(cell.value.text).type != Value::Text ? QLatin1Char('\'') + s.rows[r][c] : s.rows[r][c];
						if (cell.input.startsWith(QLatin1Char('='))) {
							cell.input.prepend(QLatin1Char('\''));
						}
						sheet.cells.insert(key(r, c), cell);
					}
				}
			}
			out.sheets << sheet;
		}
		*warnings << QStringLiteral("Excel 97–2003 files keep values only (formulas are read as their last results)");
		*wb = out;
		return true;
	}
	if (suffix == QLatin1String("csv") || suffix == QLatin1String("tsv") || suffix == QLatin1String("tab")) {
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			*error = f.errorString();
			return false;
		}
		if (f.size() > 256LL * 1024 * 1024) {
			*error = QStringLiteral("The file is larger than 256 MB");
			return false;
		}
		const QByteArray data = f.readAll();
		QChar sep = suffix == QLatin1String("csv") ? QLatin1Char(',') : QLatin1Char('\t');
		if (suffix == QLatin1String("csv")) {
			// European files use ";" when "," is the decimal mark.
			const QByteArray firstLine = data.left(data.indexOf('\n'));
			if (firstLine.count(';') > firstLine.count(',')) {
				sep = QLatin1Char(';');
			}
		}
		Workbook out = makeNew();
		out.sheets[0].name = QFileInfo(path).completeBaseName().left(31);
		if (!readCsv(data, sep, &out.sheets[0])) {
			*warnings << QStringLiteral("Only the first %1 rows were read").arg(kMaxRows);
		}
		*nativeSave = true;
		*wb = out;
		return true;
	}
	*error = QStringLiteral("RYTE cannot open .%1 spreadsheets").arg(suffix);
	return false;
}

bool save(const QString &path, const Workbook &wb, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	QByteArray data;
	if (suffix == QLatin1String("csv")) {
		data = QByteArray("\xEF\xBB\xBF") + toCsv(wb.sheets.value(wb.active), QLatin1Char(','));
	} else if (suffix == QLatin1String("tsv") || suffix == QLatin1String("tab")) {
		data = toCsv(wb.sheets.value(wb.active), QLatin1Char('\t'));
	} else if (suffix == QLatin1String("xlsx")) {
		data = toXlsx(wb);
	} else {
		*error = QStringLiteral("RYTE cannot write .%1 files (save as XLSX, CSV or TSV)").arg(suffix);
		return false;
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

} // namespace Sheets
