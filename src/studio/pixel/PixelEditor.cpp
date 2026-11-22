#include "studio/pixel/PixelEditor.h"

#include "office/common/EditorKit.h"
#include "ui/FlowLayout.h"
#include "studio/pixel/PixelEditorParts.h"

#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelOps.h"
#include "studio/pixel/PhotoOps.h"
#include "theme/ThemeManager.h"

#include <QButtonGroup>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QImageWriter>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QTimer>
#include <QLabel>
#include <QMessageBox>
#include <QScrollArea>
#include <QShortcut>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QMenu>
#include <QComboBox>
#include <QFormLayout>

#include <cmath>
#include <memory>

using namespace PixelParts;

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
	auto *bar = new FlowLayout(nullptr, 2, 4); // wraps in a narrow window instead of cutting labels short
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
	const auto sideButton = [&](QLayout *row, const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	const auto iconButton = [&](QLayout *row, const QString &icon, const QString &tip) {
		QToolButton *b = sideButton(row, QString(), tip);
		EditorKit::setThemeIcon(b, icon);
		b->setAccessibleName(tip);
		return b;
	};
	connect(iconButton(layerButtons, QStringLiteral("plus"), tr("New layer above")), &QToolButton::clicked, this, [this] {
		const int count = int(m_doc.layers.size());
		if (!editDoc([&](PixelDoc::Document &d) { return PixelDoc::addLayer(d, m_layer, tr("Layer %1").arg(count + 1)); }, m_frame, m_layer + 1)) {
			QMessageBox::information(this, tr("Pixel Studio"), tr("No more layers fit (up to %1, and the whole picture within the size limit).").arg(PixelDoc::kMaxLayers));
		}
	});
	connect(iconButton(layerButtons, QStringLiteral("minus"), tr("Delete layer")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::removeLayer(d, m_layer); }, m_frame, qMax(0, m_layer - 1));
	});
	connect(iconButton(layerButtons, QStringLiteral("arrow-up"), tr("Move layer up")), &QToolButton::clicked, this, [this] {
		editDoc([&](PixelDoc::Document &d) { return PixelDoc::moveLayer(d, m_layer, m_layer + 1); }, m_frame, m_layer + 1);
	});
	connect(iconButton(layerButtons, QStringLiteral("arrow-down"), tr("Move layer down")), &QToolButton::clicked, this, [this] {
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
	auto *frames = new FlowLayout(nullptr, 2, 4);
	connect(iconButton(frames, QStringLiteral("chevron-left"), tr("Previous frame")), &QToolButton::clicked, this, [this] {
		setCurrent((m_frame + int(m_doc.frames.size()) - 1) % int(m_doc.frames.size()), m_layer);
	});
	m_frameLabel = new QLabel(this);
	frames->addWidget(m_frameLabel);
	connect(iconButton(frames, QStringLiteral("chevron-right"), tr("Next frame")), &QToolButton::clicked, this, [this] { setCurrent((m_frame + 1) % int(m_doc.frames.size()), m_layer); });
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

QString PixelEditor::title() const
{
	return m_path.isEmpty() ? tr("Untitled Pixel Art") : QFileInfo(m_path).fileName();
}

// The undo stack is deleted with the child widgets, after this; its clear() would report "clean"
// through modificationChanged to listeners that then reach into a half-destroyed tab.
PixelEditor::~PixelEditor()
{
	disconnect(m_undo, nullptr, this, nullptr);
}

bool PixelEditor::isModified() const
{
	return !m_undo->isClean();
}

void PixelEditor::updateStatus()
{
	m_status->setText(tr("%1×%2 px · zoom %3×").arg(m_doc.width).arg(m_doc.height).arg(m_canvas->zoom));
}

// ---------------------------------------------------------------------------
// Photo menu
// ---------------------------------------------------------------------------

