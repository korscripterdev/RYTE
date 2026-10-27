#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QString>

// Color codes in source text (#rgb, #rgba, #rrggbb, #rrggbbaa, rgb(), rgba(), hsl(), hsla()):
// found, read and written back in the same notation, for the color swatches in the editor.
namespace CssColor {

const QRegularExpression &pattern();
// The color a code stands for (CSS order: #rrggbbaa has alpha last); invalid if it isn't one.
QColor parse(const QString &code);
// A new code for color, written the way original was written (hex stays hex, rgb() stays rgb() …).
QString format(const QColor &color, const QString &original);

} // namespace CssColor
