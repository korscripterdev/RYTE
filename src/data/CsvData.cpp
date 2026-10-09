#include "data/CsvData.h"

CsvData CsvData::parse(const QString &text, QChar delimiter, int maxRows)
{
	CsvData data;
	QList<Field> row;
	Field field;
	QString value;
	int line = 0;
	int rowLine = 0;
	int i = 0;
	const int n = int(text.size());
	field.start = 0;
	bool inQuotes = false;
	bool quoted = false;
	const auto endField = [&](int end) {
		field.text = value;
		field.end = end;
		row << field;
		value.clear();
		quoted = false;
	};
	const auto endRow = [&] {
		data.rows << row;
		data.lines << rowLine;
		data.columns = qMax(data.columns, int(row.size()));
		row.clear();
	};
	while (i < n) {
		const QChar ch = text.at(i);
		if (inQuotes) {
			if (ch == QLatin1Char('"')) {
				if (i + 1 < n && text.at(i + 1) == QLatin1Char('"')) {
					value += QLatin1Char('"');
					i += 2;
					continue;
				}
				inQuotes = false;
				++i;
				continue;
			}
			if (ch == QLatin1Char('\n')) {
				++line;
			}
			value += ch;
			++i;
			continue;
		}
		if (ch == QLatin1Char('"') && value.trimmed().isEmpty() && !quoted) {
			inQuotes = true;
			quoted = true;
			value.clear();
			++i;
			continue;
		}
		if (ch == delimiter) {
			endField(i);
			field.start = i + 1;
			++i;
			continue;
		}
		if (ch == QLatin1Char('\r') && i + 1 < n && text.at(i + 1) == QLatin1Char('\n')) {
			++i;
			continue;
		}
		if (ch == QLatin1Char('\n')) {
			// A Windows line ending's \r is not part of the last field.
			endField(i > field.start && text.at(i - 1) == QLatin1Char('\r') ? i - 1 : i);
			endRow();
			++line;
			rowLine = line;
			field.start = i + 1;
			++i;
			if (data.rows.size() >= maxRows) {
				return data;
			}
			continue;
		}
		value += ch;
		++i;
	}
	// The last row (unless the text ends with a line break).
	if (!value.isEmpty() || !row.isEmpty() || quoted) {
		endField(n);
		endRow();
	}
	return data;
}

QChar CsvData::guessDelimiter(const QString &text, const QString &suffix)
{
	if (suffix == QLatin1String("tsv") || suffix == QLatin1String("tab")) {
		return QLatin1Char('\t');
	}
	// The candidate that splits the first lines into the same number of fields (more than one).
	const QStringList lines = text.left(20000).split(QLatin1Char('\n')).mid(0, 20);
	QChar best = QLatin1Char(',');
	int bestScore = -1;
	for (const QChar candidate : { QLatin1Char(','), QLatin1Char('\t'), QLatin1Char(';'), QLatin1Char('|') }) {
		int first = -1;
		int consistent = 0;
		for (const QString &l : lines) {
			if (l.trimmed().isEmpty()) {
				continue;
			}
			const int count = int(l.count(candidate));
			if (first < 0) {
				first = count;
			}
			consistent += count > 0 && count == first;
		}
		const int score = first > 0 ? consistent * 100 + first : -1;
		if (score > bestScore) {
			bestScore = score;
			best = candidate;
		}
	}
	return best;
}

QString CsvData::quoted(const QString &value, QChar delimiter)
{
	if (value.contains(delimiter) || value.contains(QLatin1Char('"')) || value.contains(QLatin1Char('\n')) || value != value.trimmed()) {
		return QLatin1Char('"') + QString(value).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
	}
	return value;
}
