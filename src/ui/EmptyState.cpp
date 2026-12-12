#include "ui/EmptyState.h"

#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QBoxLayout>
#include <QEvent>
#include <QLabel>
#include <QTimer>

EmptyState::EmptyState(QAbstractItemView *view, QLabel *status, const QString &icon)
	: QObject(view)
	, m_view(view)
	, m_status(status)
	, m_overlay(new QWidget(view->viewport()))
	, m_icon(new QLabel(m_overlay))
{
	auto *layout = new QVBoxLayout(m_overlay);
	layout->setSpacing(10);
	layout->setContentsMargins(48, 24, 48, 24);
	layout->addStretch(1);
	m_icon->setAlignment(Qt::AlignCenter);
	m_icon->setPixmap(RYTE_THEME.icon(icon).pixmap(36, 36));
	layout->addWidget(m_icon);
	layout->addStretch(1);
	m_overlay->hide();
	view->viewport()->installEventFilter(this);
	if (auto *parent = status->parentWidget(); parent && parent->layout()) {
		// The status label's own box layout (it may sit in a nested one).
		for (QBoxLayout *box : parent->findChildren<QBoxLayout *>()) {
			if (box->indexOf(status) >= 0) m_home = box;
		}
		if (auto *box = qobject_cast<QBoxLayout *>(parent->layout()); box && box->indexOf(status) >= 0) m_home = box;
	}
	QTimer::singleShot(0, this, &EmptyState::update);
}

bool EmptyState::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_view->viewport()) {
		if (event->type() == QEvent::Resize) {
			m_overlay->setGeometry(m_view->viewport()->rect());
		} else if (event->type() == QEvent::Paint || event->type() == QEvent::Show) {
			QTimer::singleShot(0, this, &EmptyState::update); // never move widgets while painting
		}
	}
	return false;
}

void EmptyState::update()
{
	if (!m_status || !m_home) return;
	const bool empty = !m_view->model() || m_view->model()->rowCount() == 0;
	if (empty == m_inside) return;
	m_inside = empty;
	auto *layout = static_cast<QVBoxLayout *>(m_overlay->layout());
	if (empty) {
		m_homeIndex = m_home->indexOf(m_status);
		m_home->removeWidget(m_status);
		m_status->setParent(m_overlay);
		m_status->setAlignment(Qt::AlignCenter);
		layout->insertWidget(2, m_status);
		m_status->show();
		m_overlay->setGeometry(m_view->viewport()->rect());
		m_overlay->show();
	} else {
		layout->removeWidget(m_status);
		m_status->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		m_home->insertWidget(qMax(0, m_homeIndex), m_status);
		m_status->show();
		m_overlay->hide();
	}
}
