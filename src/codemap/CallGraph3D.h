#pragma once

#include "codemap/CodeMap.h"

#include <QVector3D>
#include <QWidget>

#include <functional>

// The call graph as a cloud of points in 3D: functions that call each other are pulled
// together, the rest pushed apart. Drag to turn it, wheel to zoom, click a function to light up
// what it calls (orange) and what calls it (blue), double-click to open it.
// shortcut: QPainter projection with a force layout of at most kMaxNodes functions (the most
// connected); a GPU view would be needed for whole large projects.
class CallGraph3D : public QWidget
{
public:
	static constexpr int kMaxNodes = 10000;
	explicit CallGraph3D(QWidget *parent = nullptr);
	void setMap(const CodeMap::Map &map);
	std::function<void(const QString &file, int line)> activated;

	struct Node
	{
		int function; // index into the map's functions
		QVector3D pos;
		QList<int> calls; // node indices
		QList<int> data;
	};
	const QList<Node> &nodes() const { return m_nodes; }

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

private:
	QPointF project(const QVector3D &p, double *depth) const;
	int nodeAt(const QPointF &pos) const;

	CodeMap::Map m_map;
	QList<Node> m_nodes;
	double m_yaw = 0.6, m_pitch = 0.35, m_zoom = 1.0;
	QPointF m_last;
	bool m_moved = false;
	int m_selected = -1;
	int m_labelMin = 0; // connections a function needs to show its name
};
