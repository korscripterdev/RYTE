// Merge conflict markers (<<<<<<< / ||||||| / ======= / >>>>>>>) in the code
// editor: colored regions and VS Code's "Accept Current / Incoming / Both" links.
#include "editor/CodeEditor.h"

#include "theme/ThemeManager.h"

#include <QPainter>
#include <QTextBlock>

void CodeEditor::scanConflicts()
{
	QList<Conflict> found;
	Conflict current;
	int state = 0; // 0 outside, 1 current part, 2 base part, 3 incoming part
	for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
		const QString text = b.text();
		if (text.startsWith(QLatin1String("<<<<<<<"))) {
			current = Conflict();
			current.start = b.blockNumber();
			state = 1;
		} else if (state >= 1 && state <= 2 && text.startsWith(QLatin1String("|||||||"))) {
			current.base = b.blockNumber();
			state = 2;
		} else if (state >= 1 && state <= 2 && text.startsWith(QLatin1String("======="))) {
			current.middle = b.blockNumber();
			state = 3;
		} else if (state == 3 && text.startsWith(QLatin1String(">>>>>>>"))) {
			current.end = b.blockNumber();
			found << current;
			state = 0;
		}
	}
	if (found.size() != m_conflicts.size() || (!found.isEmpty() && (found.first().start != m_conflicts.first().start || found.last().end != m_conflicts.last().end))) {
		m_conflicts = found;
		viewport()->update();
		emit conflictsChanged(int(m_conflicts.size()));
	} else {
		m_conflicts = found;
	}
}

QString CodeEditor::conflictPart(int index, bool incoming) const
{
	if (index < 0 || index >= m_conflicts.size()) {
		return {};
	}
	const Conflict &c = m_conflicts[index];
	const int from = incoming ? c.middle + 1 : c.start + 1;
	const int to = incoming ? c.end : (c.base >= 0 ? c.base : c.middle);
	QStringList lines;
	for (int n = from; n < to; ++n) {
		lines << document()->findBlockByNumber(n).text();
	}
	return lines.join(QLatin1Char('\n'));
}

void CodeEditor::resolveConflict(int index, int mode)
{
	if (index < 0 || index >= m_conflicts.size() || isReadOnly()) {
		return;
	}
	const Conflict c = m_conflicts[index];
	QString replacement;
	if (mode == AcceptCurrent) {
		replacement = conflictPart(index, false);
	} else if (mode == AcceptIncoming) {
		replacement = conflictPart(index, true);
	} else {
		const QString a = conflictPart(index, false);
		const QString b = conflictPart(index, true);
		replacement = a.isEmpty() ? b : b.isEmpty() ? a : a + QLatin1Char('\n') + b;
	}
	const QTextBlock first = document()->findBlockByNumber(c.start);
	const QTextBlock last = document()->findBlockByNumber(c.end);
	QTextCursor cursor(document());
	cursor.beginEditBlock();
	cursor.setPosition(first.position());
	// Include the line break after the >>>>>>> line when the replacement is empty.
	int stop = last.position() + last.length() - 1;
	if (replacement.isEmpty() && last.next().isValid()) {
		++stop;
	}
	cursor.setPosition(stop, QTextCursor::KeepAnchor);
	cursor.insertText(replacement);
	cursor.endEditBlock();
	scanConflicts();
}

void CodeEditor::resolveAllConflicts(int mode)
{
	// From the bottom up so earlier line numbers stay valid; stop if nothing changes (read-only).
	while (!m_conflicts.isEmpty()) {
		const int before = int(m_conflicts.size());
		resolveConflict(before - 1, mode);
		if (m_conflicts.size() >= before) {
			break;
		}
	}
}

void CodeEditor::goToConflict(int direction)
{
	if (m_conflicts.isEmpty()) {
		return;
	}
	const int line = textCursor().blockNumber();
	if (direction > 0) {
		for (const Conflict &c : std::as_const(m_conflicts)) {
			if (c.start > line) {
				goToLine(c.start);
				return;
			}
		}
		goToLine(m_conflicts.first().start);
	} else {
		for (int i = int(m_conflicts.size()) - 1; i >= 0; --i) {
			if (m_conflicts[i].start < line) {
				goToLine(m_conflicts[i].start);
				return;
			}
		}
		goToLine(m_conflicts.last().start);
	}
}

void CodeEditor::paintConflictBackgrounds(QPainter &p, const QRect &area)
{
	const Theme &t = RYTE_THEME.theme();
	QColor current = t.color("gitAdded");
	QColor incoming = t.color("info");
	QTextBlock block = firstVisibleBlock();
	qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
	while (block.isValid() && top <= area.bottom()) {
		const qreal height = blockBoundingRect(block).height();
		const int n = block.blockNumber();
		for (const Conflict &c : std::as_const(m_conflicts)) {
			if (n < c.start || n > c.end) {
				continue;
			}
			const bool header = n == c.start || n == c.middle || n == c.end || n == c.base;
			const bool isIncoming = n > c.middle;
			QColor color = (n == c.start || (n > c.start && n < (c.base >= 0 ? c.base : c.middle))) ? current : isIncoming || n == c.end ? incoming : t.color("textMuted");
			color.setAlpha(header ? 70 : 30);
			p.fillRect(QRectF(0, top, viewport()->width(), height), color);
			break;
		}
		block = block.next();
		top += height;
	}
}

void CodeEditor::paintConflictActions(QPainter &p)
{
	m_conflictLinks.clear();
	if (m_conflicts.isEmpty()) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	QFont small = font();
	small.setPointSizeF(qMax(7.0, font().pointSizeF() - 1));
	p.setFont(small);
	const QFontMetrics fm(small);
	const QStringList labels = { tr("Accept Current Change"), tr("Accept Incoming Change"), tr("Accept Both Changes"), tr("Compare Changes") };
	for (int i = 0; i < m_conflicts.size(); ++i) {
		const QTextBlock block = document()->findBlockByNumber(m_conflicts[i].start);
		if (!block.isVisible()) {
			continue;
		}
		const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
		if (geometry.bottom() < 0 || geometry.top() > viewport()->height()) {
			continue;
		}
		// After the end of the <<<<<<< line's text, like VS Code's CodeLens.
		QTextCursor end(block);
		end.movePosition(QTextCursor::EndOfBlock);
		int x = cursorRect(end).right() + 24;
		const int y = int(geometry.top());
		for (int k = 0; k < labels.size(); ++k) {
			const QRect rect(x, y, fm.horizontalAdvance(labels[k]) + 4, int(geometry.height()));
			const bool hover = rect.contains(m_hoverPos);
			p.setPen(hover ? t.color("accent") : t.color("textMuted"));
			p.drawText(rect, Qt::AlignVCenter | Qt::AlignLeft, labels[k]);
			if (hover) {
				p.drawLine(rect.left() + 2, rect.bottom() - 3, rect.right() - 2, rect.bottom() - 3);
			}
			m_conflictLinks << ConflictLink { rect, i, k };
			x = rect.right() + 6;
			if (k + 1 < labels.size()) {
				p.setPen(t.color("textMuted"));
				p.drawText(QRect(x, y, 8, int(geometry.height())), Qt::AlignCenter, QStringLiteral("|"));
				x += 14;
			}
		}
	}
	p.setFont(font());
}

bool CodeEditor::conflictLinkClicked(const QPoint &pos)
{
	for (const ConflictLink &link : std::as_const(m_conflictLinks)) {
		if (link.rect.contains(pos)) {
			if (link.action == 3) {
				emit compareConflictRequested(conflictPart(link.conflict, false), conflictPart(link.conflict, true));
			} else {
				resolveConflict(link.conflict, link.action);
			}
			return true;
		}
	}
	return false;
}
