#pragma once

#include <QImage>
#include <QList>
#include <QPoint>
#include <QRegion>
#include <QRgb>
#include <QColor>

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

// Edits of a region of the image (a selection of any shape; clipped to the image). The pixels of
// the region move together: flips and rotations turn the selected part about its own centre.
void clear(QImage &image, const QRegion &area);
// The region's pixels in an image the size of its bounding box; pixels outside it are transparent.
QImage extract(const QImage &image, const QRegion &area);
void flip(QImage &image, const QRegion &area, bool horizontal);
void rotate90(QImage &image, const QRegion &area); // clockwise
// Scale (1.0 = as is) and rotate (degrees, clockwise) about the region's centre. Without `smooth`
// pixels stay sharp (nearest neighbour), as pixel art needs. Returns where the result landed.
QRect transform(QImage &image, const QRegion &area, double scale, double angle, bool smooth);
// Draws `source` over the image at `at`, keeping what shows through its transparent pixels.
void stamp(QImage &image, const QImage &source, QPoint at);

// The pixels like the one at `start` (each channel within `tolerance`, 0–255): touching it, or
// anywhere in the image when not `contiguous`. The magic wand.
QRegion colorRegion(const QImage &image, QPoint start, int tolerance, bool contiguous);

// A soft round brush stroke from a to b (centres of pixels): anti-aliased, fading at the edge.
void softLine(QImage &image, QPointF a, QPointF b, double diameter, const QColor &color, double hardness);

// Photo adjustments inside the region. Brightness, contrast and saturation run from -100 to 100.
void adjust(QImage &image, const QRegion &area, int brightness, int contrast, int saturation);
void invert(QImage &image, const QRegion &area);
void grayscale(QImage &image, const QRegion &area);
void blur(QImage &image, const QRegion &area, int radius); // box blur, `radius` pixels each way

} // namespace PixelOps
