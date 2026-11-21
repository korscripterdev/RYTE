// Document editor › tables, pictures and links.
#include "office/document/DocumentEditor.h"

#include "office/common/EditorKit.h"
#include "office/document/DocumentEditorParts.h"
#include "office/document/DocxIO.h"

#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>
#include <QUrl>

#include <cmath>
#include <memory>

using namespace DocParts;

void DocumentEditor::insertTable()
{
	QList<EditorKit::Field> fields { { tr("Rows"), 3, 1, 500 }, { tr("Columns"), 3, 1, 63 } };
	if (!EditorKit::askNumbers(this, tr("Insert Table"), fields)) {
		return;
	}
	QTextTableFormat tf;
	tf.setBorder(1);
	tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
	tf.setBorderBrush(QColor(0x99, 0x99, 0x99));
	tf.setBorderCollapse(true);
	tf.setCellPadding(4);
	tf.setCellSpacing(0);
	tf.setWidth(QTextLength(QTextLength::PercentageLength, 100));
	m_edit->textCursor().insertTable(int(fields[0].value), int(fields[1].value), tf);
}

void DocumentEditor::insertImage()
{
	const QString file = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QFileInfo(m_path).absolutePath(), tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.svg)"));
	if (file.isEmpty()) {
		return;
	}
	QImageReader reader(file);
	const QImage image = reader.read();
	if (image.isNull()) {
		EditorKit::showError(this, tr("Insert Picture"), reader.errorString());
		return;
	}
	const QString name = QStringLiteral("docx-media/%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(QFileInfo(file).fileName());
	m_edit->document()->addResource(QTextDocument::ImageResource, QUrl(name), image);
	QTextImageFormat f;
	f.setName(name);
	const double maxWidth = DocPageEdit::kPageWidth - 2 * DocPageEdit::kMargin;
	const double scale = image.width() > maxWidth ? maxWidth / image.width() : 1.0;
	f.setWidth(image.width() * scale);
	f.setHeight(image.height() * scale);
	m_edit->textCursor().insertImage(f);
}

void DocumentEditor::insertLink()
{
	QTextCursor c = m_edit->textCursor();
	bool ok = false;
	const QString url = QInputDialog::getText(this, tr("Insert Link"), tr("Address (https://…)"), QLineEdit::Normal, c.charFormat().anchorHref(), &ok).trimmed();
	if (!ok) {
		return;
	}
	QTextCharFormat f;
	if (url.isEmpty()) {
		f.setAnchor(false);
		f.setAnchorHref(QString());
		f.setFontUnderline(false);
		f.setForeground(QBrush());
	} else {
		f.setAnchor(true);
		f.setAnchorHref(url);
		f.setFontUnderline(true);
		f.setForeground(QColor(0x05, 0x63, 0xc1));
	}
	if (!c.hasSelection()) {
		c.insertText(url, f);
		return;
	}
	c.mergeCharFormat(f);
}

void DocumentEditor::tableCommand(const QString &command)
{
	QTextCursor c = m_edit->textCursor();
	QTextTable *table = c.currentTable();
	if (!table) {
		m_status->setText(tr("Put the cursor in a table first"));
		return;
	}
	const QTextTableCell cell = table->cellAt(c);
	if (command == QLatin1String("rowAbove")) {
		table->insertRows(cell.row(), 1);
	} else if (command == QLatin1String("rowBelow")) {
		table->insertRows(cell.row() + cell.rowSpan(), 1);
	} else if (command == QLatin1String("colLeft")) {
		table->insertColumns(cell.column(), 1);
	} else if (command == QLatin1String("colRight")) {
		table->insertColumns(cell.column() + cell.columnSpan(), 1);
	} else if (command == QLatin1String("deleteRow")) {
		table->rows() > 1 ? table->removeRows(cell.row(), 1) : table->removeRows(0, table->rows());
	} else if (command == QLatin1String("deleteCol")) {
		table->columns() > 1 ? table->removeColumns(cell.column(), 1) : table->removeColumns(0, table->columns());
	} else if (command == QLatin1String("deleteTable")) {
		table->removeRows(0, table->rows());
	} else if (command == QLatin1String("merge")) {
		table->mergeCells(c);
	} else if (command == QLatin1String("split")) {
		table->splitCell(cell.row(), cell.column(), 1, 1);
	} else if (command == QLatin1String("color")) {
		const QColor color = EditorKit::pickColor(this, cell.format().background().color(), tr("Cell Colour"));
		if (color.isValid()) {
			int r0, c0, nr, nc;
			c.selectedTableCells(&r0, &nr, &c0, &nc);
			if (nr <= 0) {
				r0 = cell.row();
				c0 = cell.column();
				nr = nc = 1;
			}
			for (int r = r0; r < r0 + nr; ++r) {
				for (int col = c0; col < c0 + nc; ++col) {
					QTextTableCell tc = table->cellAt(r, col);
					QTextCharFormat f = tc.format();
					f.setBackground(color);
					tc.setFormat(f);
				}
			}
		}
	}
}
