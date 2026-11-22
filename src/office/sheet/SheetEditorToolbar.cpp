// Spreadsheet editor › the toolbar and its menus.
#include "office/sheet/SheetEditor.h"

#include "office/common/EditorKit.h"
#include "office/sheet/SheetEditorParts.h"

#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QTableView>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <climits>
#include <cmath>

using namespace Sheets;
using namespace SheetParts;

void SheetEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("Save a copy as XLSX, CSV, TSV or PDF"), [this] { exportAs(); });
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	QToolButton *b = EditorKit::button(bar, QStringLiteral("B"), tr("Bold (Ctrl+B)"), [this] { styleSelection([](Style &s) { s.bold = !s.bold; }); });
	QFont f = b->font();
	f.setBold(true);
	b->setFont(f);
	b = EditorKit::button(bar, QStringLiteral("I"), tr("Italic (Ctrl+I)"), [this] { styleSelection([](Style &s) { s.italic = !s.italic; }); });
	f = b->font();
	f.setItalic(true);
	b->setFont(f);
	b = EditorKit::button(bar, QStringLiteral("U"), tr("Underline (Ctrl+U)"), [this] { styleSelection([](Style &s) { s.underline = !s.underline; }); });
	f = b->font();
	f.setUnderline(true);
	b->setFont(f);
	EditorKit::button(bar, tr("Color"), tr("Text colour"), [this] {
		const QColor c = EditorKit::pickColor(this, Qt::black, tr("Text Colour"));
		if (c.isValid()) styleSelection([c](Style &s) { s.foreground = c; });
	});
	EditorKit::button(bar, tr("Fill"), tr("Cell colour (cancel for none)"), [this] {
		const QColor c = EditorKit::pickColor(this, QColor(255, 242, 204), tr("Cell Colour"));
		styleSelection([c](Style &s) { s.background = c; });
	});
	EditorKit::button(bar, tr("Borders"), tr("Thin borders around the cells (again to remove)"), [this] { styleSelection([](Style &s) { s.borders = !s.borders; }); });
	QMenu *align = EditorKit::menuButton(bar, tr("Align"), tr("Horizontal and vertical alignment, wrapping"));
	EditorKit::add(align, tr("General"), [this] { styleSelection([](Style &s) { s.align = 0; }); });
	EditorKit::add(align, tr("Left"), [this] { styleSelection([](Style &s) { s.align = 1; }); });
	EditorKit::add(align, tr("Centre"), [this] { styleSelection([](Style &s) { s.align = 2; }); });
	EditorKit::add(align, tr("Right"), [this] { styleSelection([](Style &s) { s.align = 3; }); });
	align->addSeparator();
	EditorKit::add(align, tr("Top"), [this] { styleSelection([](Style &s) { s.valign = 0; }); });
	EditorKit::add(align, tr("Middle"), [this] { styleSelection([](Style &s) { s.valign = 1; }); });
	EditorKit::add(align, tr("Bottom"), [this] { styleSelection([](Style &s) { s.valign = 2; }); });
	align->addSeparator();
	EditorKit::add(align, tr("Wrap Text"), [this] { styleSelection([](Style &s) { s.wrap = !s.wrap; }); });
	EditorKit::add(align, tr("Merge Cells"), [this] {
		const QRect r = selectedRange();
		if (r.width() * r.height() <= 1) return;
		edit(tr("Merge"), [r](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int i = int(s.merges.size()) - 1; i >= 0; --i) if (s.merges[i].intersects(r)) s.merges.removeAt(i);
			s.merges << r;
		});
		applyViewState();
	});
	EditorKit::add(align, tr("Unmerge Cells"), [this] {
		const QRect r = selectedRange();
		edit(tr("Unmerge"), [r](Workbook &wb) {
			Sheet &s = wb.sheets[wb.active];
			for (int i = int(s.merges.size()) - 1; i >= 0; --i) if (s.merges[i].intersects(r)) s.merges.removeAt(i);
		});
		applyViewState();
	});
	m_numberFormat = new QComboBox(bar);
	m_numberFormat->setEditable(true);
	m_numberFormat->addItems(builtInFormats());
	m_numberFormat->setToolTip(tr("Number format (type your own, like 0.0\"kg\")"));
	m_numberFormat->setMinimumWidth(110);
	bar->addWidget(m_numberFormat);
	connect(m_numberFormat, &QComboBox::textActivated, this, [this](const QString &fmt) {
		if (!m_updating) styleSelection([fmt](Style &s) { s.numberFormat = fmt.isEmpty() ? QStringLiteral("General") : fmt; });
	});
	const auto decimals = [this](int delta) {
		styleSelection([delta](Style &s) {
			QString f = s.numberFormat == QLatin1String("General") ? QStringLiteral("0") : s.numberFormat;
			const qsizetype dot = f.indexOf(QLatin1Char('.'));
			int places = 0;
			if (dot >= 0) {
				qsizetype k = dot + 1;
				while (k < f.size() && (f[k] == QLatin1Char('0') || f[k] == QLatin1Char('#'))) ++k;
				places = int(k - dot - 1);
				f.remove(dot, places + 1);
			}
			places = qBound(0, places + delta, 15);
			qsizetype end = f.lastIndexOf(QLatin1Char('0'));
			if (end < 0) end = f.size() - 1;
			if (places > 0) f.insert(end + 1, QLatin1Char('.') + QString(places, QLatin1Char('0')));
			s.numberFormat = f;
		});
	};
	EditorKit::button(bar, QStringLiteral(".0←"), tr("Fewer decimals"), [decimals] { decimals(-1); });
	EditorKit::button(bar, QStringLiteral("→.00"), tr("More decimals"), [decimals] { decimals(1); });
	bar->addSeparator();
	QMenu *cells = EditorKit::menuButton(bar, tr("Cells"), tr("Rows, columns, fill"));
	EditorKit::add(cells, tr("Insert Row Above"), [this] { insertRows(true, false); });
	EditorKit::add(cells, tr("Insert Column Left"), [this] { insertRows(false, false); });
	EditorKit::add(cells, tr("Delete Rows"), [this] { insertRows(true, true); });
	EditorKit::add(cells, tr("Delete Columns"), [this] { insertRows(false, true); });
	cells->addSeparator();
	EditorKit::add(cells, tr("Fill Down (Ctrl+D)"), [this] { fill(true); });
	EditorKit::add(cells, tr("Fill Right (Ctrl+R)"), [this] { fill(false); });
	EditorKit::add(cells, tr("Fill Series"), [this] { fillSeries(); });
	cells->addSeparator();
	EditorKit::add(cells, tr("Column Width…"), [this] {
		const QRect r = selectedRange();
		QList<EditorKit::Field> fields { { tr("Width"), double(m_view->columnWidth(r.left())), 10, 2000, 0, tr(" px") } };
		if (!EditorKit::askNumbers(this, tr("Column Width"), fields)) return;
		edit(tr("Column Width"), [r, w = int(fields[0].value)](Workbook &wb) {
			for (int c = r.left(); c <= r.right(); ++c) wb.sheets[wb.active].colWidths.insert(c, w);
		});
		applyViewState();
	});
	EditorKit::add(cells, tr("Freeze Panes Here"), [this] {
		const QModelIndex cur = m_view->currentIndex();
		edit(tr("Freeze Panes"), [cur](Workbook &wb) {
			wb.sheets[wb.active].frozenRows = cur.row();
			wb.sheets[wb.active].frozenCols = cur.column();
		});
		m_status->setText(tr("Panes are frozen in the saved file at %1 (the grid here scrolls as a whole)").arg(cellName(cur.row(), cur.column())));
	});
	QMenu *data = EditorKit::menuButton(bar, tr("Data"), tr("Sum, sort, filter, find"));
	EditorKit::add(data, tr("AutoSum (Alt+=)"), [this] { autoSum(QStringLiteral("SUM")); });
	EditorKit::add(data, tr("Average"), [this] { autoSum(QStringLiteral("AVERAGE")); });
	EditorKit::add(data, tr("Count"), [this] { autoSum(QStringLiteral("COUNT")); });
	EditorKit::add(data, tr("Maximum"), [this] { autoSum(QStringLiteral("MAX")); });
	EditorKit::add(data, tr("Minimum"), [this] { autoSum(QStringLiteral("MIN")); });
	data->addSeparator();
	EditorKit::add(data, tr("Sort A → Z"), [this] { sort(true); });
	EditorKit::add(data, tr("Sort Z → A"), [this] { sort(false); });
	EditorKit::add(data, tr("Filter…"), [this] { filter(); });
	EditorKit::add(data, tr("Show All Rows"), [this] {
		edit(tr("Show All Rows"), [](Workbook &wb) { wb.sheets[wb.active].hiddenRows.clear(); });
		applyViewState();
	});
	data->addSeparator();
	EditorKit::add(data, tr("Find and Replace… (Ctrl+F)"), [this] { findReplace(); });
	EditorKit::button(bar, tr("Chart"), tr("A chart of the selected cells"), [this] { chart(); });
}
