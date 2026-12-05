#pragma once

#include "log/LogTypes.h"

#include <QColor>
#include <QIcon>

// The Log Center's colors and icons, from the current RYTE theme.
namespace LogStyle {

QColor levelColor(Log::Level level);
QIcon levelIcon(Log::Level level);
QIcon bookmarkIcon();

} // namespace LogStyle
