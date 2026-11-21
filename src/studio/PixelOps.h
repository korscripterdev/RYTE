#pragma once

#include <QImage>
#include <QList>
#include <QPoint>
#include <QRgb>

// Pixel art operations on ARGB32 images, kept apart from the widget so they can be tested.
namespace PixelOps {

// Replaces the 4-connected region of the colour at `start` with `color`. Returns how many pixels changed.
int floodFill(QImage &image, QPoint start, QRgb color);
// The pixels of a 1-pixel line from a to b (Bresenham), both ends included.
QList<QPoint> line(QPoint a, QPoint b);
// Sets the pixels, mirrored across the vertical centre line too when `mirror` is on.
void plot(QImage &image, const QList<QPoint> &points, QRgb color, bool mirror);
// A fresh transparent canvas.
QImage blank(int width, int height);
// The points widened to a square brush of `size` pixels (1 leaves them as they are).
QList<QPoint> brush(const QList<QPoint> &points, int size);

// Edits of a rectangle of the image (clipped to it).
void clear(QImage &image, QRect area);
void flip(QImage &image, QRect area, bool horizontal);
bool rotate90(QImage &image, QRect area); // clockwise; the area must be square
// Draws `source` over the image at `at`, keeping what shows through its transparent pixels.
void stamp(QImage &image, const QImage &source, QPoint at);

} // namespace PixelOps
