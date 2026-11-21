// DXF drawings read-only: pan, zoom, layers; export SVG or PNG.
#include "office/viewers/Viewers.h"

#include "office/viewers/ViewerKit.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QSplitter>
#include <QSvgGenerator>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace ViewerKit;

namespace {

class DrawingCanvas : public QWidget
{
public:
	DrawingCanvas(const Dxf::Drawing *d, QWidget *parent)
		: QWidget(parent)
		, m_d(d)
	{
		setMinimumSize(200, 200);
		setCursor(Qt::OpenHandCursor);
	}
	QSet<QString> hidden;
	void fit()
	{
		m_scale = 0;
		update();
	}
	// Drawing units → widget pixels, y up.
	QTransform transform()
	{
		if (m_scale <= 0) {
			const QRectF b = m_d->bounds.isValid() ? m_d->bounds : QRectF(0, 0, 1, 1);
			m_scale = 0.92 * qMin(width() / qMax(1e-9, b.width()), height() / qMax(1e-9, b.height()));
			m_center = b.center();
		}
		QTransform t;
		t.translate(width() / 2.0, height() / 2.0);
		t.scale(m_scale, -m_scale);
		t.translate(-m_center.x(), -m_center.y());
		return t;
	}
	void paintTo(QPainter &p, const QTransform &t, const QColor &background, const QColor &foreground)
	{
		p.fillRect(p.viewport(), background);
		p.setRenderHint(QPainter::Antialiasing);
		p.setTransform(t);
		Dxf::paint(p, *m_d, hidden, foreground, 1.0 / t.m11());
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		paintTo(p, transform(), palette().color(QPalette::Base), palette().color(QPalette::Text));
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_last = e->position();
		setCursor(Qt::ClosedHandCursor);
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!(e->buttons() & Qt::LeftButton)) {
			return;
		}
		const QPointF d = e->position() - m_last;
		m_last = e->position();
		m_center -= QPointF(d.x() / m_scale, -d.y() / m_scale);
		update();
	}
	void mouseReleaseEvent(QMouseEvent *) override { setCursor(Qt::OpenHandCursor); }
	void mouseDoubleClickEvent(QMouseEvent *) override { fit(); }
	void wheelEvent(QWheelEvent *e) override
	{
		// Zoom about the mouse: the point under it stays put.
		const QTransform before = transform();
		const QPointF at = before.inverted().map(e->position());
		m_scale *= e->angleDelta().y() > 0 ? 1.2 : 1 / 1.2;
		const QPointF moved = transform().map(at);
		m_center += QPointF((moved.x() - e->position().x()) / m_scale, -(moved.y() - e->position().y()) / m_scale);
		update();
	}
	void resizeEvent(QResizeEvent *) override { fit(); }

private:
	const Dxf::Drawing *m_d;
	double m_scale = 0;
	QPointF m_center;
	QPointF m_last;
};

} // namespace

DrawingViewer::DrawingViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new DrawingCanvas(&m_drawing, this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Fit"), tr("The whole drawing (double-click)")), &QToolButton::clicked, this, [canvas] { canvas->fit(); });
	connect(toolButton(this, bar, tr("Export…"), tr("Save as SVG or PNG")), &QToolButton::clicked, this, &DrawingViewer::exportAs);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	bar->addWidget(m_info, 1);
	layout->addLayout(bar);
	auto *split = new QSplitter(this);
	split->addWidget(m_canvas);
	m_layers = new QListWidget(split);
	m_layers->setToolTip(tr("Tick to show or hide a layer"));
	split->setSizes({ 900, 180 });
	layout->addWidget(split, 1);
	connect(m_layers, &QListWidget::itemChanged, this, [canvas](QListWidgetItem *item) {
		if (item->checkState() == Qt::Checked) {
			canvas->hidden.remove(item->text());
		} else {
			canvas->hidden.insert(item->text());
		}
		canvas->update();
	});
	reload();
}

QString DrawingViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void DrawingViewer::reload()
{
	QString error;
	if (!Dxf::load(m_path, &m_drawing, &error)) {
		m_drawing = Dxf::Drawing();
		m_info->setText(tr("Could not read the drawing: %1").arg(error));
	} else {
		QStringList skipped;
		for (auto it = m_drawing.skipped.cbegin(); it != m_drawing.skipped.cend(); ++it) {
			skipped << QStringLiteral("%1 %2").arg(it.value()).arg(it.key());
		}
		m_info->setText(tr("%n entity(ies)", nullptr, int(m_drawing.entities.size())) + QStringLiteral(" · %1 × %2").arg(m_drawing.bounds.width(), 0, 'g', 6).arg(m_drawing.bounds.height(), 0, 'g', 6)
			+ (skipped.isEmpty() ? QString() : QStringLiteral(" · ") + tr("not drawn: %1").arg(skipped.join(QStringLiteral(", ")))));
	}
	m_layers->clear();
	for (const QString &layer : std::as_const(m_drawing.layers)) {
		auto *item = new QListWidgetItem(layer, m_layers);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Checked);
	}
	static_cast<DrawingCanvas *>(m_canvas)->fit();
}

void DrawingViewer::exportAs()
{
	auto *canvas = static_cast<DrawingCanvas *>(m_canvas);
	QString filter;
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Drawing"), QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".svg"),
		tr("SVG (*.svg);;PNG image (*.png)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	// The whole drawing, 2000 pixels on its long side, black on white.
	const QRectF b = m_drawing.bounds.isValid() ? m_drawing.bounds : QRectF(0, 0, 1, 1);
	const double scale = 2000 / qMax(b.width(), b.height());
	const QSize size(qMax(1, int(b.width() * scale)) + 40, qMax(1, int(b.height() * scale)) + 40);
	QTransform t;
	t.translate(20, size.height() - 20);
	t.scale(scale, -scale);
	t.translate(-b.left(), -b.top());
	if (path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive) || filter.contains(QLatin1String("PNG"))) {
		QImage image(size, QImage::Format_RGB32);
		QPainter p(&image);
		p.setViewport(image.rect());
		canvas->paintTo(p, t, Qt::white, Qt::black);
		p.end();
		if (!image.save(path, "PNG")) {
			QMessageBox::warning(this, tr("Export"), tr("Could not save %1").arg(QDir::toNativeSeparators(path)));
		}
		return;
	}
	QSvgGenerator svg;
	svg.setFileName(path);
	svg.setSize(size);
	svg.setViewBox(QRect(QPoint(), size));
	svg.setTitle(QFileInfo(m_path).fileName());
	QPainter p(&svg);
	p.setViewport(QRect(QPoint(), size));
	canvas->paintTo(p, t, Qt::white, Qt::black);
}
