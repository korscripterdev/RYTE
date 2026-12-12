#pragma once

// The UI designer's pieces shared by its files: the canvas items and helpers.
#include "studio/ui/UiDesigner.h"

#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsObject>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QtMath>

namespace UiParts {

constexpr double kSnap = 8;

// The whole document before and after one change.
class DocCommand : public QUndoCommand
{
public:
	DocCommand(UiDocument::Document *doc, const UiDocument::Document &before, const UiDocument::Document &after, std::function<void()> apply)
		: m_doc(doc)
		, m_before(before)
		, m_after(after)
		, m_apply(std::move(apply))
	{
	}
	void undo() override
	{
		*m_doc = m_before;
		m_apply();
	}
	void redo() override
	{
		*m_doc = m_after;
		m_apply();
	}

private:
	UiDocument::Document *m_doc;
	UiDocument::Document m_before;
	UiDocument::Document m_after;
	std::function<void()> m_apply;
};

// One element on the canvas, drawn the way the HTML export shows it.
class ElementItem : public QGraphicsObject
{
public:
	ElementItem(const UiDocument::Element &e, const QString &baseDir, UiDesigner *owner)
		: m_e(e)
		, m_owner(owner)
	{
		setPos(e.geometry.topLeft());
		setRotation(e.rotation);
		setOpacity(e.opacity);
		setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
		setAcceptHoverEvents(true);
		setData(0, e.id);
		if (e.kind == UiDocument::Kind::Image && !e.imagePath.isEmpty()) {
			m_image.load(QDir(baseDir).filePath(e.imagePath));
		}
	}
	QRectF boundingRect() const override
	{
		const qreal s = m_e.shadowBlur / 2 + qAbs(m_e.shadowY);
		return QRectF(QPointF(), m_e.geometry.size()).adjusted(-2 - s, -2 - s, 2 + s, 2 + s);
	}
	void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override
	{
		p->setRenderHint(QPainter::Antialiasing);
		const QRectF r(QPointF(), m_e.geometry.size());
		const qreal half = m_e.borderWidth / 2;
		if (m_e.shadowBlur > 0) {
			// A soft shadow from a few widening translucent layers.
			const int steps = 6;
			p->setPen(Qt::NoPen);
			for (int i = steps; i >= 1; --i) {
				QColor c = m_e.shadowColor;
				c.setAlphaF(c.alphaF() / steps);
				const qreal grow = m_e.shadowBlur * i / steps / 2;
				p->setBrush(c);
				p->drawRoundedRect(r.translated(0, m_e.shadowY).adjusted(-grow, -grow, grow, grow), m_e.radius + grow, m_e.radius + grow);
			}
		}
		p->setPen(m_e.borderWidth > 0 ? QPen(m_e.border, m_e.borderWidth) : Qt::NoPen);
		if (m_e.gradientTo.isValid()) {
			// CSS angle: 0deg points up, 180deg down.
			const qreal rad = qDegreesToRadians(m_e.gradientAngle);
			const QPointF dir(qSin(rad), -qCos(rad));
			const QPointF c = r.center();
			const qreal len = (qAbs(dir.x()) * r.width() + qAbs(dir.y()) * r.height()) / 2;
			QLinearGradient g(c - dir * len, c + dir * len);
			g.setColorAt(0, m_e.background);
			g.setColorAt(1, m_e.gradientTo);
			p->setBrush(g);
		} else {
			p->setBrush(m_e.background);
		}
		p->drawRoundedRect(r.adjusted(half, half, -half, -half), m_e.radius, m_e.radius);
		if (!m_image.isNull()) {
			QPainterPath clip;
			clip.addRoundedRect(r, m_e.radius, m_e.radius);
			p->save();
			p->setClipPath(clip);
			p->drawImage(r, m_image.scaled(r.size().toSize(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
			p->restore();
		}
		if (!m_e.text.isEmpty() && m_e.kind != UiDocument::Kind::Image) {
			QFont f = p->font();
			if (!m_e.fontFamily.isEmpty()) {
				f.setFamily(m_e.fontFamily);
			}
			f.setPixelSize(qMax(1, int(m_e.fontSize)));
			f.setWeight(QFont::Weight(m_e.fontWeight));
			p->setFont(f);
			p->setPen(m_e.foreground);
			const Qt::Alignment h = m_e.align == QLatin1String("center") ? Qt::AlignHCenter : m_e.align == QLatin1String("right") ? Qt::AlignRight : Qt::AlignLeft;
			p->drawText(r.adjusted(10, 0, -10, 0), h | Qt::AlignVCenter, m_e.text);
		}
		if (isSelected()) {
			p->setPen(QPen(QColor(61, 109, 242), 1.5, Qt::DashLine));
			p->setBrush(Qt::NoBrush);
			p->drawRect(r.adjusted(-1, -1, 1, 1));
			p->setPen(Qt::NoPen);
			p->setBrush(QColor(61, 109, 242));
			p->drawRect(handle());
		}
	}

protected:
	QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
	{
		if (change == ItemPositionChange) {
			// Snap to the grid while dragging; Alt drags freely.
			QPointF p = value.toPointF();
			QList<QLineF> guides;
			if (!(QApplication::keyboardModifiers() & Qt::AltModifier)) {
				p = QPointF(qRound(p.x() / kSnap) * kSnap, qRound(p.y() / kSnap) * kSnap);
				// one element at a time lines up with the others' edges and centres (a group keeps its shape)
				if (scene() && scene()->selectedItems().size() <= 1) {
					p += UiDocument::smartSnap(QRectF(p, m_e.geometry.size()), m_owner->snapTargets(this), 6, &guides);
				}
			}
			m_owner->showGuides(guides);
			return p;
		}
		return QGraphicsObject::itemChange(change, value);
	}
	// The square at the bottom right of a selected element resizes it (snapped; Alt resizes freely).
	void hoverMoveEvent(QGraphicsSceneHoverEvent *event) override
	{
		if (isSelected() && handle().contains(event->pos())) {
			setCursor(Qt::SizeFDiagCursor);
		} else {
			unsetCursor();
		}
	}
	void mousePressEvent(QGraphicsSceneMouseEvent *event) override
	{
		m_resizing = event->button() == Qt::LeftButton && isSelected() && handle().contains(event->pos());
		if (m_resizing) {
			event->accept();
			return;
		}
		QGraphicsObject::mousePressEvent(event);
	}
	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override
	{
		if (!m_resizing) {
			QGraphicsObject::mouseMoveEvent(event);
			return;
		}
		QPointF p = event->pos();
		if (!(event->modifiers() & Qt::AltModifier)) {
			p = QPointF(qRound(p.x() / kSnap) * kSnap, qRound(p.y() / kSnap) * kSnap);
		}
		prepareGeometryChange();
		m_e.geometry.setSize(QSizeF(qMax<qreal>(8, p.x()), qMax<qreal>(8, p.y())));
		update();
	}
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
	{
		if (m_resizing) {
			m_resizing = false;
			m_owner->commitResize(m_e.id, m_e.geometry.size());
			return;
		}
		QGraphicsObject::mouseReleaseEvent(event);
		m_owner->commitMoves();
	}

private:
	QRectF handle() const
	{
		const QSizeF s = m_e.geometry.size();
		return QRectF(s.width() - 5, s.height() - 5, 10, 10);
	}
	bool m_resizing = false;
	UiDocument::Element m_e;
	UiDesigner *m_owner;
	QImage m_image;
};

inline QPushButton *colorButton(QWidget *parent)
{
	auto *b = new QPushButton(parent);
	b->setFixedHeight(24);
	return b;
}

inline void paintColorButton(QPushButton *b, const QColor &c)
{
	b->setText(c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb));
	b->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border-radius: 4px; }")
						 .arg(c.name(QColor::HexArgb), c.lightness() > 140 || c.alpha() < 100 ? QStringLiteral("#000") : QStringLiteral("#fff")));
}

} // namespace UiParts
