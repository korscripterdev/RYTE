#pragma once

#include <QFrame>

// Notification that slides in at the bottom-right corner and fades away.
class Toast : public QFrame
{
	Q_OBJECT

public:
	enum Kind { Info, Success, Warning, Error };

	static void notify(QWidget *host, const QString &message, Kind kind = Info, int ms = 3800);

private:
	Toast(QWidget *host, const QString &message, Kind kind);
	static void relayout(QWidget *host);
};
