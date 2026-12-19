#pragma once

#include <QCryptographicHash>
#include <QString>
#include <QStringList>

// Identify a hash by its shape and, given a wordlist, recover the input that produced it (a
// dictionary attack on your own hashes / CTF). Pure logic.
namespace HashId {

// Likely algorithms for a hash string, best guess first (by prefix, length and charset).
QStringList identify(const QString &hash);

// Map an identify() name to a Qt algorithm. ok=false for names Qt can't compute (bcrypt, NTLM…).
QCryptographicHash::Algorithm algorithmFor(const QString &name, bool *ok);

// First word in `words` whose hash (hex) equals `hashHex`, or empty if none. Case-insensitive hex.
QString crack(const QString &hashHex, QCryptographicHash::Algorithm algo, const QStringList &words);

} // namespace HashId
