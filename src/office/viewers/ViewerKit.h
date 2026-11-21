#pragma once

#include <QString>

class QHBoxLayout;
class QToolButton;
class QWidget;

// Small helpers the read-only viewers share.
namespace ViewerKit {

QToolButton *toolButton(QWidget *parent, QHBoxLayout *bar, const QString &text, const QString &tip = QString());
// Writes `data` to `path`; shows what went wrong and returns false when it cannot.
bool saveText(QWidget *parent, const QString &path, const QByteArray &data);
QString suffixOf(const QString &path); // lower case

} // namespace ViewerKit
