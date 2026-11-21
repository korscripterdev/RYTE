#include "office/DrawingEditor.h"

#include "core/Settings.h"
#include "office/EditorKit.h"

#include <QDir>
#include <QFile>
#include <QtMath>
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

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;

// ---- Canvas -----------------------------------------------------------------------------------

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

// ---- Editor -----------------------------------------------------------------------------------

namespace {

// AutoCAD colour indices offered for layers.
QList<QPair<int, const char *>> layerColours()
{
	return { { 7, QT_TRANSLATE_NOOP("DrawingEditor", "White / Black") }, { 1, QT_TRANSLATE_NOOP("DrawingEditor", "Red") }, { 2, QT_TRANSLATE_NOOP("DrawingEditor", "Yellow") },
		{ 3, QT_TRANSLATE_NOOP("DrawingEditor", "Green") }, { 4, QT_TRANSLATE_NOOP("DrawingEditor", "Cyan") }, { 5, QT_TRANSLATE_NOOP("DrawingEditor", "Blue") },
		{ 6, QT_TRANSLATE_NOOP("DrawingEditor", "Magenta") }, { 8, QT_TRANSLATE_NOOP("DrawingEditor", "Grey") }, { 30, QT_TRANSLATE_NOOP("DrawingEditor", "Orange") } };
}

} // namespace

bool DrawingEditor::handles(const QString &path)
{
	const QString s = QFileInfo(path).suffix().toLower();
	return s == QLatin1String("dxf") || s == QLatin1String("dwg");
}

bool DrawingEditor::createEmpty(const QString &path, QString *error)
{
	Dxf::Drawing d;
	d.layers << QStringLiteral("0");
	return Dxf::save(path, d, error);
}

QString DrawingEditor::converterPath() const
{
	return Settings::stringValue("cad.dwgConverter");
}

DrawingEditor::DrawingEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo->setUndoLimit(200);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_canvas = new CadCanvas(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);
	auto *split = new QSplitter(this);
	split->addWidget(m_canvas);
	auto *side = new QWidget(split);
	auto *sl = new QVBoxLayout(side);
	sl->setContentsMargins(4, 4, 4, 4);
	auto *title = new QLabel(tr("Layers (tick to show, double-click to draw on)"), side);
	title->setObjectName(QStringLiteral("Muted"));
	title->setWordWrap(true);
	sl->addWidget(title);
	m_layers = new QListWidget(side);
	sl->addWidget(m_layers, 1);
	auto *lb = new QHBoxLayout;
	auto *addLayer = new QToolButton(side);
	addLayer->setText(tr("New"));
	auto *colourLayer = new QToolButton(side);
	colourLayer->setText(tr("Colour"));
	auto *delLayer = new QToolButton(side);
	delLayer->setText(tr("Delete"));
	for (QToolButton *b : { addLayer, colourLayer, delLayer }) {
		b->setAutoRaise(true);
		lb->addWidget(b);
	}
	sl->addLayout(lb);
	split->addWidget(side);
	split->setStretchFactor(0, 1);
	split->setSizes({ 900, 200 });
	layout->addWidget(split, 1);
	auto *bottom = new QWidget(this);
	auto *bl = new QHBoxLayout(bottom);
	bl->setContentsMargins(6, 2, 6, 2);
	m_command = new QLineEdit(bottom);
	m_command->setPlaceholderText(tr("Point: x,y or @dx,dy · Enter alone finishes"));
	m_command->setMaximumWidth(280);
	m_status = new QLabel(bottom);
	m_status->setObjectName(QStringLiteral("Muted"));
	bl->addWidget(m_command);
	bl->addWidget(m_status, 1);
	layout->addWidget(bottom);

	connect(m_command, &QLineEdit::returnPressed, this, [this] {
		const QString t = m_command->text().trimmed();
		m_command->clear();
		if (t.isEmpty()) {
			m_canvas->finish();
			return;
		}
		static const QRegularExpression re(QStringLiteral("^(@?)\\s*(-?[0-9.]+)\\s*[, ]\\s*(-?[0-9.]+)$"));
		const auto m = re.match(t);
		if (!m.hasMatch()) {
			setStatus(tr("Type a point as x,y or @dx,dy"));
			return;
		}
		m_canvas->addPoint(QPointF(m.captured(2).toDouble(), m.captured(3).toDouble()), !m.captured(1).isEmpty());
	});
	connect(m_layers, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (m_updating) return;
		const QString name = item->data(Qt::UserRole).toString();
		if (item->checkState() == Qt::Checked) m_canvas->hidden.remove(name); else m_canvas->hidden.insert(name);
		m_canvas->update();
	});
	connect(m_layers, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		m_layer = item->data(Qt::UserRole).toString();
		refreshLayers();
	});
	connect(addLayer, &QToolButton::clicked, this, [this] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("New Layer"), tr("Name"), QLineEdit::Normal, QString(), &ok).trimmed();
		if (!ok || name.isEmpty() || m_drawing.layers.contains(name)) return;
		edit(tr("New Layer"), [name](Dxf::Drawing &d) {
			d.layers << name;
			d.layerColors.insert(name, 7);
		});
		m_layer = name;
		refreshLayers();
	});
	connect(colourLayer, &QToolButton::clicked, this, [this] {
		QStringList names;
		for (const auto &c : layerColours()) names << tr(c.second);
		const int i = EditorKit::askChoice(this, tr("Layer Colour"), m_layer, names);
		if (i < 0) return;
		const QString layer = m_layer;
		const int aci = layerColours()[i].first;
		edit(tr("Layer Colour"), [layer, aci](Dxf::Drawing &d) { d.layerColors.insert(layer, aci); });
	});
	connect(delLayer, &QToolButton::clicked, this, [this] {
		const QString layer = m_layer;
		if (layer == QLatin1String("0")) return;
		for (const Entity &e : m_drawing.entities) {
			if (e.layer == layer) {
				setStatus(tr("The layer still has shapes; delete or move them first"));
				return;
			}
		}
		edit(tr("Delete Layer"), [layer](Dxf::Drawing &d) {
			d.layers.removeAll(layer);
			d.layerColors.remove(layer);
		});
		m_layer = QStringLiteral("0");
		refreshLayers();
	});
	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence::Undo, [this] { m_undo->undo(); });
	shortcut(QKeySequence::Redo, [this] { m_undo->redo(); });
	shortcut(QKeySequence::SelectAll, [this] {
		m_canvas->selected.clear();
		for (int i = 0; i < m_drawing.entities.size(); ++i) m_canvas->selected << i;
		selectionChanged();
	});
	reload();
}

void DrawingEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("DXF, DWG, SVG, PNG or PDF"), [this] { exportAs(); });
	bar->addSeparator();
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	using T = CadCanvas::Tool;
	const QList<QPair<T, QString>> tools { { T::Select, tr("Select") }, { T::Line, tr("Line") }, { T::Polyline, tr("Polyline") }, { T::Rect, tr("Rectangle") },
		{ T::Circle, tr("Circle") }, { T::Arc, tr("Arc") }, { T::Text, tr("Text") }, { T::Point, tr("Point") }, { T::Measure, tr("Measure") } };
	for (const auto &t : tools) {
		const T tool = t.first;
		EditorKit::button(bar, t.second, t.second, [this, tool] {
			m_canvas->setTool(tool);
			m_canvas->setFocus();
		});
	}
	bar->addSeparator();
	QMenu *modify = EditorKit::menuButton(bar, tr("Modify"), tr("Change the selected shapes"));
	EditorKit::add(modify, tr("Move By…"), [this] { transformSelection(QStringLiteral("move")); });
	EditorKit::add(modify, tr("Copy By…"), [this] { transformSelection(QStringLiteral("copy")); });
	EditorKit::add(modify, tr("Rotate…"), [this] { transformSelection(QStringLiteral("rotate")); });
	EditorKit::add(modify, tr("Scale…"), [this] { transformSelection(QStringLiteral("scale")); });
	EditorKit::add(modify, tr("Mirror Left–Right"), [this] { transformSelection(QStringLiteral("mirrorX")); });
	EditorKit::add(modify, tr("Mirror Up–Down"), [this] { transformSelection(QStringLiteral("mirrorY")); });
	EditorKit::add(modify, tr("Rectangular Array…"), [this] { transformSelection(QStringLiteral("array")); });
	EditorKit::add(modify, tr("Move to Current Layer"), [this] {
		const QList<int> sel = m_canvas->selected;
		const QString layer = m_layer;
		edit(tr("Change Layer"), [sel, layer](Dxf::Drawing &d) { for (int i : sel) { d.entities[i].layer = layer; d.entities[i].color = 256; } });
	});
	modify->addSeparator();
	EditorKit::add(modify, tr("Delete"), [this] {
		QList<int> sel = m_canvas->selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		m_canvas->selected.clear();
		edit(tr("Delete"), [sel](Dxf::Drawing &d) { for (int i : sel) d.entities.removeAt(i); });
	});
	QMenu *snap = EditorKit::menuButton(bar, tr("Snap"), tr("Grid, object snaps and ortho"));
	QAction *gridA = EditorKit::add(snap, tr("Snap to Grid"), [this] { m_canvas->gridSnap = !m_canvas->gridSnap; });
	gridA->setCheckable(true);
	QAction *objA = EditorKit::add(snap, tr("Snap to Ends, Middles and Centres"), [this] { m_canvas->objectSnap = !m_canvas->objectSnap; });
	objA->setCheckable(true);
	objA->setChecked(true);
	QAction *orthoA = EditorKit::add(snap, tr("Ortho (F8)"), [this] { m_canvas->ortho = !m_canvas->ortho; });
	orthoA->setCheckable(true);
	EditorKit::add(snap, tr("Grid Size…"), [this] {
		bool ok = false;
		const double g = QInputDialog::getDouble(this, tr("Grid Size"), tr("Grid size (drawing units)"), m_canvas->grid, 0.0001, 1e6, 4, &ok);
		if (ok) {
			m_canvas->grid = g;
			m_canvas->update();
		}
	});
	EditorKit::button(bar, tr("Fit"), tr("The whole drawing (F)"), [this] { m_canvas->fit(); });
}

QString DrawingEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool DrawingEditor::isModified() const
{
	return m_modified;
}

void DrawingEditor::setStatus(const QString &text)
{
	m_status->setText(text);
}

void DrawingEditor::reload()
{
	QString error;
	Dxf::Drawing d;
	QStringList notes;
	m_nativeSave = true;
	QString source = m_path;
	if (QFileInfo(m_path).suffix().compare(QLatin1String("dwg"), Qt::CaseInsensitive) == 0 && QFileInfo::exists(m_path)) {
		QFile f(m_path);
		if (f.open(QIODevice::ReadOnly)) {
			const QString version = Dxf::dwgVersion(f.read(6));
			if (!version.isEmpty()) {
				notes << tr("DWG from %1").arg(version);
			}
		}
		m_dwgTemp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("ryte-dwg-%1.dxf").arg(QUuid::createUuid().toString(QUuid::Id128)));
		if (!Dxf::dwgToDxf(m_path, m_dwgTemp, converterPath(), &error)) {
			m_notice->setText(error);
			m_notice->show();
			m_drawing = Dxf::Drawing();
			m_drawing.layers << QStringLiteral("0");
			m_nativeSave = false;
			refreshLayers();
			return;
		}
		source = m_dwgTemp;
	}
	if (QFileInfo::exists(source) && !Dxf::load(source, &d, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
	} else {
		if (!d.skipped.isEmpty()) {
			QStringList kinds;
			for (auto it = d.skipped.cbegin(); it != d.skipped.cend(); ++it) {
				kinds << QStringLiteral("%1 × %2").arg(it.key()).arg(it.value());
			}
			notes << tr("Not editable and dropped when saving: %1").arg(kinds.join(QStringLiteral(", ")));
		}
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	if (d.layers.isEmpty() || !d.layers.contains(QStringLiteral("0"))) {
		d.layers.prepend(QStringLiteral("0"));
	}
	if (!m_dwgTemp.isEmpty()) {
		QFile::remove(m_dwgTemp);
		m_dwgTemp.clear();
	}
	m_drawing = d;
	m_layer = QStringLiteral("0");
	m_canvas->selected.clear();
	m_undo->clear();
	m_modified = false;
	refreshLayers();
	m_canvas->fit();
	emit modificationChanged(false);
}

void DrawingEditor::refreshLayers()
{
	m_updating = true;
	m_layers->clear();
	for (const QString &l : m_drawing.layers) {
		auto *item = new QListWidgetItem(l == m_layer ? QStringLiteral("▶ %1").arg(l) : l, m_layers);
		item->setData(Qt::UserRole, l);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(m_canvas->hidden.contains(l) ? Qt::Unchecked : Qt::Checked);
		QPixmap pm(12, 12);
		pm.fill(Dxf::aciColor(m_drawing.layerColors.value(l, 7), palette().color(QPalette::Text)));
		item->setIcon(QIcon(pm));
	}
	m_updating = false;
}

void DrawingEditor::edit(const QString &label, const std::function<void(Dxf::Drawing &)> &fn)
{
	class Step : public QUndoCommand
	{
	public:
		Step(DrawingEditor *e, const Dxf::Drawing &b, const Dxf::Drawing &a, const QString &t) : QUndoCommand(t), m_e(e), m_b(b), m_a(a) { }
		void undo() override { apply(m_b); }
		void redo() override
		{
			if (m_first) {
				m_first = false;
				return;
			}
			apply(m_a);
		}

	private:
		void apply(const Dxf::Drawing &d)
		{
			m_e->m_drawing = d;
			m_e->m_modified = true;
			m_e->m_canvas->selected.removeIf([&d](int i) { return i >= d.entities.size(); });
			m_e->refreshLayers();
			m_e->m_canvas->update();
			emit m_e->modificationChanged(true);
		}
		DrawingEditor *m_e;
		Dxf::Drawing m_b, m_a;
		bool m_first = true;
	};
	const Dxf::Drawing before = m_drawing;
	fn(m_drawing);
	Dxf::updateBounds(m_drawing);
	m_undo->push(new Step(this, before, m_drawing, label));
	m_modified = true;
	m_canvas->selected.removeIf([this](int i) { return i >= m_drawing.entities.size(); });
	m_canvas->update();
	emit modificationChanged(true);
}

void DrawingEditor::selectionChanged()
{
	const QList<int> &sel = m_canvas->selected;
	if (sel.size() == 1 && sel.first() < m_drawing.entities.size()) {
		setStatus(Dxf::describe(m_drawing.entities[sel.first()]) + QStringLiteral(" · ") + tr("layer %1").arg(m_drawing.entities[sel.first()].layer));
	} else if (sel.size() > 1) {
		setStatus(tr("%n selected", nullptr, int(sel.size())));
	}
}

void DrawingEditor::transformSelection(const QString &kind)
{
	const QList<int> sel = m_canvas->selected;
	if (sel.isEmpty()) {
		setStatus(tr("Select shapes first"));
		return;
	}
	QRectF box;
	for (int i : sel) {
		box = box.isNull() ? Dxf::bounds(m_drawing.entities[i]) : box.united(Dxf::bounds(m_drawing.entities[i]));
	}
	const QPointF c = box.center();
	if (kind == QLatin1String("move") || kind == QLatin1String("copy")) {
		QList<EditorKit::Field> f { { tr("ΔX"), 0, -1e9, 1e9, 4 }, { tr("ΔY"), 0, -1e9, 1e9, 4 } };
		if (!EditorKit::askNumbers(this, kind == QLatin1String("move") ? tr("Move By") : tr("Copy By"), f)) return;
		const QPointF d(f[0].value, f[1].value);
		const bool copy = kind == QLatin1String("copy");
		edit(copy ? tr("Copy") : tr("Move"), [sel, d, copy](Dxf::Drawing &dr) {
			for (int i : sel) {
				if (copy) { Entity e = dr.entities[i]; Dxf::translate(e, d); dr.entities << e; } else Dxf::translate(dr.entities[i], d);
			}
		});
	} else if (kind == QLatin1String("rotate")) {
		QList<EditorKit::Field> f { { tr("Angle"), 90, -360, 360, 3, QStringLiteral("°") } };
		if (!EditorKit::askNumbers(this, tr("Rotate"), f)) return;
		const double a = f[0].value;
		edit(tr("Rotate"), [sel, c, a](Dxf::Drawing &dr) { for (int i : sel) Dxf::rotate(dr.entities[i], c, a); });
	} else if (kind == QLatin1String("scale")) {
		QList<EditorKit::Field> f { { tr("Factor"), 2, 0.0001, 10000, 4 } };
		if (!EditorKit::askNumbers(this, tr("Scale"), f)) return;
		const double k = f[0].value;
		edit(tr("Scale"), [sel, c, k](Dxf::Drawing &dr) { for (int i : sel) Dxf::scale(dr.entities[i], c, k); });
	} else if (kind == QLatin1String("mirrorX") || kind == QLatin1String("mirrorY")) {
		const QPointF a = c, b = kind == QLatin1String("mirrorX") ? c + QPointF(0, 1) : c + QPointF(1, 0);
		edit(tr("Mirror"), [sel, a, b](Dxf::Drawing &dr) { for (int i : sel) Dxf::mirror(dr.entities[i], a, b); });
	} else if (kind == QLatin1String("array")) {
		QList<EditorKit::Field> f { { tr("Rows"), 2, 1, 1000 }, { tr("Columns"), 3, 1, 1000 }, { tr("Row spacing"), box.height() * 1.5 + 1, -1e9, 1e9, 4 },
			{ tr("Column spacing"), box.width() * 1.5 + 1, -1e9, 1e9, 4 } };
		if (!EditorKit::askNumbers(this, tr("Rectangular Array"), f)) return;
		const int rows = int(f[0].value), cols = int(f[1].value);
		if (qint64(rows) * cols * sel.size() > 100000) {
			setStatus(tr("That array would make more than 100,000 shapes"));
			return;
		}
		const double dy = f[2].value, dx = f[3].value;
		edit(tr("Array"), [sel, rows, cols, dx, dy](Dxf::Drawing &dr) {
			for (int r = 0; r < rows; ++r)
				for (int k = 0; k < cols; ++k) {
					if (r == 0 && k == 0) continue;
					for (int i : sel) { Entity e = dr.entities[i]; Dxf::translate(e, QPointF(k * dx, r * dy)); dr.entities << e; }
				}
		});
	}
}

void DrawingEditor::exportAs()
{
	QString filter;
	const QString path = EditorKit::saveFileName(this, tr("Export Drawing"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".svg"),
		tr("SVG (*.svg);;PNG (*.png);;PDF (*.pdf);;DXF R12 (*.dxf);;DWG (*.dwg)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	QString error;
	if (suffix == QLatin1String("dxf") || suffix == QLatin1String("dwg")) {
		if (!Dxf::save(path, m_drawing, &error, converterPath())) EditorKit::showError(this, tr("Export"), error);
		return;
	}
	Dxf::updateBounds(m_drawing);
	const QRectF b = m_drawing.bounds.isValid() ? m_drawing.bounds.adjusted(-1, -1, 1, 1) : QRectF(0, 0, 100, 100);
	const double scale = 2000.0 / qMax(b.width(), b.height());
	const QSize size(qMax(1, int(b.width() * scale)), qMax(1, int(b.height() * scale)));
	const auto draw = [&](QPainter &p, const QSize &out) {
		const double s = qMin(out.width() / b.width(), out.height() / b.height());
		p.translate(0, out.height());
		p.scale(s, -s);
		p.translate(-b.left(), -b.top());
		Dxf::paint(p, m_drawing, m_canvas->hidden, Qt::black, 1.0 / s);
	};
	if (suffix == QLatin1String("svg")) {
		QSvgGenerator gen;
		gen.setFileName(path);
		gen.setSize(size);
		gen.setViewBox(QRect(QPoint(0, 0), size));
		gen.setTitle(QFileInfo(m_path).fileName());
		QPainter p(&gen);
		draw(p, size);
	} else if (suffix == QLatin1String("pdf")) {
		QPdfWriter pdf(path);
		pdf.setPageSize(QPageSize(QPageSize::A3));
		pdf.setPageOrientation(b.width() > b.height() ? QPageLayout::Landscape : QPageLayout::Portrait);
		QPainter p(&pdf);
		draw(p, QSize(pdf.width(), pdf.height()));
	} else {
		QImage img(size, QImage::Format_ARGB32);
		img.fill(Qt::white);
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing);
		draw(p, size);
		p.end();
		img.save(path);
	}
}

bool DrawingEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Drawing"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".dxf"), tr("DXF R12 (*.dxf);;DWG (*.dwg)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool DrawingEditor::saveAs(const QString &path)
{
	QString error;
	if (!Dxf::save(path, m_drawing, &error, converterPath())) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	m_path = path;
	m_nativeSave = true;
	m_modified = false;
	emit titleChanged();
	emit modificationChanged(false);
	return true;
}

QJsonObject DrawingEditor::scriptState(const QJsonObject &) const
{
	QJsonArray entities;
	static const char *kinds[] = { "line", "circle", "arc", "polyline", "ellipse", "text", "point" };
	for (const Entity &e : m_drawing.entities) {
		QJsonArray pts;
		for (const QPointF &p : e.points) pts.append(QJsonArray { p.x(), p.y() });
		entities.append(QJsonObject { { "kind", kinds[int(e.kind)] }, { "layer", e.layer }, { "points", pts }, { "center", QJsonArray { e.center.x(), e.center.y() } },
			{ "radius", e.radius }, { "start", e.startAngle }, { "end", e.endAngle }, { "closed", e.closed }, { "text", e.text } });
	}
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "layers", QJsonArray::fromStringList(m_drawing.layers) }, { "entities", entities } };
}

// Operations: { "op": "line", "from": [x, y], "to": [x, y] }, { "op": "polyline", "points": [[x, y]…], "closed"? },
// { "op": "circle", "center", "radius" }, { "op": "arc", "center", "radius", "start", "end" }, { "op": "text", "at", "text", "height"? },
// { "op": "layer", "name", "color"? } (adds or recolours), { "op": "remove", "entity" }, { "op": "move", "entity", "by": [dx, dy] }.
// Shapes go on "layer" or the current layer.
bool DrawingEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Dxf::Drawing d = m_drawing;
	const auto pt = [](const QJsonValue &v) {
		const QJsonArray a = v.toArray();
		return QPointF(a.size() > 0 ? a.at(0).toDouble() : 0, a.size() > 1 ? a.at(1).toDouble() : 0);
	};
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		Entity e;
		e.layer = o.value(QStringLiteral("layer")).toString(m_layer);
		if (!d.layers.contains(e.layer)) d.layers << e.layer;
		if (op == QLatin1String("line")) {
			e.kind = Entity::Line;
			e.points = { pt(o.value(QStringLiteral("from"))), pt(o.value(QStringLiteral("to"))) };
			d.entities << e;
		} else if (op == QLatin1String("polyline")) {
			e.kind = Entity::Polyline;
			for (const QJsonValue &p : o.value(QStringLiteral("points")).toArray()) e.points << pt(p);
			e.closed = o.value(QStringLiteral("closed")).toBool();
			if (e.points.size() < 2) {
				*error = QStringLiteral("A polyline needs two points or more");
				return false;
			}
			d.entities << e;
		} else if (op == QLatin1String("circle") || op == QLatin1String("arc")) {
			e.kind = op == QLatin1String("circle") ? Entity::Circle : Entity::Arc;
			e.center = pt(o.value(QStringLiteral("center")));
			e.radius = o.value(QStringLiteral("radius")).toDouble();
			e.startAngle = o.value(QStringLiteral("start")).toDouble(0);
			e.endAngle = o.value(QStringLiteral("end")).toDouble(360);
			if (e.radius <= 0) {
				*error = QStringLiteral("The radius must be more than 0");
				return false;
			}
			d.entities << e;
		} else if (op == QLatin1String("text")) {
			e.kind = Entity::Text;
			e.points = { pt(o.value(QStringLiteral("at"))) };
			e.text = o.value(QStringLiteral("text")).toString();
			e.height = o.value(QStringLiteral("height")).toDouble(2.5);
			d.entities << e;
		} else if (op == QLatin1String("layer")) {
			const QString name = o.value(QStringLiteral("name")).toString();
			if (name.isEmpty()) {
				*error = QStringLiteral("A layer needs a name");
				return false;
			}
			if (!d.layers.contains(name)) d.layers << name;
			d.layerColors.insert(name, qBound(1, o.value(QStringLiteral("color")).toInt(d.layerColors.value(name, 7)), 255));
		} else if (op == QLatin1String("remove") || op == QLatin1String("move")) {
			const int i = o.value(QStringLiteral("entity")).toInt(-1);
			if (i < 0 || i >= d.entities.size()) {
				*error = QStringLiteral("No entity %1").arg(i);
				return false;
			}
			if (op == QLatin1String("remove")) d.entities.removeAt(i); else Dxf::translate(d.entities[i], pt(o.value(QStringLiteral("by"))));
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&d](Dxf::Drawing &target) { target = d; });
	refreshLayers();
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
