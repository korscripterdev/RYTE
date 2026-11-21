#pragma once

#include "core/ProblemMatchers.h"

#include <QString>

// Makes build and run errors say what they are about, not just where the tool stopped:
//  - Package: which package the file belongs to (the project's own: its CMake target, Cargo /
//    npm / Python / Go package; or a library: site-packages, node_modules, Qt, Homebrew, Cargo
//    registry, Go modules, the SDK).
//  - Where: the place the error was raised.
//  - Fix: the project line to change. An error raised inside a library is moved to the last
//    project line that led there (traceback frame, #include, template use), so the underline
//    lands in code you can change; a missing module, package or library gets the step to add it.
// Errors without any file (undefined symbols at link time) are underlined at the target's
// add_executable / add_library line in CMakeLists.txt when the output names the target.
namespace ProblemExplain {

void enrich(QList<ProblemMatchers::Problem> &problems, const QString &output, const QString &root);

// The Package / Build target / Where / Fix lines that enrich() added to a message.
QStringList detailLines(const QString &message);

// "requests (Python package)", "Qt (QtCore)", "ryte (CMake target)"…; empty when unknown.
QString packageOf(const QString &path, const QString &root);

} // namespace ProblemExplain
