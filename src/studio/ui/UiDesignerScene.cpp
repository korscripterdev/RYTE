// UI designer › the canvas: drawing the elements, selecting, moving, the properties panel.
#include "studio/ui/UiDesigner.h"

#include "studio/ui/UiDesignerParts.h"

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>

using namespace UiParts;

QStringList UiDesigner::selectedIds() const
{
	QStringList ids;
	for (QGraphicsItem *item : m_scene->selectedItems()) {
		ids << item->data(0).toString();
	}
	if (!m_selected.isEmpty() && !ids.contains(m_selected)) {
		ids << m_selected;
	}
	return ids;
}

void UiDesigner::commitResize(const QString &id, const QSizeF &size)
{
	// Deferred like moves: the change rebuilds the item that is still handling the mouse.
	QMetaObject::invokeMethod(this, [this, id, size] {
		const int i = indexOf(id);
		if (i >= 0 && m_doc.elements.at(i).geometry.size() != size) {
			change([&](UiDocument::Document &d) { d.elements[i].geometry.setSize(size); });
		}
	}, Qt::QueuedConnection);
}

QList<QRectF> UiDesigner::snapTargets(const QGraphicsItem *moving) const
{
	QList<QRectF> out { QRectF(0, 0, m_doc.width, m_doc.height) };
	for (QGraphicsItem *item : m_scene->items()) {
		const int i = indexOf(item->data(0).toString());
		if (item == moving || i < 0 || item->isSelected()) continue;
		out << QRectF(item->pos(), m_doc.elements.at(i).geometry.size());
	}
	return out;
}

void UiDesigner::showGuides(const QList<QLineF> &lines)
{
	while (m_guides.size() > lines.size()) delete m_guides.takeLast();
	for (int i = 0; i < lines.size(); ++i) {
		if (i == m_guides.size()) {
			auto *g = m_scene->addLine(QLineF(), QPen(QColor(0xff, 0x3d, 0x8b), 0)); // cosmetic pen: 1 px at any zoom
			g->setZValue(1e6);
			m_guides << g;
		}
		m_guides[i]->setLine(lines[i]);
	}
}

void UiDesigner::commitMoves()
{
	showGuides({});
	// Deferred: the items that reported the move are rebuilt by the change.
	QMetaObject::invokeMethod(this, [this] {
		QHash<QString, QPointF> moved;
		for (QGraphicsItem *item : m_scene->items()) {
			const int i = indexOf(item->data(0).toString());
			if (i >= 0 && item->pos() != m_doc.elements.at(i).geometry.topLeft()) {
				moved.insert(m_doc.elements.at(i).id, item->pos());
			}
		}
		if (!moved.isEmpty()) {
			change([&](UiDocument::Document &d) {
				// Containers carry what is inside them; an element moved along with its container moves once.
				for (auto it = moved.cbegin(); it != moved.cend(); ++it) {
					const int i = indexOf(it.key());
					bool ancestorMoved = false;
					for (QString p = d.elements.at(i).parentId; !p.isEmpty() && !ancestorMoved;) {
						ancestorMoved = moved.contains(p);
						const int pi = indexOf(p);
						p = pi >= 0 ? d.elements.at(pi).parentId : QString();
					}
					if (!ancestorMoved) {
						UiDocument::moveBy(d, { it.key() }, it.value() - d.elements.at(i).geometry.topLeft());
					}
				}
			});
		}
	}, Qt::QueuedConnection);
}

void UiDesigner::addElement(UiDocument::Kind kind)
{
	UiDocument::Element e = UiDocument::make(kind, QPointF(40 + (m_serial % 10) * 16, 40 + (m_serial % 10) * 16), m_serial);
	++m_serial;
	if (kind == UiDocument::Kind::Image) {
		const QString base = m_path.isEmpty() ? QDir::homePath() : QFileInfo(m_path).absolutePath();
		const QString image = QFileDialog::getOpenFileName(this, tr("Choose an Image"), base, tr("Images (*.png *.jpg *.jpeg *.gif *.webp *.svg)"));
		if (image.isEmpty()) {
			return;
		}
		e.imagePath = m_path.isEmpty() ? image : QDir(base).relativeFilePath(image);
	}
	change([&](UiDocument::Document &d) { d.elements << e; });
	selectElement(e.id);
}

void UiDesigner::selectElement(const QString &id)
{
	m_selected = id;
	m_updating = true;
	for (QGraphicsItem *item : m_scene->items()) {
		item->setSelected(!id.isEmpty() && item->data(0).toString() == id);
	}
	for (int r = 0; r < m_layers->count(); ++r) {
		if (m_layers->item(r)->data(Qt::UserRole).toString() == id) {
			m_layers->setCurrentRow(r);
		}
	}
	m_updating = false;
	showProperties();
}

void UiDesigner::rebuildScene()
{
	const QStringList keep = selectedIds();
	m_updating = true;
	m_guides.clear(); // the scene deletes them
	m_scene->clear();
	m_scene->addRect(0, 0, m_doc.width, m_doc.height, QPen(QColor(255, 255, 255, 40)), m_doc.background)->setZValue(-1);
	const QString base = m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
	m_layers->clear();
	for (const UiDocument::Element &e : std::as_const(m_doc.elements)) {
		auto *item = new ElementItem(e, base, this);
		m_scene->addItem(item);
		item->setSelected(keep.contains(e.id));
		auto *row = new QListWidgetItem(e.name, nullptr);
		row->setData(Qt::UserRole, e.id);
		m_layers->insertItem(0, row); // the front-most on top, as in a layers panel
		if (e.id == m_selected) {
			m_layers->setCurrentItem(row);
		}
	}
	m_scene->setSceneRect(QRectF(-40, -40, m_doc.width + 80, m_doc.height + 80));
	// The size box shows the real size: a preset, or Custom with the numbers.
	const int preset = m_screen->findData(QSize(m_doc.width, m_doc.height));
	m_screen->setItemText(m_screen->count() - 1, preset >= 0 ? tr("Custom…") : tr("Custom: %1×%2").arg(m_doc.width).arg(m_doc.height));
	m_screen->setCurrentIndex(preset >= 0 ? preset : m_screen->count() - 1);
	m_updating = false;
	fitScreen();
}

void UiDesigner::showProperties()
{
	const int i = indexOf(m_selected);
	m_properties->setEnabled(i >= 0);
	if (i < 0) {
		return;
	}
	const UiDocument::Element &e = m_doc.elements.at(i);
	m_updating = true;
	m_name->setText(e.name);
	m_text->setText(e.text);
	m_x->setValue(e.geometry.x());
	m_y->setValue(e.geometry.y());
	m_w->setValue(e.geometry.width());
	m_h->setValue(e.geometry.height());
	m_fontSize->setValue(e.fontSize);
	m_fontWeight->setValue(e.fontWeight);
	m_radius->setValue(e.radius);
	m_borderWidth->setValue(e.borderWidth);
	m_opacity->setValue(e.opacity);
	m_rotation->setValue(e.rotation);
	m_align->setCurrentIndex(qMax(0, m_align->findData(e.align)));
	paintColorButton(m_fg, e.foreground);
	paintColorButton(m_bg, e.background);
	paintColorButton(m_border, e.border);
	if (e.gradientTo.isValid()) {
		paintColorButton(m_gradient, e.gradientTo);
	} else {
		m_gradient->setText(tr("Add…"));
		m_gradient->setStyleSheet(QString());
	}
	m_gradientAngle->setValue(e.gradientAngle);
	m_shadow->setValue(e.shadowBlur);
	m_anchorX->setCurrentIndex(qMax(0, m_anchorX->findData(e.anchorX)));
	m_layout->setCurrentIndex(qMax(0, m_layout->findData(e.layout)));
	m_gap->setValue(e.gap);
	m_padding->setValue(e.padding);
	// The other screens of this folder.
	m_link->clear();
	m_link->addItem(tr("(nothing)"), QString());
	if (!m_path.isEmpty()) {
		for (const QFileInfo &fi : QDir(QFileInfo(m_path).absolutePath()).entryInfoList({ QStringLiteral("*.ryui") }, QDir::Files, QDir::Name)) {
			if (fi.absoluteFilePath() != QFileInfo(m_path).absoluteFilePath()) {
				m_link->addItem(fi.completeBaseName(), fi.completeBaseName());
			}
		}
	}
	if (!e.link.isEmpty() && m_link->findData(e.link) < 0) {
		m_link->addItem(tr("%1 (missing)").arg(e.link), e.link);
	}
	m_link->setCurrentIndex(qMax(0, m_link->findData(e.link)));
	m_anchorY->setCurrentIndex(qMax(0, m_anchorY->findData(e.anchorY)));
	m_updating = false;
}
