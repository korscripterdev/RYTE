#pragma once

#include <QStringList>

namespace DevProject {
// A Dev project's files under `folder`, sorted, in four groups: screens (.ryui), flows (.ryflow),
// scenes (.ryscene) and assets (pictures, sounds, plugins/*.js). Hidden, build and export folders are skipped.
QList<QStringList> scan(const QString &folder);
}
