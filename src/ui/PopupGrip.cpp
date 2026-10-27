#include "ui/PopupGrip.h"

#include "theme/ThemeManager.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>

PopupGrip *PopupGrip::attach(QWidget *popup, const QString &key)
{
	return new PopupGrip(popup, key);
}

QSize PopupGrip::remembered(const QString &key, const QSize &fallback, const QSize &within)
{
	QSize size = QSettings().value(QStringLiteral("popups/") + key).toSize();
	if (!size.isValid()) {
		size = fallback;
	}
	if (within.isValid()) {
		size = size.boundedTo(within);
	}
	return size.expandedTo(QSize(220, 140));
}

PopupGrip::PopupGrip(QWidget *popup, const QString &key)
	: QWidget(popup)
	, m_popup(popup)
	, m_key(key)
{
	setFixedSize(14, 14);
	setCursor(Qt::SizeFDiagCursor);
	setToolTip(tr("Drag to resize"));
	popup->installEventFilter(this);
	place();
	raise();
}

void PopupGrip::place()
{
	if (m_popup) {
		move(m_popup->width() - width() - 1, m_popup->height() - height() - 1);
		raise();
	}
}

bool PopupGrip::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_popup && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
		place();
	}
	return QWidget::eventFilter(watched, event);
}

void PopupGrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QColor c = RYTE_THEME.theme().color("textMuted");
	c.setAlpha(150);
	p.setPen(Qt::NoPen);
	p.setBrush(c);
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j <= i; ++j) {
			p.drawEllipse(QPointF(width() - 3 - (i - j) * 4, height() - 3 - j * 4), 1.0, 1.0);
		}
	}
}

void PopupGrip::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && m_popup) {
		m_dragging = true;
		m_pressGlobal = event->globalPosition().toPoint();
		m_pressSize = m_popup->size();
		event->accept();
	}
}

void PopupGrip::mouseMoveEvent(QMouseEvent *event)
{
	if (!m_dragging || !m_popup) {
		return;
	}
	const QPoint delta = event->globalPosition().toPoint() - m_pressGlobal;
	QSize size = (m_pressSize + QSize(delta.x(), delta.y())).expandedTo(QSize(220, 140));
	if (!m_popup->isWindow() && m_popup->parentWidget()) {
		const QWidget *host = m_popup->parentWidget();
		size = size.boundedTo(QSize(host->width() - m_popup->x() - 8, host->height() - m_popup->y() - 8));
	}
	m_popup->resize(size);
}

void PopupGrip::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_dragging && event->button() == Qt::LeftButton && m_popup) {
		m_dragging = false;
		QSettings().setValue(QStringLiteral("popups/") + m_key, m_popup->size());
	}
}
