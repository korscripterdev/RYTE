#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRegion>

// Photo editing for Pixel Studio's Photo menu: filters, tone and colour adjustments, resizing,
// gradients, healing and text. Every operation works inside a region (a selection of any shape)
// of an ARGB32 image and leaves the rest untouched; nothing here needs a widget.
namespace PhotoOps {

// Filters.
void gaussianBlur(QImage &image, const QRegion &area, double sigma);
void unsharpMask(QImage &image, const QRegion &area, double amount, double radius, int threshold);
void addNoise(QImage &image, const QRegion &area, int amount, bool monochrome, quint32 seed = 1);
void median(QImage &image, const QRegion &area, int radius); // removes speckles, keeps edges
void emboss(QImage &image, const QRegion &area);
void edges(QImage &image, const QRegion &area);			   // Sobel, white edges on black
void pixelate(QImage &image, const QRegion &area, int cell);
void vignette(QImage &image, const QRegion &area, double amount, double size); // amount -1…1, size 0…1
void motionBlur(QImage &image, const QRegion &area, double angle, int distance);
void oilPaint(QImage &image, const QRegion &area, int radius, int levels);

// Tone and colour.
// Levels: input black / white points (0–255), gamma (0.1–9.99), output black / white.
void levels(QImage &image, const QRegion &area, int inBlack, int inWhite, double gamma, int outBlack, int outWhite);
// Curves: control points (input, output) 0–255, a smooth monotone curve through them, on all of R, G, B.
void curves(QImage &image, const QRegion &area, const QList<QPointF> &points);
QList<int> curveTable(const QList<QPointF> &points); // 256 entries
void hueSaturation(QImage &image, const QRegion &area, int hue, int saturation, int lightness); // hue -180…180, others -100…100
void colorBalance(QImage &image, const QRegion &area, int cyanRed, int magentaGreen, int yellowBlue); // -100…100
void exposure(QImage &image, const QRegion &area, double stops);
void vibrance(QImage &image, const QRegion &area, int amount); // -100…100, gentle on saturated colours
void temperature(QImage &image, const QRegion &area, int warmth, int tint); // -100…100
void threshold(QImage &image, const QRegion &area, int level);
void posterize(QImage &image, const QRegion &area, int levels);
void sepia(QImage &image, const QRegion &area);
void autoLevels(QImage &image, const QRegion &area); // stretches each channel to 0–255 (0.5 % clipped)
// The red, green and blue histograms (256 each) of the region.
QList<QList<int>> histogram(const QImage &image, const QRegion &area);

// Painting.
void gradient(QImage &image, const QRegion &area, const QColor &from, const QColor &to, double angle, bool radial);
// Fills the region from its surroundings (repeated averaging): removes small blemishes and objects.
void heal(QImage &image, const QRegion &area);
// Text as an image just big enough for it.
QImage renderText(const QString &text, const QFont &font, const QColor &color, bool shadow);

// A smooth resize (area averaging when shrinking, bicubic-quality when growing).
QImage resized(const QImage &image, int width, int height, bool smooth);

} // namespace PhotoOps
