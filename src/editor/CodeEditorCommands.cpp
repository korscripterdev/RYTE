// Line and selection commands of the code editor (Selection / Edit menus).
#include "editor/CodeEditor.h"

#include "editor/Emmet.h"

#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>

namespace {

bool isOpener(QChar c)
{
	return c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{');
}

bool isCloser(QChar c)
{
	return c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}');
}

QChar partner(QChar c)
{
	switch (c.unicode()) {
	case '(': return QLatin1Char(')');
	case '[': return QLatin1Char(']');
	case '{': return QLatin1Char('}');
	case ')': return QLatin1Char('(');
	case ']': return QLatin1Char('[');
	case '}': return QLatin1Char('{');
	default: return QChar();
	}
}

// Splits "fooBar_baz-qux 2D" into foo, Bar, baz, qux, 2D.
QStringList words(const QString &text)
{
	QStringList out;
	QString current;
	for (int i = 0; i < text.size(); ++i) {
		const QChar c = text[i];
		if (c == QLatin1Char('_') || c == QLatin1Char('-') || c.isSpace()) {
			if (!current.isEmpty()) {
				out << current;
			}
			current.clear();
			continue;
		}
		const bool boundary = !current.isEmpty() && c.isUpper()
			&& (current.back().isLower() || current.back().isDigit() || (i + 1 < text.size() && text[i + 1].isLower() && current.back().isUpper()));
		if (boundary) {
			out << current;
			current.clear();
		}
		current += c;
	}
	if (!current.isEmpty()) {
		out << current;
	}
	return out;
}

QString capitalized(const QString &w)
{
	return w.isEmpty() ? w : w.left(1).toUpper() + w.mid(1).toLower();
}

} // namespace

void CodeEditor::transformSelection(int mode)
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		wordUnderCursor(&c);
	}
	QString text = c.selectedText();
	switch (mode) {
	case Upper:
		text = text.toUpper();
		break;
	case Lower:
		text = text.toLower();
		break;
	case Title: {
		bool start = true;
		for (QChar &ch : text) {
			ch = start ? ch.toUpper() : ch.toLower();
			start = !ch.isLetterOrNumber();
		}
		break;
	}
	default: {
		// Identifier styles work word by word on each whitespace-separated token.
		const QStringList tokens = text.split(QLatin1Char(' '));
		QStringList result;
		for (const QString &token : tokens) {
			const QStringList parts = words(token);
			QStringList lower;
			for (const QString &p : parts) {
				lower << p.toLower();
			}
			if (mode == Snake) {
				result << lower.join(QLatin1Char('_'));
			} else if (mode == Kebab) {
				result << lower.join(QLatin1Char('-'));
			} else {
				QString joined;
				for (int i = 0; i < parts.size(); ++i) {
					joined += (mode == Camel && i == 0) ? lower[i] : capitalized(parts[i]);
				}
				result << joined;
			}
		}
		text = result.join(QLatin1Char(' '));
		break;
	}
	}
	const bool forward = c.position() >= c.anchor();
	const int start = c.selectionStart();
	c.insertText(text);
	c.setPosition(forward ? start : start + int(text.size()));
	c.setPosition(forward ? start + int(text.size()) : start, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

void CodeEditor::editSelectedLines(const std::function<QStringList(const QStringList &)> &fn, bool wholeDocumentWithoutSelection)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock first;
	QTextBlock last;
	if (!c.hasSelection() && wholeDocumentWithoutSelection) {
		first = document()->firstBlock();
		last = document()->lastBlock();
	} else {
		first = document()->findBlock(c.selectionStart());
		last = document()->findBlock(c.selectionEnd());
		// A selection ending at the start of a line doesn't include that line.
		if (c.hasSelection() && last != first && c.selectionEnd() == last.position()) {
			last = last.previous();
		}
	}
	QTextCursor sel(document());
	sel.setPosition(first.position());
	sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	const QStringList before = sel.selectedText().split(QChar::ParagraphSeparator);
	const QStringList after = fn(before);
	if (after == before) {
		return;
	}
	const int start = first.position();
	sel.insertText(after.join(QLatin1Char('\n')));
	QTextCursor result(document());
	result.setPosition(start);
	result.setPosition(sel.position(), QTextCursor::KeepAnchor);
	setTextCursor(result);
}

void CodeEditor::sortLines()
{
	editSelectedLines([](QStringList lines) {
		std::stable_sort(lines.begin(), lines.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
		return lines;
	}, false);
}

void CodeEditor::sortLinesDescending()
{
	editSelectedLines([](QStringList lines) {
		std::stable_sort(lines.begin(), lines.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) > 0; });
		return lines;
	}, false);
}

void CodeEditor::reverseLines()
{
	editSelectedLines([](QStringList lines) {
		std::reverse(lines.begin(), lines.end());
		return lines;
	}, true);
}

void CodeEditor::deleteDuplicateLines()
{
	editSelectedLines([](const QStringList &lines) {
		QStringList out;
		QSet<QString> seen;
		for (const QString &line : lines) {
			if (!seen.contains(line)) {
				seen.insert(line);
				out << line;
			}
		}
		return out;
	}, true);
}

void CodeEditor::trimTrailingWhitespace()
{
	static const QRegularExpression trailing(QStringLiteral("[ \\t]+$"));
	editSelectedLines([](QStringList lines) {
		for (QString &line : lines) {
			line.remove(trailing);
		}
		return lines;
	}, true);
}

void CodeEditor::convertIndentation(bool toTabs)
{
	const int tab = qMax(1, m_tabSize);
	editSelectedLines([toTabs, tab](QStringList lines) {
		for (QString &line : lines) {
			int width = 0;
			int i = 0;
			for (; i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t')); ++i) {
				width = line[i] == QLatin1Char('\t') ? (width / tab + 1) * tab : width + 1;
			}
			const QString indent = toTabs ? QString(width / tab, QLatin1Char('\t')) + QString(width % tab, QLatin1Char(' ')) : QString(width, QLatin1Char(' '));
			line = indent + line.mid(i);
		}
		return lines;
	}, true);
	m_insertSpaces = !toTabs;
}

void CodeEditor::joinLines()
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if (first == last) {
		last = first.next(); // no multi-line selection: join with the next line
	}
	if (!last.isValid() || first == last) {
		return;
	}
	c.beginEditBlock();
	QTextCursor edit(document());
	int caret = 0;
	for (int n = last.blockNumber() - first.blockNumber(); n > 0; --n) {
		// Replace the line break and the next line's indentation with one space.
		const QTextBlock line = first;
		edit.setPosition(line.position() + line.length() - 1);
		QString trimmedEnd = line.text();
		while (!trimmedEnd.isEmpty() && trimmedEnd.back().isSpace()) {
			trimmedEnd.chop(1);
		}
		edit.setPosition(line.position() + int(trimmedEnd.size()));
		const QTextBlock next = line.next();
		int skip = 0;
		while (skip < next.text().size() && next.text()[skip].isSpace()) {
			++skip;
		}
		edit.setPosition(next.position() + skip, QTextCursor::KeepAnchor);
		const bool needSpace = !trimmedEnd.isEmpty() && skip < next.text().size();
		edit.insertText(needSpace ? QStringLiteral(" ") : QString());
		caret = edit.position();
	}
	c.endEditBlock();
	QTextCursor result(document());
	result.setPosition(caret);
	setTextCursor(result);
}

void CodeEditor::selectLine()
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		c.movePosition(QTextCursor::StartOfBlock);
	} else {
		const int start = document()->findBlock(c.selectionStart()).position();
		c.setPosition(start);
		c.setPosition(textCursor().selectionEnd(), QTextCursor::KeepAnchor);
		// A selection already ending at a line start grows by the next line.
		if (c.atBlockStart() && c.position() != start) {
			c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
			c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
			setTextCursor(c);
			return;
		}
	}
	c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
	if (!c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor)) {
		c.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
	}
	setTextCursor(c);
}

void CodeEditor::insertLine(bool above)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	const QString indent = lineIndent(c.block());
	c.beginEditBlock();
	if (above) {
		c.movePosition(QTextCursor::StartOfBlock);
		c.insertText(indent + QLatin1Char('\n'));
		c.movePosition(QTextCursor::PreviousBlock);
		c.movePosition(QTextCursor::EndOfBlock);
	} else {
		c.movePosition(QTextCursor::EndOfBlock);
		c.insertText(QLatin1Char('\n') + indent);
	}
	c.endEditBlock();
	setTextCursor(c);
}

void CodeEditor::copyLines(bool up)
{
	if (isReadOnly()) {
		return;
	}
	QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if (c.hasSelection() && last != first && c.selectionEnd() == last.position()) {
		last = last.previous();
	}
	QTextCursor sel(document());
	sel.setPosition(first.position());
	sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	const QString text = sel.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	const int lines = last.blockNumber() - first.blockNumber() + 1;
	const int anchorOffset = c.anchor() - first.position();
	const int posOffset = c.position() - first.position();
	QTextCursor insert(document());
	insert.beginEditBlock();
	insert.setPosition(last.position() + last.length() - 1);
	insert.insertText(QLatin1Char('\n') + text);
	insert.endEditBlock();
	// Copy up keeps the caret on the upper copy, copy down moves it to the lower one.
	const QTextBlock target = up ? first : document()->findBlockByNumber(first.blockNumber() + lines);
	QTextCursor result(document());
	result.setPosition(target.position() + anchorOffset);
	result.setPosition(target.position() + posOffset, QTextCursor::KeepAnchor);
	setTextCursor(result);
}

bool CodeEditor::enclosingBrackets(int start, int end, int *open, int *close) const
{
	const QString text = document()->toPlainText();
	QHash<QChar, int> depth;
	for (int i = start - 1; i >= 0; --i) {
		const QChar ch = text[i];
		if (isCloser(ch)) {
			++depth[partner(ch)];
		} else if (isOpener(ch)) {
			if (depth.value(ch) > 0) {
				--depth[ch];
				continue;
			}
			// Find this opener's match and check that it lies beyond the selection.
			int level = 0;
			for (int j = i + 1; j < text.size(); ++j) {
				if (text[j] == ch) {
					++level;
				} else if (text[j] == partner(ch)) {
					if (level == 0) {
						if (j >= end) {
							*open = i;
							*close = j;
							return true;
						}
						break;
					}
					--level;
				}
			}
		}
	}
	return false;
}

void CodeEditor::expandSelection()
{
	QTextCursor c = textCursor();
	const int s = c.selectionStart();
	const int e = c.selectionEnd();
	const QString text = document()->toPlainText();
	QList<QPair<int, int>> candidates;

	QTextCursor word = c;
	if (!wordUnderCursor(&word).isEmpty()) {
		candidates << qMakePair(word.selectionStart(), word.selectionEnd());
	}
	// Inside and around quotes on the same line.
	const QTextBlock block = document()->findBlock(s);
	if (block == document()->findBlock(e)) {
		const QString line = block.text();
		const int base = block.position();
		for (const QChar q : { QLatin1Char('"'), QLatin1Char('\''), QLatin1Char('`') }) {
			int open = -1;
			for (int i = 0; i < line.size(); ++i) {
				if (line[i] != q || (i > 0 && line[i - 1] == QLatin1Char('\\'))) {
					continue;
				}
				if (open < 0) {
					open = i;
				} else {
					if (base + open < s + 1 && base + i >= e) {
						candidates << qMakePair(base + open + 1, base + i) << qMakePair(base + open, base + i + 1);
					}
					open = -1;
				}
			}
		}
	}
	// Inside and around brackets, outward.
	int from = s;
	int to = e;
	for (int guard = 0; guard < 64; ++guard) {
		int open = 0;
		int close = 0;
		if (!enclosingBrackets(from, to, &open, &close)) {
			break;
		}
		candidates << qMakePair(open + 1, close) << qMakePair(open, close + 1);
		from = open;
		to = close + 1;
	}
	// Line content, whole lines, the document.
	const QTextBlock first = document()->findBlock(s);
	const QTextBlock last = document()->findBlock(e);
	const int indent = int(lineIndent(first).size());
	candidates << qMakePair(first.position() + indent, last.position() + last.length() - 1);
	candidates << qMakePair(first.position(), last.position() + last.length() - 1);
	candidates << qMakePair(0, int(text.size()));

	QPair<int, int> best(-1, -1);
	for (const auto &r : candidates) {
		const bool contains = r.first <= s && r.second >= e && (r.first < s || r.second > e);
		if (contains && (best.first < 0 || r.second - r.first < best.second - best.first)) {
			best = r;
		}
	}
	if (best.first < 0) {
		return;
	}
	// Remember the steps so Shrink can walk back, as long as nothing else changed the selection.
	if (m_expandedSelection != qMakePair(s, e)) {
		m_selectionHistory.clear();
	}
	m_selectionHistory << qMakePair(s, e);
	m_expandedSelection = best;
	QTextCursor result(document());
	result.setPosition(best.first);
	result.setPosition(best.second, QTextCursor::KeepAnchor);
	setTextCursor(result);
}

void CodeEditor::shrinkSelection()
{
	const QTextCursor c = textCursor();
	if (m_selectionHistory.isEmpty() || m_expandedSelection != qMakePair(c.selectionStart(), c.selectionEnd())) {
		m_selectionHistory.clear();
		return;
	}
	const QPair<int, int> previous = m_selectionHistory.takeLast();
	m_expandedSelection = previous;
	QTextCursor result(document());
	result.setPosition(previous.first);
	result.setPosition(previous.second, QTextCursor::KeepAnchor);
	setTextCursor(result);
}

bool CodeEditor::expandEmmet()
{
	const QString id = m_lang ? m_lang->id : QString();
	const bool css = Emmet::isCssLanguage(id);
	if (isReadOnly() || (!css && !Emmet::isHtmlLanguage(id))) {
		return false;
	}
	QTextCursor c = textCursor();
	const QString line = c.block().text();
	const int column = c.positionInBlock();
	// Only at the end of a word: not in the middle of text.
	if (column < line.size() && !line[column].isSpace() && line[column] != QLatin1Char('<')) {
		return false;
	}
	const QString abbreviation = Emmet::abbreviationBefore(line.left(column), css);
	if (abbreviation.isEmpty()) {
		return false;
	}
	const Emmet::Expansion e = css ? Emmet::expandCss(abbreviation) : Emmet::expandHtml(abbreviation, indentUnit(), lineIndent(c.block()));
	if (!e.ok) {
		return false;
	}
	c.beginEditBlock();
	c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, int(abbreviation.size()));
	const int start = c.selectionStart();
	c.insertText(e.text);
	c.endEditBlock();
	c.setPosition(start + e.cursor);
	setTextCursor(c);
	return true;
}

void CodeEditor::jumpToBracket(bool select)
{
	QTextCursor c = textCursor();
	const QString text = document()->toPlainText();
	const int pos = c.position();
	int target = -1;
	// A bracket right after or before the caret jumps to its partner.
	for (const int at : { pos, pos - 1 }) {
		if (at < 0 || at >= text.size()) {
			continue;
		}
		const QChar ch = text[at];
		if (!isOpener(ch) && !isCloser(ch)) {
			continue;
		}
		const int step = isOpener(ch) ? 1 : -1;
		int level = 0;
		for (int i = at + step; i >= 0 && i < text.size(); i += step) {
			if (text[i] == ch) {
				++level;
			} else if (text[i] == partner(ch)) {
				if (level == 0) {
					target = i;
					break;
				}
				--level;
			}
		}
		if (target >= 0) {
			break;
		}
	}
	int open = 0;
	int close = 0;
	if (target < 0 && enclosingBrackets(pos, pos, &open, &close)) {
		target = close; // otherwise to the closing bracket of the enclosing pair
	}
	if (target < 0) {
		return;
	}
	if (select) {
		const int from = qMin(pos, target);
		const int to = qMax(pos, target) + 1;
		c.setPosition(from);
		c.setPosition(qMin(to, int(text.size())), QTextCursor::KeepAnchor);
	} else {
		c.setPosition(target);
	}
	setTextCursor(c);
}
