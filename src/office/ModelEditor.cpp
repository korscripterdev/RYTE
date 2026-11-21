#include "office/ModelEditor.h"

#include "office/EditorKit.h"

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

// ---- Canvas -----------------------------------------------------------------------------------

class Model3DCanvas : public QWidget
{
public:
	explicit Model3DCanvas(ModelEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMinimumSize(300, 200);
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

// ---- Editor ----------------------------------------------------------------------------------

bool ModelEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply"), QStringLiteral("gltf"), QStringLiteral("glb"),
		QStringLiteral("fbx"), QStringLiteral("ryscene3d") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

ModelEditor::ModelEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_undo(new QUndoStack(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_undo->setUndoLimit(100);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_canvas = new Model3DCanvas(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	auto *split = new QSplitter(this);
	m_list = new QListWidget(split);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setMinimumWidth(150);
	split->addWidget(m_list);
	split->addWidget(m_canvas);
	auto *props = new QWidget(split);
	auto *form = new QFormLayout(props);
	m_name = new QLineEdit(props);
	form->addRow(tr("Name"), m_name);
	const char *labels[3] = { "X", "Y", "Z" };
	const auto row = [&](const QString &title, QDoubleSpinBox **boxes, double step, int decimals) {
		auto *w = new QWidget(props);
		auto *h = new QHBoxLayout(w);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(2);
		for (int i = 0; i < 3; ++i) {
			boxes[i] = new QDoubleSpinBox(w);
			boxes[i]->setRange(-1e7, 1e7);
			boxes[i]->setDecimals(decimals);
			boxes[i]->setSingleStep(step);
			boxes[i]->setPrefix(QString::fromLatin1(labels[i]) + QLatin1Char(' '));
			h->addWidget(boxes[i]);
		}
		form->addRow(title, w);
	};
	row(tr("Position"), m_pos, 0.1, 3);
	row(tr("Rotation"), m_rot, 5, 1);
	row(tr("Scale"), m_scale, 0.1, 3);
	m_color = new QToolButton(props);
	m_color->setText(tr("Colour…"));
	m_color->setAutoRaise(true);
	form->addRow(tr("Colour"), m_color);
	m_info = new QLabel(props);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setWordWrap(true);
	form->addRow(m_info);
	split->addWidget(props);
	split->setStretchFactor(1, 1);
	split->setSizes({ 170, 800, 260 });
	layout->addWidget(split, 1);

	const auto apply = [this] {
		if (m_updating || m_selected.size() != 1) return;
		const int i = m_selected.first();
		const QVector3D pos(float(m_pos[0]->value()), float(m_pos[1]->value()), float(m_pos[2]->value()));
		const QVector3D rot(float(m_rot[0]->value()), float(m_rot[1]->value()), float(m_rot[2]->value()));
		const QVector3D sc(float(m_scale[0]->value()), float(m_scale[1]->value()), float(m_scale[2]->value()));
		edit(tr("Transform"), [i, pos, rot, sc](Scene &s) {
			s.objects[i].position = pos;
			s.objects[i].rotation = rot;
			s.objects[i].scale = sc;
		}, true);
	};
	for (int k = 0; k < 3; ++k) {
		for (QDoubleSpinBox *b : { m_pos[k], m_rot[k], m_scale[k] }) {
			connect(b, &QDoubleSpinBox::editingFinished, this, apply);
		}
	}
	connect(m_name, &QLineEdit::editingFinished, this, [this] {
		if (m_updating || m_selected.size() != 1) return;
		const int i = m_selected.first();
		const QString name = m_name->text().trimmed();
		if (name.isEmpty() || name == m_scene.objects[i].name) return;
		edit(tr("Rename"), [i, name](Scene &s) { s.objects[i].name = name; });
	});
	connect(m_color, &QToolButton::clicked, this, [this] {
		if (m_selected.isEmpty()) return;
		const QColor c = EditorKit::pickColor(this, m_scene.objects[m_selected.first()].color, tr("Colour"));
		if (!c.isValid()) return;
		const QList<int> sel = m_selected;
		edit(tr("Colour"), [sel, c](Scene &s) { for (int i : sel) s.objects[i].color = c; });
	});
	connect(m_list, &QListWidget::itemSelectionChanged, this, [this] {
		if (m_updating) return;
		m_selected.clear();
		for (QListWidgetItem *item : m_list->selectedItems()) {
			m_selected << m_list->row(item);
		}
		m_canvas->update();
		refreshProperties();
	});
	connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (m_updating) return;
		const int i = m_list->row(item);
		const bool visible = item->checkState() == Qt::Checked;
		if (i >= 0 && i < m_scene.objects.size() && m_scene.objects[i].visible != visible) {
			edit(visible ? tr("Show") : tr("Hide"), [i, visible](Scene &s) { s.objects[i].visible = visible; });
		}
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
	shortcut(QKeySequence(Qt::Key_Delete), [this] {
		if (m_selected.isEmpty() || !m_canvas->hasFocus()) return;
		QList<int> sel = m_selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		m_selected.clear();
		edit(tr("Delete"), [sel](Scene &s) { for (int i : sel) s.objects.removeAt(i); });
	});
	shortcut(QKeySequence(QStringLiteral("Ctrl+D")), [this] {
		if (m_selected.isEmpty()) return;
		const QList<int> sel = m_selected;
		edit(tr("Duplicate"), [sel](Scene &s) {
			for (int i : sel) {
				Object o = s.objects[i];
				o.name += QStringLiteral(" copy");
				o.position += QVector3D(0.2f, 0, 0.2f);
				s.objects << o;
			}
		});
	});
	const auto setMode = [this](const QString &mode) {
		m_mode = mode;
		m_canvas->update();
	};
	shortcut(QKeySequence(Qt::Key_G), [setMode] { setMode(QStringLiteral("move")); });
	shortcut(QKeySequence(Qt::Key_R), [setMode] { setMode(QStringLiteral("rotate")); });
	shortcut(QKeySequence(Qt::Key_S), [setMode] { setMode(QStringLiteral("scale")); });
	for (const QString &a : { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") }) {
		shortcut(QKeySequence(a.toUpper()), [this, a] {
			m_axis = m_axis == a ? QString() : a;
			m_canvas->update();
		});
	}
	reload();
}

void ModelEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	QMenu *exp = EditorKit::menuButton(bar, tr("Export"), tr("GLB, glTF, OBJ, STL, PLY or a picture"));
	EditorKit::add(exp, tr("Model…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Model"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".glb"),
			tr("glTF binary (*.glb);;glTF (*.gltf);;Wavefront OBJ (*.obj);;STL (*.stl);;PLY (*.ply);;RYTE scene (*.ryscene3d)"));
		QString error;
		if (!path.isEmpty() && !Scene3D::save(path, m_scene, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	EditorKit::add(exp, tr("Picture (PNG)…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Picture"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".png"), tr("PNG (*.png)"));
		if (path.isEmpty()) return;
		Scene3D::render(m_scene, QSize(1920, 1080), m_canvas->camera, {}, QColor(0xee, 0xef, 0xf2), Qt::transparent).save(path);
	});
	bar->addSeparator();
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	QMenu *add = EditorKit::menuButton(bar, tr("Add"), tr("Primitives and other models"));
	const QStringList names { tr("Cube"), tr("Sphere"), tr("Cylinder"), tr("Cone"), tr("Plane"), tr("Torus") };
	for (int i = 0; i < names.size(); ++i) {
		const QString label = names[i];
		EditorKit::add(add, label, [this, i, label] {
			Object o = makePrimitive(Primitive(i), 32);
			o.name = label;
			o.position = m_canvas->camera.target;
			edit(tr("Add %1").arg(label), [o](Scene &s) { s.objects << o; });
			m_selected = { int(m_scene.objects.size()) - 1 };
			selectionChanged();
		});
	}
	add->addSeparator();
	EditorKit::add(add, tr("Import Model File…"), [this] { importModel(); });
	QToolButton *modeButtons[3];
	const QStringList modes { QStringLiteral("move"), QStringLiteral("rotate"), QStringLiteral("scale") };
	const QStringList modeNames { tr("Move (G)"), tr("Rotate (R)"), tr("Scale (S)") };
	const QStringList modeTips { tr("Drag a selected object to move it"), tr("Drag a selected object to rotate it"), tr("Drag a selected object to scale it") };
	for (int i = 0; i < 3; ++i) {
		const QString m = modes[i];
		modeButtons[i] = EditorKit::button(bar, modeNames[i], modeTips[i], [this, m] {
			m_mode = m;
			m_canvas->update();
		});
	}
	QMenu *axis = EditorKit::menuButton(bar, tr("Axis"), tr("Limit dragging to one axis (X, Y, Z keys)"));
	EditorKit::add(axis, tr("Free"), [this] { m_axis.clear(); m_canvas->update(); });
	for (const QString &a : { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") }) {
		EditorKit::add(axis, a.toUpper(), [this, a] { m_axis = a; m_canvas->update(); });
	}
	QMenu *mesh = EditorKit::menuButton(bar, tr("Mesh"), tr("Tools for the selected objects"));
	EditorKit::add(mesh, tr("Duplicate (Ctrl+D)"), [this] {
		const QList<int> sel = m_selected;
		edit(tr("Duplicate"), [sel](Scene &s) { for (int i : sel) { Object o = s.objects[i]; o.position += QVector3D(0.2f, 0, 0.2f); s.objects << o; } });
	});
	EditorKit::add(mesh, tr("Delete"), [this] {
		QList<int> sel = m_selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		m_selected.clear();
		edit(tr("Delete"), [sel](Scene &s) { for (int i : sel) s.objects.removeAt(i); });
	});
	EditorKit::add(mesh, tr("Merge into One"), [this] {
		if (m_selected.size() < 2) return;
		QList<int> sel = m_selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		edit(tr("Merge"), [sel](Scene &s) {
			QList<Object> parts;
			for (int i : sel) parts.prepend(s.objects[i]);
			for (int i : sel) s.objects.removeAt(i);
			s.objects << merged(parts);
		});
		m_selected = { int(m_scene.objects.size()) - 1 };
		selectionChanged();
	});
	EditorKit::add(mesh, tr("Flip Normals"), [this] {
		const QList<int> sel = m_selected;
		edit(tr("Flip Normals"), [sel](Scene &s) { for (int i : sel) flipNormals(s.objects[i]); });
	});
	EditorKit::add(mesh, tr("Origin to Centre"), [this] {
		const QList<int> sel = m_selected;
		edit(tr("Origin to Centre"), [sel](Scene &s) { for (int i : sel) recenter(s.objects[i]); });
	});
	EditorKit::add(mesh, tr("Apply Transform"), [this] {
		const QList<int> sel = m_selected;
		edit(tr("Apply Transform"), [sel](Scene &s) { for (int i : sel) bakeTransform(s.objects[i]); });
	});
	EditorKit::add(mesh, tr("Drop to Floor"), [this] {
		const QList<int> sel = m_selected;
		edit(tr("Drop to Floor"), [sel](Scene &s) {
			for (int i : sel) {
				const Mesh::Model w = worldMesh(s.objects[i]);
				s.objects[i].position.setY(s.objects[i].position.y() - w.min.y());
			}
		});
	});
	QMenu *view = EditorKit::menuButton(bar, tr("View"), tr("Camera and display"));
	EditorKit::add(view, tr("Fit All (F)"), [this] { m_canvas->fit(); });
	EditorKit::add(view, tr("Front"), [this] { m_canvas->camera.yaw = 0; m_canvas->camera.pitch = 0; m_canvas->update(); });
	EditorKit::add(view, tr("Side"), [this] { m_canvas->camera.yaw = 90; m_canvas->camera.pitch = 0; m_canvas->update(); });
	EditorKit::add(view, tr("Top"), [this] { m_canvas->camera.yaw = 0; m_canvas->camera.pitch = 89; m_canvas->update(); });
	view->addSeparator();
	EditorKit::add(view, tr("Wireframe"), [this] { m_canvas->camera.wireframe = !m_canvas->camera.wireframe; m_canvas->update(); });
	EditorKit::add(view, tr("Grid"), [this] { m_canvas->camera.grid = !m_canvas->camera.grid; m_canvas->update(); });
}

QString ModelEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool ModelEditor::isModified() const
{
	return m_modified;
}

void ModelEditor::reload()
{
	QString error;
	Scene s;
	m_nativeSave = true;
	const QString suffix = QFileInfo(m_path).suffix().toLower();
	if (QFileInfo::exists(m_path) && !Scene3D::load(m_path, &s, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
	} else {
		QStringList notes = s.warnings;
		if (suffix == QLatin1String("fbx")) {
			m_nativeSave = false;
			notes.prepend(tr("FBX is read only: saving asks for a GLB, OBJ, STL, PLY or .ryscene3d file."));
		}
		if (suffix == QLatin1String("obj") || suffix == QLatin1String("stl") || suffix == QLatin1String("ply")) {
			notes.prepend(tr("%1 keeps no object transforms: saving writes the objects where they are.").arg(suffix.toUpper()));
		}
		m_notice->setText(notes.join(QStringLiteral(" · ")));
		m_notice->setVisible(!notes.isEmpty());
	}
	m_scene = s;
	m_selected.clear();
	m_undo->clear();
	m_modified = false;
	refreshList();
	refreshProperties();
	m_canvas->fit();
	emit modificationChanged(false);
}

void ModelEditor::importModel()
{
	const QString file = QFileDialog::getOpenFileName(this, tr("Import Model"), QFileInfo(m_path).absolutePath(),
		tr("3D models (*.obj *.stl *.ply *.gltf *.glb *.fbx *.ryscene3d)"));
	if (file.isEmpty()) {
		return;
	}
	Scene other;
	QString error;
	if (!Scene3D::load(file, &other, &error)) {
		EditorKit::showError(this, tr("Import Model"), error);
		return;
	}
	edit(tr("Import"), [other](Scene &s) { s.objects += other.objects; });
}

void ModelEditor::edit(const QString &label, const std::function<void(Scene &)> &fn, bool merge)
{
	class Step : public QUndoCommand
	{
	public:
		Step(ModelEditor *e, const Scene &before, const Scene &after, const QString &text, int id) : QUndoCommand(text), m_e(e), m_before(before), m_after(after), m_id(id) { }
		void undo() override { apply(m_before); }
		void redo() override
		{
			if (m_first) {
				m_first = false;
				return;
			}
			apply(m_after);
		}
		int id() const override { return m_id; }
		bool mergeWith(const QUndoCommand *o) override
		{
			if (o->id() != m_id || o->text() != text()) return false;
			m_after = static_cast<const Step *>(o)->m_after;
			return true;
		}

	private:
		void apply(const Scene &s)
		{
			m_e->m_scene = s;
			m_e->m_modified = true;
			m_e->m_selected.removeIf([&s](int i) { return i >= s.objects.size(); });
			m_e->refreshList();
			m_e->refreshProperties();
			m_e->m_canvas->update();
			emit m_e->modificationChanged(true);
		}
		ModelEditor *m_e;
		Scene m_before, m_after;
		int m_id;
		bool m_first = true;
	};
	const Scene before = m_scene;
	fn(m_scene);
	m_undo->push(new Step(this, before, m_scene, label, merge ? 9 : -1));
	m_modified = true;
	m_selected.removeIf([this](int i) { return i >= m_scene.objects.size(); });
	refreshList();
	refreshProperties();
	m_canvas->update();
	emit modificationChanged(true);
}

void ModelEditor::selectionChanged()
{
	m_updating = true;
	for (int i = 0; i < m_list->count(); ++i) {
		m_list->item(i)->setSelected(m_selected.contains(i));
	}
	m_updating = false;
	refreshProperties();
	m_canvas->update();
}

void ModelEditor::refreshList()
{
	m_updating = true;
	m_list->clear();
	for (int i = 0; i < m_scene.objects.size(); ++i) {
		auto *item = new QListWidgetItem(m_scene.objects[i].name, m_list);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(m_scene.objects[i].visible ? Qt::Checked : Qt::Unchecked);
		item->setSelected(m_selected.contains(i));
	}
	m_updating = false;
}

void ModelEditor::refreshProperties()
{
	m_updating = true;
	const bool one = m_selected.size() == 1 && m_selected.first() < m_scene.objects.size();
	for (int k = 0; k < 3; ++k) {
		m_pos[k]->setEnabled(one);
		m_rot[k]->setEnabled(one);
		m_scale[k]->setEnabled(one);
	}
	m_name->setEnabled(one);
	m_color->setEnabled(!m_selected.isEmpty());
	qsizetype verts = 0, tris = 0;
	for (const Object &o : m_scene.objects) {
		verts += o.mesh.vertices.size();
		tris += o.mesh.triangles.size();
	}
	if (one) {
		const Object &o = m_scene.objects[m_selected.first()];
		m_name->setText(o.name);
		for (int k = 0; k < 3; ++k) {
			m_pos[k]->setValue(o.position[k]);
			m_rot[k]->setValue(o.rotation[k]);
			m_scale[k]->setValue(o.scale[k]);
		}
		EditorKit::setSwatch(m_color, o.color);
		m_info->setText(tr("%1 vertices, %2 triangles").arg(o.mesh.vertices.size()).arg(o.mesh.triangles.size()));
	} else {
		m_info->setText(tr("%n object(s)", nullptr, int(m_scene.objects.size())) + QStringLiteral(" · ") + tr("%1 vertices, %2 triangles").arg(verts).arg(tris));
	}
	m_updating = false;
}

bool ModelEditor::save()
{
	if (!m_nativeSave) {
		const QString path = EditorKit::saveFileName(this, tr("Save Model"),
			QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName() + QStringLiteral(".glb"),
			tr("glTF binary (*.glb);;glTF (*.gltf);;Wavefront OBJ (*.obj);;STL (*.stl);;PLY (*.ply);;RYTE scene (*.ryscene3d)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool ModelEditor::saveAs(const QString &path)
{
	QString error;
	if (!Scene3D::save(path, m_scene, &error)) {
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

QJsonObject ModelEditor::scriptState(const QJsonObject &) const
{
	QJsonArray objects;
	for (const Object &o : m_scene.objects) {
		objects.append(QJsonObject { { "name", o.name }, { "visible", o.visible }, { "color", o.color.name() },
			{ "position", QJsonArray { o.position.x(), o.position.y(), o.position.z() } }, { "rotation", QJsonArray { o.rotation.x(), o.rotation.y(), o.rotation.z() } },
			{ "scale", QJsonArray { o.scale.x(), o.scale.y(), o.scale.z() } }, { "vertices", int(o.mesh.vertices.size()) }, { "triangles", int(o.mesh.triangles.size()) } });
	}
	QJsonArray sel;
	for (int i : m_selected) sel.append(i);
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "objects", objects }, { "selection", sel } };
}

// Operations: { "op": "add", "primitive": "cube", "name"?, "position"?, "color"? }, { "op": "set", "object", "position"?, "rotation"?, "scale"?,
// "color"?, "name"?, "visible"? }, { "op": "remove", "object" }, { "op": "duplicate", "object" }
bool ModelEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Scene s = m_scene;
	const auto vec = [](const QJsonValue &v, const QVector3D &fallback) {
		const QJsonArray a = v.toArray();
		return a.size() == 3 ? QVector3D(float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble())) : fallback;
	};
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		const int i = o.value(QStringLiteral("object")).toInt(-1);
		if (op != QLatin1String("add") && (i < 0 || i >= s.objects.size())) {
			*error = QStringLiteral("No object %1").arg(i);
			return false;
		}
		if (op == QLatin1String("add")) {
			const int kind = primitiveNames().indexOf(o.value(QStringLiteral("primitive")).toString(QStringLiteral("cube")));
			if (kind < 0) {
				*error = QStringLiteral("Unknown primitive (use %1)").arg(primitiveNames().join(QStringLiteral(", ")));
				return false;
			}
			Object obj = makePrimitive(Primitive(kind), 32);
			obj.name = o.value(QStringLiteral("name")).toString(obj.name);
			obj.position = vec(o.value(QStringLiteral("position")), QVector3D());
			if (QColor(o.value(QStringLiteral("color")).toString()).isValid()) obj.color = QColor(o.value(QStringLiteral("color")).toString());
			s.objects << obj;
		} else if (op == QLatin1String("set")) {
			Object &obj = s.objects[i];
			obj.position = vec(o.value(QStringLiteral("position")), obj.position);
			obj.rotation = vec(o.value(QStringLiteral("rotation")), obj.rotation);
			obj.scale = vec(o.value(QStringLiteral("scale")), obj.scale);
			if (o.contains(QStringLiteral("name"))) obj.name = o.value(QStringLiteral("name")).toString();
			if (o.contains(QStringLiteral("visible"))) obj.visible = o.value(QStringLiteral("visible")).toBool();
			if (QColor(o.value(QStringLiteral("color")).toString()).isValid()) obj.color = QColor(o.value(QStringLiteral("color")).toString());
		} else if (op == QLatin1String("remove")) {
			s.objects.removeAt(i);
		} else if (op == QLatin1String("duplicate")) {
			s.objects << s.objects[i];
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&s](Scene &target) { target = s; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
