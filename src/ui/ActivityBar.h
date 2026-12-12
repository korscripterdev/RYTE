#pragma once

#include <QFrame>
#include <QList>

#include <functional>

class QToolButton;
class QVariantAnimation;
class QVBoxLayout;

// Vertical icon bar with an animated "active" pill that glides between items.
class ActivityBar : public QFrame
{
	Q_OBJECT

public:
	explicit ActivityBar(QWidget *parent = nullptr);

	int addItem(const QString &icon, const QString &tooltip);
	class QToolButton *addBottomItem(const QString &icon, const QString &tooltip, std::function<void()> action = {});
	void setCurrent(int index, bool animate = true);
	// Items contributed by extensions come and go.
	void setItemVisible(int index, bool visible);
	void setItem(int index, const QString &icon, const QString &tooltip);
	int current() const { return m_current; }
	void setExpanded(bool expanded);

signals:
	void currentChanged(int index);
	void toggleRequested();

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void refreshIcons();
	QRectF targetRect() const;

	QVBoxLayout *m_layout;
	QList<QToolButton *> m_items;
	QList<QPair<QToolButton *, QString>> m_icons;
	int m_current = -1;
	bool m_expanded = true;
	QRectF m_indicator;
	QVariantAnimation *m_animation;
	int m_insertAt = 0;
};
