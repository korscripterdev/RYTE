#pragma once

#include "lsp/LspClient.h"

#include <QString>
#include <QStringList>

// Image and sound files that are too big for mobile and the web, or textures whose sides are not a
// power of two, reported as problems; and one-click compression with a backup of the original.
namespace AssetCheck {

inline const QString kSource = QStringLiteral("RYTE Assets");

struct Limits {
	qint64 imageBytes = 1024 * 1024;
	qint64 audioBytes = 5 * 1024 * 1024;
	int maxSide = 2048;
	bool powerOfTwo = true; // check texture sides (the caller decides per project and folder)
};

bool isImage(const QString &path);
bool isAudio(const QString &path);
bool isPowerOfTwo(int n);
int nearestPowerOfTwo(int n); // the closer of the two neighbours, ties going down
// Unity, Godot or Unreal projects, or a textures / sprites folder somewhere in the path.
bool looksLikeGameAsset(const QString &root, const QString &path);

QList<LspDiagnostic> check(const QString &path, const Limits &limits);
// Image and sound files under the folders (skips .git, node_modules, build output and the like).
QStringList findAssets(const QStringList &roots, int limit = 20000);

// Shrinks an image in place: down to maxSide, to power-of-two sides when that was reported, and
// re-encoded (JPEG / WebP quality 82, PNG at full compression). The original goes to backupDir.
// Returns false and leaves the file alone when nothing could be saved.
bool compressImage(const QString &path, const Limits &limits, const QString &backupDir, QString *report, QString *error);
// ffmpeg arguments that re-encode a sound at a lower bit rate into `output` (same format).
QStringList audioArguments(const QString &input, const QString &output);

} // namespace AssetCheck
