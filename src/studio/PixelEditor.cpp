#include "studio/PixelEditor.h"

#include "studio/PixelDoc.h"
#include "studio/PixelOps.h"
#include "studio/PhotoOps.h"
#include "theme/ThemeManager.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QImageReader>
#include <QImageWriter>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QTimer>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QShortcut>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QTabletEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeData>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QPainterPath>
#include <QSlider>
#include <QTransform>
#include <QSignalBlocker>

#include <cmath>
#include <memory>

namespace {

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

} // namespace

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

PixelEditor::PixelEditor(const QString &path, QSize newSize, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo = new QUndoStack(this);
	m_doc = PixelDoc::make(qBound(1, newSize.width(), PixelDoc::kMaxSide), qBound(1, newSize.height(), PixelDoc::kMaxSide));
	m_doc.layers[0].name = tr("Layer %1").arg(1);
	m_canvas = new PixelCanvas(this);
	m_canvas->doc = &m_doc;

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	const auto toolButton = [&](const QString &text, const QString &tip, bool checkable) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setCheckable(checkable);
		b->setAutoRaise(true);
		bar->addWidget(b);
		return b;
	};
	auto *tools = new QButtonGroup(this);
	const QList<QPair<Tool, QPair<QString, QString>>> toolList {
		{ Tool::Pencil, { tr("Pencil"), tr("Draw pixels (B); right button erases") } },
		{ Tool::Brush, { tr("Brush"), tr("Soft, anti-aliased painting (P); a pen's pressure sets the size") } },
		{ Tool::Eraser, { tr("Eraser"), tr("Make pixels transparent (E)") } },
		{ Tool::Line, { tr("Line"), tr("Drag a straight line (L)") } }, { Tool::Fill, { tr("Fill"), tr("Fill the touching area of one colour (G)") } },
		{ Tool::Picker, { tr("Picker"), tr("Take a colour from the canvas (I)") } },
		{ Tool::Select, { tr("Box Select"), tr("Drag a rectangle to select (M); a click clears it; Shift adds") } },
		{ Tool::Lasso, { tr("Lasso"), tr("Draw around the pixels to select (Q); Shift adds") } },
		{ Tool::Wand, { tr("Wand"), tr("Select the area of one colour (W), within the tolerance; Shift adds") } },
		{ Tool::Move, { tr("Move"), tr("Drag the selected pixels, or the whole layer (V)") } } };
	const QStringList keys { QStringLiteral("B"), QStringLiteral("P"), QStringLiteral("E"), QStringLiteral("L"), QStringLiteral("G"), QStringLiteral("I"),
		QStringLiteral("M"), QStringLiteral("Q"), QStringLiteral("W"), QStringLiteral("V") };
	for (int i = 0; i < toolList.size(); ++i) {
		QToolButton *b = toolButton(toolList.at(i).second.first, toolList.at(i).second.second, true);
		tools->addButton(b, i);
		const Tool t = toolList.at(i).first;
		connect(b, &QToolButton::clicked, this, [this, t] { m_canvas->tool = t; });
		new QShortcut(QKeySequence(keys.at(i)), this, b, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	}
	tools->button(0)->setChecked(true);
	m_moveButton = qobject_cast<QToolButton *>(tools->button(int(toolList.size()) - 1));
	auto *brush = new QSpinBox(this);
	brush->setRange(1, 32);
	brush->setSuffix(tr(" px"));
	brush->setToolTip(tr("Brush size; with a pen, pressure makes it thinner"));
	connect(brush, &QSpinBox::valueChanged, this, [this](int v) { m_canvas->brushSize = v; });
	auto *tolerance = new QSpinBox(this);
	tolerance->setRange(0, 255);
	tolerance->setValue(m_canvas->tolerance);
	tolerance->setPrefix(tr("Tolerance "));
	tolerance->setToolTip(tr("Magic wand: how far a colour may differ (0 = the same colour only)"));
	connect(tolerance, &QSpinBox::valueChanged, this, [this](int v) { m_canvas->tolerance = v; });
	auto *contiguous = new QToolButton(this);
	contiguous->setText(tr("Contiguous"));
	contiguous->setToolTip(tr("Magic wand: only pixels touching the one clicked"));
	contiguous->setCheckable(true);
	contiguous->setAutoRaise(true);
	contiguous->setChecked(true);
	connect(contiguous, &QToolButton::toggled, this, [this](bool on) { m_canvas->contiguous = on; });
	bar->addSpacing(8);
	m_colorButton = toolButton(QString(), tr("Colour"), false);
	m_colorButton->setFixedSize(28, 24);
	connect(m_colorButton, &QToolButton::clicked, this, [this] {
		const QColor c = QColorDialog::getColor(m_canvas->color, this, tr("Colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			setColor(c);
		}
	});
	QToolButton *mirror = toolButton(tr("Mirror"), tr("Draw on both halves at once"), true);
	connect(mirror, &QToolButton::toggled, this, [this](bool on) {
		m_canvas->mirror = on;
		m_canvas->update();
	});
	QToolButton *grid = toolButton(tr("Grid"), tr("Show the pixel grid"), true);
	grid->setChecked(true);
	connect(grid, &QToolButton::toggled, this, [this](bool on) {
		m_canvas->grid = on;
		m_canvas->update();
	});
	QToolButton *zoomOut = toolButton(QStringLiteral("−"), tr("Zoom out (Ctrl+wheel)"), false);
	QToolButton *zoomIn = toolButton(QStringLiteral("+"), tr("Zoom in (Ctrl+wheel)"), false);
	connect(zoomOut, &QToolButton::clicked, this, [this] { m_canvas->setZoom(m_canvas->zoom - 2); updateStatus(); });
	connect(zoomIn, &QToolButton::clicked, this, [this] { m_canvas->setZoom(m_canvas->zoom + 2); updateStatus(); });
	QToolButton *undo = toolButton(tr("Undo"), tr("Undo (Ctrl+Z)"), false);
	QToolButton *redo = toolButton(tr("Redo"), tr("Redo (Ctrl+Shift+Z)"), false);
	connect(undo, &QToolButton::clicked, m_undo, &QUndoStack::undo);
	connect(redo, &QToolButton::clicked, m_undo, &QUndoStack::redo);
	connect(m_undo, &QUndoStack::canUndoChanged, undo, &QToolButton::setEnabled);
	connect(m_undo, &QUndoStack::canRedoChanged, redo, &QToolButton::setEnabled);
	undo->setEnabled(false);
	redo->setEnabled(false);
	new QShortcut(QKeySequence::Undo, this, m_undo, &QUndoStack::undo, Qt::WidgetWithChildrenShortcut);
	new QShortcut(QKeySequence::Redo, this, m_undo, &QUndoStack::redo, Qt::WidgetWithChildrenShortcut);
	QToolButton *edit = toolButton(tr("Edit"), tr("Selection, clipboard, flip, rotate and canvas size"), false);
	edit->setPopupMode(QToolButton::InstantPopup);
	auto *editMenu = new QMenu(edit);
	const auto action = [&](const QString &text, const QKeySequence &keys, std::function<void()> fn) {
		QAction *a = editMenu->addAction(text, this, std::move(fn));
		if (!keys.isEmpty()) {
			// The editor's own keys: the window-wide Edit commands carry none.
			a->setShortcut(keys);
			a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
			addAction(a);
		}
	};
	action(tr("Select All"), QKeySequence::SelectAll, [this] { m_canvas->setSelection(QRegion(0, 0, m_doc.width, m_doc.height)); });
	action(tr("Deselect"), QKeySequence(tr("Ctrl+Shift+A")), [this] { m_canvas->setSelection(QRegion()); });
	action(tr("Invert Selection"), QKeySequence(tr("Ctrl+Shift+I")), [this] {
		m_canvas->setSelection(QRegion(0, 0, m_doc.width, m_doc.height) - m_canvas->selection);
	});
	editMenu->addSeparator();
	action(tr("Copy"), QKeySequence::Copy, [this] { copySelection(false); });
	action(tr("Cut"), QKeySequence::Cut, [this] { copySelection(true); });
	action(tr("Paste"), QKeySequence::Paste, [this] { paste(); });
	action(tr("Delete Pixels"), QKeySequence::Delete, [this] {
		editLayer([](QImage &img, const QRegion &area) { PixelOps::clear(img, area); });
	});
	editMenu->addSeparator();
	action(tr("Flip Horizontally"), QKeySequence(), [this] { editLayer([](QImage &img, const QRegion &area) { PixelOps::flip(img, area, true); }); });
	action(tr("Flip Vertically"), QKeySequence(), [this] { editLayer([](QImage &img, const QRegion &area) { PixelOps::flip(img, area, false); }); });
	action(tr("Rotate 90° Clockwise"), QKeySequence(), [this] { editLayer([](QImage &img, const QRegion &area) { PixelOps::rotate90(img, area); }); });
	action(tr("Transform…"), QKeySequence(tr("Ctrl+T")), [this] { transformDialog(); });
	editMenu->addSeparator();
	action(tr("Adjust Colours…"), QKeySequence(), [this] { adjustDialog(); });
	action(tr("Invert Colours"), QKeySequence(), [this] { editLayer([](QImage &img, const QRegion &area) { PixelOps::invert(img, area); }); });
	action(tr("Grayscale"), QKeySequence(), [this] { editLayer([](QImage &img, const QRegion &area) { PixelOps::grayscale(img, area); }); });
	action(tr("Blur…"), QKeySequence(), [this] {
		bool ok = false;
		const int radius = QInputDialog::getInt(this, tr("Blur"), tr("Radius (pixels):"), 1, 1, 32, 1, &ok);
		if (ok) {
			editLayer([radius](QImage &img, const QRegion &area) { PixelOps::blur(img, area, radius); });
		}
	});
	editMenu->addSeparator();
	action(tr("Load Palette…"), QKeySequence(), [this] { loadPalette(); });
	action(tr("Reset Palette"), QKeySequence(), [this] { setPalette(defaultPalette()); });
	editMenu->addSeparator();
	action(tr("Canvas Size…"), QKeySequence(), [this] { canvasSize(); });
	edit->setMenu(editMenu);
	QToolButton *photo = toolButton(tr("Photo"), tr("Filters, adjustments, image size, crop, text and gradients"), false);
	photo->setPopupMode(QToolButton::InstantPopup);
	buildPhotoMenu(photo);
	bar->addStretch(1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	layout->addLayout(bar);

	// Palette: swatches in rows of 32, rebuilt when a palette file is loaded.
	m_palette = new QGridLayout;
	m_palette->setSpacing(2);
	auto *paletteRow = new QHBoxLayout;
	paletteRow->addLayout(m_palette);
	paletteRow->addStretch(1);
	// Tool options on the palette row: the tool row is full.
	paletteRow->addWidget(brush);
	paletteRow->addWidget(tolerance);
	paletteRow->addWidget(contiguous);
	layout->addLayout(paletteRow);
	setPalette(defaultPalette());

	auto *scroll = new QScrollArea(this);
	scroll->setAlignment(Qt::AlignCenter);
	scroll->setWidget(m_canvas);
	auto *middle = new QHBoxLayout;
	middle->addWidget(scroll, 1);

	// Layers, top layer first as in every paint program.
	auto *side = new QVBoxLayout;
	auto *layersTitle = new QLabel(tr("Layers"), this);
	layersTitle->setObjectName(QStringLiteral("Muted"));
	side->addWidget(layersTitle);
	m_layers = new QListWidget(this);
	m_layers->setFixedWidth(180);
	m_layers->setToolTip(tr("Tick to show or hide; double-click to rename"));
	side->addWidget(m_layers, 1);
	auto *layerButtons = new QHBoxLayout;
	const auto sideButton = [&](QBoxLayout *row, const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	connect(sideButton(layerButtons, QStringLiteral("+"), tr("New layer above")), &QToolButton::clicked, this, [this] {
		const int count = int(m_doc.layers.size());
		if (!editDoc([&](PixelDoc::Document &d) { return PixelDoc::addLayer(d, m_layer, tr("Layer %1").arg(count + 1)); }, m_frame, m_layer + 1)) {
			QMessageBox::information(this, tr("Pixel Studio"), tr("No more layers fit (up to %1, and the whole picture within the size limit).").arg(PixelDoc::kMaxLayers));
		}
	});
	connect(sideButton(layerButtons, QStringLiteral("−"), tr("Delete layer")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::removeLayer(d, m_layer); }, m_frame, qMax(0, m_layer - 1));
	});
	connect(sideButton(layerButtons, QStringLiteral("↑"), tr("Move layer up")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::moveLayer(d, m_layer, m_layer + 1); }, m_frame, m_layer + 1);
	});
	connect(sideButton(layerButtons, QStringLiteral("↓"), tr("Move layer down")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::moveLayer(d, m_layer, m_layer - 1); }, m_frame, m_layer - 1);
	});
	layerButtons->addStretch(1);
	side->addLayout(layerButtons);
	auto *layerForm = new QFormLayout;
	m_layerOpacity = new QSpinBox(this);
	m_layerOpacity->setRange(0, 100);
	m_layerOpacity->setSuffix(QStringLiteral(" %"));
	m_layerBlend = new QComboBox(this);
	const QStringList blendNames { tr("Normal"), tr("Multiply"), tr("Screen"), tr("Overlay"), tr("Add"), tr("Darken"), tr("Lighten") };
	for (int i = 0; i < PixelDoc::blendModes().size(); ++i) {
		m_layerBlend->addItem(blendNames.at(i), PixelDoc::blendModes().at(i));
	}
	layerForm->addRow(tr("Opacity"), m_layerOpacity);
	layerForm->addRow(tr("Blend"), m_layerBlend);
	side->addLayout(layerForm);
	connect(m_layerOpacity, &QSpinBox::valueChanged, this, [this](int v) {
		if (!m_updating && m_doc.layers.at(m_layer).opacity != v) {
			editDoc([&](PixelDoc::Document &d) { return d.layers[m_layer].opacity = v, true; }, m_frame, m_layer);
		}
	});
	connect(m_layerBlend, &QComboBox::currentIndexChanged, this, [this] {
		const QString blend = m_layerBlend->currentData().toString();
		if (!m_updating && m_doc.layers.at(m_layer).blend != blend) {
			editDoc([&](PixelDoc::Document &d) { return d.layers[m_layer].blend = blend, true; }, m_frame, m_layer);
		}
	});
	middle->addLayout(side);
	layout->addLayout(middle, 1);
	connect(m_layers, &QListWidget::currentRowChanged, this, [this](int row) {
		if (!m_updating && row >= 0) {
			setCurrent(m_frame, int(m_doc.layers.size()) - 1 - row);
		}
	});
	connect(m_layers, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		const int layer = int(m_doc.layers.size()) - 1 - m_layers->row(item);
		const bool visible = item->checkState() == Qt::Checked;
		if (!m_updating && layer >= 0 && m_doc.layers.at(layer).visible != visible) {
			editDoc([&](PixelDoc::Document &d) { return d.layers[layer].visible = visible, true; }, m_frame, m_layer);
		}
	});
	connect(m_layers, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		const int layer = int(m_doc.layers.size()) - 1 - m_layers->row(item);
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Rename Layer"), tr("Name:"), QLineEdit::Normal, m_doc.layers.at(layer).name, &ok).trimmed();
		if (ok && !name.isEmpty()) {
			editDoc([&](PixelDoc::Document &d) { return d.layers[layer].name = name.left(100), true; }, m_frame, m_layer);
		}
	});

	// Frames: step, add, delete, onion skin, play.
	auto *frames = new QHBoxLayout;
	connect(sideButton(frames, QStringLiteral("◀"), tr("Previous frame")), &QToolButton::clicked, this, [this] {
		setCurrent((m_frame + int(m_doc.frames.size()) - 1) % int(m_doc.frames.size()), m_layer);
	});
	m_frameLabel = new QLabel(this);
	frames->addWidget(m_frameLabel);
	connect(sideButton(frames, QStringLiteral("▶"), tr("Next frame")), &QToolButton::clicked, this, [this] { setCurrent((m_frame + 1) % int(m_doc.frames.size()), m_layer); });
	connect(sideButton(frames, tr("+ Frame"), tr("Add a copy of this frame after it")), &QToolButton::clicked, this, [this] {
		if (!editDoc([&](PixelDoc::Document &d) { return PixelDoc::addFrame(d, m_frame, true); }, m_frame + 1, m_layer)) {
			QMessageBox::information(this, tr("Pixel Studio"), tr("No more frames fit (up to %1, and the whole picture within the size limit).").arg(PixelDoc::kMaxFrames));
		}
	});
	connect(sideButton(frames, tr("− Frame"), tr("Delete this frame")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::removeFrame(d, m_frame); }, qMax(0, m_frame - 1), m_layer);
	});
	QToolButton *onion = sideButton(frames, tr("Onion Skin"), tr("Show the previous frame faintly"));
	onion->setCheckable(true);
	connect(onion, &QToolButton::toggled, this, [this](bool on) {
		m_canvas->onion = on;
		m_canvas->update();
	});
	QToolButton *play = sideButton(frames, tr("Play"), tr("Play the frames"));
	play->setCheckable(true);
	m_playTimer = new QTimer(this);
	connect(m_playTimer, &QTimer::timeout, this, [this] { setCurrent((m_frame + 1) % int(m_doc.frames.size()), m_layer); });
	connect(play, &QToolButton::toggled, this, [this](bool on) { on ? m_playTimer->start(1000 / qMax(1, m_doc.fps)) : m_playTimer->stop(); });
	m_fps = new QSpinBox(this);
	m_fps->setRange(1, 60);
	m_fps->setSuffix(tr(" fps"));
	frames->addWidget(m_fps);
	connect(m_fps, &QSpinBox::valueChanged, this, [this](int fps) {
		if (!m_updating && fps != m_doc.fps) {
			editDoc([&](PixelDoc::Document &d) { return d.fps = fps, true; }, m_frame, m_layer);
			m_playTimer->setInterval(1000 / fps);
		}
	});
	frames->addStretch(1);
	connect(sideButton(frames, tr("Export Sprite Sheet…"), tr("Every frame side by side in one PNG")), &QToolButton::clicked, this, [this] {
		const QString base = m_path.isEmpty() ? QDir::homePath() + QStringLiteral("/sprites") : QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName();
		const QString path = QFileDialog::getSaveFileName(this, tr("Export Sprite Sheet"), base + QStringLiteral("-sheet.png"), tr("PNG image (*.png)"));
		QImageWriter writer(path, "png");
		if (!path.isEmpty() && !writer.write(PixelDoc::spriteSheet(m_doc))) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), writer.errorString()));
		}
	});
	connect(sideButton(frames, tr("Export GIF…"), tr("An animated GIF of every frame, looping")), &QToolButton::clicked, this, [this] { exportGif(); });
	layout->addLayout(frames);

	m_canvas->committed = [this](const PixelDoc::Document &before) {
		const PixelDoc::Document after = m_doc;
		m_doc = before;
		pushDoc(after, m_frame, m_layer);
	};
	m_canvas->picked = [this](const QColor &c) { setColor(c); };
	m_canvas->hovered = [this](QPoint p) {
		m_status->setText(tr("%1×%2 px · zoom %3× · %4, %5").arg(m_doc.width).arg(m_doc.height).arg(m_canvas->zoom).arg(p.x()).arg(p.y()));
	};
	connect(m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) { emit modificationChanged(!clean); });
	if (!m_path.isEmpty()) {
		reload();
	}
	m_canvas->setZoom(qBound(2, 512 / qMax(m_doc.width, m_doc.height), 32));
	setColor(m_canvas->color);
	refreshPanels();
}

bool PixelEditor::editDoc(const std::function<bool(PixelDoc::Document &)> &edit, int frame, int layer)
{
	PixelDoc::Document after = m_doc;
	if (!edit(after)) {
		return false;
	}
	pushDoc(after, frame, layer);
	return true;
}

void PixelEditor::pushDoc(const PixelDoc::Document &after, int frame, int layer)
{
	m_undo->push(new DocCommand(m_doc, QPoint(m_frame, m_layer), after, QPoint(frame, layer), [this](const PixelDoc::Document &d, int f, int l) {
		m_doc = d;
		setCurrent(f, l);
	})); // applies `after`
}

void PixelEditor::setCurrent(int frame, int layer)
{
	m_frame = qBound(0, frame, int(m_doc.frames.size()) - 1);
	m_layer = qBound(0, layer, int(m_doc.layers.size()) - 1);
	m_canvas->frame = m_frame;
	m_canvas->layer = m_layer;
	if (m_canvas->size() != QSize(m_doc.width, m_doc.height) * m_canvas->zoom) {
		m_canvas->setZoom(m_canvas->zoom);
		m_canvas->setSelection(m_canvas->selection); // the canvas size changed: keep it inside
	}
	m_canvas->update();
	refreshPanels();
}

void PixelEditor::refreshPanels()
{
	m_updating = true;
	m_layers->clear();
	for (int l = int(m_doc.layers.size()) - 1; l >= 0; --l) {
		auto *item = new QListWidgetItem(m_doc.layers.at(l).name, m_layers);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(m_doc.layers.at(l).visible ? Qt::Checked : Qt::Unchecked);
	}
	m_layers->setCurrentRow(int(m_doc.layers.size()) - 1 - m_layer);
	m_frameLabel->setText(tr("Frame %1 / %2").arg(m_frame + 1).arg(m_doc.frames.size()));
	m_fps->setValue(m_doc.fps);
	m_layerOpacity->setValue(m_doc.layers.at(m_layer).opacity);
	m_layerBlend->setCurrentIndex(qMax(0, m_layerBlend->findData(m_doc.layers.at(m_layer).blend)));
	m_updating = false;
	updateStatus();
}

QRegion PixelEditor::workArea() const
{
	return m_canvas->selection.isEmpty() ? QRegion(0, 0, m_doc.width, m_doc.height) : m_canvas->selection;
}

void PixelEditor::editLayer(const std::function<void(QImage &, const QRegion &)> &edit)
{
	const QRegion area = workArea();
	editDoc([&](PixelDoc::Document &d) {
		QImage &img = d.frames[m_frame][m_layer];
		const QImage before = img;
		edit(img, area);
		return img != before; // nothing changed: no undo step
	}, m_frame, m_layer);
}

void PixelEditor::copySelection(bool cut)
{
	QGuiApplication::clipboard()->setImage(PixelOps::extract(m_doc.frames.at(m_frame).at(m_layer), workArea()));
	if (cut) {
		editLayer([](QImage &img, const QRegion &area) { PixelOps::clear(img, area); });
	}
}

void PixelEditor::paste()
{
	QImage image = QGuiApplication::clipboard()->image();
	if (image.isNull()) {
		return;
	}
	image = image.convertToFormat(QImage::Format_ARGB32);
	// Larger than the canvas: only the top-left part fits; say so instead of growing the canvas silently.
	if (image.width() > m_doc.width || image.height() > m_doc.height) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("The pasted picture (%1×%2) is larger than the canvas; only the part that fits is pasted. Use Edit › Canvas Size… first to keep all of it.")
			.arg(image.width()).arg(image.height()));
		image = image.copy(0, 0, qMin(image.width(), m_doc.width), qMin(image.height(), m_doc.height));
	}
	const QPoint at = m_canvas->selection.isEmpty() ? QPoint() : m_canvas->selection.boundingRect().topLeft();
	if (editDoc([&](PixelDoc::Document &d) { return PixelOps::stamp(d.frames[m_frame][m_layer], image, at), true; }, m_frame, m_layer)) {
		// Ready to drag into place.
		m_canvas->setSelection(QRect(at, image.size()));
		m_moveButton->click();
	}
}

void PixelEditor::previewDialog(QDialog &dialog, const std::function<void(QImage &, const QRegion &)> &apply, const std::function<void()> &wire)
{
	// Live preview on the canvas; Cancel puts the picture back, OK makes it one undo step.
	const PixelDoc::Document before = m_doc;
	const QRegion area = workArea();
	const auto preview = [this, before, area, apply] {
		m_doc = before;
		apply(m_doc.frames[m_frame][m_layer], area);
		m_canvas->update();
	};
	wire();
	for (QObject *child : dialog.children()) {
		if (auto *spin = qobject_cast<QAbstractSpinBox *>(child)) {
			connect(spin, &QAbstractSpinBox::editingFinished, &dialog, preview);
		}
		if (auto *sliderBox = qobject_cast<QSpinBox *>(child)) {
			connect(sliderBox, &QSpinBox::valueChanged, &dialog, preview);
		}
		if (auto *box = qobject_cast<QDoubleSpinBox *>(child)) {
			connect(box, &QDoubleSpinBox::valueChanged, &dialog, preview);
		}
		if (auto *slider = qobject_cast<QSlider *>(child)) {
			connect(slider, &QSlider::valueChanged, &dialog, preview);
		}
		if (auto *check = qobject_cast<QCheckBox *>(child)) {
			connect(check, &QCheckBox::toggled, &dialog, preview);
		}
	}
	const bool accepted = dialog.exec() == QDialog::Accepted;
	m_doc = before;
	m_canvas->update();
	if (accepted) {
		editLayer(apply);
	}
}

void PixelEditor::adjustDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Adjust Colours"));
	auto *form = new QFormLayout(&dialog);
	const auto slider = [&](const QString &label) {
		auto *s = new QSlider(Qt::Horizontal, &dialog);
		s->setRange(-100, 100);
		s->setMinimumWidth(220);
		form->addRow(label, s);
		return s;
	};
	QSlider *brightness = slider(tr("Brightness"));
	QSlider *contrast = slider(tr("Contrast"));
	QSlider *saturation = slider(tr("Saturation"));
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [=](QImage &img, const QRegion &area) { PixelOps::adjust(img, area, brightness->value(), contrast->value(), saturation->value()); }, [] {});
}

void PixelEditor::transformDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Transform"));
	auto *form = new QFormLayout(&dialog);
	auto *scale = new QDoubleSpinBox(&dialog);
	scale->setRange(1, 2000);
	scale->setValue(100);
	scale->setSuffix(QStringLiteral(" %"));
	auto *angle = new QDoubleSpinBox(&dialog);
	angle->setRange(-360, 360);
	angle->setSuffix(QStringLiteral("°"));
	auto *smooth = new QCheckBox(tr("Smooth (blends pixels; off keeps pixel art sharp)"), &dialog);
	form->addRow(tr("Scale"), scale);
	form->addRow(tr("Rotation"), angle);
	form->addRow(smooth);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QRect landed;
	previewDialog(dialog, [=, &landed](QImage &img, const QRegion &area) {
		landed = PixelOps::transform(img, area, scale->value() / 100.0, angle->value(), smooth->isChecked());
	}, [] {});
	// The selection follows the moved pixels.
	if (!m_canvas->selection.isEmpty() && landed.isValid()) {
		m_canvas->setSelection(landed);
	}
}

QList<QColor> PixelEditor::defaultPalette()
{
	// Greys, then 12 hues in a dark and a light row.
	QList<QColor> colors;
	for (int i = 0; i < 8; ++i) {
		colors << QColor::fromHsv(0, 0, i * 255 / 7);
	}
	for (int h = 0; h < 12; ++h) {
		colors << QColor::fromHsv(h * 30, 200, 150) << QColor::fromHsv(h * 30, 150, 240);
	}
	return colors;
}

void PixelEditor::setPalette(const QList<QColor> &colors)
{
	while (QLayoutItem *item = m_palette->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	for (int i = 0; i < colors.size(); ++i) {
		auto *swatch = new QToolButton(this);
		swatch->setFixedSize(18, 18);
		swatch->setToolTip(colors.at(i).name());
		swatch->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(255,255,255,40); border-radius: 3px; }").arg(colors.at(i).name()));
		const QColor c = colors.at(i);
		connect(swatch, &QToolButton::clicked, this, [this, c] { setColor(c); });
		m_palette->addWidget(swatch, i / 32, i % 32);
	}
}

void PixelEditor::loadPalette()
{
	const QString path = QFileDialog::getOpenFileName(this, tr("Load Palette"), m_path.isEmpty() ? QDir::homePath() : QFileInfo(m_path).absolutePath(),
		tr("Palettes (*.gpl *.pal *.hex *.txt)"));
	if (path.isEmpty()) {
		return;
	}
	QFile f(path);
	QString error;
	const QList<QColor> colors = f.open(QIODevice::ReadOnly) ? PixelDoc::parsePalette(f.read(1024 * 1024), &error) : QList<QColor>();
	if (colors.isEmpty()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(path).fileName(), error.isEmpty() ? f.errorString() : error));
		return;
	}
	setPalette(colors);
}

void PixelEditor::canvasSize()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Canvas Size"));
	auto *form = new QFormLayout(&dialog);
	auto *w = new QSpinBox(&dialog);
	auto *h = new QSpinBox(&dialog);
	w->setRange(1, PixelDoc::kMaxSide);
	h->setRange(1, PixelDoc::kMaxSide);
	w->setValue(m_doc.width);
	h->setValue(m_doc.height);
	auto *centre = new QCheckBox(tr("Keep the picture centred (else at the top-left)"), &dialog);
	form->addRow(tr("Width"), w);
	form->addRow(tr("Height"), h);
	form->addRow(centre);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted || (w->value() == m_doc.width && h->value() == m_doc.height)) {
		return;
	}
	if (!editDoc([&](PixelDoc::Document &d) { return PixelDoc::resizeCanvas(d, w->value(), h->value(), centre->isChecked()); }, m_frame, m_layer)) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("That size does not fit with this many layers and frames (up to %1 pixels in all).").arg(PixelDoc::kMaxPixels));
	}
}

void PixelEditor::exportGif()
{
	const QString base = m_path.isEmpty() ? QDir::homePath() + QStringLiteral("/animation") : QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export GIF"), base + QStringLiteral(".gif"), tr("GIF image (*.gif)"));
	if (path.isEmpty()) {
		return;
	}
	bool reduced = false;
	const QByteArray gif = PixelDoc::toGif(m_doc, &reduced);
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(gif) != gif.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return;
	}
	if (reduced) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("A GIF frame holds at most 255 colours, so some colours were merged. Half-transparent pixels became either solid or clear."));
	}
}

QString PixelEditor::aiContext() const
{
	// The most used colours, so the AI can talk about the palette.
	QHash<QRgb, int> counts;
	const QImage img = PixelDoc::composite(m_doc, m_frame);
	for (int y = 0; y < img.height(); ++y) {
		for (int x = 0; x < img.width(); ++x) {
			const QRgb p = img.pixel(x, y);
			if (qAlpha(p) > 0) {
				++counts[p];
			}
		}
	}
	QList<QPair<int, QRgb>> sorted;
	for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
		sorted << qMakePair(it.value(), it.key());
	}
	std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	QJsonArray colors;
	for (int i = 0; i < qMin(32, int(sorted.size())); ++i) {
		colors.append(QJsonObject { { QStringLiteral("color"), QColor::fromRgba(sorted.at(i).second).name(QColor::HexArgb) }, { QStringLiteral("pixels"), sorted.at(i).first } });
	}
	return QString::fromUtf8(QJsonDocument(QJsonObject { { QStringLiteral("editor"), QStringLiteral("Pixel Studio") }, { QStringLiteral("file"), m_path },
													  { QStringLiteral("width"), img.width() }, { QStringLiteral("height"), img.height() },
													  { QStringLiteral("currentColor"), m_canvas->color.name(QColor::HexArgb) }, { QStringLiteral("colorsInUse"), colors },
													  { QStringLiteral("layers"), int(m_doc.layers.size()) }, { QStringLiteral("frames"), int(m_doc.frames.size()) },
													  { QStringLiteral("currentFrame"), m_frame + 1 } })
							 .toJson(QJsonDocument::Compact));
}

QString PixelEditor::title() const
{
	return m_path.isEmpty() ? tr("Untitled Pixel Art") : QFileInfo(m_path).fileName();
}

bool PixelEditor::isModified() const
{
	return !m_undo->isClean();
}

void PixelEditor::reload()
{
	PixelDoc::Document doc;
	if (QFileInfo(m_path).suffix().compare(QLatin1String("rypix"), Qt::CaseInsensitive) == 0) {
		QFile f(m_path);
		QString error;
		// Each pixel is at most a few bytes of base64 PNG: a bigger file can't be within the pixel budget.
		if (f.size() > 512LL * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), f.isOpen() ? tr("the file is too large") : f.errorString()));
			return;
		}
		if (!PixelDoc::fromJson(f.readAll(), &doc, &error)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), error));
			return;
		}
	} else if (QImageReader(m_path).imageCount() > 1) {
		// An animation (GIF, animated WebP…): one frame each.
		QString error;
		if (!PixelDoc::fromAnimation(m_path, &doc, &error)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), error));
			return;
		}
		doc.layers[0].name = tr("Layer %1").arg(1);
	} else {
		QImageReader reader(m_path);
		// Pixel art is small; a huge image would make every stroke copy megabytes.
		if (reader.size().width() * qint64(reader.size().height()) > 4096 * 4096) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("%1 is too large for Pixel Studio (up to 4096×4096).").arg(QFileInfo(m_path).fileName()));
			return;
		}
		const QImage image = reader.read();
		if (image.isNull()) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), reader.errorString()));
			return;
		}
		doc = PixelDoc::fromImage(image);
		doc.layers[0].name = tr("Layer %1").arg(1);
	}
	m_doc = doc;
	m_undo->clear();
	setCurrent(0, int(m_doc.layers.size()) - 1);
}

bool PixelEditor::save()
{
	if (m_path.isEmpty()) {
		// An absolute starting folder: an app started from the Finder works in "/", which can't be written.
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
		const bool layered = m_doc.layers.size() > 1 || m_doc.frames.size() > 1;
		QString path = QFileDialog::getSaveFileName(this, tr("Save Pixel Art"),
			QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(layered ? QStringLiteral("pixel-art.rypix") : QStringLiteral("pixel-art.png")),
			tr("PNG image (*.png)") + QStringLiteral(";;") + tr("Pixel Studio, layers and frames (*.rypix)") + QStringLiteral(";;") + tr("GIF image (*.gif)"));
		if (path.isEmpty()) {
			return false;
		}
		if (QFileInfo(path).suffix().isEmpty()) {
			path += layered ? QStringLiteral(".rypix") : QStringLiteral(".png");
		}
		return saveAs(path);
	}
	return saveAs(m_path);
}

bool PixelEditor::saveAs(const QString &target)
{
	QString path = target;
	const bool layered = m_doc.layers.size() > 1 || m_doc.frames.size() > 1;
	bool rypix = QFileInfo(path).suffix().compare(QLatin1String("rypix"), Qt::CaseInsensitive) == 0;
	const bool gif = QFileInfo(path).suffix().compare(QLatin1String("gif"), Qt::CaseInsensitive) == 0;
	// A GIF keeps every frame but flattens the layers; a PNG keeps one flattened frame. Never drop
	// layers or frames without asking.
	const bool loses = gif ? m_doc.layers.size() > 1 : layered;
	if (!rypix && loses) {
		QMessageBox box(QMessageBox::Warning, tr("Pixel Studio"),
			gif ? tr("A GIF keeps every frame but merges the visible layers into one. Save the layers as a .rypix file instead?")
				: tr("A PNG keeps only the visible layers of frame %1, flattened. Save the layers and frames as a .rypix file instead?").arg(m_frame + 1),
			QMessageBox::NoButton, this);
		QPushButton *keep = box.addButton(tr("Save as .rypix"), QMessageBox::AcceptRole);
		QPushButton *flatten = box.addButton(gif ? tr("Merge Layers into GIF") : tr("Flatten to PNG"), QMessageBox::DestructiveRole);
		box.addButton(QMessageBox::Cancel);
		box.exec();
		if (box.clickedButton() == keep) {
			path = QFileInfo(path).absolutePath() + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".rypix");
			rypix = true;
		} else if (box.clickedButton() != flatten) {
			return false;
		}
	}
	QString error;
	if (rypix) {
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(PixelDoc::toJson(m_doc)) < 0 || !f.commit()) {
			error = f.errorString();
		}
	} else if (gif) {
		const QByteArray data = PixelDoc::toGif(m_doc);
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
			error = f.errorString();
		}
	} else {
		QImageWriter writer(path, "png");
		if (!writer.write(PixelDoc::composite(m_doc, layered ? m_frame : 0))) {
			error = writer.errorString();
		}
	}
	if (!error.isEmpty()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), error));
		return false;
	}
	m_path = path;
	m_undo->setClean();
	emit titleChanged();
	return true;
}

void PixelEditor::setColor(const QColor &color)
{
	m_canvas->color = color;
	m_colorButton->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(255,255,255,60); border-radius: 4px; }").arg(color.name(QColor::HexArgb)));
}

void PixelEditor::updateStatus()
{
	m_status->setText(tr("%1×%2 px · zoom %3×").arg(m_doc.width).arg(m_doc.height).arg(m_canvas->zoom));
}

// ---------------------------------------------------------------------------
// Photo menu
// ---------------------------------------------------------------------------

void PixelEditor::buildPhotoMenu(QToolButton *button)
{
	auto *menu = new QMenu(button);
	button->setMenu(menu);
	const auto item = [this](QMenu *m, const QString &text, std::function<void()> fn) { m->addAction(text, this, std::move(fn)); };
	QMenu *adjust = menu->addMenu(tr("Adjustments"));
	item(adjust, tr("Levels…"), [this] {
		filterDialog(tr("Levels"), { { tr("Input black"), { 0, 254, 0, 0 } }, { tr("Input white"), { 1, 255, 255, 0 } }, { tr("Gamma"), { 0.1, 9.99, 1, 2 } },
									   { tr("Output black"), { 0, 255, 0, 0 } }, { tr("Output white"), { 0, 255, 255, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::levels(img, a, int(v[0]), int(v[1]), v[2], int(v[3]), int(v[4])); });
	});
	item(adjust, tr("Curves…"), [this] { curvesDialog(); });
	item(adjust, tr("Auto Levels"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::autoLevels(img, a); }); });
	item(adjust, tr("Exposure…"), [this] {
		filterDialog(tr("Exposure"), { { tr("Stops"), { -5, 5, 0.5, 2 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::exposure(img, a, v[0]); });
	});
	item(adjust, tr("Hue / Saturation…"), [this] {
		filterDialog(tr("Hue / Saturation"), { { tr("Hue"), { -180, 180, 0, 0 } }, { tr("Saturation"), { -100, 100, 0, 0 } }, { tr("Lightness"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::hueSaturation(img, a, int(v[0]), int(v[1]), int(v[2])); });
	});
	item(adjust, tr("Vibrance…"), [this] {
		filterDialog(tr("Vibrance"), { { tr("Amount"), { -100, 100, 30, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::vibrance(img, a, int(v[0])); });
	});
	item(adjust, tr("Colour Balance…"), [this] {
		filterDialog(tr("Colour Balance"), { { tr("Cyan ↔ Red"), { -100, 100, 0, 0 } }, { tr("Magenta ↔ Green"), { -100, 100, 0, 0 } }, { tr("Yellow ↔ Blue"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::colorBalance(img, a, int(v[0]), int(v[1]), int(v[2])); });
	});
	item(adjust, tr("Temperature / Tint…"), [this] {
		filterDialog(tr("Temperature / Tint"), { { tr("Warmth"), { -100, 100, 20, 0 } }, { tr("Tint"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::temperature(img, a, int(v[0]), int(v[1])); });
	});
	item(adjust, tr("Threshold…"), [this] {
		filterDialog(tr("Threshold"), { { tr("Level"), { 0, 255, 128, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::threshold(img, a, int(v[0])); });
	});
	item(adjust, tr("Posterize…"), [this] {
		filterDialog(tr("Posterize"), { { tr("Levels"), { 2, 64, 6, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::posterize(img, a, int(v[0])); });
	});
	item(adjust, tr("Sepia"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::sepia(img, a); }); });
	QMenu *filters = menu->addMenu(tr("Filters"));
	item(filters, tr("Gaussian Blur…"), [this] {
		filterDialog(tr("Gaussian Blur"), { { tr("Radius"), { 0.1, 100, 2, 1 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::gaussianBlur(img, a, v[0]); });
	});
	item(filters, tr("Motion Blur…"), [this] {
		filterDialog(tr("Motion Blur"), { { tr("Angle"), { -180, 180, 0, 0 } }, { tr("Distance"), { 1, 200, 15, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::motionBlur(img, a, v[0], int(v[1])); });
	});
	item(filters, tr("Unsharp Mask…"), [this] {
		filterDialog(tr("Unsharp Mask"), { { tr("Amount"), { 0, 5, 1, 2 } }, { tr("Radius"), { 0.1, 50, 1.5, 1 } }, { tr("Threshold"), { 0, 255, 2, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::unsharpMask(img, a, v[0], v[1], int(v[2])); });
	});
	item(filters, tr("Reduce Noise (Median)…"), [this] {
		filterDialog(tr("Reduce Noise"), { { tr("Radius"), { 1, 8, 1, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::median(img, a, int(v[0])); });
	});
	item(filters, tr("Add Noise…"), [this] {
		filterDialog(tr("Add Noise"), { { tr("Amount"), { 1, 128, 20, 0 } }, { tr("Monochrome (1 = yes)"), { 0, 1, 1, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::addNoise(img, a, int(v[0]), v[1] > 0.5); });
	});
	item(filters, tr("Vignette…"), [this] {
		filterDialog(tr("Vignette"), { { tr("Amount (negative lightens)"), { -1, 1, 0.5, 2 } }, { tr("Clear centre size"), { 0, 1, 0.4, 2 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::vignette(img, a, v[0], v[1]); });
	});
	item(filters, tr("Pixelate…"), [this] {
		filterDialog(tr("Pixelate"), { { tr("Cell size"), { 2, 256, 8, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::pixelate(img, a, int(v[0])); });
	});
	item(filters, tr("Oil Paint…"), [this] {
		filterDialog(tr("Oil Paint"), { { tr("Brush radius"), { 1, 10, 3, 0 } }, { tr("Levels"), { 2, 64, 20, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::oilPaint(img, a, int(v[0]), int(v[1])); });
	});
	item(filters, tr("Emboss"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::emboss(img, a); }); });
	item(filters, tr("Find Edges"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::edges(img, a); }); });
	menu->addSeparator();
	item(menu, tr("Heal Selection (remove a blemish)"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::heal(img, a); }); });
	item(menu, tr("Gradient…"), [this] { gradientDialog(); });
	item(menu, tr("Text…"), [this] { addText(); });
	menu->addSeparator();
	item(menu, tr("Image Size…"), [this] { imageSize(); });
	item(menu, tr("Crop to Selection"), [this] { cropToSelection(); });
}

void PixelEditor::filterDialog(const QString &title, const QList<QPair<QString, QList<double>>> &params,
	const std::function<void(QImage &, const QRegion &, const QList<double> &)> &apply)
{
	QDialog dialog(this);
	dialog.setWindowTitle(title);
	auto *form = new QFormLayout(&dialog);
	QList<QDoubleSpinBox *> boxes;
	for (const auto &p : params) {
		auto *box = new QDoubleSpinBox(&dialog);
		box->setRange(p.second.value(0), p.second.value(1));
		box->setDecimals(int(p.second.value(3)));
		box->setSingleStep(p.second.value(3) >= 2 ? 0.05 : p.second.value(3) >= 1 ? 0.5 : 1);
		box->setValue(p.second.value(2));
		box->setMinimumWidth(120);
		form->addRow(p.first, box);
		boxes << box;
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [boxes, apply](QImage &img, const QRegion &area) {
		QList<double> v;
		for (QDoubleSpinBox *b : boxes) v << b->value();
		apply(img, area, v);
	}, [] {});
}

void PixelEditor::curvesDialog()
{
	// Three movable points (shadows, midtones, highlights) on the curve.
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Curves"));
	auto *form = new QFormLayout(&dialog);
	const auto box = [&](const QString &label, int value) {
		auto *b = new QSpinBox(&dialog);
		b->setRange(0, 255);
		b->setValue(value);
		form->addRow(label, b);
		return b;
	};
	QSpinBox *shadows = box(tr("Shadows (64 →)"), 64);
	QSpinBox *mid = box(tr("Midtones (128 →)"), 128);
	QSpinBox *highlights = box(tr("Highlights (192 →)"), 192);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [=](QImage &img, const QRegion &area) {
		PhotoOps::curves(img, area, { QPointF(0, 0), QPointF(64, shadows->value()), QPointF(128, mid->value()), QPointF(192, highlights->value()), QPointF(255, 255) });
	}, [] {});
}

void PixelEditor::gradientDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Gradient"));
	auto *form = new QFormLayout(&dialog);
	auto colors = std::make_shared<QPair<QColor, QColor>>(m_canvas->color, QColor(255, 255, 255, 0));
	auto *fromButton = new QPushButton(tr("Start colour…"), &dialog);
	auto *toButton = new QPushButton(tr("End colour…"), &dialog);
	auto *angle = new QDoubleSpinBox(&dialog);
	angle->setRange(-360, 360);
	angle->setValue(90);
	angle->setSuffix(QStringLiteral("°"));
	auto *radial = new QCheckBox(tr("Radial (from the centre)"), &dialog);
	form->addRow(fromButton);
	form->addRow(toButton);
	form->addRow(tr("Angle"), angle);
	form->addRow(radial);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(fromButton, &QPushButton::clicked, &dialog, [this, colors, angle] {
		const QColor c = QColorDialog::getColor(colors->first, this, tr("Start colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			colors->first = c;
			emit angle->valueChanged(angle->value()); // refreshes the preview
		}
	});
	connect(toButton, &QPushButton::clicked, &dialog, [this, colors, angle] {
		const QColor c = QColorDialog::getColor(colors->second, this, tr("End colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			colors->second = c;
			emit angle->valueChanged(angle->value());
		}
	});
	previewDialog(dialog, [=](QImage &img, const QRegion &area) { PhotoOps::gradient(img, area, colors->first, colors->second, angle->value(), radial->isChecked()); }, [] {});
}

void PixelEditor::addText()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Text"));
	auto *form = new QFormLayout(&dialog);
	auto *text = new QLineEdit(&dialog);
	text->setPlaceholderText(tr("Text"));
	auto *size = new QSpinBox(&dialog);
	size->setRange(4, 2000);
	size->setValue(qMax(12, m_doc.height / 10));
	size->setSuffix(tr(" px"));
	auto *bold = new QCheckBox(tr("Bold"), &dialog);
	auto *shadow = new QCheckBox(tr("Shadow"), &dialog);
	auto *family = new QComboBox(&dialog);
	family->setEditable(true);
	family->addItems({ font().family(), QStringLiteral("Arial"), QStringLiteral("Georgia"), QStringLiteral("Courier New"), QStringLiteral("Malgun Gothic"),
		QStringLiteral("Apple SD Gothic Neo"), QStringLiteral("Noto Sans CJK KR") });
	form->addRow(tr("Text"), text);
	form->addRow(tr("Font"), family);
	form->addRow(tr("Size"), size);
	form->addRow(bold);
	form->addRow(shadow);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted || text->text().isEmpty()) {
		return;
	}
	QFont f(family->currentText());
	f.setPixelSize(size->value());
	f.setBold(bold->isChecked());
	const QImage rendered = PhotoOps::renderText(text->text(), f, m_canvas->color, shadow->isChecked());
	// On a new layer of its own, at the selection's corner or the middle of the canvas.
	const QRect sel = m_canvas->selection.boundingRect();
	const QPoint at = sel.isEmpty() ? QPoint((m_doc.width - rendered.width()) / 2, (m_doc.height - rendered.height()) / 2) : sel.topLeft();
	const int frame = m_frame, layer = m_layer;
	const QString name = tr("Text: %1").arg(text->text().left(20));
	editDoc([&](PixelDoc::Document &d) {
		if (!PixelDoc::addLayer(d, layer, name)) {
			return false;
		}
		PixelOps::stamp(d.frames[frame][layer + 1], rendered, at);
		return true;
	}, frame, layer + 1);
}

void PixelEditor::imageSize()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Image Size"));
	auto *form = new QFormLayout(&dialog);
	auto *w = new QSpinBox(&dialog);
	auto *h = new QSpinBox(&dialog);
	w->setRange(1, PixelDoc::kMaxSide);
	h->setRange(1, PixelDoc::kMaxSide);
	w->setValue(m_doc.width);
	h->setValue(m_doc.height);
	w->setSuffix(tr(" px"));
	h->setSuffix(tr(" px"));
	auto *keep = new QCheckBox(tr("Keep proportions"), &dialog);
	keep->setChecked(true);
	auto *smooth = new QCheckBox(tr("Smooth (photos); off keeps pixel art sharp"), &dialog);
	smooth->setChecked(m_doc.width > 256 || m_doc.height > 256);
	form->addRow(tr("Width"), w);
	form->addRow(tr("Height"), h);
	form->addRow(keep);
	form->addRow(smooth);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	const double ratio = double(m_doc.height) / qMax(1, m_doc.width);
	connect(w, &QSpinBox::valueChanged, &dialog, [=](int v) {
		if (keep->isChecked()) {
			const QSignalBlocker b(h);
			h->setValue(qMax(1, int(std::lround(v * ratio))));
		}
	});
	connect(h, &QSpinBox::valueChanged, &dialog, [=](int v) {
		if (keep->isChecked()) {
			const QSignalBlocker b(w);
			w->setValue(qMax(1, int(std::lround(v / ratio))));
		}
	});
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const int nw = w->value(), nh = h->value();
	const bool sm = smooth->isChecked();
	if (!PixelDoc::fitsBudget(nw, nh, int(m_doc.layers.size()), int(m_doc.frames.size()))) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("That size does not fit the memory limit for this many layers and frames."));
		return;
	}
	editDoc([=](PixelDoc::Document &d) {
		for (auto &frame : d.frames) {
			for (QImage &img : frame) {
				img = PhotoOps::resized(img, nw, nh, sm);
			}
		}
		d.width = nw;
		d.height = nh;
		return true;
	}, m_frame, m_layer);
	m_canvas->setSelection(QRegion());
}

void PixelEditor::cropToSelection()
{
	const QRect r = m_canvas->selection.boundingRect().intersected(QRect(0, 0, m_doc.width, m_doc.height));
	if (r.isEmpty()) {
		m_status->setText(tr("Select the part to keep first"));
		return;
	}
	editDoc([r](PixelDoc::Document &d) {
		for (auto &frame : d.frames) {
			for (QImage &img : frame) {
				img = img.copy(r);
			}
		}
		d.width = r.width();
		d.height = r.height();
		return true;
	}, m_frame, m_layer);
	m_canvas->setSelection(QRegion());
}
