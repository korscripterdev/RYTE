#include "ui/WheelGuard.h"

#include "core/Settings.h"

#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QScrollBar>
#include <QWheelEvent>

namespace {

// The value control the wheel would change, or nullptr.
QWidget *valueControl(QWidget *w)
{
	for (int depth = 0; w && depth < 4; ++depth, w = w->parentWidget()) {
		if (qobject_cast<QAbstractScrollArea *>(w) || w->isWindow()) {
			return nullptr;
		}
		if (qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w)) {
			return w;
		}
		if (qobject_cast<QAbstractSlider *>(w) && !qobject_cast<QScrollBar *>(w)) {
			return w;
		}
	}
	return nullptr;
}

} // namespace

bool WheelGuard::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() != QEvent::Wheel || !watched->isWidgetType()) {
		return QObject::eventFilter(watched, event);
	}
	QWidget *control = valueControl(static_cast<QWidget *>(watched));
	if (!control || Settings::boolValue("workbench.wheelChangesValues")) {
		return QObject::eventFilter(watched, event);
	}
	// Hand the wheel to the page the control sits in.
	for (QWidget *w = control->parentWidget(); w; w = w->parentWidget()) {
		if (auto *area = qobject_cast<QAbstractScrollArea *>(w)) {
			auto *wheel = static_cast<QWheelEvent *>(event);
			QScrollBar *bar = (wheel->angleDelta().y() == 0 && wheel->angleDelta().x() != 0) ? area->horizontalScrollBar() : area->verticalScrollBar();
			if (bar && bar->isVisible()) {
				QApplication::sendEvent(bar, event);
			}
			break;
		}
	}
	return true;
}
