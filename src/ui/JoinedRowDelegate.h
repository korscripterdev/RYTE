#pragma once

#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QHeaderView>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTreeView>
#include <QEvent>
#include <QPainterPath>
#include <QTimer>

// Multi-column row selections share one outline; individual cells retain their native content.
class JoinedRowDelegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		const auto *view = qobject_cast<const QAbstractItemView *>(parent());
		const QHeaderView *header = nullptr;
		if (const auto *tree = qobject_cast<const QTreeView *>(view)) {
			header = tree->header();
		} else if (const auto *table = qobject_cast<const QTableView *>(view)) {
			header = table->horizontalHeader();
		}
		if (!header || header->count() < 2 || view->selectionBehavior() != QAbstractItemView::SelectRows) {
			QStyledItemDelegate::paint(painter, option, index);
			return;
		}
		QStyleOptionViewItem opt = option;
		initStyleOption(&opt, index);
		const bool selected = opt.state.testFlag(QStyle::State_Selected);
		const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
		if (selected || hovered) {
			QRect row;
			// Include only visible sections, in their visual order (including reordered columns).
			for (int visual : { 0, header->count() - 1 }) {
				const int step = visual == 0 ? 1 : -1;
				while (visual >= 0 && visual < header->count()) {
					const int column = header->logicalIndex(visual);
					if (!header->isSectionHidden(column)) {
						row |= view->visualRect(index.siblingAtColumn(column));
						break;
					}
					visual += step;
				}
			}
			painter->save();
			painter->setClipRect(opt.rect, Qt::IntersectClip);
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(Qt::NoPen);
			painter->setBrush(RYTE_THEME.theme().color(selected ? "selection" : "hover"));
			const qreal radius = RYTE_THEME.theme().radiusSmall;
			painter->drawRoundedRect(QRectF(row).adjusted(0, 1, 0, -1), radius, radius);
			painter->restore();
			opt.backgroundBrush = Qt::NoBrush;
			opt.features &= ~QStyleOptionViewItem::Alternate;
		}
		// Native content and editors, without a second selection/focus outline per cell.
		opt.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
		if (selected) {
			opt.palette.setColor(QPalette::Text, RYTE_THEME.theme().color("text"));
		}
		view->style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, view);
	}
};

// Clip the complete header strip, including Qt's empty-area background, at its outer corners.
class RoundedHeaderCorners : public QObject
{
public:
	explicit RoundedHeaderCorners(QHeaderView *header)
		: QObject(header), m_header(header)
	{
		header->installEventFilter(this);
		connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] { updateMask(); });
		QTimer::singleShot(0, this, [this] { updateMask(); });
	}

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::StyleChange) {
			updateMask();
		}
		return QObject::eventFilter(object, event);
	}

private:
	void updateMask()
	{
		const int radius = RYTE_THEME.theme().radiusSmall;
		if (radius <= 0) {
			m_header->clearMask();
			return;
		}
		QPainterPath outline;
		outline.addRoundedRect(QRectF(m_header->rect()), radius, radius);
		m_header->setMask(QRegion(outline.toFillPolygon().toPolygon()));
	}
	QHeaderView *m_header;
};
