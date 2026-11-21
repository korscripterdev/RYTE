#include "project/Snapshots.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <algorithm>

namespace Snapshots {

namespace {

const QSet<QString> &skippedFolders()
{
	static const QSet<QString> s { QStringLiteral(".git"), QStringLiteral(".ryte"), QStringLiteral(".svn"), QStringLiteral(".hg"),
		QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("dist"), QStringLiteral("out"), QStringLiteral("target"),
		QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__"), QStringLiteral("Library"), QStringLiteral("Temp"),
		QStringLiteral("obj"), QStringLiteral(".gradle"), QStringLiteral(".idea"), QStringLiteral(".godot"), QStringLiteral("Intermediate"),
		QStringLiteral("DerivedData"), QStringLiteral("Pods") };
	return s;
}

QString hashFile(const QString &path, qint64 *size)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	QCryptographicHash h(QCryptographicHash::Sha256);
	if (!h.addData(&f)) {
		return QString();
	}
	*size = f.size();
	return QString::fromLatin1(h.result().toHex());
}

bool validHash(const QString &hash)
{
	static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
	return hex.match(hash).hasMatch();
}

bool writeAtomic(const QString &path, const QByteArray &data, QString *error)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		if (error) {
			*error = f.errorString();
		}
		return false;
	}
	return true;
}

// Copies a file into the object store unless it is there already.
bool storeObject(const QString &root, const QString &source, const QString &hash, QString *error)
{
	const QString target = storeDir(root) + QStringLiteral("/objects/") + hash;
	if (QFileInfo::exists(target)) {
		return true;
	}
	QDir().mkpath(QFileInfo(target).absolutePath());
	QFile in(source);
	QSaveFile out(target);
	if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) {
		*error = in.isOpen() ? out.errorString() : in.errorString();
		return false;
	}
	QCryptographicHash check(QCryptographicHash::Sha256);
	while (!in.atEnd()) {
		const QByteArray chunk = in.read(1 << 20);
		check.addData(chunk);
		if (out.write(chunk) != chunk.size()) {
			*error = out.errorString();
			return false;
		}
	}
	// The file changed while it was copied: keep nothing rather than a wrong object.
	if (QString::fromLatin1(check.result().toHex()) != hash) {
		out.cancelWriting();
		*error = QStringLiteral("%1 changed while the snapshot was taken").arg(source);
		return false;
	}
	return out.commit() || (*error = out.errorString(), false);
}

QJsonObject toJson(const Snapshot &s)
{
	QJsonArray files;
	for (const FileEntry &f : s.files) {
		files.append(QJsonObject { { QStringLiteral("path"), f.path }, { QStringLiteral("hash"), f.hash }, { QStringLiteral("size"), double(f.size) } });
	}
	return QJsonObject { { QStringLiteral("formatVersion"), 1 }, { QStringLiteral("id"), s.id }, { QStringLiteral("name"), s.name },
		{ QStringLiteral("time"), s.time.toString(Qt::ISODateWithMs) }, { QStringLiteral("automatic"), s.automatic }, { QStringLiteral("files"), files } };
}

bool fromJson(const QByteArray &data, Snapshot *out)
{
	const QJsonObject o = QJsonDocument::fromJson(data).object();
	if (o.isEmpty()) {
		return false;
	}
	Snapshot s;
	s.id = o.value(QStringLiteral("id")).toString();
	s.name = o.value(QStringLiteral("name")).toString().left(200);
	s.time = QDateTime::fromString(o.value(QStringLiteral("time")).toString(), Qt::ISODateWithMs);
	s.automatic = o.value(QStringLiteral("automatic")).toBool();
	for (const QJsonValue &v : o.value(QStringLiteral("files")).toArray()) {
		const QJsonObject f = v.toObject();
		FileEntry e { f.value(QStringLiteral("path")).toString(), f.value(QStringLiteral("hash")).toString(), qint64(f.value(QStringLiteral("size")).toDouble()) };
		if (safeRelative(e.path) && validHash(e.hash)) {
			s.files << e;
		}
	}
	if (s.id.isEmpty()) {
		return false;
	}
	*out = s;
	return true;
}

} // namespace

bool safeRelative(const QString &path)
{
	return !path.isEmpty() && !QDir::isAbsolutePath(path) && !path.contains(QLatin1Char('\\')) && !path.startsWith(QLatin1Char('/'))
		&& !path.split(QLatin1Char('/')).contains(QStringLiteral("..")) && !path.contains(QChar(0)) && !(path.size() > 1 && path.at(1) == QLatin1Char(':'));
}

qint64 Snapshot::totalSize() const
{
	qint64 total = 0;
	for (const FileEntry &f : files) {
		total += f.size;
	}
	return total;
}

QString storeDir(const QString &root)
{
	return QDir(root).filePath(QStringLiteral(".ryte/snapshots"));
}

QStringList projectFiles(const QString &root)
{
	QStringList out;
	QStringList folders { root };
	while (!folders.isEmpty()) {
		const QDir dir(folders.takeFirst());
		for (const QFileInfo &fi : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
			if (fi.isSymLink()) {
				continue; // never follow links out of the project
			}
			if (fi.isDir()) {
				if (!skippedFolders().contains(fi.fileName())) {
					folders << fi.absoluteFilePath();
				}
			} else if (fi.isFile() && fi.fileName() != QLatin1String(".DS_Store")) {
				out << QDir(root).relativeFilePath(fi.absoluteFilePath());
			}
		}
	}
	std::sort(out.begin(), out.end());
	return out;
}

Snapshot current(const QString &root, const Limits &limits)
{
	Snapshot s;
	s.time = QDateTime::currentDateTime();
	for (const QString &rel : projectFiles(root)) {
		const QFileInfo fi(QDir(root).filePath(rel));
		if (fi.size() > limits.maxFileBytes) {
			continue;
		}
		qint64 size = 0;
		const QString hash = hashFile(fi.absoluteFilePath(), &size);
		if (!hash.isEmpty()) {
			s.files << FileEntry { rel, hash, size };
		}
	}
	return s;
}

Snapshot create(const QString &root, const QString &name, bool automatic, const Limits &limits, QString *error, QStringList *skipped)
{
	Snapshot s;
	qint64 total = 0;
	for (const QString &rel : projectFiles(root)) {
		const QFileInfo fi(QDir(root).filePath(rel));
		if (fi.size() > limits.maxFileBytes) {
			if (skipped) {
				*skipped << rel;
			}
			continue;
		}
		total += fi.size();
		if (total > limits.maxTotalBytes) {
			*error = QStringLiteral("The project is larger than %1 MB; no snapshot was taken.").arg(limits.maxTotalBytes / 1024 / 1024);
			return Snapshot();
		}
		qint64 size = 0;
		const QString hash = hashFile(fi.absoluteFilePath(), &size);
		if (hash.isEmpty()) {
			if (skipped) {
				*skipped << rel; // unreadable
			}
			continue;
		}
		if (!storeObject(root, fi.absoluteFilePath(), hash, error)) {
			return Snapshot();
		}
		s.files << FileEntry { rel, hash, size };
	}
	s.id = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-")) + QUuid::createUuid().toString(QUuid::Id128).left(8);
	s.name = name.trimmed().isEmpty() ? QStringLiteral("Checkpoint") : name.trimmed().left(200);
	s.time = QDateTime::currentDateTime();
	s.automatic = automatic;
	QDir().mkpath(storeDir(root));
	// Snapshots are per machine: keep them out of version control.
	if (!QFileInfo::exists(storeDir(root) + QStringLiteral("/.gitignore"))) {
		writeAtomic(storeDir(root) + QStringLiteral("/.gitignore"), "*\n", nullptr);
	}
	if (!writeAtomic(storeDir(root) + QLatin1Char('/') + s.id + QStringLiteral(".json"), QJsonDocument(toJson(s)).toJson(QJsonDocument::Compact), error)) {
		return Snapshot();
	}
	return s;
}

QList<Snapshot> list(const QString &root)
{
	QList<Snapshot> out;
	const QDir dir(storeDir(root));
	for (const QString &name : dir.entryList({ QStringLiteral("*.json") }, QDir::Files)) {
		QFile f(dir.filePath(name));
		Snapshot s;
		if (f.size() < 64 * 1024 * 1024 && f.open(QIODevice::ReadOnly) && fromJson(f.readAll(), &s)) {
			out << s;
		}
	}
	std::sort(out.begin(), out.end(), [](const Snapshot &a, const Snapshot &b) { return a.time > b.time; });
	return out;
}

bool load(const QString &root, const QString &id, Snapshot *out)
{
	if (id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('\\')) || id.contains(QStringLiteral(".."))) {
		return false;
	}
	QFile f(storeDir(root) + QLatin1Char('/') + id + QStringLiteral(".json"));
	return f.open(QIODevice::ReadOnly) && fromJson(f.readAll(), out);
}

QByteArray content(const QString &root, const QString &hash)
{
	if (!validHash(hash)) {
		return QByteArray();
	}
	QFile f(storeDir(root) + QStringLiteral("/objects/") + hash);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

Difference compare(const Snapshot &from, const Snapshot &to)
{
	QHash<QString, QString> a;
	for (const FileEntry &f : from.files) {
		a.insert(f.path, f.hash);
	}
	Difference d;
	QSet<QString> seen;
	for (const FileEntry &f : to.files) {
		seen.insert(f.path);
		if (!a.contains(f.path)) {
			d.added << f.path;
		} else if (a.value(f.path) != f.hash) {
			d.changed << f.path;
		}
	}
	for (const FileEntry &f : from.files) {
		if (!seen.contains(f.path)) {
			d.removed << f.path;
		}
	}
	return d;
}

RestoreResult restore(const QString &root, const QString &id, const QStringList &paths, const Limits &limits)
{
	RestoreResult r;
	Snapshot s;
	if (!load(root, id, &s)) {
		r.error = QStringLiteral("The snapshot could not be read.");
		return r;
	}
	// The current state first, so the restore itself can be undone.
	QString error;
	const Snapshot safety = create(root, QStringLiteral("Before restoring \"%1\"").arg(s.name), true, limits, &error);
	if (safety.id.isEmpty()) {
		r.error = QStringLiteral("Could not save the current state first: %1").arg(error);
		return r;
	}
	r.safetySnapshot = safety.id;
	const QSet<QString> wanted(paths.cbegin(), paths.cend());
	QSet<QString> inSnapshot;
	for (const FileEntry &f : s.files) {
		inSnapshot.insert(f.path);
		if (!wanted.isEmpty() && !wanted.contains(f.path)) {
			continue;
		}
		const QString target = QDir(root).filePath(f.path);
		// Never write through a symlink or outside the project.
		const QString cleanRoot = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
		if (QFileInfo(target).isSymLink() || !QDir::cleanPath(QFileInfo(target).absoluteFilePath()).startsWith(cleanRoot + QLatin1Char('/'))) {
			r.failed << f.path;
			continue;
		}
		qint64 size = 0;
		if (QFileInfo(target).isFile() && hashFile(target, &size) == f.hash) {
			continue; // already the same
		}
		const QByteArray data = content(root, f.hash);
		if ((data.isEmpty() && f.size > 0) || QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) != f.hash) {
			r.failed << f.path; // missing or damaged object
			continue;
		}
		QDir().mkpath(QFileInfo(target).absolutePath());
		if (writeAtomic(target, data, nullptr)) {
			r.restored << f.path;
		} else {
			r.failed << f.path;
		}
	}
	if (wanted.isEmpty()) {
		for (const QString &p : projectFiles(root)) {
			if (!inSnapshot.contains(p)) {
				r.keptExtra << p;
			}
		}
	}
	r.ok = r.failed.isEmpty();
	if (!r.ok) {
		r.error = QStringLiteral("%1 file(s) could not be restored.").arg(r.failed.size());
	}
	return r;
}

QStringList verify(const QString &root)
{
	QStringList damaged;
	QDirIterator it(storeDir(root) + QStringLiteral("/objects"), QDir::Files);
	while (it.hasNext()) {
		const QString path = it.next();
		qint64 size = 0;
		if (hashFile(path, &size) != QFileInfo(path).fileName()) {
			damaged << QFileInfo(path).fileName();
		}
	}
	return damaged;
}

namespace {

void collectGarbage(const QString &root)
{
	QSet<QString> used;
	for (const Snapshot &s : list(root)) {
		for (const FileEntry &f : s.files) {
			used.insert(f.hash);
		}
	}
	QDirIterator it(storeDir(root) + QStringLiteral("/objects"), QDir::Files);
	while (it.hasNext()) {
		const QString path = it.next();
		if (!used.contains(QFileInfo(path).fileName())) {
			QFile::remove(path);
		}
	}
}

} // namespace

bool remove(const QString &root, const QString &id)
{
	Snapshot s;
	if (!load(root, id, &s) || !QFile::remove(storeDir(root) + QLatin1Char('/') + id + QStringLiteral(".json"))) {
		return false;
	}
	collectGarbage(root);
	return true;
}

int prune(const QString &root, int keepAutomatic)
{
	int kept = 0;
	int removed = 0;
	for (const Snapshot &s : list(root)) {
		if (!s.automatic) {
			continue;
		}
		if (++kept > keepAutomatic && QFile::remove(storeDir(root) + QLatin1Char('/') + s.id + QStringLiteral(".json"))) {
			++removed;
		}
	}
	if (removed > 0) {
		collectGarbage(root);
	}
	return removed;
}

namespace {

bool copyAtomic(const QString &from, const QString &to, QString *error)
{
	QFile in(from);
	if (!in.open(QIODevice::ReadOnly)) {
		*error = in.errorString();
		return false;
	}
	QSaveFile out(to);
	if (!out.open(QIODevice::WriteOnly)) {
		*error = out.errorString();
		return false;
	}
	while (!in.atEnd()) {
		const QByteArray chunk = in.read(1 << 20);
		if (out.write(chunk) != chunk.size()) {
			*error = out.errorString();
			return false;
		}
	}
	return out.commit() || (*error = out.errorString(), false);
}

} // namespace

BackupResult backup(const QString &root, const QString &folder)
{
	BackupResult r;
	const QString store = storeDir(root);
	if (folder.isEmpty() || !QDir().mkpath(folder + QStringLiteral("/objects"))) {
		r.error = QStringLiteral("Could not use the folder %1").arg(folder);
		return r;
	}
	// Objects first: a snapshot is only copied once everything it names is there.
	for (const QFileInfo &fi : QDir(store + QStringLiteral("/objects")).entryInfoList(QDir::Files)) {
		const QString target = folder + QStringLiteral("/objects/") + fi.fileName();
		if (!validHash(fi.fileName()) || (QFileInfo::exists(target) && QFileInfo(target).size() == fi.size())) {
			continue;
		}
		if (!copyAtomic(fi.absoluteFilePath(), target, &r.error)) {
			return r;
		}
		++r.objects;
	}
	for (const QFileInfo &fi : QDir(store).entryInfoList({ QStringLiteral("*.json") }, QDir::Files)) {
		const QString target = folder + QLatin1Char('/') + fi.fileName();
		if (QFileInfo::exists(target)) {
			continue;
		}
		if (!copyAtomic(fi.absoluteFilePath(), target, &r.error)) {
			return r;
		}
		++r.snapshots;
	}
	r.ok = true;
	return r;
}

BackupResult importBackup(const QString &root, const QString &folder)
{
	BackupResult r;
	const QString store = storeDir(root);
	QDir().mkpath(store + QStringLiteral("/objects"));
	if (!QFileInfo::exists(store + QStringLiteral("/.gitignore"))) {
		writeAtomic(store + QStringLiteral("/.gitignore"), "*\n", nullptr);
	}
	for (const QFileInfo &fi : QDir(folder).entryInfoList({ QStringLiteral("*.json") }, QDir::Files)) {
		QFile f(fi.absoluteFilePath());
		Snapshot s;
		if (fi.size() > 64 * 1024 * 1024 || !f.open(QIODevice::ReadOnly) || !fromJson(f.readAll(), &s)) {
			continue; // not a snapshot
		}
		static const QRegularExpression safeId(QStringLiteral("^[A-Za-z0-9_-]{1,80}$"));
		if (!safeId.match(s.id).hasMatch() || QFileInfo::exists(store + QLatin1Char('/') + s.id + QStringLiteral(".json"))) {
			continue;
		}
		// Every stored file of it, checked against its name before it is taken.
		bool complete = true;
		for (const FileEntry &e : std::as_const(s.files)) {
			const QString local = store + QStringLiteral("/objects/") + e.hash;
			if (QFileInfo::exists(local)) {
				continue;
			}
			const QString source = folder + QStringLiteral("/objects/") + e.hash;
			qint64 size = 0;
			if (hashFile(source, &size) != e.hash) {
				complete = false;
				break;
			}
			if (!copyAtomic(source, local, &r.error)) {
				return r;
			}
			++r.objects;
		}
		if (!complete) {
			continue; // missing or damaged in the backup: not imported
		}
		if (!writeAtomic(store + QLatin1Char('/') + s.id + QStringLiteral(".json"), QJsonDocument(toJson(s)).toJson(), &r.error)) {
			return r;
		}
		++r.snapshots;
	}
	r.ok = true;
	return r;
}

} // namespace Snapshots
