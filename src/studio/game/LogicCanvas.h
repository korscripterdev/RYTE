#pragma once
#include <QGraphicsView>
#include <QJsonObject>
#include <functional>
class LogicCanvas : public QGraphicsView
{
public:
	explicit LogicCanvas(QWidget *parent=nullptr);
	void setGraph(const QJsonObject &graph);
	QString selectedId() const;
	std::function<void(const QJsonObject &)> changed;
	std::function<void(const QString &)> editNode;
protected:
	void mousePressEvent(QMouseEvent *) override;
	void mouseReleaseEvent(QMouseEvent *) override;
	void mouseDoubleClickEvent(QMouseEvent *) override;
private:
	QJsonObject m_graph;
	QString m_source, m_port;
};
