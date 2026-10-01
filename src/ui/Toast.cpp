#include "ui/Toast.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QTimer>
#include <QToolButton>

Toast::Toast(QWidget *host, const QString &message, Kind kind)
	: QFrame(host)
{
	setObjectName(QStringLiteral("Toast"));
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(12, 10, 8, 10);
	layout->setSpacing(10);

	const Theme &t = RYTE_THEME.theme();
	const char *iconName = kind == Error ? "error" : kind == Warning ? "warning" : kind == Success ? "check" : "info";
	const char *colorKey = kind == Error ? "error" : kind == Warning ? "warning" : kind == Success ? "success" : "info";
	auto *icon = new QLabel(this);
	icon->setPixmap(RYTE_THEME.pixmap(QString::fromLatin1(iconName), 18, t.color(QString::fromLatin1(colorKey))));
	auto *text = new QLabel(message, this);
	text->setWordWrap(true);
	text->setMaximumWidth(360);
	text->setTextInteractionFlags(Qt::TextSelectableByMouse);
	auto *close = new QToolButton(this);
	close->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	close->setIconSize(QSize(14, 14));
	layout->addWidget(icon, 0, Qt::AlignTop);
	layout->addWidget(text, 1);
	layout->addWidget(close, 0, Qt::AlignTop);
	connect(close, &QToolButton::clicked, this, [this] {
		Anim::fadeOut(this, 160, [self = QPointer<Toast>(this)] {
			if (self) {
				QWidget *host = self->parentWidget();
				self->deleteLater();
				QTimer::singleShot(0, host, [host] { relayout(host); });
			}
		});
	});
	adjustSize();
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

void Toast::notify(QWidget *host, const QString &message, Kind kind, int ms)
{
	if (!host || (!Settings::boolValue("notifications.enabled") && kind != Error)) {
		return;
	}
	if (ms == 3800) {
		ms = Settings::intValue("notifications.duration");
	}
	auto *toast = new Toast(host, message, kind);
	toast->adjustSize();
	toast->show();
	relayout(host);
	const QPoint end = toast->pos();
	toast->move(end);
	Anim::slideIn(toast, end + QPoint(Settings::stringValue("notifications.position") == QLatin1String("bottomLeft") ? -40 : 40, 0),
		Anim::ms("animation.notifications", 280));

	QPointer<Toast> guard(toast);
	QTimer::singleShot(ms, host, [guard, host] {
		if (!guard) {
			return;
		}
		Anim::fadeOut(guard, 220, [guard, host] {
			if (guard) {
				guard->deleteLater();
			}
			QTimer::singleShot(0, host, [host] { relayout(host); });
		});
	});
}
