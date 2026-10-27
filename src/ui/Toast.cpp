#include "ui/Toast.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

const char *iconFor(Toast::Kind kind)
{
	return kind == Toast::Error ? "error" : kind == Toast::Warning ? "warning" : kind == Toast::Success ? "check" : "info";
}

QColor colorFor(Toast::Kind kind)
{
	const Theme &t = RYTE_THEME.theme();
	return t.color(QString::fromLatin1(kind == Toast::Error ? "error" : kind == Toast::Warning ? "warning" : kind == Toast::Success ? "success" : "info"));
}

} // namespace

// ---------------------------------------------------------------------------
// History and Do Not Disturb
// ---------------------------------------------------------------------------

ToastCenter &ToastCenter::instance()
{
	static ToastCenter center;
	return center;
}

void ToastCenter::add(const Toast::Entry &entry, bool held)
{
	m_history.prepend(entry);
	while (m_history.size() > 200) {
		m_history.removeLast();
	}
	++m_unread;
	if (held) {
		++m_held;
	}
	emit changed();
}

void ToastCenter::markRead()
{
	if (m_unread) {
		m_unread = 0;
		emit changed();
	}
}

void ToastCenter::clear()
{
	m_history.clear();
	m_unread = 0;
	emit changed();
}

bool ToastCenter::doNotDisturb() const
{
	return Settings::boolValue("notifications.doNotDisturb") || !m_quiet.isEmpty();
}

void ToastCenter::setDoNotDisturb(bool on)
{
	Settings::setValue(QStringLiteral("notifications.doNotDisturb"), on);
	if (!doNotDisturb() && m_held) {
		const int held = m_held;
		m_held = 0;
		emit released(held);
	}
	emit changed();
}

void ToastCenter::setQuietReason(const QString &reason, bool on)
{
	if (on && !m_quiet.contains(reason)) {
		m_quiet << reason;
	} else if (!on) {
		m_quiet.removeAll(reason);
	}
	if (!doNotDisturb() && m_held) {
		const int held = m_held;
		m_held = 0;
		emit released(held);
	}
	emit changed();
}

bool ToastCenter::isHidden(const QString &message) const
{
	return QSettings().value(QStringLiteral("notifications/hidden")).toStringList().contains(message);
}

void ToastCenter::hide(const QString &message)
{
	QSettings s;
	QStringList hidden = s.value(QStringLiteral("notifications/hidden")).toStringList();
	if (!hidden.contains(message)) {
		hidden << message;
		s.setValue(QStringLiteral("notifications/hidden"), hidden);
	}
}

void ToastCenter::resetHidden()
{
	QSettings().remove(QStringLiteral("notifications/hidden"));
}

// ---------------------------------------------------------------------------
// Toast
// ---------------------------------------------------------------------------

Toast::Toast(QWidget *host, const QString &message, Kind kind, const QList<Action> &actions)
	: QFrame(host)
	, m_message(message)
	, m_kind(kind)
{
	setObjectName(QStringLiteral("Toast"));
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(12, 10, 8, 10);
	outer->setSpacing(8);
	auto *layout = new QHBoxLayout;
	layout->setSpacing(10);
	outer->addLayout(layout);

	const Theme &t = RYTE_THEME.theme();
	auto *icon = new QLabel(this);
	icon->setPixmap(RYTE_THEME.pixmap(QString::fromLatin1(iconFor(kind)), 18, colorFor(kind)));
	auto *text = new QLabel(message, this);
	text->setWordWrap(true);
	text->setMaximumWidth(360);
	text->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_countLabel = new QLabel(this);
	m_countLabel->setObjectName(QStringLiteral("Muted"));
	m_countLabel->hide();
	auto *close = new QToolButton(this);
	close->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	close->setIconSize(QSize(14, 14));
	close->setToolTip(tr("Close"));
	layout->addWidget(icon, 0, Qt::AlignTop);
	layout->addWidget(text, 1);
	layout->addWidget(m_countLabel, 0, Qt::AlignTop);
	// Informational messages can be silenced for good (errors always show).
	if (kind != Error) {
		auto *mute = new QToolButton(this);
		mute->setIcon(RYTE_THEME.icon(QStringLiteral("bell-off"), t.color("textMuted")));
		mute->setIconSize(QSize(13, 13));
		mute->setToolTip(tr("Don't Show Again"));
		layout->addWidget(mute, 0, Qt::AlignTop);
		connect(mute, &QToolButton::clicked, this, [this] {
			Center::instance().hide(m_message);
			dismiss();
		});
	}
	layout->addWidget(close, 0, Qt::AlignTop);
	connect(close, &QToolButton::clicked, this, &Toast::dismiss);

	if (!actions.isEmpty()) {
		auto *row = new QHBoxLayout;
		row->setSpacing(6);
		row->addSpacing(28);
		for (int i = 0; i < actions.size(); ++i) {
			const Action action = actions.at(i);
			auto *button = new QPushButton(action.text, this);
			if (i == 0) {
				button->setObjectName(QStringLiteral("Primary"));
			}
			button->setCursor(Qt::PointingHandCursor);
			row->addWidget(button);
			connect(button, &QPushButton::clicked, this, [this, action] {
				dismiss();
				if (action.run) {
					action.run();
				}
			});
		}
		row->addStretch();
		outer->addLayout(row);
	}
	m_life.setSingleShot(true);
	connect(&m_life, &QTimer::timeout, this, &Toast::dismiss);
	adjustSize();
}

void Toast::dismiss()
{
	m_life.stop();
	if (property("ryteClosing").toBool()) {
		return;
	}
	setProperty("ryteClosing", true);
	Anim::fadeOut(this, 160, [self = QPointer<Toast>(this)] {
		if (self) {
			QWidget *host = self->parentWidget();
			self->deleteLater();
			QTimer::singleShot(0, host, [host] { relayout(host); });
		}
	});
}

void Toast::bump()
{
	++m_count;
	m_countLabel->setText(QStringLiteral("×%1").arg(m_count));
	m_countLabel->show();
	adjustSize();
	relayout(parentWidget());
	if (!underMouse()) {
		m_life.start(m_lifetime);
	}
}

// Hovering keeps the toast up, so its buttons can be reached.
void Toast::enterEvent(QEnterEvent *event)
{
	QFrame::enterEvent(event);
	m_life.stop();
}

void Toast::leaveEvent(QEvent *event)
{
	QFrame::leaveEvent(event);
	if (!property("ryteClosing").toBool()) {
		m_life.start(qMin(m_lifetime, 2500));
	}
}

void Toast::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	menu.addAction(tr("Copy Message"), this, [this] { QApplication::clipboard()->setText(m_message); });
	if (m_kind != Error) {
		menu.addAction(tr("Don't Show Again"), this, [this] {
			Center::instance().hide(m_message);
			dismiss();
		});
	}
	menu.addAction(tr("Do Not Disturb"), this, [] { Center::instance().setDoNotDisturb(true); });
	menu.exec(event->globalPos());
}

void Toast::relayout(QWidget *host)
{
	const QString position = Settings::stringValue("notifications.position");
	const bool top = position == QLatin1String("topRight");
	const bool left = position == QLatin1String("bottomLeft");
	int y = top ? 52 : host->height() - 44;
	const QList<Toast *> toasts = host->findChildren<Toast *>(QString(), Qt::FindDirectChildrenOnly);
	for (int i = toasts.size() - 1; i >= 0; --i) {
		Toast *toast = toasts.at(i);
		if (!toast->isVisible()) {
			continue;
		}
		toast->adjustSize();
		const int x = left ? 20 : host->width() - toast->width() - 20;
		if (top) {
			toast->move(x, y);
			y += toast->height() + 8;
		} else {
			y -= toast->height();
			toast->move(x, y);
			y -= 8;
		}
	}
}

Toast *Toast::notify(QWidget *host, const QString &message, Kind kind, int ms, const QList<Action> &actions)
{
	if (!host) {
		return nullptr;
	}
	Center &center = Center::instance();
	const bool hidden = kind != Error && center.isHidden(message);
	const bool held = kind != Error && !hidden && center.doNotDisturb();
	// Repeats of a message that is still on screen only bump its counter.
	if (!hidden && !held) {
		for (Toast *t : host->findChildren<Toast *>(QString(), Qt::FindDirectChildrenOnly)) {
			if (t->m_message == message && t->m_kind == kind && !t->property("ryteClosing").toBool()) {
				t->bump();
				return t;
			}
		}
	}
	center.add(Entry { QDateTime::currentDateTime(), message, kind, actions }, held);
	if (hidden || held || (!Settings::boolValue("notifications.enabled") && kind != Error)) {
		return nullptr;
	}
	if (ms == 3800) {
		ms = Settings::intValue("notifications.duration");
	}
	if (!actions.isEmpty()) {
		ms = qMax(ms, 7000); // time to reach the buttons
	}
	auto *toast = new Toast(host, message, kind, actions);
	toast->m_lifetime = ms;
	toast->adjustSize();
	toast->show();
	relayout(host);
	const QPoint end = toast->pos();
	toast->move(end);
	Anim::slideIn(toast, end + QPoint(Settings::stringValue("notifications.position") == QLatin1String("bottomLeft") ? -40 : 40, 0),
		Anim::ms("animation.notifications", 280));
	toast->m_life.start(ms);
	return toast;
}

// ---------------------------------------------------------------------------
// Notification center
// ---------------------------------------------------------------------------

void Toast::showCenter(QWidget *anchor, std::function<void()> openSettings)
{
	Center &center = Center::instance();
	auto *popup = new QFrame(anchor->window(), Qt::Popup);
	popup->setObjectName(QStringLiteral("Popup"));
	popup->setAttribute(Qt::WA_DeleteOnClose);
	auto *layout = new QVBoxLayout(popup);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);
	auto *header = new QHBoxLayout;
	auto *title = new QLabel(tr("Notifications"), popup);
	title->setObjectName(QStringLiteral("PanelTitle"));
	auto *dnd = new QToolButton(popup);
	dnd->setCheckable(true);
	dnd->setChecked(Settings::boolValue("notifications.doNotDisturb"));
	dnd->setIcon(RYTE_THEME.icon(QStringLiteral("bell-off")));
	dnd->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	dnd->setText(tr("Do Not Disturb"));
	dnd->setToolTip(tr("Only errors pop up; the rest wait here"));
	auto *clear = new QToolButton(popup);
	clear->setIcon(RYTE_THEME.icon(QStringLiteral("trash")));
	clear->setToolTip(tr("Clear All Notifications"));
	header->addWidget(title);
	header->addStretch();
	header->addWidget(dnd);
	header->addWidget(clear);
	if (openSettings) {
		auto *settings = new QToolButton(popup);
		settings->setIcon(RYTE_THEME.icon(QStringLiteral("settings")));
		settings->setToolTip(tr("Notification Settings"));
		header->addWidget(settings);
		connect(settings, &QToolButton::clicked, popup, [popup, openSettings] {
			popup->close();
			openSettings();
		});
	}
	layout->addLayout(header);

	auto *list = new QListWidget(popup);
	list->setFrameShape(QFrame::NoFrame);
	list->setWordWrap(true);
	list->setTextElideMode(Qt::ElideNone);
	layout->addWidget(list, 1);
	const auto fill = [list] {
		list->clear();
		const QList<Toast::Entry> &history = ToastCenter::instance().history();
		if (history.isEmpty()) {
			auto *item = new QListWidgetItem(tr("No notifications"), list);
			item->setFlags(Qt::NoItemFlags);
			return;
		}
		for (int i = 0; i < history.size(); ++i) {
			const Entry &e = history.at(i);
			const QString when = e.time.date() == QDate::currentDate() ? QLocale().toString(e.time.time(), QLocale::ShortFormat)
																	   : QLocale().toString(e.time, QLocale::ShortFormat);
			auto *item = new QListWidgetItem(RYTE_THEME.icon(QString::fromLatin1(iconFor(e.kind)), colorFor(e.kind)), e.message + QStringLiteral("\n") + when, list);
			item->setData(Qt::UserRole, i);
			if (!e.actions.isEmpty()) {
				QStringList names;
				for (const Action &a : e.actions) {
					names << a.text;
				}
				item->setToolTip(tr("Click for: %1").arg(names.join(QStringLiteral(", "))));
			}
		}
	};
	fill();
	// An entry with buttons offers them again.
	connect(list, &QListWidget::itemClicked, popup, [popup](QListWidgetItem *item) {
		const int index = item->data(Qt::UserRole).toInt();
		const QList<Toast::Entry> &history = ToastCenter::instance().history();
		if (index < 0 || index >= history.size() || history.at(index).actions.isEmpty()) {
			return;
		}
		const QList<Action> actions = history.at(index).actions;
		QMenu menu(popup);
		for (const Action &a : actions) {
			menu.addAction(a.text, popup, [popup, a] {
				popup->close();
				if (a.run) {
					a.run();
				}
			});
		}
		menu.exec(QCursor::pos());
	});
	connect(clear, &QToolButton::clicked, popup, [fill] {
		Center::instance().clear();
		fill();
	});
	connect(dnd, &QToolButton::toggled, popup, [](bool on) { Center::instance().setDoNotDisturb(on); });

	center.markRead();
	popup->resize(420, 360);
	const QPoint global = anchor->mapToGlobal(QPoint(anchor->width(), 0));
	QPoint at(global.x() - popup->width(), global.y() - popup->height() - 4);
	if (const QScreen *screen = anchor->screen()) {
		const QRect area = screen->availableGeometry();
		at.setX(qBound(area.left(), at.x(), area.right() - popup->width()));
		if (at.y() < area.top()) {
			at.setY(anchor->mapToGlobal(QPoint(0, anchor->height())).y() + 4);
		}
	}
	popup->move(at);
	popup->show();
	list->setFocus();
}
