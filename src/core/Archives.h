#pragma once

// Archives: look inside, extract and create. ZIP (and passwords: AES-256 or ZipCrypto) is RYTE's own
// code; 7z, RAR, TAR (gz, bz2, xz, zst), ISO, CAB, XAR, CPIO, LZH, DEB and RPM go through bsdtar
// (libarchive), which macOS and Windows 10+ ship and Linux has as libarchive-tools.
// Extraction never writes outside the target folder: absolute paths, ".." and links that escape are refused.
#include "core/Zip.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace Archives {

enum class Format { Zip, SevenZip, TarGz, TarXz, TarBz2, Tar, Iso };

struct Entry
{
	QString path; // "folder/file.txt"; folders end in "/"
	qint64 size = -1;
	QDateTime modified;
	bool encrypted = false;
	bool isDir() const { return path.endsWith(QLatin1Char('/')); }
};

bool isArchive(const QString &path);
QString bsdtar(); // empty when there is none
// "Archive name.zip" → "Archive name"; "x.tar.gz" → "x".
QString baseName(const QString &path);
QString extensionOf(Format format);

bool list(const QString &archive, QList<Entry> *entries, QString *error);
struct ExtractResult
{
	bool ok = false;
	bool needsPassword = false; // missing or wrong: ask and try again
	QString error;
	QStringList written;
};
// Everything, or the given entries (folders include what is inside), into `folder`.
ExtractResult extract(const QString &archive, const QString &folder, const QStringList &only = {}, const QString &password = QString());
// `inputs` are files and folders; their names become the top level of the archive.
bool create(const QStringList &inputs, const QString &archive, Format format, const QString &password, Zip::Encryption encryption, QString *error);

// Passwords are UTF-8 in NFC, as 7-Zip and WinZip use them (macOS may hand over "ä" decomposed).
QByteArray passwordBytes(const QString &password);
// A relative path that stays inside the folder ("a/b.txt"), or empty for "../x", "/etc", "C:\x".
QString safeRelative(const QString &entry);

} // namespace Archives
