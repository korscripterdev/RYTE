#pragma once

// The CAD editor's pieces shared by its files: the drawing canvas (tools, snaps, selection) and
// helpers.
#include "office/cad/DrawingEditor.h"

#include "core/Settings.h"
#include "office/common/EditorKit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSplitter>
#include <QStandardPaths>
#include <QSvgGenerator>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;

class CadCanvas : public QWidget
{
public:
	enum class Tool { Select, Line, Polyline, Rect, Circle, Arc, Text, Point, Measure };

	explicit CadCanvas(DrawingEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setMinimumSize(300, 200);
	}

	Tool tool = Tool::Select;
	bool gridSnap = false;
	bool objectSnap = true;
	bool ortho = false;
	double grid = 10;
	QSet<QString> hidden;
	QList<int> selected;

	void setTool(Tool t)
	{
		tool = t;
		m_points.clear();
		setCursor(t == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
		static const char *hints[] = { QT_TRANSLATE_NOOP("DrawingEditor", "Select: click, Shift-click to add, drag a box; drag the selection to move it (Ctrl copies)"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Line: click the start and end (Esc stops)"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Polyline: click points; Enter finishes, C closes"), QT_TRANSLATE_NOOP("DrawingEditor", "Rectangle: click two corners"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Circle: click the centre, then a point on the circle"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Arc: click the centre, the start, then the end (counter-clockwise)"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Text: click where it starts"), QT_TRANSLATE_NOOP("DrawingEditor", "Point: click to place"),
			QT_TRANSLATE_NOOP("DrawingEditor", "Measure: click two points") };
		m_editor->setStatus(DrawingEditor::tr(hints[int(t)]));
		update();
	}

	void fit()
	{
		Dxf::updateBounds(m_editor->drawing());
		const QRectF b = m_editor->drawing().bounds;
		if (!b.isValid() || b.width() + b.height() <= 0) {
			m_center = QPointF(0, 0);
			m_scale = 2;
		} else {
			m_center = b.center();
			m_scale = qMin((width() - 40) / qMax(1e-9, b.width()), (height() - 40) / qMax(1e-9, b.height()));
		}
		update();
	}

	// A point typed on the command line.
	void addPoint(QPointF world, bool relative)
	{
		if (relative && !m_points.isEmpty()) {
			world += m_points.last();
		}
		place(world);
	}
	void finish() { commitPolyline(); }

protected:
	QPointF toScreen(QPointF w) const { return QPointF(width() / 2.0 + (w.x() - m_center.x()) * m_scale, height() / 2.0 - (w.y() - m_center.y()) * m_scale); }
	QPointF toWorld(QPointF s) const { return QPointF(m_center.x() + (s.x() - width() / 2.0) / m_scale, m_center.y() - (s.y() - height() / 2.0) / m_scale); }

	QPointF snapped(QPointF screen, bool *snappedToObject = nullptr) const
	{
		QPointF w = toWorld(screen);
		if (objectSnap) {
			double best = 10;
			QPointF hit;
			bool found = false;
			for (const Entity &e : m_editor->drawing().entities) {
				if (hidden.contains(e.layer)) continue;
				for (const QPointF &p : Dxf::snapPoints(e)) {
					const double d = QLineF(toScreen(p), screen).length();
					if (d < best) {
						best = d;
						hit = p;
						found = true;
					}
				}
			}
			if (found) {
				if (snappedToObject) *snappedToObject = true;
				return hit;
			}
		}
		if (gridSnap && grid > 0) {
			w = QPointF(std::round(w.x() / grid) * grid, std::round(w.y() / grid) * grid);
		}
		if (ortho && !m_points.isEmpty()) {
			const QPointF last = m_points.last();
			if (std::fabs(w.x() - last.x()) > std::fabs(w.y() - last.y())) w.setY(last.y()); else w.setX(last.x());
		}
		return w;
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const bool dark = palette().color(QPalette::Base).lightness() < 128;
		const QColor bg = dark ? QColor(0x1e, 0x21, 0x27) : QColor(0xfa, 0xfa, 0xfa);
		const QColor fg = dark ? QColor(0xe8, 0xe8, 0xe8) : QColor(0x20, 0x20, 0x20);
		p.fillRect(rect(), bg);
		// Grid: a step that keeps lines 12+ px apart.
		double step = grid > 0 ? grid : 10;
		while (step * m_scale < 12) step *= 5;
		while (step * m_scale > 120) step /= 5;
		const QPointF a = toWorld(QPointF(0, height())), b = toWorld(QPointF(width(), 0));
		p.setPen(dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 18));
		if ((b.x() - a.x()) / step < 400 && (b.y() - a.y()) / step < 400) {
			for (double x = std::floor(a.x() / step) * step; x <= b.x(); x += step) p.drawLine(toScreen(QPointF(x, a.y())), toScreen(QPointF(x, b.y())));
			for (double y = std::floor(a.y() / step) * step; y <= b.y(); y += step) p.drawLine(toScreen(QPointF(a.x(), y)), toScreen(QPointF(b.x(), y)));
		}
		p.setPen(dark ? QColor(230, 80, 80, 90) : QColor(200, 40, 40, 90));
		p.drawLine(toScreen(QPointF(a.x(), 0)), toScreen(QPointF(b.x(), 0)));
		p.setPen(dark ? QColor(80, 200, 100, 90) : QColor(40, 150, 60, 90));
		p.drawLine(toScreen(QPointF(0, a.y())), toScreen(QPointF(0, b.y())));

		Dxf::Drawing shown = m_editor->drawing();
		if (m_moving) {
			for (int i : selected) {
				if (i < shown.entities.size()) {
					if (m_copying) shown.entities << shown.entities[i];
					Dxf::translate(shown.entities[i], m_moveDelta);
				}
			}
		}
		p.save();
		p.translate(width() / 2.0, height() / 2.0);
		p.scale(m_scale, -m_scale);
		p.translate(-m_center);
		p.setRenderHint(QPainter::Antialiasing);
		Dxf::paint(p, shown, hidden, fg, 1.0 / m_scale);
		p.restore();
		// Selection: grips on every snap point and a dashed box.
		p.setRenderHint(QPainter::Antialiasing);
		for (int i : selected) {
			if (i >= shown.entities.size()) continue;
			const QRectF r = Dxf::bounds(shown.entities[i]);
			const QRectF sr = QRectF(toScreen(r.bottomLeft()), toScreen(r.topRight())).normalized().adjusted(-3, -3, 3, 3);
			p.setPen(QPen(QColor(0x2f, 0x81, 0xf7), 1, Qt::DashLine));
			p.setBrush(Qt::NoBrush);
			p.drawRect(sr);
			p.setPen(QPen(QColor(0x2f, 0x81, 0xf7), 1));
			p.setBrush(QColor(0x2f, 0x81, 0xf7));
			for (const QPointF &g : Dxf::snapPoints(shown.entities[i])) p.drawRect(QRectF(toScreen(g) - QPointF(3, 3), QSizeF(6, 6)));
		}
		// The shape being drawn.
		if (!m_points.isEmpty()) {
			QPen rubber(QColor(0x2f, 0x81, 0xf7), 1.2);
			p.setPen(rubber);
			p.setBrush(Qt::NoBrush);
			const QPointF cur = m_cursor;
			QPolygonF poly;
			for (const QPointF &pt : m_points) poly << toScreen(pt);
			switch (tool) {
			case Tool::Line:
			case Tool::Polyline:
			case Tool::Measure:
				poly << toScreen(cur);
				p.drawPolyline(poly);
				break;
			case Tool::Rect:
				p.drawRect(QRectF(toScreen(m_points[0]), toScreen(cur)).normalized());
				break;
			case Tool::Circle: {
				const double r = QLineF(m_points[0], cur).length() * m_scale;
				p.drawEllipse(toScreen(m_points[0]), r, r);
				break;
			}
			case Tool::Arc: {
				const double r = QLineF(m_points[0], m_points.size() > 1 ? m_points[1] : cur).length() * m_scale;
				p.drawEllipse(toScreen(m_points[0]), r, r);
				p.drawLine(toScreen(m_points[0]), toScreen(cur));
				break;
			}
			default:
				break;
			}
		}
		if (m_boxing) {
			p.setPen(QPen(QColor(0x2f, 0x81, 0xf7), 1, Qt::DashLine));
			p.setBrush(QColor(0x2f, 0x81, 0xf7, 30));
			p.drawRect(QRectF(m_boxStart, m_boxEnd).normalized());
		}
		if (m_snapHit) {
			p.setPen(QPen(QColor(0xff, 0xa0, 0x20), 1.5));
			p.setBrush(Qt::NoBrush);
			p.drawRect(QRectF(toScreen(m_cursor) - QPointF(5, 5), QSizeF(10, 10)));
		}
	}

	int entityAt(QPointF screen) const
	{
		const QPointF w = toWorld(screen);
		const double tol = 6 / m_scale;
		int best = -1;
		double bestD = tol;
		const auto &ents = m_editor->drawing().entities;
		for (int i = int(ents.size()) - 1; i >= 0; --i) {
			if (hidden.contains(ents[i].layer)) continue;
			const double d = Dxf::distance(ents[i], w);
			if (d <= bestD) {
				bestD = d;
				best = i;
			}
		}
		return best;
	}

	void place(QPointF w)
	{
		const QString layer = m_editor->currentLayer();
		const auto add = [this, layer](Entity e) {
			e.layer = layer;
			m_editor->edit(DrawingEditor::tr("Draw"), [e](Dxf::Drawing &d) { d.entities << e; });
		};
		m_points << w;
		switch (tool) {
		case Tool::Line:
			if (m_points.size() == 2) {
				Entity e;
				e.kind = Entity::Line;
				e.points = m_points;
				add(e);
				m_points = { w }; // keep drawing from the end
			}
			break;
		case Tool::Rect:
			if (m_points.size() == 2) {
				Entity e;
				e.kind = Entity::Polyline;
				const QPointF a = m_points[0], b = m_points[1];
				e.points = { a, QPointF(b.x(), a.y()), b, QPointF(a.x(), b.y()) };
				e.closed = true;
				add(e);
				m_points.clear();
			}
			break;
		case Tool::Circle:
			if (m_points.size() == 2) {
				Entity e;
				e.kind = Entity::Circle;
				e.center = m_points[0];
				e.radius = QLineF(m_points[0], m_points[1]).length();
				if (e.radius > 0) add(e);
				m_points.clear();
			}
			break;
		case Tool::Arc:
			if (m_points.size() == 3) {
				Entity e;
				e.kind = Entity::Arc;
				e.center = m_points[0];
				e.radius = QLineF(m_points[0], m_points[1]).length();
				e.startAngle = std::atan2(m_points[1].y() - e.center.y(), m_points[1].x() - e.center.x()) * 180 / M_PI;
				e.endAngle = std::atan2(m_points[2].y() - e.center.y(), m_points[2].x() - e.center.x()) * 180 / M_PI;
				if (e.startAngle < 0) e.startAngle += 360;
				if (e.endAngle < 0) e.endAngle += 360;
				if (e.radius > 0) add(e);
				m_points.clear();
			}
			break;
		case Tool::Point: {
			Entity e;
			e.kind = Entity::Point;
			e.points = { w };
			add(e);
			m_points.clear();
			break;
		}
		case Tool::Text: {
			m_points.clear();
			bool ok = false;
			const QString text = QInputDialog::getText(this, DrawingEditor::tr("Text"), DrawingEditor::tr("Text"), QLineEdit::Normal, QString(), &ok);
			if (!ok || text.isEmpty()) break;
			const double height = QInputDialog::getDouble(this, DrawingEditor::tr("Text"), DrawingEditor::tr("Height"), grid > 0 ? grid / 2 : 2.5, 0.001, 1e6, 3, &ok);
			if (!ok) break;
			Entity e;
			e.kind = Entity::Text;
			e.points = { w };
			e.text = text;
			e.height = height;
			add(e);
			break;
		}
		case Tool::Measure:
			if (m_points.size() == 2) {
				const QLineF l(m_points[0], m_points[1]);
				m_editor->setStatus(DrawingEditor::tr("Distance %1 · ΔX %2 · ΔY %3 · angle %4°")
										.arg(l.length(), 0, 'f', 4)
										.arg(l.dx(), 0, 'f', 4)
										.arg(l.dy(), 0, 'f', 4)
										.arg(std::fmod(360 - l.angle(), 360), 0, 'f', 2));
				m_points.clear();
			}
			break;
		default:
			break;
		}
		update();
	}

	void commitPolyline(bool closed = false)
	{
		if (tool == Tool::Polyline && m_points.size() >= 2) {
			Entity e;
			e.kind = Entity::Polyline;
			e.points = m_points;
			e.closed = closed && m_points.size() >= 3;
			e.layer = m_editor->currentLayer();
			m_editor->edit(DrawingEditor::tr("Draw"), [e](Dxf::Drawing &d) { d.entities << e; });
		}
		m_points.clear();
		update();
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		setFocus();
		m_press = e->position();
		if (e->button() == Qt::MiddleButton || e->button() == Qt::RightButton) {
			m_panning = true;
			return;
		}
		if (e->button() != Qt::LeftButton) return;
		if (tool != Tool::Select) {
			place(snapped(e->position()));
			return;
		}
		const int hit = entityAt(e->position());
		if (hit >= 0 && selected.contains(hit) && !(e->modifiers() & Qt::ShiftModifier)) {
			m_moving = true;
			m_copying = e->modifiers() & Qt::ControlModifier;
			m_moveFrom = snapped(e->position());
			m_moveDelta = QPointF();
			return;
		}
		if (hit >= 0) {
			if (e->modifiers() & Qt::ShiftModifier) {
				selected.contains(hit) ? void(selected.removeAll(hit)) : selected.append(hit);
			} else {
				selected = { hit };
			}
		} else {
			if (!(e->modifiers() & Qt::ShiftModifier)) selected.clear();
			m_boxing = true;
			m_boxStart = m_boxEnd = e->position();
		}
		m_editor->selectionChanged();
		update();
	}

	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (m_panning) {
			m_userMoved = true;
			const QPointF d = e->position() - m_press;
			m_press = e->position();
			m_center -= QPointF(d.x() / m_scale, -d.y() / m_scale);
			update();
			return;
		}
		bool hit = false;
		m_cursor = snapped(e->position(), &hit);
		m_snapHit = hit && tool != Tool::Select;
		if (m_moving) {
			m_moveDelta = snapped(e->position()) - m_moveFrom;
		}
		if (m_boxing) {
			m_boxEnd = e->position();
		}
		m_editor->setStatus(QStringLiteral("X %1   Y %2").arg(m_cursor.x(), 0, 'f', 3).arg(m_cursor.y(), 0, 'f', 3) + statusTail());
		update();
	}

	QString statusTail() const
	{
		if (selected.size() == 1 && selected.first() < m_editor->drawing().entities.size()) {
			return QStringLiteral("   ·   ") + Dxf::describe(m_editor->drawing().entities[selected.first()]);
		}
		if (selected.size() > 1) {
			return QStringLiteral("   ·   ") + DrawingEditor::tr("%n selected", nullptr, int(selected.size()));
		}
		return QString();
	}

	void mouseReleaseEvent(QMouseEvent *) override
	{
		if (m_panning) {
			m_panning = false;
			return;
		}
		if (m_moving) {
			m_moving = false;
			if (!m_moveDelta.isNull()) {
				const QList<int> sel = selected;
				const QPointF d = m_moveDelta;
				const bool copy = m_copying;
				m_editor->edit(copy ? DrawingEditor::tr("Copy") : DrawingEditor::tr("Move"), [sel, d, copy](Dxf::Drawing &dr) {
					for (int i : sel) {
						if (copy) {
							Entity c = dr.entities[i];
							Dxf::translate(c, d);
							dr.entities << c;
						} else {
							Dxf::translate(dr.entities[i], d);
						}
					}
				});
			}
			update();
			return;
		}
		if (m_boxing) {
			m_boxing = false;
			const QRectF box = QRectF(toWorld(m_boxStart), toWorld(m_boxEnd)).normalized();
			if (box.width() * m_scale > 3 || box.height() * m_scale > 3) {
				const auto &ents = m_editor->drawing().entities;
				for (int i = 0; i < ents.size(); ++i) {
					if (!hidden.contains(ents[i].layer) && box.contains(Dxf::bounds(ents[i])) && !selected.contains(i)) selected << i;
				}
			}
			m_editor->selectionChanged();
			update();
		}
	}

	void mouseDoubleClickEvent(QMouseEvent *) override
	{
		if (tool == Tool::Polyline) {
			if (!m_points.isEmpty()) m_points.removeLast(); // the double-click's second press
			commitPolyline();
		}
	}

	void wheelEvent(QWheelEvent *e) override
	{
		m_userMoved = true;
		const QPointF before = toWorld(e->position());
		m_scale = qBound(1e-6, m_scale * std::pow(1.0015, e->angleDelta().y()), 1e7);
		const QPointF after = toWorld(e->position());
		m_center += before - after;
		update();
	}

	void keyPressEvent(QKeyEvent *e) override
	{
		switch (e->key()) {
		case Qt::Key_Escape:
			if (!m_points.isEmpty()) {
				commitPolyline();
				m_points.clear();
			} else if (tool != Tool::Select) {
				setTool(Tool::Select);
			} else {
				selected.clear();
				m_editor->selectionChanged();
			}
			update();
			return;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			commitPolyline();
			return;
		case Qt::Key_C:
			if (tool == Tool::Polyline) {
				commitPolyline(true);
				return;
			}
			break;
		case Qt::Key_Delete:
		case Qt::Key_Backspace:
			if (!selected.isEmpty()) {
				QList<int> sel = selected;
				std::sort(sel.begin(), sel.end(), std::greater<int>());
				selected.clear();
				m_editor->edit(DrawingEditor::tr("Delete"), [sel](Dxf::Drawing &d) { for (int i : sel) d.entities.removeAt(i); });
				m_editor->selectionChanged();
			}
			return;
		case Qt::Key_F8:
			ortho = !ortho;
			m_editor->setStatus(ortho ? DrawingEditor::tr("Ortho on") : DrawingEditor::tr("Ortho off"));
			return;
		case Qt::Key_F:
			fit();
			return;
		default:
			break;
		}
		QWidget::keyPressEvent(e);
	}

	void resizeEvent(QResizeEvent *) override
	{
		// Keep the whole drawing in view while the window settles, until the user pans or zooms.
		if (!m_userMoved) {
			fit();
		}
	}

private:
	DrawingEditor *m_editor;
	QPointF m_center;
	double m_scale = 2;
	QList<QPointF> m_points;
	QPointF m_cursor, m_press, m_moveFrom, m_moveDelta, m_boxStart, m_boxEnd;
	bool m_panning = false, m_moving = false, m_copying = false, m_boxing = false, m_snapHit = false, m_userMoved = false;
};

namespace CadParts {

// AutoCAD colour indices offered for layers.
inline QList<QPair<int, const char *>> layerColours()
{
	return { { 7, QT_TRANSLATE_NOOP("DrawingEditor", "White / Black") }, { 1, QT_TRANSLATE_NOOP("DrawingEditor", "Red") }, { 2, QT_TRANSLATE_NOOP("DrawingEditor", "Yellow") },
		{ 3, QT_TRANSLATE_NOOP("DrawingEditor", "Green") }, { 4, QT_TRANSLATE_NOOP("DrawingEditor", "Cyan") }, { 5, QT_TRANSLATE_NOOP("DrawingEditor", "Blue") },
		{ 6, QT_TRANSLATE_NOOP("DrawingEditor", "Magenta") }, { 8, QT_TRANSLATE_NOOP("DrawingEditor", "Grey") }, { 30, QT_TRANSLATE_NOOP("DrawingEditor", "Orange") } };
}

} // namespace CadParts
