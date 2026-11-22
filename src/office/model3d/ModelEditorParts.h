#pragma once

// The 3D editor's pieces shared by its files: the 3D view (orbit, pan, zoom, G/R/S dragging).
#include "office/model3d/ModelEditor.h"

#include "office/common/EditorKit.h"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <functional>
#include <cmath>

using namespace Scene3D;

class Model3DCanvas : public QWidget
{
public:
	explicit Model3DCanvas(ModelEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMinimumSize(160, 120); // small enough that the list and the fields beside it still fit
		m_full.setSingleShot(true);
		m_full.setInterval(120);
		connect(&m_full, &QTimer::timeout, this, [this] {
			m_draft = false;
			update();
		});
	}
	Camera camera;
	void fit()
	{
		camera.fit(m_editor->scene());
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const QColor bg = palette().color(QPalette::Base).lightness() > 128 ? QColor(0xee, 0xef, 0xf2) : QColor(0x23, 0x25, 0x2b);
		// While dragging, half resolution keeps it smooth; the full picture follows when it stops.
		const qreal factor = m_draft ? 0.5 : devicePixelRatioF();
		const QSize size(qMax(1, int(width() * factor)), qMax(1, int(height() * factor)));
		Scene shown = m_editor->scene();
		if (m_dragging && !m_preview.objects.isEmpty()) {
			shown = m_preview;
		}
		const QImage img = Scene3D::render(shown, size, camera, m_editor->selection(), bg, QColor(0xff, 0xa0, 0x20), m_draft ? nullptr : &m_ids);
		if (!m_draft) {
			m_idSize = size;
		}
		p.drawImage(rect(), img);
		// Axis lines through the selection, coloured X red, Y green, Z blue.
		const QList<int> &sel = m_editor->selection();
		if (sel.size() == 1 && sel.first() < shown.objects.size()) {
			const QVector3D c = shown.objects[sel.first()].position;
			const float len = camera.distance / qMax(0.05f, camera.zoom) * 0.15f;
			const QColor colors[3] = { QColor(230, 70, 70), QColor(70, 190, 90), QColor(70, 120, 235) };
			const QVector3D dirs[3] = { QVector3D(1, 0, 0), QVector3D(0, 1, 0), QVector3D(0, 0, 1) };
			QPointF a;
			if (project(camera, QSize(width(), height()), c, &a)) {
				p.setRenderHint(QPainter::Antialiasing);
				for (int i = 0; i < 3; ++i) {
					QPointF b;
					if (project(camera, QSize(width(), height()), c + dirs[i] * len, &b)) {
						const bool active = m_editor->axis() == QString(QChar('x' + i));
						p.setPen(QPen(colors[i], active ? 3.5 : 2));
						p.drawLine(a, b);
						p.drawText(b + QPointF(4, -4), QString(QChar('X' + i)));
					}
				}
			}
		}
		p.setPen(palette().color(QPalette::Text));
		p.drawText(rect().adjusted(8, 6, -8, -6), Qt::AlignLeft | Qt::AlignTop,
			ModelEditor::tr("Drag: turn · right-drag: pan · wheel: zoom · G/R/S: move/rotate/scale · X/Y/Z: axis · F: fit"));
	}

	int objectAt(QPointF pos) const
	{
		if (m_idSize.isEmpty() || m_ids.isEmpty()) {
			return -1;
		}
		const int x = int(pos.x() * m_idSize.width() / qMax(1, width())), y = int(pos.y() * m_idSize.height() / qMax(1, height()));
		if (x < 0 || y < 0 || x >= m_idSize.width() || y >= m_idSize.height()) {
			return -1;
		}
		return m_ids.value(qsizetype(y) * m_idSize.width() + x, -1);
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		setFocus();
		m_press = m_last = e->position();
		m_button = e->button();
		m_moved = false;
		if (e->button() == Qt::LeftButton) {
			const int hit = objectAt(e->position());
			QList<int> &sel = m_editor->selection();
			if (hit >= 0 && sel.contains(hit) && !(e->modifiers() & Qt::ShiftModifier)) {
				m_dragging = true; // transform the selection
				m_preview = m_editor->scene();
			} else {
				m_dragging = false;
			}
		}
	}

	QVector3D axisVector() const
	{
		const QString a = m_editor->axis();
		return a == QLatin1String("x") ? QVector3D(1, 0, 0) : a == QLatin1String("y") ? QVector3D(0, 1, 0) : a == QLatin1String("z") ? QVector3D(0, 0, 1) : QVector3D();
	}

	void cameraBasis(QVector3D *right, QVector3D *up) const
	{
		const float yaw = qDegreesToRadians(camera.yaw), pitch = qDegreesToRadians(camera.pitch);
		const QVector3D eyeDir(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
		const QVector3D forward = -eyeDir;
		*right = QVector3D::crossProduct(forward, QVector3D(0, 1, 0)).normalized();
		*up = QVector3D::crossProduct(*right, forward).normalized();
	}

	void mouseMoveEvent(QMouseEvent *e) override
	{
		const QPointF d = e->position() - m_last;
		m_last = e->position();
		if ((e->position() - m_press).manhattanLength() > 3) {
			m_moved = true;
		}
		if (!(e->buttons() & (Qt::LeftButton | Qt::RightButton | Qt::MiddleButton))) {
			return;
		}
		m_draft = true;
		m_full.start();
		if (m_dragging && (e->buttons() & Qt::LeftButton)) {
			const QPointF total = e->position() - m_press;
			const float perPixel = 2 * camera.distance / qMax(0.05f, camera.zoom) * std::tan(qDegreesToRadians(20.0f)) / qMax(1, height());
			QVector3D right, up;
			cameraBasis(&right, &up);
			const Scene &base = m_editor->scene();
			m_preview = base;
			const QVector3D axis = axisVector();
			for (int i : m_editor->selection()) {
				if (i >= m_preview.objects.size()) continue;
				Object &o = m_preview.objects[i];
				const Object &orig = base.objects[i];
				if (m_editor->mode() == QLatin1String("move")) {
					QVector3D move = (right * float(total.x()) - up * float(total.y())) * perPixel;
					if (!axis.isNull()) {
						move = axis * QVector3D::dotProduct(move, axis);
					}
					o.position = orig.position + move;
				} else if (m_editor->mode() == QLatin1String("rotate")) {
					const float degrees = float(total.x()) * 0.5f;
					QVector3D r = orig.rotation;
					const QString a = m_editor->axis().isEmpty() ? QStringLiteral("y") : m_editor->axis();
					if (a == QLatin1String("x")) r.setX(r.x() + degrees);
					else if (a == QLatin1String("y")) r.setY(r.y() + degrees);
					else r.setZ(r.z() + degrees);
					o.rotation = r;
				} else {
					const float f = std::exp(float(-total.y()) * 0.01f);
					o.scale = axis.isNull() ? orig.scale * f : orig.scale * (QVector3D(1, 1, 1) + axis * (f - 1));
				}
			}
			update();
			return;
		}
		if (e->buttons() & Qt::LeftButton) {
			camera.yaw -= float(d.x()) * 0.5f;
			camera.pitch = qBound(-89.0f, camera.pitch + float(d.y()) * 0.5f, 89.0f);
		} else {
			QVector3D right, up;
			cameraBasis(&right, &up);
			const float perPixel = 2 * camera.distance / qMax(0.05f, camera.zoom) * std::tan(qDegreesToRadians(20.0f)) / qMax(1, height());
			camera.target += (-right * float(d.x()) + up * float(d.y())) * perPixel;
		}
		update();
	}

	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if (m_dragging && m_moved) {
			const Scene after = m_preview;
			m_dragging = false;
			m_editor->edit(m_editor->mode() == QLatin1String("move") ? ModelEditor::tr("Move") : m_editor->mode() == QLatin1String("rotate") ? ModelEditor::tr("Rotate") : ModelEditor::tr("Scale"),
				[after](Scene &s) { s = after; });
		} else if (!m_moved && m_button == Qt::LeftButton) {
			const int hit = objectAt(e->position());
			QList<int> &sel = m_editor->selection();
			if (e->modifiers() & Qt::ShiftModifier) {
				if (hit >= 0) {
					sel.contains(hit) ? void(sel.removeAll(hit)) : sel.append(hit);
				}
			} else {
				sel.clear();
				if (hit >= 0) sel << hit;
			}
			m_editor->selectionChanged();
		}
		m_dragging = false;
		m_draft = false;
		update();
	}

	void wheelEvent(QWheelEvent *e) override
	{
		camera.zoom = qBound(0.02f, camera.zoom * std::pow(1.0015f, float(e->angleDelta().y())), 200.0f);
		m_draft = true;
		m_full.start();
		update();
	}

	void keyPressEvent(QKeyEvent *e) override
	{
		switch (e->key()) {
		case Qt::Key_F: fit(); return;
		default: QWidget::keyPressEvent(e);
		}
	}

private:
	ModelEditor *m_editor;
	QPointF m_press, m_last;
	Qt::MouseButton m_button = Qt::NoButton;
	bool m_dragging = false, m_moved = false, m_draft = false;
	Scene m_preview;
	QList<int> m_ids;
	QSize m_idSize;
	QTimer m_full;
};
