// Spreadsheet editor › extensions and the AI (Scriptable, kind "sheet").
#include "office/sheet/SheetEditor.h"

#include "office/common/EditorKit.h"
#include "office/sheet/SheetEditorParts.h"

#include <QJsonArray>
#include <QTableView>

#include <climits>
#include <cmath>

using namespace Sheets;
using namespace SheetParts;

QJsonObject SheetEditor::scriptState(const QJsonObject &query) const
{
	QJsonArray names;
	for (const Sheet &s : m_wb.sheets) {
		names.append(s.name);
	}
	int sheet = m_wb.active;
	if (query.contains(QStringLiteral("sheet"))) {
		sheet = qMax(0, m_wb.sheetIndex(query.value(QStringLiteral("sheet")).toString()));
	}
	const Sheet &s = m_wb.sheets[sheet];
	QRect r = s.usedRange();
	if (query.contains(QStringLiteral("range"))) {
		parseRange(query.value(QStringLiteral("range")).toString(), &r);
	}
	QJsonArray values, inputs;
	if (r.isValid() && qint64(r.width()) * r.height() <= 100000) {
		for (int row = r.top(); row <= r.bottom(); ++row) {
			QJsonArray vr, ir;
			for (int c = r.left(); c <= r.right(); ++c) {
				const Cell *cell = s.cell(row, c);
				const Value v = cell ? cell->value : Value();
				vr.append(v.type == Value::Number ? QJsonValue(v.number) : v.type == Value::Bool ? QJsonValue(v.number != 0) : v.type == Value::Empty ? QJsonValue() : QJsonValue(v.text));
				ir.append(cell ? cell->input : QString());
			}
			values.append(vr);
			inputs.append(ir);
		}
	}
	const QModelIndex cur = m_view->currentIndex();
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "sheets", names }, { "sheet", s.name }, { "range", r.isValid() ? rangeName(r) : QString() },
		{ "values", values }, { "inputs", inputs }, { "selection", rangeName(selectedRange()) }, { "current", cur.isValid() ? cellName(cur.row(), cur.column()) : QString() } };
}

// Operations: { "op": "set", "cell": "B2", "value": "=A1*2" }, { "op": "setRange", "range": "A1", "values": [[…]] },
// { "op": "format", "range", "bold"?, "italic"?, "color"?, "fill"?, "numberFormat"?, "align"? }, { "op": "addSheet", "name" },
// { "op": "renameSheet", "from", "to" }, { "op": "insertRows"/"insertColumns"/"deleteRows"/"deleteColumns", "at", "count" },
// { "op": "sort", "range", "column", "ascending" }, { "op": "activate", "sheet" }
bool SheetEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	const QJsonArray ops = operations.value(QStringLiteral("operations")).toArray();
	Workbook wb = m_wb;
	int changed = 0;
	for (const QJsonValue &v : ops) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		Sheet *s = &wb.sheets[wb.active];
		if (o.contains(QStringLiteral("sheet")) && op != QLatin1String("addSheet")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("sheet")).toString());
			if (i < 0) {
				*error = QStringLiteral("No sheet named \"%1\"").arg(o.value(QStringLiteral("sheet")).toString());
				return false;
			}
			s = &wb.sheets[i];
		}
		const auto toInput = [](const QJsonValue &j) {
			if (j.isDouble()) return valueText(Value::num(j.toDouble()));
			if (j.isBool()) return j.toBool() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
			return j.toString();
		};
		if (op == QLatin1String("set")) {
			int row, col;
			if (!parseCell(o.value(QStringLiteral("cell")).toString(), &row, &col)) {
				*error = QStringLiteral("\"%1\" is not a cell").arg(o.value(QStringLiteral("cell")).toString());
				return false;
			}
			Cell &c = s->cells[key(row, col)];
			c.input = toInput(o.value(QStringLiteral("value")));
			c.value = c.isFormula() ? Value() : parseInput(c.input);
		} else if (op == QLatin1String("setRange")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r)) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			const QJsonArray rows = o.value(QStringLiteral("values")).toArray();
			for (int i = 0; i < rows.size(); ++i) {
				const QJsonArray cols = rows[i].toArray();
				for (int k = 0; k < cols.size(); ++k) {
					Cell &c = s->cells[key(r.top() + i, r.left() + k)];
					c.input = toInput(cols[k]);
					c.value = c.isFormula() ? Value() : parseInput(c.input);
				}
			}
		} else if (op == QLatin1String("format")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r) || qint64(r.width()) * r.height() > 1'000'000) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			for (int row = r.top(); row <= r.bottom(); ++row) {
				for (int c = r.left(); c <= r.right(); ++c) {
					Cell &cell = s->cells[key(row, c)];
					Style st = wb.styles.value(cell.style);
					if (o.contains(QStringLiteral("bold"))) st.bold = o.value(QStringLiteral("bold")).toBool();
					if (o.contains(QStringLiteral("italic"))) st.italic = o.value(QStringLiteral("italic")).toBool();
					if (o.contains(QStringLiteral("color"))) st.foreground = QColor(o.value(QStringLiteral("color")).toString());
					if (o.contains(QStringLiteral("fill"))) st.background = QColor(o.value(QStringLiteral("fill")).toString());
					if (o.contains(QStringLiteral("numberFormat"))) st.numberFormat = o.value(QStringLiteral("numberFormat")).toString();
					if (o.contains(QStringLiteral("align"))) st.align = QStringList { QStringLiteral("general"), QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right") }.indexOf(o.value(QStringLiteral("align")).toString());
					st.align = qMax(0, st.align);
					cell.style = wb.styleIndex(st);
				}
			}
		} else if (op == QLatin1String("addSheet")) {
			const QString name = o.value(QStringLiteral("name")).toString().left(31);
			if (name.isEmpty() || wb.sheetIndex(name) >= 0) {
				*error = QStringLiteral("A new sheet needs a name that is not taken");
				return false;
			}
			Sheet ns;
			ns.name = name;
			wb.sheets << ns;
		} else if (op == QLatin1String("renameSheet")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("from")).toString());
			const QString to = o.value(QStringLiteral("to")).toString().left(31);
			if (i < 0 || to.isEmpty() || wb.sheetIndex(to) >= 0) {
				*error = QStringLiteral("Cannot rename the sheet");
				return false;
			}
			wb.sheets[i].name = to;
		} else if (op == QLatin1String("activate")) {
			const int i = wb.sheetIndex(o.value(QStringLiteral("sheet")).toString());
			if (i >= 0) wb.active = i;
		} else if (op == QLatin1String("sort")) {
			QRect r;
			if (!parseRange(o.value(QStringLiteral("range")).toString(), &r)) {
				*error = QStringLiteral("\"%1\" is not a range").arg(o.value(QStringLiteral("range")).toString());
				return false;
			}
			const int col = columnIndex(o.value(QStringLiteral("column")).toString());
			sortRange(*s, r, col < 0 ? r.left() : col, o.value(QStringLiteral("ascending")).toBool(true), o.value(QStringLiteral("header")).toBool(false));
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&wb](Workbook &target) { target = wb; });
	refresh(true);
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
