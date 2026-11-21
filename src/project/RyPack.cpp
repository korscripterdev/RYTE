#include "project/RyPack.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QtEndian>

namespace RyPack {

namespace {

const QByteArray kMagic("RYPACK\0\1", 8);
constexpr qint64 kChunk = 1 << 20;
constexpr quint32 kMaxManifest = 32 * 1024 * 1024;
constexpr int kMaxFiles = 200000;

bool writeUint32(QIODevice &out, quint32 v)
{
	const quint32 be = qToBigEndian(v);
	return out.write(reinterpret_cast<const char *>(&be), 4) == 4;
}

bool readUint32(QIODevice &in, quint32 *v)
{
	const QByteArray b = in.read(4);
	if (b.size() != 4) {
		return false;
	}
	*v = qFromBigEndian<quint32>(b.constData());
	return true;
}

QString hashOf(const QString &path)
{
	QFile f(path);
	QCryptographicHash h(QCryptographicHash::Sha256);
	return f.open(QIODevice::ReadOnly) && h.addData(&f) ? QString::fromLatin1(h.result().toHex()) : QString();
}

} // namespace

bool looksSecret(const QString &relativePath)
{
	const QString name = QFileInfo(relativePath).fileName().toLower();
	if (name == QLatin1String(".env")
		|| (name.startsWith(QLatin1String(".env.")) && !name.endsWith(QLatin1String(".example")) && !name.endsWith(QLatin1String(".sample"))
			&& !name.endsWith(QLatin1String(".template")))) {
		return true;
	}
	static const QSet<QString> names { QStringLiteral(".npmrc"), QStringLiteral(".pypirc"), QStringLiteral(".netrc"), QStringLiteral(".git-credentials"),
		QStringLiteral("credentials.json"), QStringLiteral("secrets.json") };
	static const QSet<QString> suffixes { QStringLiteral("pem"), QStringLiteral("key"), QStringLiteral("p12"), QStringLiteral("pfx"),
		QStringLiteral("keystore"), QStringLiteral("jks"), QStringLiteral("ppk") };
	static const QRegularExpression ssh(QStringLiteral("^id_(rsa|dsa|ecdsa|ed25519)"));
	return names.contains(name) || suffixes.contains(QFileInfo(name).suffix()) || ssh.match(name).hasMatch();
}

Plan plan(const QString &root)
{
	Plan p;
	for (const QString &rel : Snapshots::projectFiles(root)) {
		if (rel.endsWith(QLatin1String(".rypack"), Qt::CaseInsensitive)) {
			continue;
		}
		if (looksSecret(rel)) {
			p.excluded << rel;
			continue;
		}
		p.files << rel;
		p.totalBytes += QFileInfo(QDir(root).filePath(rel)).size();
	}
	return p;
}

bool write(const QString &root, const QStringList &files, const QString &packPath, const QString &name, QString *error)
{
	// Hashes first: the manifest comes before the data.
	QJsonArray list;
	QStringList hashes;
	for (const QString &rel : files) {
		const QString path = QDir(root).filePath(rel);
		const QString hash = hashOf(path);
		if (hash.isEmpty() || !Snapshots::safeRelative(rel)) {
			*error = QStringLiteral("Could not read %1").arg(rel);
			return false;
		}
		hashes << hash;
		list.append(QJsonObject { { QStringLiteral("path"), rel }, { QStringLiteral("size"), double(QFileInfo(path).size()) }, { QStringLiteral("sha256"), hash } });
	}
	const QByteArray manifest = QJsonDocument(QJsonObject { { QStringLiteral("formatVersion"), 1 }, { QStringLiteral("name"), name.left(200) },
												  { QStringLiteral("files"), list } })
									.toJson(QJsonDocument::Compact);
	if (manifest.size() > qint64(kMaxManifest)) {
		*error = QStringLiteral("Too many files for one pack");
		return false;
	}
	QSaveFile out(packPath);
	if (!out.open(QIODevice::WriteOnly)) {
		*error = out.errorString();
		return false;
	}
	out.write(kMagic);
	writeUint32(out, quint32(manifest.size()));
	out.write(manifest);
	for (int i = 0; i < files.size(); ++i) {
		QFile in(QDir(root).filePath(files.at(i)));
		if (!in.open(QIODevice::ReadOnly)) {
			*error = QStringLiteral("Could not read %1").arg(files.at(i));
			out.cancelWriting();
			return false;
		}
		const qint64 size = qint64(list.at(i).toObject().value(QStringLiteral("size")).toDouble());
		QCryptographicHash check(QCryptographicHash::Sha256);
		qint64 done = 0;
		while (done < size) {
			const QByteArray chunk = in.read(qMin(kChunk, size - done));
			if (chunk.isEmpty()) {
				break;
			}
			check.addData(chunk);
			done += chunk.size();
			const QByteArray packed = qCompress(chunk, 6);
			writeUint32(out, quint32(packed.size()));
			out.write(packed);
		}
		// Changed while packing: a pack whose hashes lie is worse than none.
		if (done != size || QString::fromLatin1(check.result().toHex()) != hashes.at(i)) {
			*error = QStringLiteral("%1 changed while it was packed").arg(files.at(i));
			out.cancelWriting();
			return false;
		}
	}
	if (!out.commit()) {
		*error = out.errorString();
		return false;
	}
	return true;
}

bool readManifest(const QString &packPath, const Snapshots::Limits &limits, Manifest *out, QString *error)
{
	QFile f(packPath);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	quint32 length = 0;
	if (f.read(8) != kMagic || !readUint32(f, &length)) {
		*error = QStringLiteral("Not a .rypack file");
		return false;
	}
	if (length > kMaxManifest) {
		*error = QStringLiteral("The pack's file list is too large");
		return false;
	}
	const QByteArray data = f.read(length);
	const QJsonObject o = QJsonDocument::fromJson(data).object();
	if (data.size() != qint64(length) || o.isEmpty()) {
		*error = QStringLiteral("The pack is damaged (unreadable file list)");
		return false;
	}
	if (o.value(QStringLiteral("formatVersion")).toInt() != 1) {
		*error = QStringLiteral("This pack was made by a newer RYTE (format %1)").arg(o.value(QStringLiteral("formatVersion")).toInt());
		return false;
	}
	static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
	Manifest m;
	m.name = o.value(QStringLiteral("name")).toString().left(200);
	m.dataOffset = 12 + qint64(length);
	const QJsonArray files = o.value(QStringLiteral("files")).toArray();
	if (files.size() > kMaxFiles) {
		*error = QStringLiteral("The pack holds too many files");
		return false;
	}
	QSet<QString> seen;
	for (const QJsonValue &v : files) {
		const QJsonObject e = v.toObject();
		Snapshots::FileEntry entry { e.value(QStringLiteral("path")).toString(), e.value(QStringLiteral("sha256")).toString(),
			qint64(e.value(QStringLiteral("size")).toDouble(-1)) };
		const QString first = entry.path.section(QLatin1Char('/'), 0, 0);
		// One bad entry refuses the whole pack: a partial project is not what the user asked for.
		if (!Snapshots::safeRelative(entry.path) || first == QLatin1String(".ryte") || first == QLatin1String(".git") || !hex.match(entry.hash).hasMatch()) {
			*error = QStringLiteral("The pack contains an unsafe path: %1").arg(entry.path.left(200));
			return false;
		}
		if (entry.size < 0 || entry.size > limits.maxFileBytes) {
			*error = QStringLiteral("%1 is larger than allowed").arg(entry.path);
			return false;
		}
		// Case-insensitive: on macOS and Windows two such entries would overwrite each other.
		if (seen.contains(entry.path.toLower())) {
			*error = QStringLiteral("The pack lists %1 twice").arg(entry.path);
			return false;
		}
		seen.insert(entry.path.toLower());
		m.totalBytes += entry.size;
		if (m.totalBytes > limits.maxTotalBytes) {
			*error = QStringLiteral("The pack is larger than %1 MB").arg(limits.maxTotalBytes / 1024 / 1024);
			return false;
		}
		m.files << entry;
	}
	*out = m;
	return true;
}

QStringList conflicts(const Manifest &manifest, const QString &target)
{
	QStringList out;
	for (const Snapshots::FileEntry &e : manifest.files) {
		if (QFileInfo::exists(QDir(target).filePath(e.path))) {
			out << e.path;
		}
	}
	return out;
}

namespace {

// No existing part of the way from `target` to `rel` may be a link (it could point anywhere).
bool linkFree(const QString &target, const QString &rel)
{
	QString path = target;
	for (const QString &part : rel.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
		path += QLatin1Char('/') + part;
		const QFileInfo fi(path);
		if (fi.isSymLink() || fi.isJunction()) {
			return false;
		}
		if (!fi.exists()) {
			return true;
		}
	}
	return true;
}

} // namespace

ImportResult extract(const QString &packPath, const QString &target, const Snapshots::Limits &limits)
{
	ImportResult r;
	Manifest m;
	if (!readManifest(packPath, limits, &m, &r.error)) {
		return r;
	}
	if (QFileInfo(target).isSymLink() || !QDir().mkpath(target)) {
		r.error = QStringLiteral("Could not use the folder %1").arg(target);
		return r;
	}
	QFile in(packPath);
	if (!in.open(QIODevice::ReadOnly) || !in.seek(m.dataOffset)) {
		r.error = in.errorString();
		return r;
	}
	const QString staging = QDir(target).filePath(QStringLiteral(".rypack-import-") + QUuid::createUuid().toString(QUuid::Id128).left(8));
	auto fail = [&](const QString &error) {
		QDir(staging).removeRecursively();
		r.error = error;
		return r;
	};
	for (const Snapshots::FileEntry &e : m.files) {
		const QString path = staging + QLatin1Char('/') + e.path;
		QDir().mkpath(QFileInfo(path).absolutePath());
		QFile out(path);
		if (!out.open(QIODevice::WriteOnly)) {
			return fail(out.errorString());
		}
		QCryptographicHash check(QCryptographicHash::Sha256);
		qint64 remaining = e.size;
		while (remaining > 0) {
			quint32 length = 0;
			if (!readUint32(in, &length) || length < 4 || length > kChunk + kChunk / 8 + 64) {
				return fail(QStringLiteral("The pack is damaged at %1").arg(e.path));
			}
			const QByteArray packed = in.read(length);
			// qUncompress allocates what the block claims: check the claim before trusting it.
			const quint32 claimed = packed.size() == qint64(length) ? qFromBigEndian<quint32>(packed.constData()) : 0;
			if (claimed == 0 || claimed > kChunk || claimed > remaining) {
				return fail(QStringLiteral("The pack is damaged at %1").arg(e.path));
			}
			const QByteArray chunk = qUncompress(packed);
			if (chunk.size() != qint64(claimed)) {
				return fail(QStringLiteral("The pack is damaged at %1").arg(e.path));
			}
			check.addData(chunk);
			if (out.write(chunk) != chunk.size()) {
				return fail(out.errorString());
			}
			remaining -= chunk.size();
		}
		out.close();
		if (QString::fromLatin1(check.result().toHex()) != e.hash) {
			return fail(QStringLiteral("%1 does not match its checksum; the pack is damaged or was changed").arg(e.path));
		}
	}
	if (!in.atEnd()) {
		return fail(QStringLiteral("The pack has unexpected data at the end"));
	}
	// Everything checked out: verify the destinations, then move the files in.
	for (const Snapshots::FileEntry &e : m.files) {
		const QFileInfo dest(QDir(target).filePath(e.path));
		if (!linkFree(target, e.path) || dest.isDir()) {
			return fail(QStringLiteral("%1 cannot be written (a folder or link is in the way)").arg(e.path));
		}
	}
	for (const Snapshots::FileEntry &e : m.files) {
		const QString dest = QDir(target).filePath(e.path);
		QDir().mkpath(QFileInfo(dest).absolutePath());
		if (QFileInfo::exists(dest)) {
			QFile::remove(dest);
		}
		if (!QFile::rename(staging + QLatin1Char('/') + e.path, dest)) {
			return fail(QStringLiteral("Could not write %1 (%2 of %3 files were written)").arg(e.path).arg(r.written.size()).arg(m.files.size()));
		}
		r.written << e.path;
	}
	QDir(staging).removeRecursively();
	r.ok = true;
	return r;
}

} // namespace RyPack
