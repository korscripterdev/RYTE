// CAD editor › changing the selection (move, copy, rotate, scale, mirror, array) and the layers.
#include "office/cad/DrawingEditor.h"

#include "core/Settings.h"
#include "office/cad/DrawingEditorParts.h"
#include "office/common/EditorKit.h"

#include <QListWidget>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;
using namespace CadParts;

void DrawingEditor::refreshLayers()
{
	m_updating = true;
	m_layers->clear();
	for (const QString &l : m_drawing.layers) {
		auto *item = new QListWidgetItem(l == m_layer ? QStringLiteral("▶ %1").arg(l) : l, m_layers);
		item->setData(Qt::UserRole, l);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(m_canvas->hidden.contains(l) ? Qt::Unchecked : Qt::Checked);
		QPixmap pm(12, 12);
		pm.fill(Dxf::aciColor(m_drawing.layerColors.value(l, 7), palette().color(QPalette::Text)));
		item->setIcon(QIcon(pm));
	}
	m_updating = false;
}

void DrawingEditor::selectionChanged()
{
	const QList<int> &sel = m_canvas->selected;
	if (sel.size() == 1 && sel.first() < m_drawing.entities.size()) {
		setStatus(Dxf::describe(m_drawing.entities[sel.first()]) + QStringLiteral(" · ") + tr("layer %1").arg(m_drawing.entities[sel.first()].layer));
	} else if (sel.size() > 1) {
		setStatus(tr("%n selected", nullptr, int(sel.size())));
	}
}

void DrawingEditor::transformSelection(const QString &kind)
{
	const QList<int> sel = m_canvas->selected;
	if (sel.isEmpty()) {
		setStatus(tr("Select shapes first"));
		return;
	}
	QRectF box;
	for (int i : sel) {
		box = box.isNull() ? Dxf::bounds(m_drawing.entities[i]) : box.united(Dxf::bounds(m_drawing.entities[i]));
	}
	const QPointF c = box.center();
	if (kind == QLatin1String("move") || kind == QLatin1String("copy")) {
		QList<EditorKit::Field> f { { tr("ΔX"), 0, -1e9, 1e9, 4 }, { tr("ΔY"), 0, -1e9, 1e9, 4 } };
		if (!EditorKit::askNumbers(this, kind == QLatin1String("move") ? tr("Move By") : tr("Copy By"), f)) return;
		const QPointF d(f[0].value, f[1].value);
		const bool copy = kind == QLatin1String("copy");
		edit(copy ? tr("Copy") : tr("Move"), [sel, d, copy](Dxf::Drawing &dr) {
			for (int i : sel) {
				if (copy) { Entity e = dr.entities[i]; Dxf::translate(e, d); dr.entities << e; } else Dxf::translate(dr.entities[i], d);
			}
		});
	} else if (kind == QLatin1String("rotate")) {
		QList<EditorKit::Field> f { { tr("Angle"), 90, -360, 360, 3, QStringLiteral("°") } };
		if (!EditorKit::askNumbers(this, tr("Rotate"), f)) return;
		const double a = f[0].value;
		edit(tr("Rotate"), [sel, c, a](Dxf::Drawing &dr) { for (int i : sel) Dxf::rotate(dr.entities[i], c, a); });
	} else if (kind == QLatin1String("scale")) {
		QList<EditorKit::Field> f { { tr("Factor"), 2, 0.0001, 10000, 4 } };
		if (!EditorKit::askNumbers(this, tr("Scale"), f)) return;
		const double k = f[0].value;
		edit(tr("Scale"), [sel, c, k](Dxf::Drawing &dr) { for (int i : sel) Dxf::scale(dr.entities[i], c, k); });
	} else if (kind == QLatin1String("mirrorX") || kind == QLatin1String("mirrorY")) {
		const QPointF a = c, b = kind == QLatin1String("mirrorX") ? c + QPointF(0, 1) : c + QPointF(1, 0);
		edit(tr("Mirror"), [sel, a, b](Dxf::Drawing &dr) { for (int i : sel) Dxf::mirror(dr.entities[i], a, b); });
	} else if (kind == QLatin1String("array")) {
		QList<EditorKit::Field> f { { tr("Rows"), 2, 1, 1000 }, { tr("Columns"), 3, 1, 1000 }, { tr("Row spacing"), box.height() * 1.5 + 1, -1e9, 1e9, 4 },
			{ tr("Column spacing"), box.width() * 1.5 + 1, -1e9, 1e9, 4 } };
		if (!EditorKit::askNumbers(this, tr("Rectangular Array"), f)) return;
		const int rows = int(f[0].value), cols = int(f[1].value);
		if (qint64(rows) * cols * sel.size() > 100000) {
			setStatus(tr("That array would make more than 100,000 shapes"));
			return;
		}
		const double dy = f[2].value, dx = f[3].value;
		edit(tr("Array"), [sel, rows, cols, dx, dy](Dxf::Drawing &dr) {
			for (int r = 0; r < rows; ++r)
				for (int k = 0; k < cols; ++k) {
					if (r == 0 && k == 0) continue;
					for (int i : sel) { Entity e = dr.entities[i]; Dxf::translate(e, QPointF(k * dx, r * dy)); dr.entities << e; }
				}
		});
	}
}
