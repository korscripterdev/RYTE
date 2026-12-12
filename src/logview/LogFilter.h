#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Which lines of a log stay visible: every word of `show` (any of them, comma-separated) and none of
// `hide`; `problems` keeps only errors and warnings. Case is ignored.
namespace LogFilter {

enum class Level { None, Warning, Error };
Level level(const QString &line);
QStringList terms(const QString &text); // "a, b ,c" -> a b c
QList<int> filter(const QStringList &lines, const QString &show, const QString &hide, bool problems);

} // namespace LogFilter
