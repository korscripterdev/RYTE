#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>

class QPainter;

// 2D CAD drawings in DXF (text form, as AutoCAD, LibreCAD, FreeCAD and Inkscape write them): lines,
// circles, arcs, polylines, ellipses, points and text, with layer names and colours. 3D solids,
// hatches, dimensions and blocks are counted as skipped.
namespace Dxf {

struct Entity {
	enum Kind { Line, Circle, Arc, Polyline, Ellipse, Text, Point } kind = Line;
	QList<QPointF> points; // Line: 2; Polyline: all; Point: 1; Text: the anchor
	bool closed = false;
	QPointF center;
	double radius = 0;
	double startAngle = 0; // degrees, counter-clockwise
	double endAngle = 360;
	QPointF majorAxis; // Ellipse: end of the major axis, relative to the centre
	double ratio = 1;  // Ellipse: minor / major
	QString text;
	double height = 1;
	QString layer;
	int color = 256; // AutoCAD colour index; 256 = the layer's
};

struct Drawing {
	QList<Entity> entities;
	QHash<QString, int> layerColors;
	QStringList layers;
	QHash<QString, int> skipped; // entity type → how many
	QRectF bounds;
};

bool load(const QString &path, Drawing *drawing, QString *error);
bool parse(const QByteArray &data, Drawing *drawing, QString *error);
QColor aciColor(int index, const QColor &foreground);
// Draws in drawing units with y up: the caller's transform maps the bounds onto the device.
void paint(QPainter &p, const Drawing &d, const QSet<QString> &hiddenLayers, const QColor &foreground, double pixelSize);

} // namespace Dxf
