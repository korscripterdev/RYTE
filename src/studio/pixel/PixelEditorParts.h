#pragma once

// Pixel Studio's pieces shared by its files: the canvas (tools, selection, pen pressure) and helpers.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelOps.h"
#include "studio/pixel/PhotoOps.h"
#include "theme/ThemeManager.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>
#include <memory>

namespace PixelParts {

enum class Tool { Pencil, Brush, Eraser, Line, Fill, Picker, Select, Lasso, Wand, Move };

// One edit (stroke, fill, layer or frame change): the document before and after, so undo is exact.
// QImage sharing keeps this cheap: only the changed image is really copied.
class DocCommand : public QUndoCommand
{
public:
	using Apply = std::function<void(const PixelDoc::Document &, int frame, int layer)>;
	DocCommand(const PixelDoc::Document &before, QPoint beforeAt, const PixelDoc::Document &after, QPoint afterAt, Apply apply)
		: m_before(before)
		, m_after(after)
		, m_beforeAt(beforeAt)
		, m_afterAt(afterAt)
		, m_apply(std::move(apply))
	{
	}
	void undo() override { m_apply(m_before, m_beforeAt.x(), m_beforeAt.y()); }
	void redo() override { m_apply(m_after, m_afterAt.x(), m_afterAt.y()); }

private:
	PixelDoc::Document m_before;
	PixelDoc::Document m_after;
	QPoint m_beforeAt; // (frame, layer)
	QPoint m_afterAt;
	Apply m_apply;
};

} // namespace PixelParts

using namespace PixelParts;

class PixelCanvas : public QWidget
{
public:
	explicit PixelCanvas(QWidget *parent)
		: QWidget(parent)
	{
		setMouseTracking(true);
		setFocusPolicy(Qt::StrongFocus);
		setCursor(Qt::CrossCursor);
		setAttribute(Qt::WA_TabletTracking);
	}

	PixelDoc::Document *doc = nullptr;
	int frame = 0;
	int layer = 0;
	bool onion = false;
	QColor color = QColor(Qt::white); // visible on the dark checkerboard
	Tool tool = Tool::Pencil;
	bool grid = true;
	bool mirror = false;
	int zoom = 16;
	int brushSize = 1;
	QRegion selection; // any shape; empty: none (tools then work on the whole layer)
	int tolerance = 16;	   // magic wand
	bool contiguous = true; // magic wand: only touching pixels
	std::function<void(const PixelDoc::Document &before)> committed; // after a stroke changed the layer
	std::function<void(QColor)> picked;
	std::function<void(QPoint)> hovered;
	std::function<void()> selectionChanged;

	void setZoom(int z)
	{
		zoom = qBound(1, z, 64);
		setFixedSize(doc->width * zoom, doc->height * zoom);
		update();
	}
	void setSelection(const QRegion &r)
	{
		selection = r & QRect(0, 0, doc->width, doc->height);
		update();
		if (selectionChanged) {
			selectionChanged();
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		// Transparency shows as a checkerboard under the pixels.
		const int cell = qMax(4, zoom / 2);
		for (int y = 0; y < height(); y += cell) {
			for (int x = 0; x < width(); x += cell) {
				p.fillRect(x, y, cell, cell, ((x / cell + y / cell) % 2) ? QColor(0x3a, 0x3a, 0x40) : QColor(0x2a, 0x2a, 0x30));
			}
		}
		// Onion skin: the frame before, faint, to line up the next pose.
		if (onion && frame > 0) {
			p.setOpacity(0.3);
			p.drawImage(rect(), PixelDoc::composite(*doc, frame - 1));
			p.setOpacity(1.0);
		}
		p.drawImage(rect(), PixelDoc::composite(*doc, frame)); // scaled without smoothing: crisp pixels
		if (grid && zoom >= 6) {
			p.setPen(QColor(255, 255, 255, 28));
			for (int x = 0; x <= doc->width; ++x) {
				p.drawLine(x * zoom, 0, x * zoom, height());
			}
			for (int y = 0; y <= doc->height; ++y) {
				p.drawLine(0, y * zoom, width(), y * zoom);
			}
		}
		if (mirror) {
			p.setPen(QPen(QColor(61, 109, 242, 160), 1, Qt::DashLine));
			p.drawLine(width() / 2, 0, width() / 2, height());
		}
		if (!selection.isEmpty()) {
			// Marching-ants style outline of any shape: dark and light dashes, visible on any colour.
			QPainterPath path;
			path.addRegion(QTransform::fromScale(zoom, zoom).map(selection));
			path = path.simplified();
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(Qt::black, 1));
			p.drawPath(path);
			p.setPen(QPen(Qt::white, 1, Qt::DashLine));
			p.drawPath(path);
		}
	}

	void mousePressEvent(QMouseEvent *e) override { press(pixelAt(e->position()), e->button() == Qt::RightButton, 1.0); }
	void mouseMoveEvent(QMouseEvent *e) override { move(pixelAt(e->position()), 1.0); }
	void mouseReleaseEvent(QMouseEvent *) override { release(); }

	// A pen: pressure sets the brush size (a light touch draws one pixel).
	void tabletEvent(QTabletEvent *e) override
	{
		const QPoint at = pixelAt(e->position());
		switch (e->type()) {
		case QEvent::TabletPress:
			press(at, e->pointerType() == QPointingDevice::PointerType::Eraser, e->pressure());
			break;
		case QEvent::TabletMove:
			move(at, e->pressure());
			break;
		case QEvent::TabletRelease:
			release();
			break;
		default:
			break;
		}
		e->accept(); // no mouse events made up from it
	}

	void wheelEvent(QWheelEvent *e) override
	{
		if (e->modifiers() & Qt::ControlModifier) {
			setZoom(zoom + (e->angleDelta().y() > 0 ? 2 : -2));
			e->accept();
			return;
		}
		QWidget::wheelEvent(e);
	}

private:
	void press(QPoint at, bool secondary, qreal pressure)
	{
		if (tool == Tool::Picker) {
			const QImage shown = PixelDoc::composite(*doc, frame);
			if (shown.rect().contains(at)) {
				picked(QColor::fromRgba(shown.pixel(at)));
			}
			return;
		}
		m_before = *doc;
		m_last = at;
		m_start = at;
		m_secondary = secondary;
		m_pressure = pressure;
		m_drawing = true;
		// Shift adds to the selection.
		m_baseSelection = (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) ? selection : QRegion();
		if (tool == Tool::Select) {
			setSelection(m_baseSelection + QRect(at, QSize(1, 1)));
			return;
		}
		if (tool == Tool::Lasso) {
			m_lasso = QPolygon { at };
			return;
		}
		if (tool == Tool::Wand) {
			setSelection(m_baseSelection + PixelOps::colorRegion(image(), at, tolerance, contiguous));
			m_drawing = false;
			return;
		}
		if (tool == Tool::Move) {
			// Lift the selected pixels (or the whole layer) off, to carry them around.
			m_moveFrom = selection.isEmpty() ? QRegion(0, 0, doc->width, doc->height) : selection;
			m_floating = PixelOps::extract(image(), m_moveFrom);
			PixelOps::clear(image(), m_moveFrom);
			m_lifted = image();
			PixelOps::stamp(image(), m_floating, m_moveFrom.boundingRect().topLeft()); // until it moves, it stays where it was
			return;
		}
		if (tool == Tool::Brush) {
			PixelOps::softLine(image(), at, at, brushDiameter(), paintColor(), 0.5);
			update();
			return;
		}
		if (tool == Tool::Fill) {
			PixelOps::floodFill(image(), at, paint());
			m_drawing = false;
			finish();
			return;
		}
		if (tool != Tool::Line) {
			PixelOps::plot(image(), PixelOps::brush({ at }, brushPixels()), paint(), mirror);
		}
		update();
	}

	void move(QPoint at, qreal pressure)
	{
		hovered(at);
		if (!m_drawing) {
			return;
		}
		m_pressure = pressure;
		if (tool == Tool::Select) {
			setSelection(m_baseSelection + QRect(m_start, at).normalized().adjusted(0, 0, 1, 1));
			return;
		}
		if (tool == Tool::Lasso) {
			if (m_lasso.isEmpty() || m_lasso.last() != at) {
				m_lasso << at;
			}
			setSelection(m_baseSelection + QRegion(m_lasso));
			return;
		}
		if (tool == Tool::Move) {
			const QPoint offset = at - m_start;
			image() = m_lifted;
			PixelOps::stamp(image(), m_floating, m_moveFrom.boundingRect().topLeft() + offset);
			if (!selection.isEmpty()) {
				selection = m_moveFrom.translated(offset);
			}
			update();
			return;
		}
		if (tool == Tool::Brush) {
			PixelOps::softLine(image(), m_last, at, brushDiameter(), paintColor(), 0.5);
			m_last = at;
			update();
			return;
		}
		if (tool == Tool::Line) {
			image() = m_before.frames.at(frame).at(layer);
			PixelOps::plot(image(), PixelOps::brush(PixelOps::line(m_start, at), brushPixels()), paint(), mirror);
		} else {
			PixelOps::plot(image(), PixelOps::brush(PixelOps::line(m_last, at), brushPixels()), paint(), mirror);
		}
		m_last = at;
		update();
	}

	void release()
	{
		if (!m_drawing) {
			return;
		}
		m_drawing = false;
		if (tool == Tool::Select || tool == Tool::Lasso) {
			if (m_lasso.size() < 3 && tool == Tool::Lasso) {
				setSelection(m_baseSelection); // a click without a drag: nothing to add
			} else if (tool == Tool::Select && m_last == m_start && m_baseSelection.isEmpty() && selection.boundingRect().size() == QSize(1, 1)) {
				setSelection(QRegion()); // a click without a drag clears the selection
			}
			m_lasso.clear();
			return;
		}
		if (tool == Tool::Move && !selection.isEmpty()) {
			setSelection(selection); // keep it within the canvas after the move
		}
		finish();
	}

	int brushPixels() const { return qMax(1, qRound(brushSize * qBound(0.0, m_pressure, 1.0))); }
	double brushDiameter() const { return qMax(1.0, brushSize * qBound(0.05, m_pressure, 1.0)); } // the soft brush: no rounding
	QColor paintColor() const { return m_secondary ? QColor(Qt::transparent) : color; }
	QPoint pixelAt(QPointF pos) const { return QPoint(int(pos.x()) / zoom, int(pos.y()) / zoom); }
	QRgb paint() const { return tool == Tool::Eraser || m_secondary ? qRgba(0, 0, 0, 0) : color.rgba(); }
	QImage &image() { return doc->frames[frame][layer]; }
	void finish()
	{
		if (image() != m_before.frames.at(frame).at(layer)) {
			committed(m_before);
		}
		update();
	}

	PixelDoc::Document m_before;
	QPoint m_last;
	QPoint m_start;
	bool m_drawing = false;
	bool m_secondary = false;
	qreal m_pressure = 1.0;
	QRegion m_moveFrom;
	QRegion m_baseSelection;
	QPolygon m_lasso;
	QImage m_floating;
	QImage m_lifted;
};
