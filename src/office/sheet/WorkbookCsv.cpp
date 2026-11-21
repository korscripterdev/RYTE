// Workbooks › CSV and TSV in and out.
#include "office/sheet/Workbook.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace Sheets {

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

} // namespace Sheets
