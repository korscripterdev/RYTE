#include "log/center/LogStyle.h"

#include "theme/ThemeManager.h"

namespace LogStyle {

QColor levelColor(Log::Level level)
{
	const Theme &t = RYTE_THEME.theme();
	switch (level) {
	case Log::Level::Trace:
	case Log::Level::Debug:
	case Log::Level::Verbose: return t.color(QStringLiteral("textMuted"));
	case Log::Level::Info: return t.color(QStringLiteral("text"));
	case Log::Level::Notice: return t.color(QStringLiteral("accent"));
	case Log::Level::Warning: return t.color(QStringLiteral("warning"));
	case Log::Level::Error:
	case Log::Level::Critical:
	case Log::Level::Fatal: return t.color(QStringLiteral("error"));
	}
	return t.color(QStringLiteral("text"));
}

QIcon levelIcon(Log::Level level)
{
	switch (level) {
	case Log::Level::Warning: return RYTE_THEME.icon(QStringLiteral("warning"), levelColor(level));
	case Log::Level::Error:
	case Log::Level::Critical:
	case Log::Level::Fatal: return RYTE_THEME.icon(QStringLiteral("error"), levelColor(level));
	default: return RYTE_THEME.icon(QStringLiteral("info"), levelColor(level));
	}
}

QIcon bookmarkIcon()
{
	return RYTE_THEME.icon(QStringLiteral("bookmark"), RYTE_THEME.theme().color(QStringLiteral("accent")));
}

} // namespace LogStyle
