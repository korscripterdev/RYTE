#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// Spreadsheets for the sheet editor: workbooks of sheets of cells, a formula engine with Excel's
// syntax and about 140 of its functions, number formats, and reading / writing XLSX (formulas,
// styles, column widths, merged cells, frozen panes), XLS (values), CSV and TSV.
namespace Sheets {

constexpr int kMaxRows = 1'048'576;
constexpr int kMaxCols = 16'384;

struct Value {
	enum Type { Empty, Number, Text, Bool, Error } type = Empty;
	double number = 0;
	QString text; // Text, or the error code ("#DIV/0!")
	static Value num(double v) { Value r; r.type = Number; r.number = v; return r; }
	static Value str(const QString &s) { Value r; r.type = Text; r.text = s; return r; }
	static Value boolean(bool b) { Value r; r.type = Bool; r.number = b ? 1 : 0; return r; }
	static Value error(const QString &code) { Value r; r.type = Error; r.text = code; return r; }
	bool isError() const { return type == Error; }
	bool operator==(const Value &o) const { return type == o.type && number == o.number && text == o.text; }
};

struct Style {
	bool bold = false, italic = false, underline = false, strike = false, wrap = false;
	QColor foreground; // invalid = default
	QColor background;
	int align = 0;	// 0 general (numbers right, text left), 1 left, 2 centre, 3 right
	int valign = 2; // 0 top, 1 middle, 2 bottom
	double fontSize = 0; // 0 = default
	QString fontFamily;
	QString numberFormat = QStringLiteral("General");
	bool borders = false; // a thin box around the cell
	bool operator==(const Style &o) const;
};

struct Cell {
	QString input; // what was typed: "=SUM(A1:A3)", "12.5", "hello"
	Value value;	// the result (the formula's, or the parsed input)
	int style = 0;	// index into Workbook::styles
	bool isFormula() const { return input.startsWith(QLatin1Char('=')) && input.size() > 1; }
};

inline quint64 key(int row, int col)
{
	return (quint64(quint32(row)) << 32) | quint32(col);
}

struct Sheet {
	QString name;
	QHash<quint64, Cell> cells; // rows and columns from 0
	QHash<int, int> colWidths;	// px; missing = default
	QHash<int, int> rowHeights;
	QList<QRect> merges; // x = column, y = row
	QSet<int> hiddenRows;
	int frozenRows = 0, frozenCols = 0;
	const Cell *cell(int row, int col) const;
	QRect usedRange() const; // empty for an empty sheet
};

struct Workbook {
	QList<Sheet> sheets;
	QList<Style> styles { Style() }; // 0 is the default
	int active = 0;
	int sheetIndex(const QString &name) const; // case-insensitive, -1 when missing
	int styleIndex(const Style &style);		   // finds or adds
};

// Addresses: "A1" ⇄ (0, 0); columns "A".."XFD".
QString columnName(int col);
int columnIndex(const QString &letters); // -1 when not letters
QString cellName(int row, int col);
bool parseCell(const QString &text, int *row, int *col);
// "A1:C3", "B2" or a column / row range; false when not a reference.
bool parseRange(const QString &text, QRect *range);
QString rangeName(const QRect &range);

// Typed input → value: numbers (1,234.5, 12%, 1e3), TRUE/FALSE, dates (2024-03-01) as date serials,
// anything else as text. "'" first keeps the rest as text.
Value parseInput(const QString &input, QString *suggestedFormat = nullptr);

// Formulas.
void recalculate(Workbook &wb); // every formula cell of every sheet
Value evaluate(const Workbook &wb, int sheet, const QString &formula); // "=…" or without "="
QStringList functionNames();
// A formula moved by (rows, cols): relative references follow, $-absolute ones stay. A reference
// pushed off the sheet becomes #REF!.
QString shiftFormula(const QString &formula, int rows, int cols);
// Rows (or columns) inserted (count > 0) or deleted (count < 0) at `at` in `sheet`: every formula of
// the workbook that points there is updated.
void adjustReferences(Workbook &wb, const QString &sheet, bool rows, int at, int count);

// Extension functions: called with evaluated arguments; return a value (or an error value).
using Function = std::function<Value(const QList<Value> &args)>;
void registerFunction(const QString &name, Function fn);
void unregisterFunction(const QString &name);

// Display text of a value in a number format ("0.00", "#,##0", "0%", "yyyy-mm-dd", "$#,##0.00"…).
QString format(const Value &value, const QString &numberFormat);
QString valueText(const Value &value); // General
QStringList builtInFormats();

// Dates as serial numbers of the 1900 system (1 = 1900-01-01, Excel's leap-year bug kept).
double dateSerial(int year, int month, int day);
void serialDate(double serial, int *year, int *month, int *day);

// Sorting rows of a range by one column; ascending numbers before text, blanks last.
void sortRange(Sheet &sheet, const QRect &range, int byColumn, bool ascending, bool hasHeader);

// Files.
bool readXlsx(const QString &path, Workbook *wb, QStringList *warnings, QString *error);
QByteArray toXlsx(const Workbook &wb);
bool readCsv(const QByteArray &data, QChar separator, Sheet *sheet);
QByteArray toCsv(const Sheet &sheet, QChar separator);
// By extension: .xlsx, .xls (values), .csv, .tsv, .ods is not supported.
bool open(const QString &path, Workbook *wb, QStringList *warnings, bool *nativeSave, QString *error);
bool save(const QString &path, const Workbook &wb, QString *error);
Workbook makeNew();

} // namespace Sheets
