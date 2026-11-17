#pragma once

#include <QString>

// Passwords and API keys in the operating system's own store, never in settings.json:
// the macOS Keychain, the Windows Credential Manager, or the Secret Service on Linux
// (through secret-tool). Linux without secret-tool falls back to a file only this user
// can read (secrets.json, mode 600) in RYTE's data folder.
namespace Secrets {

bool set(const QString &name, const QString &secret);
QString get(const QString &name); // empty when there is none
bool remove(const QString &name);
// Where secrets go on this system, for the settings page ("macOS Keychain", …).
QString storeName();

} // namespace Secrets
