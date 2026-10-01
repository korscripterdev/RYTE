#include "debug/DebugToolbar.h"

#include "core/Settings.h"
#include "debug/DebugManager.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QToolButton>

DebugToolbar::DebugToolbar(QWidget *host)
	: QFrame(host)
{
	setObjectName(QStringLiteral("Popup"));
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(6, 3, 6, 3);
	layout->setSpacing(2);
	auto *grip = new QLabel(QStringLiteral("⋮⋮"), this);
	grip->setObjectName(QStringLiteral("Muted"));
	grip->setCursor(Qt::SizeHorCursor);
	grip->setToolTip(tr("Drag to move"));
	layout->addWidget(grip);

	m_continue = button(QStringLiteral("continue"), tr("Continue (F5)"));
	m_stepOver = button(QStringLiteral("step-over"), tr("Step Over (F10)"));
	m_stepInto = button(QStringLiteral("step-into"), tr("Step Into (F11)"));
	m_stepOut = button(QStringLiteral("step-out"), tr("Step Out (Shift+F11)"));
	m_restart = button(QStringLiteral("restart"), tr("Restart (Ctrl+Shift+F5)"));
	m_stop = button(QStringLiteral("stop"), tr("Stop (Shift+F5)"));
	for (QToolButton *b : { m_continue, m_stepOver, m_stepInto, m_stepOut, m_restart, m_stop }) {
		layout->addWidget(b);
	}

	auto &d = DebugManager::instance();
	connect(m_continue, &QToolButton::clicked, this, [] {
		auto &dm = DebugManager::instance();
		dm.state() == DebugManager::State::Running ? dm.pause() : dm.continueExecution();
	});
	connect(m_stepOver, &QToolButton::clicked, &d, &DebugManager::stepOver);
	connect(m_stepInto, &QToolButton::clicked, &d, &DebugManager::stepInto);
	connect(m_stepOut, &QToolButton::clicked, &d, &DebugManager::stepOut);
	connect(m_restart, &QToolButton::clicked, &d, &DebugManager::restart);
	connect(m_stop, &QToolButton::clicked, &d, &DebugManager::stop);
	connect(&d, &DebugManager::stateChanged, this, &DebugToolbar::refresh);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &DebugToolbar::refresh);
	host->installEventFilter(this);
	grip->installEventFilter(this);
	hide();
}

QToolButton *DebugToolbar::button(const QString &icon, const QString &tip)
{
	auto *b = new QToolButton(this);
	b->setProperty("iconName", icon);
	b->setToolTip(tip);
	b->setIconSize(QSize(18, 18));
	b->setFixedSize(30, 28);
	return b;
}

void DebugToolbar::refresh()
{
	const auto &d = DebugManager::instance();
	const Theme &t = RYTE_THEME.theme();
	const bool stopped = d.state() == DebugManager::State::Stopped;
	const bool running = d.state() == DebugManager::State::Running;
	m_continue->setProperty("iconName", running ? QStringLiteral("pause") : QStringLiteral("continue"));
	m_continue->setToolTip(running ? tr("Pause (F6)") : tr("Continue (F5)"));
	for (QToolButton *b : { m_continue, m_stepOver, m_stepInto, m_stepOut, m_restart, m_stop }) {
		QColor color = t.color("iconActive");
		if (b == m_stop) {
			color = t.color("debugBreakpoint");
		} else if (b == m_continue || b == m_restart) {
			color = t.color("success");
		}
		b->setIcon(RYTE_THEME.icon(b->property("iconName").toString(), color));
	}
	m_stepOver->setEnabled(stopped);
	m_stepInto->setEnabled(stopped);
	m_stepOut->setEnabled(stopped);
	m_continue->setEnabled(stopped || running);

	if (d.isActive() && Settings::stringValue("debug.toolbarLocation") == QLatin1String("hidden")) {
		hide();
	} else if (d.isActive() && !isVisible()) {
		adjustSize();
		reposition();
		Anim::popIn(this, -12, Anim::ms("animation.debugToolbar", 220));
	} else if (!d.isActive() && isVisible()) {
		Anim::fadeOut(this, Anim::ms("animation.debugToolbar", 160));
	}
}

void DebugToolbar::reposition()
{
	QWidget *host = parentWidget();
	adjustSize();
	const int x = m_userX >= 0 ? qBound(0, m_userX, host->width() - width()) : (host->width() - width()) / 2;
	move(x, 40);
	raise();
}

bool DebugToolbar::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == parentWidget() && event->type() == QEvent::Resize && isVisible()) {
		reposition();
	}
	if (watched != parentWidget()) {
		// The grip forwards drags.
		if (event->type() == QEvent::MouseButtonPress) {
			mousePressEvent(static_cast<QMouseEvent *>(event));
			return true;
		}
		if (event->type() == QEvent::MouseMove) {
			mouseMoveEvent(static_cast<QMouseEvent *>(event));
			return true;
		}
	}
	return QFrame::eventFilter(watched, event);
}

void DebugToolbar::mousePressEvent(QMouseEvent *event)
{
	m_dragOffset = event->globalPosition().toPoint() - pos();
}

void DebugToolbar::mouseMoveEvent(QMouseEvent *event)
{
	if (event->buttons() & Qt::LeftButton) {
		m_userX = (event->globalPosition().toPoint() - m_dragOffset).x();
		reposition();
	}
}
