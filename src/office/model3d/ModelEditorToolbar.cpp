// 3D editor › the toolbar and its menus.
#include "office/model3d/ModelEditor.h"

#include "office/common/EditorKit.h"
#include "office/model3d/ModelEditorParts.h"

#include <QFileInfo>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <cmath>

using namespace Scene3D;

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
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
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
