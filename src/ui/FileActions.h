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

// Programs and installers: .app .pkg .dmg (macOS), .exe .msi .bat .cmd (Windows), .AppImage .deb .run and
// executables (Linux), scripts; a Windows program through Wine elsewhere when Wine is installed.
bool isRunnable(const QString &path);
// Asks first (a program can change the computer), then starts it the way the system does.
void run(QWidget *parent, const QString &path);
// The system's "Open With" chooser where there is one (Windows), otherwise a program to pick.
void openWith(QWidget *parent, const QString &path);

}
