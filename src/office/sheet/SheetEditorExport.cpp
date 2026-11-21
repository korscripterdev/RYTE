// Spreadsheet editor › exporting and charts.
#include "office/sheet/SheetEditor.h"

#include "office/common/EditorKit.h"
#include "office/sheet/SheetEditorParts.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <climits>
#include <cmath>

using namespace Sheets;
using namespace SheetParts;

void SheetEditor::exportAs()
{
	QString filter;
	const QString path = EditorKit::saveFileName(this, tr("Export Workbook"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".xlsx"),
		tr("Excel Workbook (*.xlsx);;CSV, this sheet (*.csv);;TSV, this sheet (*.tsv);;HTML table, this sheet (*.html)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	if (QFileInfo(path).suffix().compare(QLatin1String("html"), Qt::CaseInsensitive) == 0) {
		const Sheet &s = m_wb.sheets[m_wb.active];
		const QRect used = s.usedRange();
		QString html = QStringLiteral("<!doctype html><meta charset=\"utf-8\"><title>%1</title><table border=\"1\" style=\"border-collapse:collapse\">").arg(s.name.toHtmlEscaped());
		for (int r = used.top(); used.isValid() && r <= used.bottom(); ++r) {
			html += QStringLiteral("<tr>");
			for (int c = 0; c <= used.right(); ++c) {
				const Cell *cell = s.cell(r, c);
				const Style st = m_wb.styles.value(cell ? cell->style : 0);
				QString css;
				if (st.bold) css += QStringLiteral("font-weight:bold;");
				if (st.italic) css += QStringLiteral("font-style:italic;");
				if (st.background.isValid()) css += QStringLiteral("background:%1;").arg(st.background.name());
				if (st.foreground.isValid()) css += QStringLiteral("color:%1;").arg(st.foreground.name());
				if (cell && (st.align == 3 || (st.align == 0 && cell->value.type == Value::Number))) css += QStringLiteral("text-align:right;");
				html += QStringLiteral("<td style=\"%1\">%2</td>").arg(css, cell ? format(cell->value, st.numberFormat).toHtmlEscaped() : QString());
			}
			html += QStringLiteral("</tr>");
		}
		html += QStringLiteral("</table>");
		EditorKit::writeFile(this, path, html.toUtf8());
		return;
	}
	QString error;
	if (!Sheets::save(path, m_wb, &error)) {
		EditorKit::showError(this, tr("Export"), error);
	}
}

void SheetEditor::chart()
{
	const QRect r = selectedRange();
	const Sheet &s = m_wb.sheets[m_wb.active];
	if (r.width() * r.height() < 2) {
		m_status->setText(tr("Select the cells to chart first (labels in the first column or row)"));
		return;
	}
	// Labels: a first column of text; series names: a first row of text.
	const Cell *corner = s.cell(r.top(), r.left());
	const Cell *below = s.cell(r.top() + 1, r.left());
	const bool labelCol = below && below->value.type == Value::Text;
	const Cell *right = s.cell(r.top(), r.left() + 1);
	const bool nameRow = right && right->value.type == Value::Text;
	Q_UNUSED(corner);
	QStringList labels;
	QList<Series> series;
	for (int c = r.left() + (labelCol ? 1 : 0); c <= r.right(); ++c) {
		Series se;
		const Cell *n = s.cell(r.top(), c);
		se.name = nameRow && n ? valueText(n->value) : columnName(c);
		for (int row = r.top() + (nameRow ? 1 : 0); row <= r.bottom(); ++row) {
			const Cell *v = s.cell(row, c);
			se.values << (v && v->value.type == Value::Number ? v->value.number : 0);
		}
		series << se;
	}
	for (int row = r.top() + (nameRow ? 1 : 0); row <= r.bottom(); ++row) {
		const Cell *l = s.cell(row, r.left());
		labels << (labelCol && l ? format(l->value, m_wb.styles.value(l->style).numberFormat) : QString::number(row + 1));
	}
	QDialog d(this);
	d.setWindowTitle(tr("Chart"));
	auto *layout = new QVBoxLayout(&d);
	auto *top = new QHBoxLayout;
	auto *kind = new QComboBox(&d);
	kind->addItems({ tr("Columns"), tr("Lines"), tr("Pie"), tr("Bars") });
	auto *titleEdit = new QLineEdit(&d);
	titleEdit->setPlaceholderText(tr("Chart title"));
	top->addWidget(kind);
	top->addWidget(titleEdit, 1);
	layout->addLayout(top);
	auto *view = new ChartView(labels, series, &d);
	layout->addWidget(view, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &d);
	QPushButton *savePng = buttons->addButton(tr("Save as PNG…"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);
	connect(kind, &QComboBox::currentIndexChanged, &d, [view](int k) {
		view->kind = k;
		view->update();
	});
	connect(titleEdit, &QLineEdit::textChanged, &d, [view](const QString &t) {
		view->title = t;
		view->update();
	});
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	connect(savePng, &QPushButton::clicked, &d, [this, view] {
		const QString path = EditorKit::saveFileName(this, tr("Save Chart"), QStringLiteral("chart.png"), tr("PNG image (*.png)"));
		if (path.isEmpty()) return;
		QImage img(1200, 760, QImage::Format_ARGB32);
		QPainter p(&img);
		view->draw(p, img.rect());
		p.end();
		img.save(path);
	});
	d.resize(820, 520);
	d.exec();
}
