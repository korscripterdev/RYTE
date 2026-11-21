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

// ---- Editing (DrawingEditor) ----
// DXF R12 (AC1009, which every CAD program reads): layers with colours, LINE, CIRCLE, ARC,
// POLYLINE, POINT and TEXT; ellipses become polylines.
QByteArray write(const Drawing &d);
// .dwg goes through the converter (see below); `dwgConverter` is the configured path or empty.
bool save(const QString &path, const Drawing &d, QString *error, const QString &dwgConverter = QString());
void updateBounds(Drawing &d);
QRectF bounds(const Entity &e);
double distance(const Entity &e, QPointF point); // to the nearest part of the shape
void translate(Entity &e, QPointF delta);
void rotate(Entity &e, QPointF origin, double degrees);
void scale(Entity &e, QPointF origin, double factor);
void mirror(Entity &e, QPointF a, QPointF b); // across the line a–b
QList<QPointF> snapPoints(const Entity &e);  // ends, middles, centres, quadrants
QString describe(const Entity &e);			 // "Line 12.5 long", for the status line
// Polyline length and area (closed), circle circumference and area.
double length(const Entity &e);
double area(const Entity &e);

// DWG (AutoCAD's own format) through a converter installed on the computer: the ODA File
// Converter, or LibreDWG's dwg2dxf / dxf2dwg. `configured` is a path from the settings, tried first.
QString dwgVersion(const QByteArray &head); // "AutoCAD 2018–2025" from "AC1032", empty when unknown
QString findDwgConverter(const QString &configured, QString *kind); // empty when none; kind "oda" or "libredwg"
bool dwgToDxf(const QString &dwg, const QString &dxf, const QString &configured, QString *error);
bool dxfToDwg(const QString &dxf, const QString &dwg, const QString &configured, QString *error);

} // namespace Dxf
