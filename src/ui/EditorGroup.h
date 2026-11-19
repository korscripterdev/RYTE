#pragma once

#include <QPointer>
#include <QTabBar>
#include <QTabWidget>
#include <functional>

class TabStrip;

// Tab bar of an editor group: tab titles take the file's decoration color
// (errors red, warnings yellow, git status) and can show the "2, M" badge.
// Also: middle-click closes, Ctrl/Shift+click selects several tabs, preview tabs
// are drawn in italics, color marks, fixed-width tabs and hover previews.
class DecoratedTabBar : public QTabBar
{
	Q_OBJECT

public:
	explicit DecoratedTabBar(QWidget *parent = nullptr);

	// Tabs picked with Ctrl/Shift+click (always includes the current one when not empty).
	QList<QWidget *> selectedPages() const;
	void clearSelection();
	bool isSelected(QWidget *page) const;

	// Rich tooltip for a tab (hover preview); empty uses the plain tooltip.
	static std::function<QString(QWidget *)> &previewProvider();

signals:
	// A tab was pulled out of the bar: the main window drags it to another group or a split.
	void tabDragRequested(QWidget *page);
	void layoutChanged();
	void emptyAreaMiddleClicked();

protected:
	void initStyleOption(QStyleOptionTab *option, int tabIndex) const override;
	QSize tabSizeHint(int index) const override;
	QSize minimumTabSizeHint(int index) const override;
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	bool event(QEvent *event) override;
	void tabLayoutChange() override;

private:
	QString pathAt(int index) const;
	QWidget *pageAt(int index) const;

	QPoint m_pressPos;
	QWidget *m_pressedPage = nullptr;
	QList<QPointer<QWidget>> m_selected;
	int m_anchor = -1; // Shift+click range start
	int m_wheel = 0;   // wheel delta not yet turned into a scroll step
};

class EditorGroup : public QTabWidget
{
	Q_OBJECT

public:
	explicit EditorGroup(QWidget *parent = nullptr);

	DecoratedTabBar *decoratedTabBar() const { return m_bar; }
	// Tabs wrap onto several rows instead of scrolling (workbench.editor.wrapTabs).
	void setWrapTabs(bool wrap);
	bool wrapsTabs() const { return m_wrap; }
	void setTabsShown(bool shown);
	// A locked group gets no new editors (they open in another group).
	void setLocked(bool locked);
	bool isLocked() const { return m_locked; }
	void relayoutStrip();

signals:
	void tabDragRequested(QWidget *page);
	void newTabRequested();                                     // double / middle click on the empty tab row
	void tabContextMenuRequested(int index, const QPoint &global); // right click in the wrapped strip

protected:
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void tabInserted(int index) override;
	void tabRemoved(int index) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	void scheduleRelayout();
	bool inTabRow(const QPoint &pos) const;

	DecoratedTabBar *m_bar;
	TabStrip *m_strip = nullptr;
	bool m_wrap = false;
	bool m_tabsShown = true;
	bool m_locked = false;
	bool m_relayoutPending = false;
};
