// 3D models read-only (.obj .stl .ply): drag to turn, wheel to zoom.
#include "office/viewers/Viewers.h"

#include "office/viewers/ViewerKit.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace ViewerKit;

namespace {

class ModelCanvas : public QWidget
{
public:
	explicit ModelCanvas(const Mesh::Model *model, QWidget *parent)
		: QWidget(parent)
		, m_model(model)
	{
		setMinimumSize(200, 200);
		setCursor(Qt::OpenHandCursor);
	}
	Mesh::View view;
	void resetView()
	{
		view = Mesh::View();
		m_dirty = true;
		update();
	}
	void changed()
	{
		m_dirty = true;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		// Half resolution while turning keeps big models smooth; full again on release.
		const qreal factor = m_dragging ? 0.5 : 1.0;
		const QSize size = (QSizeF(this->size()) * devicePixelRatioF() * factor).toSize();
		if (m_dirty || m_image.size() != size) {
			m_image = Mesh::render(*m_model, size, view, QColor(0x9e, 0xb8, 0xe6), palette().color(QPalette::Base));
			m_dirty = false;
		}
		QPainter p(this);
		p.drawImage(rect(), m_image);
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_last = e->position();
		m_dragging = true;
		setCursor(Qt::ClosedHandCursor);
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (!m_dragging) {
			return;
		}
		const QPointF d = e->position() - m_last;
		m_last = e->position();
		view.yaw += float(d.x() * 0.5);
		view.pitch = qBound(-89.0f, view.pitch + float(d.y() * 0.5), 89.0f);
		changed();
	}
	void mouseReleaseEvent(QMouseEvent *) override
	{
		m_dragging = false;
		setCursor(Qt::OpenHandCursor);
		changed();
	}
	void wheelEvent(QWheelEvent *e) override
	{
		view.zoom = qBound(0.1f, view.zoom * (e->angleDelta().y() > 0 ? 1.15f : 1 / 1.15f), 50.0f);
		changed();
	}
	void mouseDoubleClickEvent(QMouseEvent *) override { resetView(); }

private:
	const Mesh::Model *m_model;
	QImage m_image;
	QPointF m_last;
	bool m_dragging = false;
	bool m_dirty = true;
};

} // namespace

bool ModelViewer::handles(const QString &path)
{
	return QStringList { QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply") }.contains(suffixOf(path));
}

ModelViewer::ModelViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new ModelCanvas(&m_model, this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Reset View"), tr("Back to the first view (double-click)")), &QToolButton::clicked, this, [canvas] { canvas->resetView(); });
	QToolButton *wire = toolButton(this, bar, tr("Wireframe"), tr("Show the triangles' edges"));
	wire->setCheckable(true);
	connect(wire, &QToolButton::toggled, this, [canvas](bool on) {
		canvas->view.wireframe = on;
		canvas->changed();
	});
	connect(toolButton(this, bar, tr("Export PNG…"), tr("Save this view as a picture")), &QToolButton::clicked, this, [this, canvas] {
		const QString path = QFileDialog::getSaveFileName(this, tr("Export PNG"), QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".png"),
			tr("PNG image (*.png)"));
		if (!path.isEmpty() && !Mesh::render(m_model, QSize(1600, 1200), canvas->view, QColor(0x9e, 0xb8, 0xe6), Qt::white).save(path, "PNG")) {
			QMessageBox::warning(this, tr("Export PNG"), tr("Could not save %1").arg(QDir::toNativeSeparators(path)));
		}
	});
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	bar->addStretch(1);
	bar->addWidget(m_info);
	layout->addLayout(bar);
	layout->addWidget(m_canvas, 1);
	reload();
}

QString ModelViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void ModelViewer::reload()
{
	QString error;
	if (!Mesh::load(m_path, &m_model, &error)) {
		m_model = Mesh::Model();
		m_info->setText(tr("Could not read the model: %1").arg(error));
	} else {
		const QVector3D size = m_model.max - m_model.min;
		m_info->setText(tr("%n triangle(s)", nullptr, int(m_model.triangles.size())) + QStringLiteral(" · ") + tr("%n vertex(es)", nullptr, int(m_model.vertices.size()))
			+ QStringLiteral(" · %1 × %2 × %3 · ").arg(size.x(), 0, 'g', 4).arg(size.y(), 0, 'g', 4).arg(size.z(), 0, 'g', 4)
			+ tr("shape only: materials and textures are not shown"));
	}
	static_cast<ModelCanvas *>(m_canvas)->changed();
}
