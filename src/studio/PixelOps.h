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

} // namespace PixelOps
