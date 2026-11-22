#pragma once

// A layout that puts its widgets in a row and wraps to the next row when they don't fit, so a
// toolbar never cuts its buttons' labels short in a narrow window.
#include <QLayout>
#include <QList>

class FlowLayout : public QLayout
{
public:
	explicit FlowLayout(QWidget *parent = nullptr, int hSpacing = 4, int vSpacing = 4);
	~FlowLayout() override;

	void addItem(QLayoutItem *item) override;
	int count() const override;
	QLayoutItem *itemAt(int index) const override;
	QLayoutItem *takeAt(int index) override;
	Qt::Orientations expandingDirections() const override { return {}; }
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;
	QSize minimumSize() const override;
	QSize sizeHint() const override { return minimumSize(); }
	void setGeometry(const QRect &rect) override;

private:
	int doLayout(const QRect &rect, bool testOnly) const;
	QList<QLayoutItem *> m_items;
	int m_hSpacing;
	int m_vSpacing;
};
