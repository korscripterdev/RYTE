#include "studio/PixelEditor.h"

#include "studio/PixelOps.h"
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
#include <QStandardPaths>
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

namespace {

enum class Tool { Pencil, Eraser, Line, Fill, Picker };

// One stroke (or fill): the image before and after, so undo is exact.
class StrokeCommand : public QUndoCommand
{
public:
	StrokeCommand(QImage *target, const QImage &before, const QImage &after, std::function<void()> changed)
		: m_target(target)
		, m_before(before)
		, m_after(after)
		, m_changed(std::move(changed))
	{
	}
	void undo() override
	{
		*m_target = m_before;
		m_changed();
	}
	void redo() override
	{
		*m_target = m_after;
		m_changed();
	}

private:
	QImage *m_target;
	QImage m_before;
	QImage m_after;
	std::function<void()> m_changed;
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
	}

	QImage image;
	QColor color = QColor(Qt::white); // visible on the dark checkerboard
	Tool tool = Tool::Pencil;
	bool grid = true;
	bool mirror = false;
	int zoom = 16;
	QUndoStack *undo = nullptr;
	std::function<void()> changed;
	std::function<void(QColor)> picked;
	std::function<void(QPoint)> hovered;

	void setZoom(int z)
	{
		zoom = qBound(1, z, 64);
		setFixedSize(image.width() * zoom, image.height() * zoom);
		update();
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
		p.drawImage(rect(), image); // scaled without smoothing: crisp pixels
		if (grid && zoom >= 6) {
			p.setPen(QColor(255, 255, 255, 28));
			for (int x = 0; x <= image.width(); ++x) {
				p.drawLine(x * zoom, 0, x * zoom, height());
			}
			for (int y = 0; y <= image.height(); ++y) {
				p.drawLine(0, y * zoom, width(), y * zoom);
			}
		}
		if (mirror) {
			p.setPen(QPen(QColor(61, 109, 242, 160), 1, Qt::DashLine));
			p.drawLine(width() / 2, 0, width() / 2, height());
		}
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		const QPoint at = pixelAt(e->position());
		const bool secondary = e->button() == Qt::RightButton;
		if (tool == Tool::Picker && image.rect().contains(at)) {
			picked(QColor::fromRgba(image.pixel(at)));
			return;
		}
		m_before = image;
		m_last = at;
		m_start = at;
		m_secondary = secondary;
		if (tool == Tool::Fill) {
			PixelOps::floodFill(image, at, paint());
			finish();
			return;
		}
		if (tool != Tool::Line) {
			PixelOps::plot(image, { at }, paint(), mirror);
		}
		m_drawing = true;
		update();
	}

	void mouseMoveEvent(QMouseEvent *e) override
	{
		const QPoint at = pixelAt(e->position());
		hovered(at);
		if (!m_drawing) {
			return;
		}
		if (tool == Tool::Line) {
			image = m_before;
			PixelOps::plot(image, PixelOps::line(m_start, at), paint(), mirror);
		} else {
			PixelOps::plot(image, PixelOps::line(m_last, at), paint(), mirror);
		}
		m_last = at;
		update();
	}

	void mouseReleaseEvent(QMouseEvent *) override
	{
		if (m_drawing) {
			m_drawing = false;
			finish();
		}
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
	QPoint pixelAt(QPointF pos) const { return QPoint(int(pos.x()) / zoom, int(pos.y()) / zoom); }
	QRgb paint() const { return tool == Tool::Eraser || m_secondary ? qRgba(0, 0, 0, 0) : color.rgba(); }
	void finish()
	{
		if (image != m_before) {
			const QImage after = image;
			image = m_before;
			undo->push(new StrokeCommand(&image, m_before, after, changed)); // applies `after`
		}
		update();
	}

	QImage m_before;
	QPoint m_last;
	QPoint m_start;
	bool m_drawing = false;
	bool m_secondary = false;
};

PixelEditor::PixelEditor(const QString &path, QSize newSize, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo = new QUndoStack(this);
	m_canvas = new PixelCanvas(this);
	m_canvas->undo = m_undo;
	m_canvas->image = PixelOps::blank(newSize.width(), newSize.height());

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
		{ Tool::Pencil, { tr("Pencil"), tr("Draw pixels (B); right button erases") } }, { Tool::Eraser, { tr("Eraser"), tr("Make pixels transparent (E)") } },
		{ Tool::Line, { tr("Line"), tr("Drag a straight line (L)") } }, { Tool::Fill, { tr("Fill"), tr("Fill the touching area of one colour (G)") } },
		{ Tool::Picker, { tr("Picker"), tr("Take a colour from the canvas (I)") } } };
	const QStringList keys { QStringLiteral("B"), QStringLiteral("E"), QStringLiteral("L"), QStringLiteral("G"), QStringLiteral("I") };
	for (int i = 0; i < toolList.size(); ++i) {
		QToolButton *b = toolButton(toolList.at(i).second.first, toolList.at(i).second.second, true);
		tools->addButton(b, i);
		const Tool t = toolList.at(i).first;
		connect(b, &QToolButton::clicked, this, [this, t] { m_canvas->tool = t; });
		new QShortcut(QKeySequence(keys.at(i)), this, b, &QToolButton::click, Qt::WidgetWithChildrenShortcut);
	}
	tools->button(0)->setChecked(true);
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
	bar->addStretch(1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_status);
	layout->addLayout(bar);

	// Palette: greys, then 12 hues in a dark and a light row.
	auto *palette = new QGridLayout;
	palette->setSpacing(2);
	QList<QColor> colors;
	for (int i = 0; i < 8; ++i) {
		colors << QColor::fromHsv(0, 0, i * 255 / 7);
	}
	for (int h = 0; h < 12; ++h) {
		colors << QColor::fromHsv(h * 30, 200, 150) << QColor::fromHsv(h * 30, 150, 240);
	}
	for (int i = 0; i < colors.size(); ++i) {
		auto *swatch = new QToolButton(this);
		swatch->setFixedSize(18, 18);
		swatch->setToolTip(colors.at(i).name());
		swatch->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(255,255,255,40); border-radius: 3px; }").arg(colors.at(i).name()));
		const QColor c = colors.at(i);
		connect(swatch, &QToolButton::clicked, this, [this, c] { setColor(c); });
		palette->addWidget(swatch, 0, i);
	}
	auto *paletteRow = new QHBoxLayout;
	paletteRow->addLayout(palette);
	paletteRow->addStretch(1);
	layout->addLayout(paletteRow);

	auto *scroll = new QScrollArea(this);
	scroll->setAlignment(Qt::AlignCenter);
	scroll->setWidget(m_canvas);
	layout->addWidget(scroll, 1);

	m_canvas->changed = [this] {
		m_canvas->update();
		updateStatus();
	};
	m_canvas->picked = [this](const QColor &c) { setColor(c); };
	m_canvas->hovered = [this](QPoint p) {
		m_status->setText(tr("%1×%2 px · zoom %3× · %4, %5").arg(m_canvas->image.width()).arg(m_canvas->image.height()).arg(m_canvas->zoom).arg(p.x()).arg(p.y()));
	};
	connect(m_undo, &QUndoStack::cleanChanged, this, [this](bool clean) { emit modificationChanged(!clean); });
	if (!m_path.isEmpty()) {
		reload();
	}
	m_canvas->setZoom(qBound(2, 512 / qMax(m_canvas->image.width(), m_canvas->image.height()), 32));
	setColor(m_canvas->color);
	updateStatus();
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
	QImageReader reader(m_path);
	// Pixel art is small; a huge image would make every stroke copy megabytes.
	if (reader.size().width() * qint64(reader.size().height()) > 4096 * 4096) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("%1 is too large for Pixel Studio (up to 4096×4096).").arg(QFileInfo(m_path).fileName()));
		return;
	}
	QImage image = reader.read();
	if (image.isNull()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), reader.errorString()));
		return;
	}
	m_canvas->image = image.convertToFormat(QImage::Format_ARGB32);
	m_undo->clear();
	m_canvas->setZoom(m_canvas->zoom);
}

bool PixelEditor::save()
{
	if (m_path.isEmpty()) {
		// An absolute starting folder: an app started from the Finder works in "/", which can't be written.
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
		QString path = QFileDialog::getSaveFileName(this, tr("Save Pixel Art"), QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(QStringLiteral("pixel-art.png")),
			tr("PNG image (*.png)"));
		if (path.isEmpty()) {
			return false;
		}
		if (QFileInfo(path).suffix().isEmpty()) {
			path += QStringLiteral(".png");
		}
		return saveAs(path);
	}
	return saveAs(m_path);
}

bool PixelEditor::saveAs(const QString &path)
{
	QImageWriter writer(path, "png");
	if (!writer.write(m_canvas->image)) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), writer.errorString()));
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
	m_status->setText(tr("%1×%2 px · zoom %3×").arg(m_canvas->image.width()).arg(m_canvas->image.height()).arg(m_canvas->zoom));
}
