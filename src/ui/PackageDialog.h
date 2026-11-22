#pragma once

// "Package Program…": pick a built program (a file or its folder) and make .app, .dmg, .deb,
// .pkg.tar.zst or a Windows installer from it.
#include <QString>

class QWidget;

namespace PackageDialog {

void open(QWidget *parent, const QString &input = QString());

} // namespace PackageDialog
