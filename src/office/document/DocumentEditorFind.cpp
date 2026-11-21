// Document editor › find and replace.
#include "office/document/DocumentEditor.h"

#include "office/common/EditorKit.h"
#include "office/document/DocumentEditorParts.h"
#include "office/document/DocxIO.h"

#include <QLabel>
#include <QLineEdit>
#include <QTextCursor>
#include <QTextDocument>

#include <cmath>
#include <memory>

using namespace DocParts;

void DocumentEditor::findNext(bool backwards)
{
	if (m_find->text().isEmpty()) {
		return;
	}
	QTextDocument::FindFlags flags;
	if (backwards) {
		flags |= QTextDocument::FindBackward;
	}
	if (!m_edit->find(m_find->text(), flags)) {
		QTextCursor c = m_edit->textCursor();
		c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
		m_edit->setTextCursor(c);
		if (!m_edit->find(m_find->text(), flags)) {
			m_status->setText(tr("\"%1\" was not found").arg(m_find->text()));
		}
	}
}

void DocumentEditor::replaceOne()
{
	QTextCursor c = m_edit->textCursor();
	if (c.hasSelection() && c.selectedText() == m_find->text()) {
		c.insertText(m_replace->text());
	}
	findNext(false);
}

void DocumentEditor::replaceAll()
{
	if (m_find->text().isEmpty()) {
		return;
	}
	QTextCursor c(m_edit->document());
	c.beginEditBlock();
	int n = 0;
	QTextCursor hit = m_edit->document()->find(m_find->text(), 0);
	while (!hit.isNull()) {
		hit.insertText(m_replace->text());
		++n;
		hit = m_edit->document()->find(m_find->text(), hit);
	}
	c.endEditBlock();
	m_status->setText(tr("Replaced %n time(s)", nullptr, n));
}
