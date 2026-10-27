// Korean typing helpers: word moves that stop before a particle (조사), double click without the
// particle, text typed with the wrong keyboard layout ("dkssud" ↔ "안녕"), and Markdown
// punctuation (... → …, straight quotes → “ ” ‘ ’).
#include "editor/CodeEditor.h"

#include "core/Hangul.h"
#include "core/Settings.h"
#include "editor/Languages.h"

#include <QKeyEvent>
#include <QTextBlock>

namespace {

// The run of Hangul syllables in text that contains index (or ends right before it when before is set).
bool hangulRun(const QString &text, int index, int *start, int *end)
{
	if (index < 0 || index >= text.size() || !Hangul::isSyllable(text[index])) {
		return false;
	}
	int s = index;
	int e = index + 1;
	while (s > 0 && Hangul::isSyllable(text[s - 1])) {
		--s;
	}
	while (e < text.size() && Hangul::isSyllable(text[e])) {
		++e;
	}
	*start = s;
	*end = e;
	return true;
}

} // namespace

bool CodeEditor::hangulWordMove(bool forward, bool select)
{
	QTextCursor c = textCursor();
	const QTextBlock block = c.block();
	const QString text = block.text();
	const int at = c.positionInBlock();
	int start = 0;
	int end = 0;
	if (!hangulRun(text, forward ? at : at - 1, &start, &end)) {
		return false;
	}
	const int stemEnd = end - Hangul::particleLength(text.mid(start, end - start));
	int target = -1;
	if (forward) {
		target = at < stemEnd ? stemEnd : end;
	} else {
		target = (stemEnd < end && at > stemEnd) ? stemEnd : start;
	}
	if (target == at) {
		return false;
	}
	c.setPosition(block.position() + target, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
	setTextCursor(c);
	return true;
}

void CodeEditor::trimParticleFromSelection()
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		return;
	}
	const QString word = c.selectedText();
	const int particle = Hangul::particleLength(word);
	if (particle <= 0) {
		return;
	}
	const int start = c.selectionStart();
	c.setPosition(start);
	c.setPosition(start + int(word.size()) - particle, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

QString CodeEditor::selectionOrWord(QTextCursor *range) const
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		// The word that ends at the caret (just typed), else the word around it.
		const QString text = c.block().text();
		int start = c.positionInBlock();
		int end = start;
		while (start > 0 && (text[start - 1].isLetterOrNumber() || text[start - 1] == QLatin1Char('_'))) {
			--start;
		}
		while (end < text.size() && (text[end].isLetterOrNumber() || text[end] == QLatin1Char('_'))) {
			++end;
		}
		c.setPosition(c.block().position() + start);
		c.setPosition(c.block().position() + end, QTextCursor::KeepAnchor);
	}
	if (range) {
		*range = c;
	}
	return c.selectedText();
}

bool CodeEditor::convertKeyboardLayout()
{
	if (isReadOnly()) {
		return false;
	}
	QTextCursor range;
	const QString text = selectionOrWord(&range);
	if (text.trimmed().isEmpty()) {
		return false;
	}
	const QString converted = Hangul::hasHangul(text) ? Hangul::toQwerty(text) : Hangul::fromQwerty(text);
	if (converted == text) {
		return false;
	}
	const int start = range.selectionStart();
	range.beginEditBlock();
	range.insertText(converted);
	range.endEditBlock();
	range.setPosition(start);
	range.setPosition(start + int(converted.size()), QTextCursor::KeepAnchor);
	setTextCursor(range);
	return true;
}

bool CodeEditor::markdownPunctuation(QKeyEvent *event)
{
	if (!m_lang || m_lang->id != QLatin1String("markdown") || isReadOnly() || !Settings::boolValue("markdown.smartPunctuation")
		|| (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
		return false;
	}
	const QString typed = event->text();
	if (typed != QLatin1String(".") && typed != QLatin1String("\"") && typed != QLatin1String("'")) {
		return false;
	}
	QTextCursor c = textCursor();
	if (c.hasSelection()) {
		return false;
	}
	const QString line = c.block().text();
	const int at = c.positionInBlock();
	// Not in code: indented blocks, `spans` and ``` fences stay as typed.
	if (line.startsWith(QLatin1Char('\t')) || line.startsWith(QStringLiteral("    ")) || line.left(at).count(QLatin1Char('`')) % 2 == 1) {
		return false;
	}
	int fences = 0;
	int scanned = 0;
	for (QTextBlock b = c.block().previous(); b.isValid() && scanned < 2000; b = b.previous(), ++scanned) {
		if (b.text().trimmed().startsWith(QStringLiteral("```")) || b.text().trimmed().startsWith(QStringLiteral("~~~"))) {
			++fences;
		}
	}
	if (fences % 2 == 1) {
		return false;
	}
	if (typed == QLatin1String(".")) {
		if (at >= 2 && line.mid(at - 2, 2) == QLatin1String("..")) {
			c.beginEditBlock();
			c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, 2);
			c.insertText(QStringLiteral("…"));
			c.endEditBlock();
			setTextCursor(c);
			return true;
		}
		return false;
	}
	// Opening after a space, a bracket or the line start; closing after a letter.
	const QChar before = at > 0 ? line[at - 1] : QChar(QLatin1Char(' '));
	const bool opening = before.isSpace() || QStringLiteral("([{<“‘—–-").contains(before);
	QString mark;
	if (typed == QLatin1String("\"")) {
		mark = opening ? QStringLiteral("“") : QStringLiteral("”");
	} else {
		mark = opening ? QStringLiteral("‘") : QStringLiteral("’");
	}
	c.insertText(mark);
	setTextCursor(c);
	return true;
}
