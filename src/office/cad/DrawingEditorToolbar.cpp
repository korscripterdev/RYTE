// CAD editor › the toolbar and its menus.
#include "office/cad/DrawingEditor.h"

#include "core/Settings.h"
#include "office/cad/DrawingEditorParts.h"
#include "office/common/EditorKit.h"

#include <QInputDialog>
#include <QMenu>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;
using namespace CadParts;

void DrawingEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("DXF, DWG, SVG, PNG or PDF"), [this] { exportAs(); });
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] { m_undo->undo(); });
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] { m_undo->redo(); });
	bar->addSeparator();
	using T = CadCanvas::Tool;
	const QList<QPair<T, QString>> tools { { T::Select, tr("Select") }, { T::Line, tr("Line") }, { T::Polyline, tr("Polyline") }, { T::Rect, tr("Rectangle") },
		{ T::Circle, tr("Circle") }, { T::Arc, tr("Arc") }, { T::Text, tr("Text") }, { T::Point, tr("Point") }, { T::Measure, tr("Measure") } };
	for (const auto &t : tools) {
		const T tool = t.first;
		EditorKit::button(bar, t.second, t.second, [this, tool] {
			m_canvas->setTool(tool);
			m_canvas->setFocus();
		});
	}
	bar->addSeparator();
	QMenu *modify = EditorKit::menuButton(bar, tr("Modify"), tr("Change the selected shapes"));
	EditorKit::add(modify, tr("Move By…"), [this] { transformSelection(QStringLiteral("move")); });
	EditorKit::add(modify, tr("Copy By…"), [this] { transformSelection(QStringLiteral("copy")); });
	EditorKit::add(modify, tr("Rotate…"), [this] { transformSelection(QStringLiteral("rotate")); });
	EditorKit::add(modify, tr("Scale…"), [this] { transformSelection(QStringLiteral("scale")); });
	EditorKit::add(modify, tr("Mirror Left–Right"), [this] { transformSelection(QStringLiteral("mirrorX")); });
	EditorKit::add(modify, tr("Mirror Up–Down"), [this] { transformSelection(QStringLiteral("mirrorY")); });
	EditorKit::add(modify, tr("Rectangular Array…"), [this] { transformSelection(QStringLiteral("array")); });
	EditorKit::add(modify, tr("Move to Current Layer"), [this] {
		const QList<int> sel = m_canvas->selected;
		const QString layer = m_layer;
		edit(tr("Change Layer"), [sel, layer](Dxf::Drawing &d) { for (int i : sel) { d.entities[i].layer = layer; d.entities[i].color = 256; } });
	});
	modify->addSeparator();
	EditorKit::add(modify, tr("Delete"), [this] {
		QList<int> sel = m_canvas->selected;
		std::sort(sel.begin(), sel.end(), std::greater<int>());
		m_canvas->selected.clear();
		edit(tr("Delete"), [sel](Dxf::Drawing &d) { for (int i : sel) d.entities.removeAt(i); });
	});
	QMenu *snap = EditorKit::menuButton(bar, tr("Snap"), tr("Grid, object snaps and ortho"));
	QAction *gridA = EditorKit::add(snap, tr("Snap to Grid"), [this] { m_canvas->gridSnap = !m_canvas->gridSnap; });
	gridA->setCheckable(true);
	QAction *objA = EditorKit::add(snap, tr("Snap to Ends, Middles and Centres"), [this] { m_canvas->objectSnap = !m_canvas->objectSnap; });
	objA->setCheckable(true);
	objA->setChecked(true);
	QAction *orthoA = EditorKit::add(snap, tr("Ortho (F8)"), [this] { m_canvas->ortho = !m_canvas->ortho; });
	orthoA->setCheckable(true);
	EditorKit::add(snap, tr("Grid Size…"), [this] {
		bool ok = false;
		const double g = QInputDialog::getDouble(this, tr("Grid Size"), tr("Grid size (drawing units)"), m_canvas->grid, 0.0001, 1e6, 4, &ok);
		if (ok) {
			m_canvas->grid = g;
			m_canvas->update();
		}
	});
	EditorKit::button(bar, tr("Fit"), tr("The whole drawing (F)"), [this] { m_canvas->fit(); });
}
