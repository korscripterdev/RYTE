// Spreadsheet editor › working with cells: clipboard, fill, series, AutoSum, rows and columns,
// sort, filter, find and replace.
#include "office/sheet/SheetEditor.h"

#include "office/common/EditorKit.h"
#include "office/sheet/SheetEditorParts.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableView>

#include <climits>
#include <cmath>

using namespace Sheets;
using namespace SheetParts;

void SheetEditor::copy(bool cut)
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	QStringList lines;
	QJsonArray cells;
	for (int row = r.top(); row <= r.bottom(); ++row) {
		QStringList fields;
		for (int c = r.left(); c <= r.right(); ++c) {
			const Cell *cell = s.cell(row, c);
			fields << (cell ? format(cell->value, m_wb.styles.value(cell->style).numberFormat) : QString());
			if (cell) {
				cells.append(QJsonObject { { "r", row - r.top() }, { "c", c - r.left() }, { "input", cell->input }, { "style", cell->style } });
			}
		}
		lines << fields.join(QLatin1Char('\t'));
	}
	auto *mime = new QMimeData;
	mime->setText(lines.join(QLatin1Char('\n')));
	mime->setData(QStringLiteral("application/x-ryte-cells"),
		QJsonDocument(QJsonObject { { "row", r.top() }, { "col", r.left() }, { "rows", r.height() }, { "cols", r.width() }, { "cells", cells } }).toJson(QJsonDocument::Compact));
	QApplication::clipboard()->setMimeData(mime);
	if (cut) {
		edit(tr("Cut"), [r](Workbook &wb) {
			for (int row = r.top(); row <= r.bottom(); ++row)
				for (int c = r.left(); c <= r.right(); ++c) wb.sheets[wb.active].cells.remove(key(row, c));
		});
	}
}

void SheetEditor::paste()
{
	const QMimeData *mime = QApplication::clipboard()->mimeData();
	if (!mime) {
		return;
	}
	const QModelIndex cur = m_view->currentIndex();
	const int row0 = qMax(0, cur.row()), col0 = qMax(0, cur.column());
	if (mime->hasFormat(QStringLiteral("application/x-ryte-cells"))) {
		const QJsonObject o = QJsonDocument::fromJson(mime->data(QStringLiteral("application/x-ryte-cells"))).object();
		const int dr = row0 - o.value(QStringLiteral("row")).toInt(), dc = col0 - o.value(QStringLiteral("col")).toInt();
		const int rows = o.value(QStringLiteral("rows")).toInt(), cols = o.value(QStringLiteral("cols")).toInt();
		const QJsonArray cells = o.value(QStringLiteral("cells")).toArray();
		const int styles = int(m_wb.styles.size());
		edit(tr("Paste"), [=](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int r = 0; r < rows; ++r)
				for (int c = 0; c < cols; ++c) s.cells.remove(key(row0 + r, col0 + c));
			for (const QJsonValue &v : cells) {
				const QJsonObject j = v.toObject();
				Cell cell;
				cell.input = j.value(QStringLiteral("input")).toString();
				if (cell.isFormula()) {
					cell.input = shiftFormula(cell.input, dr, dc);
				} else {
					cell.value = parseInput(cell.input);
				}
				cell.style = qBound(0, j.value(QStringLiteral("style")).toInt(), styles - 1);
				s.cells.insert(key(row0 + j.value(QStringLiteral("r")).toInt(), col0 + j.value(QStringLiteral("c")).toInt()), cell);
			}
		});
		return;
	}
	if (!mime->hasText()) {
		return;
	}
	const QStringList lines = mime->text().split(QRegularExpression(QStringLiteral("\r?\n")));
	edit(tr("Paste"), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		for (int r = 0; r < lines.size(); ++r) {
			if (r == lines.size() - 1 && lines[r].isEmpty()) break;
			const QStringList fields = lines[r].split(QLatin1Char('\t'));
			for (int c = 0; c < fields.size(); ++c) {
				Cell &cell = s.cells[key(row0 + r, col0 + c)];
				cell.input = fields[c];
				cell.value = cell.isFormula() ? Value() : parseInput(fields[c]);
			}
		}
	});
}

void SheetEditor::fill(bool down)
{
	const QRect r = selectedRange();
	if ((down && r.height() < 2) || (!down && r.width() < 2)) {
		return;
	}
	edit(down ? tr("Fill Down") : tr("Fill Right"), [r, down](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		for (int i = 0; i < (down ? r.width() : r.height()); ++i) {
			const int srcRow = down ? r.top() : r.top() + i, srcCol = down ? r.left() + i : r.left();
			const Cell *src = s.cell(srcRow, srcCol);
			const Cell copy = src ? *src : Cell();
			for (int k = 1; k < (down ? r.height() : r.width()); ++k) {
				const int row = down ? srcRow + k : srcRow, col = down ? srcCol : srcCol + k;
				Cell c = copy;
				if (c.isFormula()) c.input = shiftFormula(c.input, down ? k : 0, down ? 0 : k);
				if (c.input.isEmpty() && c.style == 0) s.cells.remove(key(row, col)); else s.cells.insert(key(row, col), c);
			}
		}
	});
}

void SheetEditor::fillSeries()
{
	const QRect r = selectedRange();
	edit(tr("Fill Series"), [r](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		const bool down = r.height() >= r.width();
		for (int i = 0; i < (down ? r.width() : r.height()); ++i) {
			const auto at = [&](int k) { return down ? key(r.top() + k, r.left() + i) : key(r.top() + i, r.left() + k); };
			const Cell *a = s.cells.contains(at(0)) ? &s.cells[at(0)] : nullptr;
			if (!a || a->value.type != Value::Number) continue;
			const double first = a->value.number;
			double step = 1;
			if (s.cells.contains(at(1)) && s.cells[at(1)].value.type == Value::Number) step = s.cells[at(1)].value.number - first;
			const int style = a->style;
			for (int k = 1; k < (down ? r.height() : r.width()); ++k) {
				Cell c;
				c.value = Value::num(first + step * k);
				c.input = valueText(c.value);
				c.style = style;
				s.cells.insert(at(k), c);
			}
		}
	});
}

void SheetEditor::autoSum(const QString &function)
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	if (r.width() == 1 && r.height() == 1) {
		// The numbers right above (or to the left) of the cell.
		int top = r.top() - 1;
		while (top >= 0 && s.cell(top, r.left()) && s.cell(top, r.left())->value.type == Value::Number) --top;
		QString formula;
		if (top < r.top() - 1) {
			formula = QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(r.left(), top + 1), QPoint(r.left(), r.top() - 1))));
		} else {
			int left = r.left() - 1;
			while (left >= 0 && s.cell(r.top(), left) && s.cell(r.top(), left)->value.type == Value::Number) --left;
			formula = left < r.left() - 1 ? QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(left + 1, r.top()), QPoint(r.left() - 1, r.top()))))
										  : QStringLiteral("=%1()").arg(function);
		}
		setInput(r.top(), r.left(), formula);
		return;
	}
	// A range: one result under each column.
	edit(tr("AutoSum"), [r, function](Workbook &wb) {
		for (int c = r.left(); c <= r.right(); ++c) {
			Cell &cell = wb.sheets[wb.active].cells[key(r.bottom() + 1, c)];
			cell.input = QStringLiteral("=%1(%2)").arg(function, rangeName(QRect(QPoint(c, r.top()), QPoint(c, r.bottom()))));
		}
	});
}

void SheetEditor::insertRows(bool rows, bool remove)
{
	const QRect r = selectedRange();
	const int at = rows ? r.top() : r.left();
	const int count = rows ? r.height() : r.width();
	edit(remove ? (rows ? tr("Delete Rows") : tr("Delete Columns")) : (rows ? tr("Insert Rows") : tr("Insert Columns")), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		QHash<quint64, Cell> moved;
		for (auto it = s.cells.cbegin(); it != s.cells.cend(); ++it) {
			int row = int(it.key() >> 32), col = int(it.key() & 0xffffffff);
			int &v = rows ? row : col;
			if (v >= at) {
				if (remove) {
					if (v < at + count) continue;
					v -= count;
				} else {
					v += count;
				}
			}
			moved.insert(key(row, col), it.value());
		}
		s.cells = moved;
		const auto shiftMap = [&](QHash<int, int> &m) {
			QHash<int, int> out;
			for (auto it = m.cbegin(); it != m.cend(); ++it) {
				int k = it.key();
				if (k >= at) {
					if (remove) { if (k < at + count) continue; k -= count; } else k += count;
				}
				out.insert(k, it.value());
			}
			m = out;
		};
		shiftMap(rows ? s.rowHeights : s.colWidths);
		QList<QRect> merges;
		for (QRect m : s.merges) {
			const int start = rows ? m.top() : m.left();
			if (start >= at) {
				if (remove && start < at + count) continue;
				rows ? m.translate(0, remove ? -count : count) : m.translate(remove ? -count : count, 0);
			}
			merges << m;
		}
		s.merges = merges;
		adjustReferences(wb, s.name, rows, at, remove ? -count : count);
	});
	applyViewState();
}

void SheetEditor::sort(bool ascending)
{
	QRect r = selectedRange();
	const int byColumn = m_view->currentIndex().column();
	if (r.width() == 1 && r.height() == 1) {
		r = m_wb.sheets[m_wb.active].usedRange(); // the whole table
	}
	if (!r.isValid()) {
		return;
	}
	// A first row of text over numbers is a header.
	const Sheet &s = m_wb.sheets[m_wb.active];
	const Cell *first = s.cell(r.top(), byColumn);
	const Cell *second = s.cell(r.top() + 1, byColumn);
	const bool header = first && second && first->value.type == Value::Text && second->value.type != Value::Text;
	edit(ascending ? tr("Sort A → Z") : tr("Sort Z → A"), [r, byColumn, ascending, header](Workbook &wb) { sortRange(wb.sheets[wb.active], r, byColumn, ascending, header); });
}

void SheetEditor::filter()
{
	const QRect used = m_wb.sheets[m_wb.active].usedRange();
	if (!used.isValid()) {
		return;
	}
	QDialog d(this);
	d.setWindowTitle(tr("Filter"));
	auto *form = new QFormLayout(&d);
	auto *column = new QComboBox(&d);
	for (int c = used.left(); c <= used.right(); ++c) {
		const Cell *h = m_wb.sheets[m_wb.active].cell(used.top(), c);
		column->addItem(columnName(c) + (h && h->value.type == Value::Text ? QStringLiteral(" — ") + h->value.text : QString()), c);
	}
	column->setCurrentIndex(qMax(0, m_view->currentIndex().column() - used.left()));
	auto *criteria = new QLineEdit(&d);
	criteria->setPlaceholderText(tr(">100, <>done, Seoul*, or a value"));
	auto *header = new QComboBox(&d);
	header->addItems({ tr("The first row is a header"), tr("No header row") });
	form->addRow(tr("Column"), column);
	form->addRow(tr("Show rows where"), criteria);
	form->addRow(QString(), header);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	const int col = column->currentData().toInt();
	const QString crit = criteria->text();
	const int first = used.top() + (header->currentIndex() == 0 ? 1 : 0);
	edit(tr("Filter"), [=](Workbook &wb) {
		Sheet &s = wb.sheets[wb.active];
		s.hiddenRows.clear();
		const QString formula = QStringLiteral("=COUNTIF(%1,\"%2\")").arg(cellName(0, 0), QString(crit).replace(QLatin1Char('"'), QStringLiteral("\"\"")));
		for (int r = first; r <= used.bottom(); ++r) {
			// Each row is tested with COUNTIF against its own cell, the same rules as formulas.
			Workbook probe;
			probe.sheets = { Sheet() };
			const Cell *c = s.cell(r, col);
			if (c) probe.sheets[0].cells.insert(key(0, 0), *c);
			const Value v = evaluate(probe, 0, formula);
			if (!(v.type == Value::Number && v.number > 0)) s.hiddenRows.insert(r);
		}
	});
	applyViewState();
	m_status->setText(tr("%n row(s) hidden by the filter", nullptr, int(m_wb.sheets[m_wb.active].hiddenRows.size())));
}

void SheetEditor::findReplace()
{
	QDialog d(this);
	d.setWindowTitle(tr("Find and Replace"));
	auto *form = new QFormLayout(&d);
	auto *find = new QLineEdit(&d);
	auto *replace = new QLineEdit(&d);
	form->addRow(tr("Find"), find);
	form->addRow(tr("Replace with"), replace);
	auto *buttons = new QDialogButtonBox(&d);
	QPushButton *next = buttons->addButton(tr("Find Next"), QDialogButtonBox::ActionRole);
	QPushButton *all = buttons->addButton(tr("Replace All"), QDialogButtonBox::ActionRole);
	buttons->addButton(QDialogButtonBox::Close);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	connect(next, &QPushButton::clicked, &d, [this, find] {
		const QString needle = find->text();
		if (needle.isEmpty()) return;
		const Sheet &s = m_wb.sheets[m_wb.active];
		QList<quint64> keys = s.cells.keys();
		std::sort(keys.begin(), keys.end());
		const QModelIndex cur = m_view->currentIndex();
		const quint64 from = key(qMax(0, cur.row()), qMax(0, cur.column()));
		for (int pass = 0; pass < 2; ++pass) {
			for (quint64 k : keys) {
				if (pass == 0 && k <= from) continue;
				const Cell &c = s.cells[k];
				if (c.input.contains(needle, Qt::CaseInsensitive) || format(c.value, m_wb.styles.value(c.style).numberFormat).contains(needle, Qt::CaseInsensitive)) {
					m_model->grow(int(k >> 32) + 20, int(k & 0xffffffff) + 4);
					m_view->setCurrentIndex(m_model->index(int(k >> 32), int(k & 0xffffffff)));
					return;
				}
			}
		}
		m_status->setText(tr("\"%1\" was not found").arg(needle));
	});
	connect(all, &QPushButton::clicked, &d, [this, find, replace] {
		const QString needle = find->text(), with = replace->text();
		if (needle.isEmpty()) return;
		int n = 0;
		edit(tr("Replace All"), [&](Workbook &wb) {
			for (Cell &c : wb.sheets[wb.active].cells) {
				if (c.input.contains(needle, Qt::CaseInsensitive)) {
					c.input.replace(needle, with, Qt::CaseInsensitive);
					if (!c.isFormula()) c.value = parseInput(c.input);
					++n;
				}
			}
		});
		m_status->setText(tr("Replaced in %n cell(s)", nullptr, n));
	});
	d.exec();
}
