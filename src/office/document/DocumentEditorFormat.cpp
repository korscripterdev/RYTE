// Document editor › character and paragraph formatting, lists, indents, the status line.
#include "office/document/DocumentEditor.h"

#include "office/common/EditorKit.h"
#include "office/document/DocumentEditorParts.h"
#include "office/document/DocxIO.h"

#include <QComboBox>
#include <QFontComboBox>
#include <QLabel>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextList>
#include <QToolButton>

#include <cmath>
#include <memory>

using namespace DocParts;

void DocumentEditor::mergeFormat(const QTextCharFormat &format)
{
	QTextCursor c = m_edit->textCursor();
	if (!c.hasSelection()) {
		c.select(QTextCursor::WordUnderCursor);
	}
	c.mergeCharFormat(format);
	m_edit->mergeCurrentCharFormat(format);
	m_edit->setFocus();
}

void DocumentEditor::updateControls()
{
	if (m_updating) {
		return;
	}
	m_updating = true;
	const QTextCharFormat f = m_edit->currentCharFormat();
	m_bold->setChecked(f.fontWeight() >= QFont::DemiBold);
	m_italic->setChecked(f.fontItalic());
	m_underline->setChecked(f.fontUnderline());
	m_strike->setChecked(f.fontStrikeOut());
	const QStringList families = f.fontFamilies().toStringList();
	m_font->setCurrentFont(QFont(families.isEmpty() ? m_edit->document()->defaultFont().family() : families.first()));
	const double pt = f.fontPointSize() > 0 ? f.fontPointSize() : m_edit->document()->defaultFont().pointSizeF();
	m_size->setEditText(QString::number(pt, 'g', 4));
	const int s = m_style->findData(DocxIO::styleOf(m_edit->document(), m_edit->textCursor().position()));
	m_style->setCurrentIndex(qMax(0, s));
	EditorKit::setSwatch(m_color, f.foreground().style() == Qt::NoBrush ? QColor(Qt::black) : f.foreground().color());
	m_updating = false;
}

void DocumentEditor::updateStatus()
{
	const QString text = m_edit->document()->toPlainText();
	static const QRegularExpression words(QStringLiteral("[\\p{L}\\p{N}]+(?:['’][\\p{L}]+)?"));
	int count = 0;
	auto it = words.globalMatch(text);
	while (it.hasNext()) {
		it.next();
		++count;
	}
	// Pages: the laid-out height over the text height of an A4 page (297 mm less margins).
	const double pageText = 1123 - 2 * DocPageEdit::kMargin;
	const int pages = qMax(1, int(std::ceil((m_edit->document()->size().height() - 2 * DocPageEdit::kMargin) / pageText)));
	m_status->setText(tr("%n word(s)", nullptr, count) + QStringLiteral(" · ") + tr("%n character(s)", nullptr, int(text.size())) + QStringLiteral(" · ")
		+ tr("about %n page(s)", nullptr, pages));
}

void DocumentEditor::setList(int style)
{
	QTextCursor c = m_edit->textCursor();
	c.beginEditBlock();
	if (style == 0) {
		if (QTextList *list = c.currentList()) {
			QTextBlock b = m_edit->document()->findBlock(c.selectionStart());
			const QTextBlock last = m_edit->document()->findBlock(c.selectionEnd());
			while (b.isValid()) {
				list->remove(b);
				QTextCursor bc(b);
				QTextBlockFormat f = bc.blockFormat();
				f.setIndent(0);
				bc.setBlockFormat(f);
				if (b == last) {
					break;
				}
				b = b.next();
			}
		}
	} else if (QTextList *list = c.currentList()) {
		QTextListFormat f = list->format();
		f.setStyle(QTextListFormat::Style(style));
		list->setFormat(f);
	} else {
		QTextListFormat f;
		f.setStyle(QTextListFormat::Style(style));
		f.setIndent(1);
		c.createList(f);
	}
	c.endEditBlock();
}

void DocumentEditor::indent(int delta)
{
	QTextCursor c = m_edit->textCursor();
	if (QTextList *list = c.currentList()) {
		QTextListFormat f = list->format();
		const int level = qBound(1, f.indent() + delta, 9);
		if (level == f.indent()) {
			return;
		}
		// A deeper level is a list of its own, as in Word.
		f.setIndent(level);
		const QTextListFormat::Style styles[3] = { QTextListFormat::ListDisc, QTextListFormat::ListCircle, QTextListFormat::ListSquare };
		if (f.style() == QTextListFormat::ListDisc || f.style() == QTextListFormat::ListCircle || f.style() == QTextListFormat::ListSquare) {
			f.setStyle(styles[(level - 1) % 3]);
		}
		c.beginEditBlock();
		list->remove(c.block());
		c.createList(f);
		c.endEditBlock();
		return;
	}
	QTextBlockFormat f = c.blockFormat();
	f.setLeftMargin(qMax(0.0, f.leftMargin() + delta * 48));
	c.setBlockFormat(f);
}
