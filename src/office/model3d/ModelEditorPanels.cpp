// 3D editor › the object list, the properties and importing models.
#include "office/model3d/ModelEditor.h"

#include "office/common/EditorKit.h"
#include "office/model3d/ModelEditorParts.h"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QToolButton>

#include <algorithm>
#include <functional>
#include <cmath>

using namespace Scene3D;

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
