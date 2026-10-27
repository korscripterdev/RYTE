#include "ui/DropOverlay.h"

#include "theme/ThemeManager.h"

#include <QPainter>

DropZone dropZoneAt(const QSize &size, const QPoint &pos)
{
	const double x = size.width() > 0 ? double(pos.x()) / size.width() : 0.5;
	const double y = size.height() > 0 ? double(pos.y()) / size.height() : 0.5;
	// The nearest side wins when two overlap (corners).
	const double left = x;
	const double right = 1 - x;
	const double top = y;
	const double bottom = 1 - y;
	const double nearest = qMin(qMin(left, right), qMin(top, bottom));
	if (nearest > 0.25) {
		return DropZone::Center;
	}
	if (nearest == left) {
		return DropZone::Left;
	}
	if (nearest == right) {
		return DropZone::Right;
	}
	return nearest == top ? DropZone::Top : DropZone::Bottom;
}

DropOverlay::DropOverlay(QWidget *parent)
	: QWidget(parent)
{
	// Drags must still reach the editor underneath; the overlay only paints.
	setAttribute(Qt::WA_TransparentForMouseEvents);
	hide();
}

void DropOverlay::showOver(QWidget *group, DropZone zone, const QString &text, const QString &icon)
{
	const QRect geometry(group->mapTo(parentWidget(), QPoint(0, 0)), group->size());
	QRect area(QPoint(0, 0), group->size());
	switch (zone) {
	case DropZone::Left:
		area.setWidth(area.width() / 2);
		break;
	case DropZone::Right:
		area.setLeft(area.width() / 2);
		break;
	case DropZone::Top:
		area.setHeight(area.height() / 2);
		break;
	case DropZone::Bottom:
		area.setTop(area.height() / 2);
		break;
	case DropZone::Center:
		break;
	}
	if (m_text != text || m_icon != icon || m_area != area) {
		m_text = text;
		m_icon = icon;
		m_area = area;
		update();
	}
	if (this->geometry() != geometry) {
		setGeometry(geometry);
	}
	raise();
	show();
}

void DropOverlay::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	const QColor accent = t.color("accent");
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QColor fill = accent;
	fill.setAlpha(38);
	p.setBrush(fill);
	p.setPen(QPen(accent, 2, Qt::DashLine));
	p.drawRoundedRect(QRectF(m_area).adjusted(4, 4, -4, -4), 8, 8);

	const int iconSize = qMin(56, qMax(24, qMin(m_area.width(), m_area.height()) / 4));
	const QPixmap pixmap = RYTE_THEME.pixmap(m_icon, iconSize, accent);
	QFont font = p.font();
	font.setPointSizeF(font.pointSizeF() * 1.15);
	font.setBold(true);
	p.setFont(font);
	const int textHeight = m_text.isEmpty() ? 0 : p.fontMetrics().height();
	const int top = m_area.center().y() - (iconSize + 12 + textHeight) / 2;
	p.drawPixmap(m_area.center().x() - iconSize / 2, top, pixmap);
	if (!m_text.isEmpty()) {
		p.setPen(t.color("text"));
		const QRect textRect(m_area.left() + 12, top + iconSize + 12, m_area.width() - 24, textHeight);
		p.drawText(textRect, Qt::AlignCenter, p.fontMetrics().elidedText(m_text, Qt::ElideMiddle, textRect.width()));
	}
}
