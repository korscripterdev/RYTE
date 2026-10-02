#pragma once

#include <QTabBar>
#include <QTabWidget>

// Tab bar of an editor group: tab titles take the file's decoration color
// (errors red, warnings yellow, git status) and can show the "2, M" badge.
class DecoratedTabBar : public QTabBar
{
	Q_OBJECT

public:
	explicit DecoratedTabBar(QWidget *parent = nullptr);

protected:
	void initStyleOption(QStyleOptionTab *option, int tabIndex) const override;
	QSize tabSizeHint(int index) const override;
	void paintEvent(QPaintEvent *event) override;

private:
	QString pathAt(int index) const;
};

class EditorGroup : public QTabWidget
{
	Q_OBJECT

public:
	explicit EditorGroup(QWidget *parent = nullptr);
};
