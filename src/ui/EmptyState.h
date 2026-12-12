#pragma once

#include <QObject>
#include <QPointer>

class QAbstractItemView;
class QBoxLayout;
class QLabel;
class QWidget;

// While an item view has no rows, its page's status line (a hint or an error) moves to the
// middle of the view under an icon, instead of sitting alone at the bottom of an empty page;
// with rows it goes back to its place.
class EmptyState : public QObject
{
public:
	EmptyState(QAbstractItemView *view, QLabel *status, const QString &icon);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void update();

	QAbstractItemView *m_view;
	QPointer<QLabel> m_status;
	QWidget *m_overlay;
	QLabel *m_icon;
	QBoxLayout *m_home = nullptr;
	int m_homeIndex = -1;
	bool m_inside = false;
};
