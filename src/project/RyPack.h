#pragma once

#include "project/Snapshots.h"

#include <QString>
#include <QStringList>

// .rypack: a whole project in one file, to move or share it.
//   "RYPACK" 0x00 0x01 | manifest length (uint32, big endian) | manifest JSON | file data
// The manifest lists every file's path, size and SHA-256; the data follows in the same order, each
// file as zlib chunks of at most 1 MB (uint32 length + qCompress block). Importing checks every
// path, size and hash in a staging folder before anything reaches the target.
namespace RyPack {

struct Plan {
	QStringList files;	   // relative paths that go into the pack
	QStringList excluded;  // left out because they look like secrets (.env, keys, certificates)
	qint64 totalBytes = 0;
};
// The project files (as for snapshots) minus secrets and other .rypack files.
Plan plan(const QString &root);
bool looksSecret(const QString &relativePath);

bool write(const QString &root, const QStringList &files, const QString &packPath, const QString &name, QString *error);

struct Manifest {
	QString name;
	QList<Snapshots::FileEntry> files; // hash = SHA-256
	qint64 totalBytes = 0;
	qint64 dataOffset = 0; // where the file data starts
};
// Reads and validates the manifest only (paths, duplicates, sizes against `limits`).
bool readManifest(const QString &packPath, const Snapshots::Limits &limits, Manifest *out, QString *error);
// Files of the pack that already exist in `target`: the caller asks before replacing them.
QStringList conflicts(const Manifest &manifest, const QString &target);

struct ImportResult {
	bool ok = false;
	QString error;
	QStringList written;
};
// Extracts into a staging folder inside `target`, verifies every hash, then moves the files in place.
// Nothing in `target` changes when any check fails.
ImportResult extract(const QString &packPath, const QString &target, const Snapshots::Limits &limits);

} // namespace RyPack
