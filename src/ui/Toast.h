#pragma once

#include <QDateTime>
#include <QFrame>
#include <QPointer>
#include <QTimer>

#include <functional>

class QLabel;
class ToastCenter;

// Notification that slides in at the bottom-right corner and fades away.
// A toast can carry buttons (Undo, Open, …). The same message shown again while
// it is still up adds "×2" instead of a second toast. Every message also goes to
// the notification history (the bell in the status bar); with Do Not Disturb on,
// only errors pop up and the rest wait there.
class Toast : public QFrame
{
	Q_OBJECT

public:
	enum Kind { Info, Success, Warning, Error };

	struct Action
	{
		QString text;
		std::function<void()> run;
	};

	struct Entry
	{
		QDateTime time;
		QString message;
		Kind kind = Info;
		QList<Action> actions;
	};

	static Toast *notify(QWidget *host, const QString &message, Kind kind = Info, int ms = 3800, const QList<Action> &actions = {});

	using Center = ToastCenter;

	// The notification center popup (history list) under / above a button.
	static void showCenter(QWidget *anchor, std::function<void()> openSettings = {});

protected:
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	Toast(QWidget *host, const QString &message, Kind kind, const QList<Action> &actions);
	static void relayout(QWidget *host);
	void dismiss();
	void bump();

	QString m_message;
	Kind m_kind;
	int m_count = 1;
	int m_lifetime = 3800;
	QLabel *m_countLabel = nullptr;
	QTimer m_life;
};

// Notification history and Do Not Disturb, shared by every window of the process.
class ToastCenter : public QObject
{
	Q_OBJECT

public:
	static ToastCenter &instance();
	const QList<Toast::Entry> &history() const { return m_history; }
	int unread() const { return m_unread; }
	void markRead();
	void clear();
	bool doNotDisturb() const;
	void setDoNotDisturb(bool on);
	// Zen mode and presentation hold notifications too (setting).
	void setQuietReason(const QString &reason, bool on);
	bool isHidden(const QString &message) const;
	void hide(const QString &message);
	void resetHidden();
	int heldCount() const { return m_held; }
	void add(const Toast::Entry &entry, bool held);

signals:
	void changed();
	// Do Not Disturb or a quiet reason ended with held notifications.
	void released(int count);

private:
	QList<Toast::Entry> m_history;
	QStringList m_quiet;
	int m_unread = 0;
	int m_held = 0;
};
