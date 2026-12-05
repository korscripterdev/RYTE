#pragma once

#include <QStringList>

// Stack traces for log events and crash reports, with the system's own tools (DbgHelp on Windows,
// backtrace() on macOS and Linux). Function names need symbols; without them the module and the
// address are shown.
namespace Log::StackTrace {

// This thread's stack, `skip` frames above the caller left out.
QStringList capture(int skip = 0, int maxFrames = 48);

// Crash time: raw return addresses only (no allocation, safe in a signal handler).
int captureRaw(void **frames, int maxFrames);
// Names for raw addresses (after the crash report's raw part is safely written).
QStringList symbolize(void *const *frames, int count);

// Load the symbol handler ahead of time so a crash doesn't have to (Windows; no-op elsewhere).
void prepare();

} // namespace Log::StackTrace
