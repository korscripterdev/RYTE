#include "ui/Animations.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QGraphicsOpacityEffect>
#include <QParallelAnimationGroup>
#include <QPointer>
#include <QPropertyAnimation>
#include <QSplitter>
#include <QVariantAnimation>

namespace Anim {

namespace {

QGraphicsOpacityEffect *opacityEffect(QWidget *widget)
{
	auto *effect = qobject_cast<QGraphicsOpacityEffect *>(widget->graphicsEffect());
	if (!effect) {
		effect = new QGraphicsOpacityEffect(widget);
		widget->setGraphicsEffect(effect);
	}
	return effect;
}

void clearEffect(QPointer<QWidget> widget)
{
	if (widget && qobject_cast<QGraphicsOpacityEffect *>(widget->graphicsEffect())) {
		widget->setGraphicsEffect(nullptr);
	}
}

} // namespace

int ms(const char *settingKey, int baseMs)
{
	return Settings::boolValue(settingKey) ? baseMs : 0;
}

void fadeIn(QWidget *widget, int baseMs)
{
	const int ms = RYTE_THEME.duration(baseMs);
	widget->show();
	if (ms <= 0) {
		return;
	}
	auto *effect = opacityEffect(widget);
	effect->setOpacity(0.0);
	auto *anim = new QPropertyAnimation(effect, "opacity", widget);
	anim->setDuration(ms);
	anim->setStartValue(0.0);
	anim->setEndValue(1.0);
	anim->setEasingCurve(QEasingCurve::OutCubic);
	QPointer<QWidget> guard(widget);
	QObject::connect(anim, &QAbstractAnimation::finished, widget, [guard] { clearEffect(guard); });
	anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void fadeOut(QWidget *widget, int baseMs, std::function<void()> done)
{
	const int ms = RYTE_THEME.duration(baseMs);
	if (ms <= 0) {
		widget->hide();
		if (done) {
			done();
		}
		return;
	}
	auto *effect = opacityEffect(widget);
	auto *anim = new QPropertyAnimation(effect, "opacity", widget);
	anim->setDuration(ms);
	anim->setStartValue(effect->opacity());
	anim->setEndValue(0.0);
	anim->setEasingCurve(QEasingCurve::InCubic);
	QPointer<QWidget> guard(widget);
	QObject::connect(anim, &QAbstractAnimation::finished, widget, [guard, done] {
		if (guard) {
			guard->hide();
			clearEffect(guard);
		}
		if (done) {
			done();
		}
	});
	anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void popIn(QWidget *widget, int offsetY, int baseMs)
{
	const int ms = RYTE_THEME.duration(baseMs);
	widget->show();
	widget->raise();
	if (ms <= 0) {
		return;
	}
	const QPoint end = widget->pos();
	auto *effect = opacityEffect(widget);
	effect->setOpacity(0.0);

	auto *group = new QParallelAnimationGroup(widget);
	auto *fade = new QPropertyAnimation(effect, "opacity");
	fade->setDuration(ms);
	fade->setStartValue(0.0);
	fade->setEndValue(1.0);
	fade->setEasingCurve(QEasingCurve::OutCubic);
	auto *move = new QPropertyAnimation(widget, "pos");
	move->setDuration(ms);
	move->setStartValue(end + QPoint(0, offsetY));
	move->setEndValue(end);
	move->setEasingCurve(RYTE_THEME.easing());
	group->addAnimation(fade);
	group->addAnimation(move);
	QPointer<QWidget> guard(widget);
	QObject::connect(group, &QAbstractAnimation::finished, widget, [guard] { clearEffect(guard); });
	group->start(QAbstractAnimation::DeleteWhenStopped);
}

void slideIn(QWidget *widget, QPoint from, int baseMs)
{
	const int ms = RYTE_THEME.duration(baseMs);
	const QPoint end = widget->pos();
	widget->show();
	widget->raise();
	if (ms <= 0) {
		return;
	}
	auto *move = new QPropertyAnimation(widget, "pos", widget);
	move->setDuration(ms);
	move->setStartValue(from);
	move->setEndValue(end);
	move->setEasingCurve(RYTE_THEME.easing());
	move->start(QAbstractAnimation::DeleteWhenStopped);
	fadeIn(widget, baseMs);
}

static void animateProperty(QWidget *widget, const char *minProp, const char *maxProp, int from, int to, int baseMs, std::function<void()> done)
{
	const int ms = RYTE_THEME.duration(baseMs);
	if (ms <= 0) {
		widget->setProperty(minProp, to);
		widget->setProperty(maxProp, to);
		if (done) {
			done();
		}
		return;
	}
	auto *group = new QParallelAnimationGroup(widget);
	for (const char *prop : { minProp, maxProp }) {
		auto *a = new QPropertyAnimation(widget, prop);
		a->setDuration(ms);
		a->setStartValue(from);
		a->setEndValue(to);
		a->setEasingCurve(RYTE_THEME.easing().type() == QEasingCurve::OutElastic || RYTE_THEME.easing().type() == QEasingCurve::OutBack
				? QEasingCurve(QEasingCurve::OutCubic)
				: RYTE_THEME.easing());
		group->addAnimation(a);
	}
	QObject::connect(group, &QAbstractAnimation::finished, widget, [done] {
		if (done) {
			done();
		}
	});
	group->start(QAbstractAnimation::DeleteWhenStopped);
}

void expandHeight(QWidget *widget, int to, int baseMs, std::function<void()> done)
{
	widget->show();
	animateProperty(widget, "minimumHeight", "maximumHeight", 0, to, baseMs, std::move(done));
}

void animateWidth(QWidget *widget, int from, int to, int baseMs, std::function<void()> done)
{
	animateProperty(widget, "minimumWidth", "maximumWidth", from, to, baseMs, std::move(done));
}

void animateHeight(QWidget *widget, int from, int to, int baseMs, std::function<void()> done)
{
	animateProperty(widget, "minimumHeight", "maximumHeight", from, to, baseMs, std::move(done));
}

void animateSplitter(QSplitter *splitter, int index, int follower, int from, int to, int baseMs, std::function<void()> done)
{
	const QList<int> start = splitter->sizes();
	const int total = start.value(index) + start.value(follower);
	QWidget *moving = splitter->widget(index);
	const bool horizontal = splitter->orientation() == Qt::Horizontal;
	const auto apply = [splitter, index, follower, total, start, moving, horizontal](int value) {
		// The splitter keeps a widget at the size its contents ask for; a maximum lets it really shrink.
		horizontal ? moving->setMaximumWidth(value) : moving->setMaximumHeight(value);
		QList<int> sizes = start;
		sizes[index] = value;
		sizes[follower] = qMax(0, total - value);
		splitter->setSizes(sizes);
	};
	const auto finish = [moving, horizontal, done] {
		horizontal ? moving->setMaximumWidth(QWIDGETSIZE_MAX) : moving->setMaximumHeight(QWIDGETSIZE_MAX);
		if (done) {
			done();
		}
	};
	const int ms = RYTE_THEME.duration(baseMs);
	if (ms <= 0) {
		apply(to);
		finish();
		return;
	}
	auto *a = new QVariantAnimation(splitter);
	a->setDuration(ms);
	a->setStartValue(from);
	a->setEndValue(to);
	a->setEasingCurve(RYTE_THEME.easing().type() == QEasingCurve::OutElastic || RYTE_THEME.easing().type() == QEasingCurve::OutBack
			? QEasingCurve(QEasingCurve::OutCubic)
			: RYTE_THEME.easing());
	QObject::connect(a, &QVariantAnimation::valueChanged, splitter, [apply](const QVariant &v) { apply(v.toInt()); });
	QObject::connect(a, &QAbstractAnimation::finished, splitter, finish);
	a->start(QAbstractAnimation::DeleteWhenStopped);
}

} // namespace Anim
