#pragma once

// SVG path data for the vector editor: `d` read into absolute segments (H/V become L, S/T become
// C/Q, arcs become cubic curves), written back, and the shapes (rect, circle, ellipse, line,
// polyline, polygon) turned into the same segments so every shape edits as a path.
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QString>
#include <QTransform>

class QDomElement;

namespace VectorPath {

struct Seg
{
	char op = 'M'; // M L Q C Z
	QPointF c1;    // Q, C
	QPointF c2;    // C
	QPointF p;     // the node (M L Q C); for Z, the subpath's start
};
using Path = QList<Seg>;

Path parse(const QString &d, bool *ok = nullptr);
QString write(const Path &path);
QPainterPath painterPath(const Path &path);
// "translate(10 20) scale(2) rotate(30 5 5) matrix(…)" as one transform (Qt's row-vector order).
QTransform parseTransform(const QString &text);
// The shape's outline as a path; false for elements that are not shapes.
bool fromShape(const QDomElement &e, Path *out);
bool isShape(const QString &tag);
// The element's user space mapped to the root's: every ancestor's transform, and the viewport of a
// nested <svg> (x, y, width, height, viewBox, preserveAspectRatio).
QTransform elementTransform(const QDomElement &e);
// A Qt path as segments; a subpath that ends where it started is closed with Z.
Path fromPainterPath(const QPainterPath &pp);
// The words of a <text>, one line per line of the text: a <tspan> with y or dy starts a new line.
QString textLines(const QDomElement &text);
// Writes the lines back: unchanged lines keep their <tspan>s and styles, a changed line keeps the style
// of its first run, new lines copy the line above (dy="1.2em"), removed lines go.
void setTextLines(QDomElement &text, const QString &lines);
// The attributes a shape keeps its geometry in (dropped when it becomes a <path>).
QStringList geometryAttributes(const QString &tag);

// Nodes are the segments that end at a point (all but Z). Moving one carries its handles along.
void moveNode(Path &path, int seg, const QPointF &delta);
void deleteNode(Path &path, int seg);
void translate(Path &path, const QPointF &delta);

} // namespace VectorPath
