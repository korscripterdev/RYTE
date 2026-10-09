#pragma once

#include <QChar>
#include <QList>
#include <QString>

// The rows and fields of a CSV / TSV document, with where each field sits in the text so an
// edited cell replaces only its own characters.
struct CsvData
{
	struct Field
	{
		QString text;
		int start = 0; // document positions of the field as written (quotes included)
		int end = 0;
	};
	QList<QList<Field>> rows;
	QList<int> lines; // first line of each row (rows may span lines inside quotes)
	int columns = 0;
	static CsvData parse(const QString &text, QChar delimiter, int maxRows);
	static QChar guessDelimiter(const QString &text, const QString &suffix);
	static QString quoted(const QString &value, QChar delimiter);
};
