#include "ui/ReadableBrowser.h"

#include <QResizeEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>

ReadableBrowser::ReadableBrowser(QWidget *parent)
	: QTextBrowser(parent)
{
	setFrameShape(QFrame::NoFrame);
	// Text on the page itself, not on the palette's gray input background.
	viewport()->setAutoFillBackground(false);
	setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; }"));
	document()->setDocumentMargin(24);
}

void ReadableBrowser::setMaxContentWidth(int pixels)
{
	m_maxWidth = pixels;
	updateMargins();
}

void ReadableBrowser::applyReadableFormat()
{
	QTextCursor c(document());
	c.beginEditBlock();
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		QTextBlockFormat f = b.blockFormat();
		const int heading = f.headingLevel();
		if (heading > 0) {
			f.setTopMargin(heading == 1 ? 34 : 22);
			f.setBottomMargin(heading == 1 ? 12 : 8);
			f.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
		} else {
			f.setLineHeight(170, QTextBlockFormat::ProportionalHeight);
			f.setBottomMargin(qMax(f.bottomMargin(), 6.0));
		}
		c.setPosition(b.position());
		c.setBlockFormat(f);
	}
	c.endEditBlock();
}

void ReadableBrowser::resizeEvent(QResizeEvent *event)
{
	QTextBrowser::resizeEvent(event);
	updateMargins();
}

void ReadableBrowser::updateMargins()
{
	// Center a column of at most m_maxWidth pixels.
	const int side = qMax(0, (width() - m_maxWidth) / 2);
	setViewportMargins(side, 0, side, 0);
}

void ReadableBrowser::styleMarkdown(QTextDocument *document, const QColor &codeBackground, const QColor &border, const QColor &muted)
{
	QTextCursor c(document);
	c.beginEditBlock();
	for (QTextBlock b = document->begin(); b.isValid(); b = b.next()) {
		QTextBlockFormat f = b.blockFormat();
		if (f.hasProperty(QTextFormat::BlockCodeFence) || f.nonBreakableLines()) {
			// Fenced code: one shaded box (the background spans the column), tighter lines.
			f.setBackground(codeBackground);
			f.setLineHeight(100, QTextBlockFormat::ProportionalHeight); // more leaves unshaded gaps between lines
			f.setTopMargin(b.previous().blockFormat().background() == QBrush(codeBackground) ? 0 : 6);
			f.setBottomMargin(0);
			c.setPosition(b.position());
			c.setBlockFormat(f);
			QTextCharFormat pad;
			pad.setBackground(codeBackground);
			c.setPosition(b.position());
			c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
			c.mergeCharFormat(pad);
			continue;
		}
		c.setPosition(b.position());
		if (c.currentTable()) {
			// Cells read better without the paragraph spacing applyReadableFormat() adds.
			f.setTopMargin(0);
			f.setBottomMargin(0);
			f.setLineHeight(120, QTextBlockFormat::ProportionalHeight);
			c.setBlockFormat(f);
		}
		if (f.intProperty(QTextFormat::BlockQuoteLevel) > 0) {
			QTextCharFormat quote;
			quote.setForeground(muted);
			c.setPosition(b.position());
			c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
			c.mergeCharFormat(quote);
		}
		// Inline `code`.
		for (auto it = b.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (frag.isValid() && frag.charFormat().fontFixedPitch()) {
				QTextCharFormat code;
				code.setBackground(codeBackground);
				c.setPosition(frag.position());
				c.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
				c.mergeCharFormat(code);
			}
		}
	}
	for (QTextFrame *frame : document->rootFrame()->childFrames()) {
		auto *table = qobject_cast<QTextTable *>(frame);
		if (!table) {
			continue;
		}
		QTextTableFormat tf = table->format();
		tf.setBorder(1);
		tf.setBorderBrush(border);
		tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
		tf.setBorderCollapse(true);
		tf.setCellPadding(6);
		tf.setCellSpacing(0);
		tf.setTopMargin(6);
		tf.setBottomMargin(10);
		table->setFormat(tf);
		// Qt's Markdown reader leaves an empty paragraph before the first cell's text.
		for (int row = 0; row < table->rows(); ++row) {
			for (int col = 0; col < table->columns(); ++col) {
				const QTextTableCell cell = table->cellAt(row, col);
				QTextCursor first = cell.firstCursorPosition();
				if (first.block().text().isEmpty() && first.block() != cell.lastCursorPosition().block()) {
					first.deleteChar();
				}
			}
		}
		for (int col = 0; col < table->columns(); ++col) {
			QTextTableCellFormat header = table->cellAt(0, col).format().toTableCellFormat();
			header.setBackground(codeBackground);
			table->cellAt(0, col).setFormat(header);
			QTextCursor cell = table->cellAt(0, col).firstCursorPosition();
			cell.setPosition(table->cellAt(0, col).lastCursorPosition().position(), QTextCursor::KeepAnchor);
			QTextCharFormat bold;
			bold.setFontWeight(QFont::Bold);
			cell.mergeCharFormat(bold);
		}
	}
	c.endEditBlock();
}
