#pragma once

#include <QString>
#include <QStringList>

// Leftovers in the lines a commit adds: TODO / FIXME notes and debug output such as console.log,
// debugger, print(, dbg!, var_dump, breakpoint(). One "file:line  what" per finding.
namespace CommitChecks {

QStringList leftovers(const QString &stagedDiff); // `git diff --cached -U0`

} // namespace CommitChecks
