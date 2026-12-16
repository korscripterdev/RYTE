#include "collab/UnityProject.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cstring>

namespace UnityProject
{
QString engineName(Kind kind)
{
	return kind == Kind::Unity ? QStringLiteral("unity")
		 : kind == Kind::Unreal ? QStringLiteral("unreal")
							   : QStringLiteral("godot");
}
bool portablePath(const QString &path, Kind kind)
{
	if (path.size() > 220 || path != path.normalized(QString::NormalizationForm_C))
		return false;
	const auto parts = path.split('/');
	if (kind == Kind::Godot) {
		// Godot has no fixed layout; any non-empty relative path is fine, the generic checks below reject the rest.
		if (parts.isEmpty())
			return false;
	} else if (kind == Kind::Unity) {
		if (parts.size() < 2 ||
			(parts.first() != "Assets" && parts.first() != "Packages" && parts.first() != "ProjectSettings"))
			return false;
	} else {
		if (parts.size() == 1) {
			if (!path.endsWith(".uproject", Qt::CaseInsensitive))
				return false;
		} else if (!QStringList{"Config", "Content", "Source", "Plugins", "Build", "Shaders"}.contains(
					   parts.first()))
			return false;
		for (const auto &part : parts)
			if (QStringList{"Binaries", "Intermediate", "Saved", "DerivedDataCache"}.contains(
					part, Qt::CaseInsensitive))
				return false;
	}
	static const QRegularExpression invalid(QStringLiteral("[<>:\"\\\\|?*\\x00-\\x1f]"));
	static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)"),
											 QRegularExpression::CaseInsensitiveOption);
	for (const auto &part : parts) {
		if (part.isEmpty() || part == "." || part == ".." || part.endsWith('.') || part.endsWith(' ') ||
			part.startsWith('.') || invalid.match(part).hasMatch() || reserved.match(part).hasMatch())
			return false;
	}
	return true;
}
QString recovery(Kind kind)
{
	return QStringLiteral(".ryte-") + engineName(kind);
}
bool liveText(const QString &path, Kind kind)
{
	if (kind == Kind::Godot) {
		const auto suffix = QFileInfo(path).suffix().toLower();
		return QStringList{"gd", "cs", "gdshader", "shader", "tres", "tscn", "cfg"}.contains(suffix);
	}
	if (kind == Kind::Unity)
		return path.endsWith(".cs", Qt::CaseInsensitive);
	if (!path.startsWith("Source/") && !path.startsWith("Shaders/") && !path.startsWith("Plugins/"))
		return false;
	const auto suffix = QFileInfo(path).suffix().toLower();
	return QStringList{"cpp", "h", "hpp", "c", "cc", "cxx", "cs", "usf", "ush"}.contains(suffix);
}
QStringList candidates(const QString &asset, Kind kind)
{
	if (kind == Kind::Godot)
		return QStringList{asset, asset + ".import"};
	return kind == Kind::Unity ? QStringList{asset + ".meta", asset}
							   : QStringList{asset,			  asset + ".uasset", asset + ".umap",
											 asset + ".uexp", asset + ".ubulk",	 asset + ".uptnl"};
}
QString group(const QString &path, Kind kind)
{
	if (kind == Kind::Godot)
		return path.endsWith(".import") ? path.chopped(7) : path;
	if (kind == Kind::Unity)
		return path.endsWith(".meta") ? path.chopped(5) : path;
	for (const auto &ext : {".uasset", ".umap", ".uexp", ".ubulk", ".uptnl"})
		if (path.endsWith(QLatin1String(ext), Qt::CaseInsensitive))
			return path.chopped(int(strlen(ext)));
	return path;
}
QString descriptor(const QString &root, Kind kind)
{
	if (kind == Kind::Unity)
		return "ProjectSettings/ProjectVersion.txt";
	if (kind == Kind::Godot)
		return QFileInfo(QDir(root).filePath("project.godot")).isFile() ? QStringLiteral("project.godot") : QString();
	const auto files = QDir(root).entryList({"*.uproject"}, QDir::Files | QDir::Hidden);
	return files.size() == 1 ? files.first() : QString();
}
QString safePath(const QString &root, const QString &path, Kind kind)
{
	if (!portablePath(path, kind))
		return {};
	const auto canonical = QFileInfo(root).canonicalFilePath();
	if (canonical.isEmpty() || !QFileInfo(canonical).isDir())
		return {};
	QString target = canonical;
	for (const auto &part : path.split('/')) {
		target += '/' + part;
		const QFileInfo entry(target);
		if (entry.isSymLink() || (entry.exists() && entry.canonicalFilePath() != target))
			return {};
	}
	return target;
}
QString version(const QString &root, Kind kind)
{
	const auto path = safePath(root, descriptor(root, kind), kind);
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() > (kind == Kind::Unity ? 8192 : 1024 * 1024))
		return {};
	if (kind == Kind::Unreal) {
		QJsonParseError error;
		const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
		const auto value = doc.object().value("EngineAssociation").toString();
		return error.error == QJsonParseError::NoError && !value.trimmed().isEmpty() && value.size() <= 80
				   ? value
				   : QString();
	}
	if (kind == Kind::Godot) {
		static const QRegularExpression cfg(QStringLiteral("(?:^|\\n)config_version=(\\d+)"));
		return cfg.match(QString::fromUtf8(file.readAll())).captured(1);
	}
	static const QRegularExpression pattern(
		QStringLiteral("(?:^|\\n)m_EditorVersion: ([A-Za-z0-9.]+)\\r?(?:\\n|$)"));
	return pattern.match(QString::fromUtf8(file.readAll())).captured(1);
}
QString hash(const QString &root, const QString &path, QString *error, Kind kind)
{
	const auto full = safePath(root, path, kind);
	if (full.isEmpty()) {
		if (error)
			*error = "unsafe-path";
		return {};
	}
	const QFileInfo info(full);
	if (!info.exists() || info.isDir())
		return {};
	QFile file(full);
	if (info.size() > MaxFile || !file.open(QIODevice::ReadOnly)) {
		if (error)
			*error = "unreadable-or-large";
		return {};
	}
	QCryptographicHash digest(QCryptographicHash::Sha256);
	if (!digest.addData(&file)) {
		if (error)
			*error = "read-failed";
		return {};
	}
	return QString::fromLatin1(digest.result().toHex());
}
Snapshot scan(const QString &root, const QMap<QString, File> &previous, Kind kind)
{
	Snapshot result;
	result.version = version(root, kind);
	if (result.version.isEmpty()) {
		result.error = QStringLiteral("not-") + engineName(kind) + QStringLiteral("-project");
		return result;
	}
	QMap<QString, QString> names;
	qint64 total = 0;
	QStringList pending;
	if (kind == Kind::Unity)
		pending = QStringList{"Assets", "Packages", "ProjectSettings"};
	else if (kind == Kind::Unreal)
		pending = QStringList{"Config", "Content", "Source", "Plugins", "Build", "Shaders", descriptor(root, kind)};
	else // Godot is flat: seed with the project's portable top-level entries.
		for (const auto &entry : QDir(root).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot))
			if (portablePath(entry, kind))
				pending << entry;
	while (!pending.isEmpty()) {
		const auto rel = pending.takeLast();
		const auto full = QDir(root).filePath(rel);
		const QFileInfo info(full);
		if (!info.exists())
			continue;
		if (kind == Kind::Unreal &&
			QStringList{"Binaries", "Intermediate", "Saved", "DerivedDataCache"}.contains(
				info.fileName(), Qt::CaseInsensitive))
			continue;
		if (info.fileName() == ".DS_Store" || info.fileName() == "Thumbs.db")
			continue;
		const bool top = rel.indexOf('/') < 0 && info.isDir();
		if (info.isSymLink() || (!top && (!portablePath(rel, kind) || safePath(root, rel, kind).isEmpty()))) {
			if (kind == Kind::Godot)
				continue; // no fixed layout: skip files that are not portable rather than failing the whole scan
			result.error = "nonportable-path: " + rel;
			return result;
		}
		const auto folded = rel.toCaseFolded();
		if (names.contains(folded) && names.value(folded) != rel) {
			result.error = "case-collision: " + rel;
			return result;
		}
		names[folded] = rel;
		if (names.size() > MaxFiles * 2) {
			result.error = "project-limit";
			return result;
		}
		if (info.isDir()) {
			const auto entries = QDir(full).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
			for (const auto &entry : entries)
				pending << rel + '/' + entry;
			continue;
		}
		total += info.size();
		if (info.size() > MaxFile || total > MaxProject || result.files.size() >= MaxFiles) {
			result.error = "project-limit";
			return result;
		}
		QString error;
		const auto stamp = info.lastModified().toMSecsSinceEpoch();
		const auto old = previous.value(rel);
		const auto digest = !old.hash.isEmpty() && old.size == info.size() && old.stamp == stamp
								? old.hash
								: hash(root, rel, &error, kind);
		if (!error.isEmpty()) {
			result.error = error + ": " + rel;
			return result;
		}
		result.files[rel] = {digest, info.size(), stamp};
	}
	if (kind == Kind::Unreal) {
		QMap<QString, int> groups;
		for (const auto &path : result.files.keys()) {
			const auto key = group(path, kind);
			if (key != path && !result.files.contains(key + ".uasset") &&
				!result.files.contains(key + ".umap")) {
				result.error = "orphan-sidecar: " + path;
				return result;
			}
			if (++groups[key] > 4) {
				result.error = "asset-group-limit: " + key;
				return result;
			}
			if (result.files.contains(key + ".uasset") && result.files.contains(key + ".umap")) {
				result.error = "asset-name-collision: " + key;
				return result;
			}
		}
		return result;
	}
	if (kind == Kind::Godot)
		return result; // Godot: no package manifest and no mandatory sidecars to enforce.
	QFile manifest(safePath(root, "Packages/manifest.json", kind));
	if (manifest.open(QIODevice::ReadOnly)) {
		const auto dependencies =
			QJsonDocument::fromJson(manifest.readAll()).object().value("dependencies").toObject();
		for (auto it = dependencies.begin(); it != dependencies.end(); ++it)
			if (it.value().toString().startsWith("file:")) {
				result.error = "local-package: " + it.key();
				return result;
			}
	}
	// Keep GUIDs stable: files and folders under Assets require their metadata.
	for (auto it = names.cbegin(); it != names.cend(); ++it) {
		const auto path = it.value();
		if (path.startsWith("Assets/") && !path.endsWith(".meta") && !result.files.contains(path + ".meta")) {
			result.error = "missing-meta: " + path;
			return result;
		}
	}
	return result;
}
static bool copyAtomic(const QString &source, const QString &target)
{
	QFile input(source);
	if (!input.open(QIODevice::ReadOnly))
		return false;
	QSaveFile output(target);
	if (!output.open(QIODevice::WriteOnly))
		return false;
	while (!input.atEnd()) {
		const auto bytes = input.read(65536);
		if (bytes.isEmpty() && input.error() != QFile::NoError)
			return false;
		if (output.write(bytes) != bytes.size())
			return false;
	}
	return output.commit();
}
bool apply(const QString &root, const QList<Staged> &files, QString *error, Kind kind)
{
	const auto fail = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	if (files.isEmpty() || files.size() > (kind == Kind::Unreal ? 4 : 2))
		return fail("invalid-group");
	QSet<QString> seen;
	for (const auto &file : files) {
		if (seen.contains(file.path) || group(file.path, kind) != group(files.first().path, kind) ||
			safePath(root, file.path, kind).isEmpty())
			return fail("unsafe-path");
		seen.insert(file.path);
		QString issue;
		const auto current = hash(root, file.path, &issue, kind);
		if (!issue.isEmpty() || current != file.base)
			return fail("conflict");
		if (!file.removed) {
			QFile source(file.source);
			if (!source.open(QIODevice::ReadOnly) || source.size() != file.size)
				return fail("bad-staging");
			QCryptographicHash digest(QCryptographicHash::Sha256);
			if (!digest.addData(&source) || QString::fromLatin1(digest.result().toHex()) != file.hash)
				return fail("hash-mismatch");
		}
		if (kind == Kind::Unity && file.removed && file.path.endsWith(".meta")) {
			const auto folder = safePath(root, group(file.path, kind), kind);
			if (QFileInfo(folder).isDir() &&
				!QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty())
				return fail("directory-not-empty");
		}
	}
	const auto recoveryRoot = QDir(root).filePath(recovery(kind) + "/recovery");
	// Do not follow a local recovery-directory link either.
	if (QFileInfo(QDir(root).filePath(recovery(kind))).isSymLink() || QFileInfo(recoveryRoot).isSymLink())
		return fail("unsafe-recovery");
	const auto recovery = QDir(recoveryRoot).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
	QMap<QString, QString> backups;
	QSet<QString> missing;
	QDir().mkpath(QFileInfo(recoveryRoot).absolutePath());
	const auto ignore = QDir(QFileInfo(recoveryRoot).absolutePath()).filePath(".gitignore");
	if (!QFileInfo::exists(ignore)) {
		QSaveFile file(ignore);
		if (file.open(QIODevice::WriteOnly)) {
			file.write("*\n");
			file.commit();
		}
	}
	for (const auto &file : files) {
		const auto full = safePath(root, file.path, kind);
		if (QFileInfo(full).isDir())
			return fail("directory-target");
		if (QFileInfo::exists(full)) {
			const auto backup = QDir(recovery).filePath(file.path);
			QDir().mkpath(QFileInfo(backup).absolutePath());
			if (!QFile::copy(full, backup))
				return fail("backup-failed");
			backups[full] = backup;
		} else
			missing.insert(full);
	}
	auto ordered = files;
	// Metadata is present before a new asset becomes visible to Unity.
	std::stable_sort(ordered.begin(), ordered.end(), [kind](const Staged &a, const Staged &b) {
		const auto rank = [kind](const Staged &file) {
			if (kind == Kind::Unreal) {
				const bool main = file.path.endsWith(".uasset") || file.path.endsWith(".umap");
				return main ? (file.removed ? 0 : 2) : 1;
			}
			const bool sidecar = kind == Kind::Godot ? file.path.endsWith(".import") : file.path.endsWith(".meta");
			return sidecar ? (file.removed ? 2 : 0) : 1;
		};
		return rank(a) < rank(b);
	});
	for (const auto &file : ordered) {
		const auto full = safePath(root, file.path, kind);
		bool ok = !full.isEmpty();
		if (ok && file.removed)
			ok = !QFileInfo::exists(full) || QFile::remove(full);
		else if (ok) {
			ok = QDir().mkpath(QFileInfo(full).absolutePath()) &&
				 !safePath(root, file.path, kind).isEmpty() && copyAtomic(file.source, full);
		}
		if (!ok) {
			bool restored = true;
			for (auto it = backups.cbegin(); it != backups.cend(); ++it)
				restored = copyAtomic(it.value(), it.key()) && restored;
			for (const auto &path : missing)
				if (QFileInfo::exists(path))
					restored = QFile::remove(path) && restored;
			return fail(restored ? "write-failed" : "recovery-required: " + recovery);
		}
	}
	for (const auto &file : ordered)
		if (kind == Kind::Unity && file.path.endsWith(".meta")) {
			const auto folder = safePath(root, group(file.path, kind), kind);
			if (file.removed) {
				if (QFileInfo(folder).isDir())
					QDir().rmdir(folder);
			} else {
				QFile metadata(file.source);
				if (metadata.open(QIODevice::ReadOnly) && metadata.read(8192).contains("folderAsset: yes") &&
					!QFileInfo::exists(folder))
					QDir().mkpath(folder);
			}
		}
	return true;
}
} // namespace UnityProject
