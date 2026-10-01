#pragma once

#include <QObject>

// Application-wide filter: the mouse wheel over a number box, slider or
// drop-down scrolls the surrounding page instead of changing the value
// (unless "workbench.wheelChangesValues" is on).
class WheelGuard : public QObject
{
	Q_OBJECT

public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
};
