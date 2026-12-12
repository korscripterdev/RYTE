#pragma once

#include <QStringList>

namespace HackProject {
// The programs under `folder` worth taking apart, sorted: ELF, PE and Mach-O files (by their header) and
// Java / Android packages (.jar, .class, .apk, .dex). Hidden folders and node_modules are skipped.
QStringList scanBinaries(const QString &folder);
}
