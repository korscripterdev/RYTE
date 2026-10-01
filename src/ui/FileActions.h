#pragma once

#include <QString>

class QMenu;
class QWidget;

// Context-menu actions shared by the image, font, audio and video viewers.
namespace FileActions {

// Adds "Copy Path", "Save a Copy As…" and "Reveal in File Explorer/Finder".
void addTo(QMenu *menu, QWidget *parent, const QString &path);

void copyPath(const QString &path);
bool saveCopyAs(QWidget *parent, const QString &path);
void reveal(const QString &path);
QString revealLabel();

}
