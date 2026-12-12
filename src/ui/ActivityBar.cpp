#include "ui/ActivityBar.h"

#include <QTimer>

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <functional>

ActivityBar::ActivityBar(QWidget *parent)
	: QFrame(parent)
{
	setObjectName(QStringLiteral("ActivityBar"));
	setFixedWidth(52);
	m_layout = new QVBoxLayout(this);
	m_layout->setContentsMargins(6, 8, 6, 8);
	m_layout->setSpacing(6);
	m_layout->addStretch();

	m_animation = new QVariantAnimation(this);
	connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		m_indicator = v.toRectF();
		update();
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &ActivityBar::refreshIcons);
}

int ActivityBar::addItem(const QString &icon, const QString &tooltip)
{
	auto *b = new QToolButton(this);
	b->setCheckable(true);
	b->setAutoRaise(true);
	b->setToolTip(tooltip);
	b->setFixedSize(40, 40);
	const int index = m_items.size();
	connect(b, &QToolButton::clicked, this, [this, index] {
		if (index == m_current) {
			m_items[index]->setChecked(m_expanded);
			emit toggleRequested();
			return;
		}
		setCurrent(index);
		emit currentChanged(index);
	});
	m_layout->insertWidget(m_insertAt++, b);
	m_items << b;
	m_icons << qMakePair(b, icon);
	refreshIcons();
	return index;
}

QToolButton *ActivityBar::addBottomItem(const QString &icon, const QString &tooltip, std::function<void()> action)
{
	auto *b = new QToolButton(this);
	b->setAutoRaise(true);
	b->setToolTip(tooltip);
	b->setFixedSize(40, 40);
	if (action) {
		connect(b, &QToolButton::clicked, this, [action] { action(); });
	}
	m_layout->addWidget(b);
	m_icons << qMakePair(b, icon);
	refreshIcons();
	return b;
}

void ActivityBar::refreshIcons()
{
	const int size = RYTE_THEME.theme().iconSize;
	for (auto &pair : m_icons) {
		pair.first->setIcon(RYTE_THEME.stateIcon(pair.second));
		pair.first->setIconSize(QSize(size, size));
	}
	update();
}

QRectF ActivityBar::targetRect() const
{
	if (m_current < 0 || m_current >= m_items.size() || !m_expanded) {
		return {};
	}
	const QRect g = m_items.at(m_current)->geometry();
	return QRectF(1.5, g.top() + 9, 3, g.height() - 18);
}

void ActivityBar::setItemVisible(int index, bool visible)
{
	if (index >= 0 && index < m_items.size()) {
		m_items[index]->setVisible(visible);
		QTimer::singleShot(0, this, [this] {
			m_indicator = targetRect();
			update();
		});
	}
}

void ActivityBar::setItem(int index, const QString &icon, const QString &tooltip)
{
	if (index < 0 || index >= m_items.size()) {
		return;
	}
	m_items[index]->setToolTip(tooltip);
	for (auto &pair : m_icons) {
		if (pair.first == m_items[index]) {
			pair.second = icon;
		}
	}
	refreshIcons();
}

void ActivityBar::setCurrent(int index, bool animate)
{
	m_current = index;
	for (int i = 0; i < m_items.size(); ++i) {
		m_items[i]->setChecked(i == index && m_expanded);
	}
	const QRectF target = targetRect();
	const int ms = animate && Settings::boolValue("animation.activityIndicator") ? RYTE_THEME.duration(260) : 0;
	m_animation->stop();
	if (ms <= 0 || m_indicator.isNull() || target.isNull()) {
		m_indicator = target;
		update();
		return;
	}
	m_animation->setStartValue(m_indicator);
	m_animation->setEndValue(target);
	m_animation->setDuration(ms);
	m_animation->setEasingCurve(RYTE_THEME.easing());
	m_animation->start();
}

void ActivityBar::setExpanded(bool expanded)
{
	m_expanded = expanded;
	setCurrent(m_current, false);
}

void ActivityBar::resizeEvent(QResizeEvent *event)
{
	QFrame::resizeEvent(event);
	m_indicator = targetRect();
}

void ActivityBar::paintEvent(QPaintEvent *event)
{
	QFrame::paintEvent(event);
	if (m_indicator.isNull()) {
		return;
	}
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	QColor accent = RYTE_THEME.theme().color("accent");
	// Soft glow behind the pill.
	QColor glow = accent;
	glow.setAlpha(60);
	p.setBrush(glow);
	p.drawRoundedRect(m_indicator.adjusted(-1.5, -2, 2.5, 2), 3, 3);
	p.setBrush(accent);
	p.drawRoundedRect(m_indicator, 1.5, 1.5);
}
