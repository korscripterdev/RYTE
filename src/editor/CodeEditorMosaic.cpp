// Mosaic over code: hides parts of a file on screen while it stays editable underneath.
#include "editor/CodeEditor.h"

#include "theme/ThemeManager.h"

#include <QPainter>
#include <QTextBlock>

bool CodeEditor::hasMosaicAt(int position) const
{
	for (const QTextCursor &m : m_mosaics) {
		if (position >= m.selectionStart() && position <= m.selectionEnd()) {
			return true;
		}
	}
	return false;
}

void CodeEditor::toggleMosaic()
{
	const QTextCursor sel = textCursor();
	const int from = sel.selectionStart();
	const int to = sel.selectionEnd();
	// Where the selection (or the caret) touches a mosaic, that mosaic goes; otherwise one is added.
	bool removed = false;
	for (int i = int(m_mosaics.size()) - 1; i >= 0; --i) {
		const QTextCursor &m = m_mosaics.at(i);
		if (m.selectionStart() <= to && m.selectionEnd() >= from) {
			m_mosaics.removeAt(i);
			removed = true;
		}
	}
	if (!removed && from < to) {
		QTextCursor c(document());
		c.setPosition(from);
		c.setPosition(to, QTextCursor::KeepAnchor);
		m_mosaics << c;
		QTextCursor caret = textCursor();
		caret.clearSelection(); // the mosaic shows at once, not hidden under the selection
		setTextCursor(caret);
	}
	viewport()->update();
}

QList<QPair<int, int>> CodeEditor::hiddenRanges() const
{
	QList<QPair<int, int>> out;
	for (const QTextCursor &m : m_mosaics) {
		if (m.hasSelection()) {
			out << qMakePair(m.selectionStart(), m.selectionEnd());
		}
	}
	for (const QTextCursor &m : m_masked) {
		if (m.hasSelection()) {
			out << qMakePair(m.selectionStart(), m.selectionEnd());
		}
	}
	return out;
}

void CodeEditor::clearMosaics()
{
	m_mosaics.clear();
	viewport()->update();
}

void CodeEditor::paintMosaics(QPainter &p, const QRect &area)
{
	// Edits can empty a range; those go.
	m_mosaics.removeIf([](const QTextCursor &m) { return !m.hasSelection(); });
	if (m_mosaics.isEmpty()) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	const QColor bg = t.color("editorBackground").alpha() > 0 ? t.color("editorBackground") : QColor(Qt::black);
	const QColor fg = t.color("text");
	const int tile = qMax(4, fontMetrics().height() / 3);
	p.save();
	p.setPen(Qt::NoPen);
	for (const QTextCursor &m : std::as_const(m_mosaics)) {
		QTextCursor start(document());
		start.setPosition(m.selectionStart());
		QTextCursor end(document());
		end.setPosition(m.selectionEnd());
		for (QTextBlock b = start.block(); b.isValid() && b.blockNumber() <= end.blockNumber(); b = b.next()) {
			if (!b.isVisible()) {
				continue;
			}
			const QRectF geo = blockBoundingGeometry(b).translated(contentOffset());
			if (geo.bottom() < area.top()) {
				continue;
			}
			if (geo.top() > area.bottom()) {
				break;
			}
			QTextCursor a(b);
			a.setPosition(b == start.block() ? start.position() : b.position());
			QTextCursor z(b);
			z.setPosition(b == end.block() ? end.position() : b.position() + b.length() - 1);
			const QRect ra = cursorRect(a);
			const QRect rz = cursorRect(z);
			QRect r(QPoint(ra.left(), int(geo.top())), QPoint(qMax(rz.left(), ra.left() + tile), int(geo.bottom()) - 1));
			if (ra.top() != rz.top()) { // a wrapped line: cover the whole width it uses
				r.setLeft(int(contentOffset().x()) + 2);
				r.setRight(viewport()->width() - 2);
			}
			// Tiles shaded from their position only, never from the text, so nothing leaks through.
			for (int y = r.top(); y <= r.bottom(); y += tile) {
				for (int x = r.left(); x <= r.right(); x += tile) {
					const uint h = qHash(QPoint((x - r.left()) / tile + b.blockNumber() * 131, (y - r.top()) / tile + b.blockNumber() * 7));
					const qreal k = 0.18 + (h % 100) / 100.0 * 0.42;
					p.setBrush(QColor::fromRgbF(bg.redF() + (fg.redF() - bg.redF()) * k, bg.greenF() + (fg.greenF() - bg.greenF()) * k,
						bg.blueF() + (fg.blueF() - bg.blueF()) * k));
					p.drawRect(QRect(x, y, qMin(tile, r.right() - x + 1), qMin(tile, r.bottom() - y + 1)));
				}
			}
		}
	}
	p.restore();
}
