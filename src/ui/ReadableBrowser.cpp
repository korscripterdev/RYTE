#include "ui/ReadableBrowser.h"

#include <QResizeEvent>
#include <QTextBlock>
#include <QTextCursor>

ReadableBrowser::ReadableBrowser(QWidget *parent)
	: QTextBrowser(parent)
{
	setFrameShape(QFrame::NoFrame);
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
