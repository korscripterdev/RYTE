#pragma once

// Routes Qt's own messages (qDebug, qWarning, qCritical, qFatal and categorized logging) into the
// Log Center, keeping whatever handler was there before (the console, the debugger output).
namespace Log::QtBridge {

void install();
void uninstall();

} // namespace Log::QtBridge
