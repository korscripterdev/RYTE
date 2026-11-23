#include "studio/vector/VectorEditor.h"

#include "office/common/EditorKit.h"
#include "studio/vector/VectorPath.h"
#include "theme/ThemeManager.h"

#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QRegularExpression>
#include <QSaveFile>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSvgRenderer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <optional>

using VectorPath::Path;

namespace {

// Kept as written: their shapes are not drawn where they stand.
bool insideDefinitions(const QDomElement &e)
{
	static const QStringList hidden { QStringLiteral("defs"), QStringLiteral("clipPath"), QStringLiteral("mask"), QStringLiteral("symbol"), QStringLiteral("pattern"),
		QStringLiteral("marker") };
	for (QDomNode n = e.parentNode(); !n.isNull(); n = n.parentNode()) {
		if (hidden.contains(n.toElement().tagName())) {
			return true;
		}
	}
	return false;
}

QTransform ctm(const QDomElement &e)
{
	return VectorPath::elementTransform(e);
}

// Sets fill/stroke both as attribute and inside style="…" (which would win over the attribute).
void setPaint(QDomElement &e, const QString &name, const QString &value)
{
	QStringList kept;
	for (const QString &part : e.attribute(QStringLiteral("style")).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
		if (part.section(QLatin1Char(':'), 0, 0).trimmed() != name) {
			kept << part.trimmed();
		}
	}
	if (kept.isEmpty()) {
		e.removeAttribute(QStringLiteral("style"));
	} else {
		e.setAttribute(QStringLiteral("style"), kept.join(QLatin1Char(';')));
	}
	e.setAttribute(name, value);
}

QString paintOf(const QDomElement &e, const QString &name)
{
	for (const QString &part : e.attribute(QStringLiteral("style")).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
		if (part.section(QLatin1Char(':'), 0, 0).trimmed() == name) {
			return part.section(QLatin1Char(':'), 1).trimmed();
		}
	}
	return e.attribute(name);
}

// A shape about to be edited becomes a <path> with the same attributes (its geometry moves into d).
QDomElement asPath(QDomElement e, const Path &path)
{
	if (e.tagName() != QLatin1String("path")) {
		QDomElement p = e.ownerDocument().createElement(QStringLiteral("path"));
		const QStringList geometry = VectorPath::geometryAttributes(e.tagName());
		const QDomNamedNodeMap attrs = e.attributes();
		for (int i = 0; i < attrs.count(); ++i) {
			const QDomAttr a = attrs.item(i).toAttr();
			if (!geometry.contains(a.name())) {
				p.setAttribute(a.name(), a.value());
			}
		}
		e.parentNode().replaceChild(p, e);
		e = p;
	}
	e.setAttribute(QStringLiteral("d"), VectorPath::write(path));
	return e;
}

bool isText(const QDomElement &e)
{
	return e.tagName() == QLatin1String("text");
}

bool hiddenShape(const QDomElement &e)
{
	return paintOf(e, QStringLiteral("visibility")) == QLatin1String("hidden") || paintOf(e, QStringLiteral("display")) == QLatin1String("none");
}

double number(const QDomElement &e, const QString &name, double fallback)
{
	// shortcut: a list of positions ("10 20 30" on <text>) uses the first; per-letter positions are kept as they are.
	QString v = paintOf(e, name).trimmed().section(QRegularExpression(QStringLiteral("[\\s,]+")), 0, 0);
	v.remove(QStringLiteral("px"));
	bool ok = false;
	const double d = v.toDouble(&ok);
	return ok ? d : fallback;
}

// The outline used to pick, frame and align: the path of a shape, the box of a text.
QPainterPath outlineOf(const QDomElement &e)
{
	if (isText(e)) {
		QFont font;
		font.setPixelSize(qMax(1, int(number(e, QStringLiteral("font-size"), 16))));
		const QFontMetricsF fm(font);
		const QStringList lines = VectorPath::textLines(e).split(QLatin1Char('\n'));
		double w = 4;
		for (const QString &line : lines) {
			w = qMax(w, fm.horizontalAdvance(line));
		}
		const double h = fm.height() + (lines.size() - 1) * fm.height() * 1.2;
		double x = number(e, QStringLiteral("x"), 0);
		const QString anchor = paintOf(e, QStringLiteral("text-anchor"));
		x -= anchor == QLatin1String("middle") ? w / 2 : anchor == QLatin1String("end") ? w : 0;
		QPainterPath box;
		box.addRect(QRectF(x, number(e, QStringLiteral("y"), 0) - fm.ascent(), w, h));
		return box;
	}
	Path p;
	VectorPath::fromShape(e, &p);
	return VectorPath::painterPath(p);
}

// Moves a shape or a text by `delta` in its own coordinates; a shape comes back as a path.
QDomElement moveElement(QDomElement e, const QPointF &delta)
{
	if (isText(e)) {
		e.setAttribute(QStringLiteral("x"), QString::number(number(e, QStringLiteral("x"), 0) + delta.x()));
		e.setAttribute(QStringLiteral("y"), QString::number(number(e, QStringLiteral("y"), 0) + delta.y()));
		return e;
	}
	Path p;
	VectorPath::fromShape(e, &p);
	VectorPath::translate(p, delta);
	return asPath(e, p);
}

class Snapshot : public QUndoCommand
{
public:
	Snapshot(VectorEditor *editor, QString before, QString after, const QString &label)
		: QUndoCommand(label)
		, m_editor(editor)
		, m_before(std::move(before))
		, m_after(std::move(after))
	{
	}
	void undo() override { m_editor->setDocText(m_before); }
	void redo() override
	{
		if (m_first) {
			m_first = false; // already applied
			return;
		}
		m_editor->setDocText(m_after);
	}

private:
	VectorEditor *m_editor;
	QString m_before, m_after;
	bool m_first = true;
};

} // namespace

class VectorCanvas : public QWidget
{
public:
	enum class Tool { Select, Pen, Text };

	explicit VectorCanvas(VectorEditor *editor)
		: QWidget(editor)
		, m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setMinimumSize(160, 120);
	}

	Tool tool = Tool::Select;
	QDomElement selected;
	QList<QDomElement> also; // more shapes picked with Shift-click (for moving, combining, aligning)
	int node = -1; // selected node (segment index) in the selected shape
	QColor stroke = Qt::black;

	void refresh()
	{
		m_renderer.load(m_editor->doc().toByteArray(-1));
		if (!selected.isNull() && selected.parentNode().isNull()) {
			selected = QDomElement();
		}
		also.removeIf([](const QDomElement &e) { return e.parentNode().isNull(); });
		update();
		m_editor->updateStatus();
	}
	void clearSelection()
	{
		selected = QDomElement();
		also.clear();
		node = -1;
		update();
		m_editor->updateStatus();
	}
	void finishPen()
	{
		if (m_pen.isNull()) {
			return;
		}
		Path path;
		VectorPath::fromShape(m_pen, &path);
		int nodes = 0;
		for (const VectorPath::Seg &s : path) {
			nodes += s.op != 'Z';
		}
		if (nodes < 2) {
			m_pen.parentNode().removeChild(m_pen);
			m_editor->setDocText(m_penBefore); // nothing drawn
		} else {
			selected = m_pen;
			m_editor->commit(m_penBefore, VectorEditor::tr("Draw Path"));
		}
		m_pen = QDomElement();
		m_penOut.reset();
		refresh();
	}
	void deleteSelection()
	{
		if (selected.isNull()) {
			return;
		}
		const QString before = m_editor->doc().toString(-1);
		Path path;
		VectorPath::fromShape(selected, &path);
		if (node >= 0) {
			VectorPath::deleteNode(path, node);
		}
		if (node < 0 || path.isEmpty()) {
			selected.parentNode().removeChild(selected); // no node chosen (or none left): the whole shape
			selected = QDomElement();
		} else {
			selected = asPath(selected, path);
		}
		node = -1;
		m_editor->commit(before, VectorEditor::tr("Delete"));
		refresh();
	}
	QList<QDomElement> selection() const
	{
		QList<QDomElement> out;
		if (!selected.isNull()) {
			out << selected;
		}
		out << also;
		return out;
	}
	// Unite (0), subtract the upper shapes from the lowest (1) or keep where they overlap (2); the result
	// takes the place and style of the lowest shape.
	void combine(int how)
	{
		QList<QDomElement> picked;
		const QList<QDomElement> sel = selection();
		for (const QDomElement &e : m_editor->shapes()) {
			if (sel.contains(e) && !isText(e)) {
				picked << e; // document order: the lowest first (texts are left out)
			}
		}
		if (picked.size() < 2) {
			m_editor->notice(VectorEditor::tr("Shift-click to select two or more shapes first"));
			return;
		}
		const QString before = m_editor->doc().toString(-1);
		const auto area = [](const QDomElement &e) {
			Path p;
			VectorPath::fromShape(e, &p);
			QPainterPath pp = VectorPath::painterPath(p);
			pp.setFillRule(Qt::WindingFill);
			return ctm(e).map(pp);
		};
		QPainterPath result = area(picked.first());
		for (int i = 1; i < picked.size(); ++i) {
			result = how == 0 ? result.united(area(picked[i])) : how == 1 ? result.subtracted(area(picked[i])) : result.intersected(area(picked[i]));
			picked[i].parentNode().removeChild(picked[i]);
		}
		const Path path = VectorPath::fromPainterPath(ctm(picked.first()).inverted().map(result.simplified()));
		if (path.isEmpty()) {
			picked.first().parentNode().removeChild(picked.first());
			selected = QDomElement();
		} else {
			selected = asPath(picked.first(), path);
		}
		also.clear();
		node = -1;
		m_editor->commit(before, VectorEditor::tr("Combine Shapes"));
		refresh();
	}
	// Left, centre, right, top, middle, bottom (0-5): to the selection's bounds, or to the page for one shape.
	void align(int how)
	{
		const QList<QDomElement> sel = selection();
		if (sel.isEmpty()) {
			return;
		}
		const auto bounds = [](const QDomElement &e) { return ctm(e).map(outlineOf(e)).boundingRect(); };
		QRectF ref;
		for (const QDomElement &e : sel) {
			ref = ref.isNull() ? bounds(e) : ref.united(bounds(e));
		}
		if (sel.size() == 1) {
			ref = viewBox();
		}
		const QString before = m_editor->doc().toString(-1);
		for (QDomElement e : sel) {
			const QRectF b = bounds(e);
			QPointF d;
			switch (how) {
			case 0: d.setX(ref.left() - b.left()); break;
			case 1: d.setX(ref.center().x() - b.center().x()); break;
			case 2: d.setX(ref.right() - b.right()); break;
			case 3: d.setY(ref.top() - b.top()); break;
			case 4: d.setY(ref.center().y() - b.center().y()); break;
			default: d.setY(ref.bottom() - b.bottom()); break;
			}
			const QTransform inv = ctm(e).inverted();
			const QDomElement made = moveElement(e, inv.map(b.center() + d) - inv.map(b.center()));
			if (e == selected) {
				selected = made;
			} else {
				also.replace(also.indexOf(e), made);
			}
		}
		m_editor->commit(before, VectorEditor::tr("Align"));
		refresh();
	}
	void fit()
	{
		m_zoom = 1;
		m_pan = QPointF();
		update();
	}

protected:
	QTransform view() const
	{
		QRectF vb = m_renderer.viewBoxF();
		if (vb.isEmpty()) {
			vb = QRectF(QPointF(), QSizeF(m_renderer.defaultSize().isEmpty() ? QSize(800, 600) : m_renderer.defaultSize()));
		}
		const double s = qMin(width() / vb.width(), height() / vb.height()) * 0.92 * m_zoom;
		const QPointF offset = QPointF((width() - vb.width() * s) / 2, (height() - vb.height() * s) / 2) + m_pan;
		return QTransform::fromTranslate(-vb.x(), -vb.y()) * QTransform::fromScale(s, s) * QTransform::fromTranslate(offset.x(), offset.y());
	}
	QRectF viewBox() const
	{
		const QRectF vb = m_renderer.viewBoxF();
		return vb.isEmpty() ? QRectF(QPointF(), QSizeF(m_renderer.defaultSize())) : vb;
	}
	QTransform toScreen(const QDomElement &e) const { return ctm(e) * view(); }

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), RYTE_THEME.theme().color("surfaceAlt"));
		const QRectF page = view().mapRect(viewBox());
		p.fillRect(page, Qt::white);
		m_renderer.render(&p, page);
		p.setRenderHint(QPainter::Antialiasing);
		const QColor accent(61, 109, 242);
		for (const QDomElement &e : also) {
			p.setPen(QPen(accent, 1.5, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawPath(toScreen(e).map(outlineOf(e)));
		}
		const QDomElement shown = !m_pen.isNull() ? m_pen : selected;
		if (shown.isNull()) {
			return;
		}
		if (isText(shown)) {
			p.setPen(QPen(accent, 1, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawPath(toScreen(shown).map(outlineOf(shown)));
			return;
		}
		Path path;
		VectorPath::fromShape(shown, &path);
		const QTransform t = toScreen(shown);
		p.setPen(QPen(accent, 1));
		p.setBrush(Qt::NoBrush);
		p.drawPath(t.map(VectorPath::painterPath(path)));
		QPointF prev;
		for (int i = 0; i < path.size(); ++i) {
			const VectorPath::Seg &s = path[i];
			if (s.op == 'C' || s.op == 'Q') {
				p.setPen(QPen(accent, 1, Qt::DotLine));
				p.drawLine(t.map(prev), t.map(s.c1));
				p.drawLine(t.map(s.p), t.map(s.op == 'C' ? s.c2 : s.c1));
				p.setPen(QPen(accent, 1));
				p.setBrush(Qt::white);
				p.drawEllipse(t.map(s.c1), 3.5, 3.5);
				if (s.op == 'C') {
					p.drawEllipse(t.map(s.c2), 3.5, 3.5);
				}
			}
			if (s.op != 'Z') {
				p.setPen(QPen(accent, 1));
				p.setBrush(i == node ? accent : QColor(Qt::white));
				const QPointF c = t.map(s.p);
				p.drawRect(QRectF(c - QPointF(4, 4), QSizeF(8, 8)));
				prev = s.p;
			}
		}
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		setFocus();
		const QPointF pos = event->position();
		m_last = pos;
		if (event->button() == Qt::MiddleButton) {
			m_mode = Mode::Pan;
			return;
		}
		if (event->button() != Qt::LeftButton) {
			return;
		}
		if (tool == Tool::Pen) {
			penPress(pos);
			return;
		}
		if (tool == Tool::Text) {
			textPress(pos);
			return;
		}
		m_before = m_editor->doc().toString(-1);
		m_mode = Mode::None;
		if (!selected.isNull()) {
			// Nodes first, then curve handles, of the selected shape.
			Path path;
			VectorPath::fromShape(selected, &path);
			const QTransform t = toScreen(selected);
			for (int pass = 0; pass < 2 && m_mode == Mode::None; ++pass) {
				for (int i = 0; i < path.size(); ++i) {
					const VectorPath::Seg &s = path[i];
					if (pass == 0 && s.op != 'Z' && QLineF(t.map(s.p), pos).length() <= 6) {
						m_mode = Mode::Node;
						node = m_seg = i;
						break;
					}
					if (pass == 1 && (s.op == 'C' || s.op == 'Q') && QLineF(t.map(s.c1), pos).length() <= 6) {
						m_mode = Mode::Handle1;
						m_seg = i;
						break;
					}
					if (pass == 1 && s.op == 'C' && QLineF(t.map(s.c2), pos).length() <= 6) {
						m_mode = Mode::Handle2;
						m_seg = i;
						break;
					}
				}
			}
		}
		if (m_mode == Mode::None) {
			const QList<QDomElement> all = m_editor->shapes();
			QDomElement hit;
			for (int i = int(all.size()) - 1; i >= 0 && hit.isNull(); --i) {
				if (hiddenShape(all[i])) {
					continue;
				}
				const QPainterPath outline = toScreen(all[i]).map(outlineOf(all[i]));
				QPainterPathStroker stroker;
				stroker.setWidth(8);
				const bool filled = isText(all[i]) || paintOf(all[i], QStringLiteral("fill")) != QLatin1String("none");
				if ((filled && outline.contains(pos)) || stroker.createStroke(outline).contains(pos)) {
					hit = all[i];
				}
			}
			if ((event->modifiers() & Qt::ShiftModifier) && !hit.isNull() && !selected.isNull() && hit != selected) {
				if (also.contains(hit)) {
					also.removeAll(hit);
				} else {
					also << hit;
				}
				m_mode = Mode::None;
			} else {
				if (hit != selected && !also.contains(hit)) {
					node = -1;
					also.clear();
				}
				if (also.contains(hit)) {
					// Dragging one of several selected shapes moves them all.
					also.removeAll(hit);
					also << selected;
					node = -1;
				}
				selected = hit;
				if (hit.isNull()) {
					also.clear();
				}
				m_mode = hit.isNull() ? Mode::None : Mode::Move;
			}
		}
		update();
		m_editor->updateStatus();
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		const QPointF pos = event->position();
		if (m_mode == Mode::Pan) {
			m_pan += pos - m_last;
			m_last = pos;
			update();
			return;
		}
		if (m_mode == Mode::PenDrag) {
			penDrag(pos);
			return;
		}
		if (m_mode == Mode::None || selected.isNull() || !(event->buttons() & Qt::LeftButton)) {
			return;
		}
		const QTransform inv = toScreen(selected).inverted();
		const QPointF delta = inv.map(pos) - inv.map(m_last);
		const QPointF from = m_last;
		m_last = pos;
		if (m_mode == Mode::Move) {
			selected = moveElement(selected, delta);
			for (QDomElement &e : also) {
				// Each in its own coordinates (they may sit in differently transformed groups).
				const QTransform einv = toScreen(e).inverted();
				e = moveElement(e, einv.map(pos) - einv.map(from));
			}
			refresh();
			return;
		}
		Path path;
		VectorPath::fromShape(selected, &path);
		if (m_mode == Mode::Node) {
			VectorPath::moveNode(path, m_seg, delta);
		} else if (m_mode == Mode::Handle1) {
			path[m_seg].c1 += delta;
		} else if (m_mode == Mode::Handle2) {
			path[m_seg].c2 += delta;
		}
		selected = asPath(selected, path);
		refresh();
	}

	void mouseReleaseEvent(QMouseEvent *) override
	{
		const Mode was = m_mode;
		m_mode = Mode::None;
		if (was == Mode::Node || was == Mode::Handle1 || was == Mode::Handle2 || was == Mode::Move) {
			if (m_editor->doc().toString(-1) != m_before) {
				m_editor->commit(m_before, was == Mode::Move ? VectorEditor::tr("Move") : VectorEditor::tr("Edit Nodes"));
			}
		}
	}

	void mouseDoubleClickEvent(QMouseEvent *) override
	{
		if (tool == Tool::Pen) {
			finishPen();
		} else if (!selected.isNull() && isText(selected)) {
			editText(selected);
		}
	}

	void wheelEvent(QWheelEvent *event) override
	{
		const double factor = event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
		const QPointF at = event->position();
		const QPointF center(width() / 2.0, height() / 2.0);
		// Zoom around the cursor: the point under it stays put.
		m_pan = (m_pan + center - at) * factor - center + at;
		m_zoom *= factor;
		update();
	}

	void keyPressEvent(QKeyEvent *event) override
	{
		if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Escape) {
			if (!m_pen.isNull()) {
				finishPen();
			} else if (event->key() == Qt::Key_Escape) {
				clearSelection();
			}
			return;
		}
		if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
			deleteSelection();
			return;
		}
		QWidget::keyPressEvent(event);
	}

private:
	enum class Mode { None, Node, Handle1, Handle2, Move, Pan, PenDrag };

	// The text tool: a click on a text edits it, a click elsewhere places a new one there.
	void textPress(const QPointF &pos)
	{
		const QList<QDomElement> all = m_editor->shapes();
		for (int i = int(all.size()) - 1; i >= 0; --i) {
			if (isText(all[i]) && !hiddenShape(all[i]) && toScreen(all[i]).map(outlineOf(all[i])).contains(pos)) {
				selected = all[i];
				editText(selected);
				return;
			}
		}
		bool ok = false;
		const QString text = QInputDialog::getText(this, VectorEditor::tr("Text"), VectorEditor::tr("Text:"), QLineEdit::Normal, QString(), &ok);
		if (!ok || text.trimmed().isEmpty()) {
			return;
		}
		const QString before = m_editor->doc().toString(-1);
		const QPointF at = view().inverted().map(pos);
		QDomElement e = m_editor->doc().createElement(QStringLiteral("text"));
		e.setAttribute(QStringLiteral("x"), QString::number(at.x()));
		e.setAttribute(QStringLiteral("y"), QString::number(at.y()));
		e.setAttribute(QStringLiteral("font-size"), QStringLiteral("24"));
		e.setAttribute(QStringLiteral("font-family"), QStringLiteral("sans-serif"));
		e.setAttribute(QStringLiteral("fill"), stroke.name());
		e.appendChild(m_editor->doc().createTextNode(text));
		m_editor->doc().documentElement().appendChild(e);
		selected = e;
		also.clear();
		m_editor->commit(before, VectorEditor::tr("Add Text"));
		refresh();
	}

public:
	void editText(QDomElement e)
	{
		bool ok = false;
		const QString now = VectorPath::textLines(e);
		const QString text = QInputDialog::getMultiLineText(this, VectorEditor::tr("Text"), VectorEditor::tr("Text (one line per line):"), now, &ok);
		if (!ok || text == now) {
			return;
		}
		const QString before = m_editor->doc().toString(-1);
		VectorPath::setTextLines(e, text);
		m_editor->commit(before, VectorEditor::tr("Edit Text"));
		refresh();
	}

private:
	// The pen: a click adds a corner, a drag pulls out the curve handles, a click on the first node closes.
	void penPress(const QPointF &pos)
	{
		const QPointF at = view().inverted().map(pos);
		if (m_pen.isNull()) {
			m_penBefore = m_editor->doc().toString(-1);
			m_pen = m_editor->doc().createElement(QStringLiteral("path"));
			m_pen.setAttribute(QStringLiteral("fill"), QStringLiteral("none"));
			m_pen.setAttribute(QStringLiteral("stroke"), stroke.name());
			m_pen.setAttribute(QStringLiteral("stroke-width"), QStringLiteral("2"));
			m_editor->doc().documentElement().appendChild(m_pen);
			m_penPath = { VectorPath::Seg { 'M', {}, {}, at } };
		} else {
			const QPointF first = m_penPath.first().p;
			const bool close = m_penPath.size() >= 2 && QLineF(view().map(first), pos).length() <= 8;
			const QPointF target = close ? first : at;
			if (m_penOut) {
				m_penPath << VectorPath::Seg { 'C', *m_penOut, target, target };
			} else {
				m_penPath << VectorPath::Seg { 'L', {}, {}, target };
			}
			if (close) {
				m_penPath << VectorPath::Seg { 'Z', {}, {}, first };
				m_pen.setAttribute(QStringLiteral("d"), VectorPath::write(m_penPath));
				finishPen();
				return;
			}
		}
		m_penOut.reset();
		m_mode = Mode::PenDrag;
		m_pen.setAttribute(QStringLiteral("d"), VectorPath::write(m_penPath));
		refresh();
	}
	void penDrag(const QPointF &pos)
	{
		if (m_pen.isNull() || m_penPath.isEmpty()) {
			return;
		}
		const QPointF handle = view().inverted().map(pos);
		VectorPath::Seg &last = m_penPath.last();
		m_penOut = handle;
		if (last.op != 'M') {
			// A smooth node: the incoming handle mirrors the outgoing one.
			if (last.op == 'L') {
				last.op = 'C';
				last.c1 = m_penPath[m_penPath.size() - 2].p;
			}
			last.c2 = 2 * last.p - handle;
		}
		m_pen.setAttribute(QStringLiteral("d"), VectorPath::write(m_penPath));
		refresh();
	}

	VectorEditor *m_editor;
	QSvgRenderer m_renderer;
	Mode m_mode = Mode::None;
	int m_seg = -1;
	QPointF m_last;
	QString m_before;
	double m_zoom = 1;
	QPointF m_pan;
	QDomElement m_pen;
	Path m_penPath;
	std::optional<QPointF> m_penOut;
	QString m_penBefore;
};

VectorEditor::VectorEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	QToolBar *bar = EditorKit::toolBar(this);
	layout->addWidget(bar);
	m_canvas = new VectorCanvas(this);
	const auto setTool = [this](VectorCanvas::Tool t) {
		m_canvas->finishPen();
		m_canvas->tool = t;
		m_canvas->setCursor(t == VectorCanvas::Tool::Pen ? Qt::CrossCursor : Qt::ArrowCursor);
	};
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	bar->addSeparator();
	QToolButton *select = EditorKit::iconButton(bar, QStringLiteral("pointer"), tr("Select: click a shape, drag it or its nodes and handles (V)"), {}, true);
	QToolButton *pen = EditorKit::iconButton(bar, QStringLiteral("pen"), tr("Pen: click for corners, drag for curves, click the first node to close; Enter finishes (P)"), {}, true);
	QToolButton *text = EditorKit::iconButton(bar, QStringLiteral("font"), tr("Text: click to place a text, click a text to change it; double-click a selected text to edit it (T)"), {}, true);
	select->setChecked(true);
	const QList<std::pair<QToolButton *, VectorCanvas::Tool>> tools { { select, VectorCanvas::Tool::Select }, { pen, VectorCanvas::Tool::Pen }, { text, VectorCanvas::Tool::Text } };
	for (const auto &[button, tool] : tools) {
		QObject::connect(button, &QToolButton::clicked, this, [tools, button, tool, setTool] {
			for (const auto &[b, t] : tools) {
				b->setChecked(b == button);
			}
			setTool(tool);
		});
	}
	select->setShortcut(QKeySequence(QStringLiteral("V")));
	pen->setShortcut(QKeySequence(QStringLiteral("P")));
	text->setShortcut(QKeySequence(QStringLiteral("T")));
	EditorKit::iconButton(bar, QStringLiteral("trash"), tr("Delete the selected node, or the shape when no node is selected (Delete)"), [this] { m_canvas->deleteSelection(); });
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Shift+Z)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	const auto paint = [this](const QString &name, const QString &value) {
		if (m_canvas->selected.isNull()) {
			return;
		}
		const QString before = m_doc.toString(-1);
		setPaint(m_canvas->selected, name, value);
		commit(before, name == QLatin1String("fill") ? tr("Fill") : tr("Stroke"));
		m_canvas->refresh();
	};
	EditorKit::button(bar, tr("Fill…"), tr("Fill colour of the selected shape"), [this, paint] {
		const QColor c = EditorKit::pickColor(this, QColor(paintOf(m_canvas->selected, QStringLiteral("fill"))), tr("Fill"));
		if (c.isValid()) {
			paint(QStringLiteral("fill"), c.name());
		}
	});
	EditorKit::button(bar, tr("No Fill"), tr("Remove the fill of the selected shape"), [paint] { paint(QStringLiteral("fill"), QStringLiteral("none")); });
	EditorKit::button(bar, tr("Stroke…"), tr("Outline colour of the selected shape, and of new pen paths"), [this, paint] {
		const QColor c = EditorKit::pickColor(this, m_canvas->stroke, tr("Stroke"));
		if (c.isValid()) {
			m_canvas->stroke = c;
			paint(QStringLiteral("stroke"), c.name());
		}
	});
	auto *width = new QDoubleSpinBox(bar);
	width->setRange(0, 200);
	width->setDecimals(1);
	width->setValue(2);
	width->setToolTip(tr("Outline width of the selected shape"));
	bar->addWidget(width);
	QObject::connect(width, &QDoubleSpinBox::editingFinished, this, [paint, width] { paint(QStringLiteral("stroke-width"), QString::number(width->value())); });
	bar->addSeparator();
	QMenu *combine = EditorKit::menuButton(bar, tr("Combine"), tr("Join the shapes picked with Shift-click into one"));
	EditorKit::add(combine, tr("Unite"), [this] { m_canvas->combine(0); });
	EditorKit::add(combine, tr("Subtract Front from Back"), [this] { m_canvas->combine(1); });
	EditorKit::add(combine, tr("Keep Overlap"), [this] { m_canvas->combine(2); });
	QMenu *align = EditorKit::menuButton(bar, tr("Align"), tr("Line up the selected shapes; one shape lines up with the page"));
	const QStringList aligns { tr("Left Edges"), tr("Horizontal Centres"), tr("Right Edges"), tr("Top Edges"), tr("Vertical Centres"), tr("Bottom Edges") };
	for (int i = 0; i < aligns.size(); ++i) {
		EditorKit::add(align, aligns[i], [this, i] { m_canvas->align(i); });
	}
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("zoom-out"), tr("Fit the drawing in the window"), [this] { m_canvas->fit(); });
	// Layers: the shapes from the top down; pick one, move it up or down, hide or show it.
	auto *row = new QHBoxLayout;
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(0);
	row->addWidget(m_canvas, 1);
	auto *side = new QWidget(this);
	side->setFixedWidth(200);
	auto *sideLayout = new QVBoxLayout(side);
	sideLayout->setContentsMargins(6, 6, 6, 6);
	auto *layersTitle = new QLabel(tr("Layers"), side);
	layersTitle->setObjectName(QStringLiteral("Muted"));
	sideLayout->addWidget(layersTitle);
	m_layers = new QListWidget(side);
	sideLayout->addWidget(m_layers, 1);
	auto *layerBar = new QToolBar(side);
	layerBar->setIconSize(QSize(16, 16));
	sideLayout->addWidget(layerBar);
	const auto reorder = [this](bool up) {
		QDomElement e = m_canvas->selected;
		const QDomElement other = up ? e.nextSiblingElement() : e.previousSiblingElement();
		if (e.isNull() || other.isNull()) {
			return;
		}
		const QString before = m_doc.toString(-1);
		if (up) {
			e.parentNode().insertAfter(e, other);
		} else {
			e.parentNode().insertBefore(e, other);
		}
		commit(before, up ? tr("Bring Forward") : tr("Send Backward"));
		m_canvas->refresh();
	};
	EditorKit::iconButton(layerBar, QStringLiteral("arrow-up"), tr("Bring forward (in front of the next shape)"), [reorder] { reorder(true); });
	EditorKit::iconButton(layerBar, QStringLiteral("arrow-down"), tr("Send backward"), [reorder] { reorder(false); });
	EditorKit::iconButton(layerBar, QStringLiteral("eye-off"), tr("Hide or show the selected shape"), [this] {
		if (m_canvas->selected.isNull()) {
			return;
		}
		const QString before = m_doc.toString(-1);
		setPaint(m_canvas->selected, QStringLiteral("visibility"), hiddenShape(m_canvas->selected) ? QStringLiteral("visible") : QStringLiteral("hidden"));
		commit(before, tr("Hide or Show"));
		m_canvas->refresh();
	});
	connect(m_layers, &QListWidget::currentRowChanged, this, [this](int) {
		const QListWidgetItem *item = m_layers->currentItem();
		const QList<QDomElement> all = shapes();
		const int index = item ? item->data(Qt::UserRole).toInt() : -1;
		if (index >= 0 && index < all.size() && all[index] != m_canvas->selected) {
			m_canvas->also.clear();
			m_canvas->node = -1;
			m_canvas->selected = all[index];
			m_canvas->update();
			updateStatus();
		}
	});
	row->addWidget(side);
	layout->addLayout(row, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);
	new QShortcut(QKeySequence::Undo, this, m_undo, &QUndoStack::undo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Redo, this, m_undo, &QUndoStack::redo, Qt::WidgetWithChildrenShortcut);
	connect(m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) {
		emit modificationChanged(!clean);
		emit titleChanged();
	});
	QString error;
	if (!load(path, &error)) {
		m_status->setText(error);
	}
}

// The undo stack goes with the child widgets, after this; its clear() would report "clean" to a half-destroyed tab.
VectorEditor::~VectorEditor()
{
	disconnect(m_undo, nullptr, this, nullptr);
}

// Spacing-only text is kept and nothing is re-indented, so the file keeps its own layout (and no space
// sneaks into a <text>).
bool VectorEditor::load(const QString &path, QString *error)
{
	QFile f(path);
	QDomDocument doc;
	if (!f.open(QIODevice::ReadOnly) || !doc.setContent(&f, QDomDocument::ParseOption::PreserveSpacingOnlyNodes) || doc.documentElement().tagName() != QLatin1String("svg")) {
		*error = tr("%1 is not an SVG file this editor can read").arg(QFileInfo(path).fileName());
		doc.setContent(QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"800\" height=\"600\" viewBox=\"0 0 800 600\"/>"));
		m_doc = doc;
		m_canvas->refresh();
		return false;
	}
	m_doc = doc;
	m_undo->clear();
	m_canvas->clearSelection();
	m_canvas->refresh();
	return true;
}

QString VectorEditor::title() const
{
	return QFileInfo(m_path).fileName() + (isModified() ? QStringLiteral(" •") : QString());
}

bool VectorEditor::isModified() const
{
	return !m_undo->isClean();
}

bool VectorEditor::save()
{
	return saveAs(m_path);
}

bool VectorEditor::saveAs(const QString &path)
{
	m_canvas->finishPen();
	QSaveFile f(path);
	QByteArray bytes = m_doc.toByteArray(-1);
	if (!bytes.endsWith('\n')) {
		bytes += '\n';
	}
	if (!f.open(QIODevice::WriteOnly) || f.write(bytes) < 0 || !f.commit()) {
		EditorKit::showError(this, tr("Save"), tr("Could not write %1").arg(path));
		return false;
	}
	m_path = path;
	m_undo->setClean();
	emit titleChanged();
	return true;
}

void VectorEditor::reload()
{
	QString error;
	if (!load(m_path, &error)) {
		m_status->setText(error);
	}
}

QList<QDomElement> VectorEditor::shapes() const
{
	QList<QDomElement> out;
	std::function<void(const QDomElement &)> walk = [&](const QDomElement &e) {
		for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement()) {
			if ((VectorPath::isShape(c.tagName()) || isText(c)) && !insideDefinitions(c)) {
				out << c;
			}
			walk(c);
		}
	};
	walk(m_doc.documentElement());
	return out;
}

void VectorEditor::setDocText(const QString &text)
{
	m_doc.setContent(text, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
	m_canvas->clearSelection();
	m_canvas->refresh();
}

void VectorEditor::commit(const QString &before, const QString &label)
{
	m_undo->push(new Snapshot(this, before, m_doc.toString(-1), label));
}

void VectorEditor::notice(const QString &text)
{
	m_status->setText(text);
}

void VectorEditor::refreshLayers()
{
	const QSignalBlocker block(m_layers);
	m_layers->clear();
	const QList<QDomElement> all = shapes();
	for (int i = int(all.size()) - 1; i >= 0; --i) {
		const QDomElement &e = all[i];
		QString name = e.attribute(QStringLiteral("id"));
		if (name.isEmpty()) {
			name = isText(e) ? QStringLiteral("\u201c%1\u201d").arg(VectorPath::textLines(e).replace(QLatin1Char('\n'), QLatin1Char(' ')).left(24)) : e.tagName();
		}
		if (hiddenShape(e)) {
			name += QStringLiteral(" · ") + tr("hidden");
		}
		auto *item = new QListWidgetItem(name, m_layers);
		item->setData(Qt::UserRole, i);
		if (e == m_canvas->selected) {
			m_layers->setCurrentItem(item);
		}
	}
}

void VectorEditor::updateStatus()
{
	refreshLayers();
	const QList<QDomElement> all = shapes();
	QString text = tr("%n shapes", nullptr, int(all.size()));
	if (!m_canvas->also.isEmpty()) {
		text += QStringLiteral(" · ") + tr("%n selected", nullptr, int(m_canvas->also.size()) + 1);
	} else if (!m_canvas->selected.isNull()) {
		const QString id = m_canvas->selected.attribute(QStringLiteral("id"));
		text += QStringLiteral(" · ") + tr("selected: %1").arg(id.isEmpty() ? m_canvas->selected.tagName() : id);
		if (m_canvas->node >= 0) {
			text += QStringLiteral(" · ") + tr("node %1").arg(m_canvas->node + 1);
		}
	}
	m_status->setText(text);
}

// Extensions and the AI: { shapes: [{ index, tag, id, d, fill, stroke, strokeWidth, transform }] };
// operations setPath { index, d }, addPath { d, fill, stroke, strokeWidth }, setStyle { index, fill,
// stroke, strokeWidth }, delete { index }. Indexes are those of the state before the apply.
QJsonObject VectorEditor::scriptState(const QJsonObject &) const
{
	const QDomElement root = m_doc.documentElement();
	QJsonArray list;
	const QList<QDomElement> all = shapes();
	for (int i = 0; i < all.size(); ++i) {
		Path path;
		VectorPath::fromShape(all[i], &path);
		list.append(QJsonObject { { QStringLiteral("index"), i }, { QStringLiteral("tag"), all[i].tagName() }, { QStringLiteral("id"), all[i].attribute(QStringLiteral("id")) },
			{ QStringLiteral("d"), VectorPath::write(path) }, { QStringLiteral("fill"), paintOf(all[i], QStringLiteral("fill")) },
			{ QStringLiteral("stroke"), paintOf(all[i], QStringLiteral("stroke")) }, { QStringLiteral("strokeWidth"), paintOf(all[i], QStringLiteral("stroke-width")) },
			{ QStringLiteral("transform"), all[i].attribute(QStringLiteral("transform")) }, { QStringLiteral("text"), isText(all[i]) ? all[i].text() : QString() } });
	}
	return QJsonObject { { QStringLiteral("kind"), scriptKind() }, { QStringLiteral("file"), m_path }, { QStringLiteral("width"), root.attribute(QStringLiteral("width")) },
		{ QStringLiteral("height"), root.attribute(QStringLiteral("height")) }, { QStringLiteral("viewBox"), root.attribute(QStringLiteral("viewBox")) },
		{ QStringLiteral("shapes"), list } };
}

bool VectorEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	m_canvas->finishPen();
	const QString before = m_doc.toString(-1);
	const QList<QDomElement> all = shapes();
	QList<QDomElement> removed;
	int done = 0;
	const auto fail = [&](const QString &message) {
		m_doc.setContent(before, QDomDocument::ParseOption::PreserveSpacingOnlyNodes);
		*error = message;
		return false;
	};
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		const int index = o.value(QStringLiteral("index")).toInt(-1);
		QDomElement target = index >= 0 && index < all.size() ? all[index] : QDomElement();
		const auto style = [&](QDomElement &e) {
			for (const auto &[key, attr] : { std::pair { "fill", "fill" }, std::pair { "stroke", "stroke" }, std::pair { "strokeWidth", "stroke-width" } }) {
				const QJsonValue value = o.value(QLatin1String(key));
				if (!value.isUndefined()) {
					setPaint(e, QLatin1String(attr), value.isDouble() ? QString::number(value.toDouble()) : value.toString());
				}
			}
		};
		if (op == QLatin1String("addPath")) {
			bool ok = false;
			const Path path = VectorPath::parse(o.value(QStringLiteral("d")).toString(), &ok);
			if (!ok || path.isEmpty()) {
				return fail(QStringLiteral("addPath: d is not valid path data"));
			}
			QDomElement e = m_doc.createElement(QStringLiteral("path"));
			e.setAttribute(QStringLiteral("d"), VectorPath::write(path));
			e.setAttribute(QStringLiteral("fill"), QStringLiteral("none"));
			e.setAttribute(QStringLiteral("stroke"), QStringLiteral("#000000"));
			style(e);
			m_doc.documentElement().appendChild(e);
		} else if (target.isNull() || removed.contains(target)) {
			return fail(QStringLiteral("%1: no shape with index %2").arg(op).arg(index));
		} else if (op == QLatin1String("setPath") && isText(target)) {
			return fail(QStringLiteral("setPath: shape %1 is a text").arg(index));
		} else if (op == QLatin1String("setPath")) {
			bool ok = false;
			const Path path = VectorPath::parse(o.value(QStringLiteral("d")).toString(), &ok);
			if (!ok) {
				return fail(QStringLiteral("setPath: d is not valid path data"));
			}
			asPath(target, path);
		} else if (op == QLatin1String("setStyle")) {
			style(target);
		} else if (op == QLatin1String("delete")) {
			target.parentNode().removeChild(target);
			removed << target;
		} else {
			return fail(QStringLiteral("Unknown operation: %1").arg(op));
		}
		++done;
	}
	if (done > 0) {
		commit(before, tr("Change by Script"));
	}
	m_canvas->clearSelection();
	m_canvas->refresh();
	*result = QJsonObject { { QStringLiteral("applied"), done }, { QStringLiteral("shapes"), int(shapes().size()) } };
	return true;
}
