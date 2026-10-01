#pragma once

#include <QStringList>

// "Open with RYTE" for file types, like VS Code's installer options.
// Windows: per-user registry entries (HKCU\Software\Classes) so RYTE appears in
// "Open with" and can be chosen as the default app; no administrator rights.
// macOS: the app bundle declares its document types (Info.plist); nothing to register.
namespace FileAssociations {

bool supported();                   // true on Windows
QStringList knownExtensions();      // every extension RYTE can open (without the dot)
QStringList commonExtensions();     // a sensible default selection
QStringList registeredExtensions(); // what RYTE registered last time
bool contextMenuRegistered();

// Registers the extensions (replacing the previous set) and optionally the
// "Open with RYTE" entries in the File Explorer context menu.
bool apply(const QStringList &extensions, bool contextMenu, QString *error = nullptr);
void unregisterAll();

}
