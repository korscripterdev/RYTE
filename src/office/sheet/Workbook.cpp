#include "office/sheet/Workbook.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>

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

// ---- XLSX -------------------------------------------------------------------------------------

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
