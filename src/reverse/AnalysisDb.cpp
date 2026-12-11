#include "reverse/AnalysisDb.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace AnalysisDb {

namespace {

constexpr int kVersion = 1;

QJsonObject toObject(const QHash<quint64, QString> &map)
{
	QJsonObject o;
	for (auto it = map.cbegin(); it != map.cend(); ++it) {
		o.insert(QStringLiteral("0x%1").arg(it.key(), 0, 16), it.value());
	}
	return o;
}

QHash<quint64, QString> fromObject(const QJsonValue &value)
{
	QHash<quint64, QString> map;
	const QJsonObject o = value.toObject();
	for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
		bool ok = false;
		const quint64 address = it.key().toULongLong(&ok, 0);
		if (ok && it.value().isString() && !it.value().toString().isEmpty()) {
			map.insert(address, it.value().toString());
		}
	}
	return map;
}

QString readError(const QString &path, const QString &why)
{
	return QCoreApplication::translate("AnalysisDb", "Could not read %1: %2").arg(QDir::toNativeSeparators(path), why);
}

} // namespace

QByteArray toJson(const Db &db)
{
	QJsonObject o;
	o.insert(QStringLiteral("ryteidb"), kVersion);
	o.insert(QStringLiteral("sha256"), db.sha256);
	if (!db.arch.isEmpty()) {
		o.insert(QStringLiteral("arch"), db.arch);
	}
	o.insert(QStringLiteral("names"), toObject(db.names));
	o.insert(QStringLiteral("comments"), toObject(db.comments));
	o.insert(QStringLiteral("prototypes"), toObject(db.prototypes));
	o.insert(QStringLiteral("types"), db.types);
	QJsonObject patches;
	for (auto it = db.patches.cbegin(); it != db.patches.cend(); ++it) {
		patches.insert(QStringLiteral("0x%1").arg(it.key(), 0, 16),
			QJsonObject { { QStringLiteral("original"), QString::fromLatin1(it->original.toHex()) }, { QStringLiteral("bytes"), QString::fromLatin1(it->bytes.toHex()) } });
	}
	o.insert(QStringLiteral("patches"), patches);
	QJsonArray breakpoints;
	for (quint64 a : db.breakpoints) {
		breakpoints << QStringLiteral("0x%1").arg(a, 0, 16);
	}
	o.insert(QStringLiteral("breakpoints"), breakpoints);
	return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

Db fromJson(const QByteArray &json, QString *error)
{
	Db db;
	QJsonParseError parse;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &parse);
	if (!doc.isObject() || !doc.object().contains(QStringLiteral("ryteidb"))) {
		*error = parse.error != QJsonParseError::NoError ? parse.errorString() : QCoreApplication::translate("AnalysisDb", "not a RYTE analysis database");
		return db;
	}
	const QJsonObject o = doc.object();
	if (o.value(QStringLiteral("ryteidb")).toInt() > kVersion) {
		*error = QCoreApplication::translate("AnalysisDb", "made by a newer RYTE");
		return db;
	}
	db.names = fromObject(o.value(QStringLiteral("names")));
	db.comments = fromObject(o.value(QStringLiteral("comments")));
	db.prototypes = fromObject(o.value(QStringLiteral("prototypes")));
	db.types = o.value(QStringLiteral("types")).toString();
	const QJsonObject patches = o.value(QStringLiteral("patches")).toObject();
	for (auto it = patches.constBegin(); it != patches.constEnd(); ++it) {
		bool ok = false;
		const quint64 address = it.key().toULongLong(&ok, 0);
		const Patch p { QByteArray::fromHex(it->toObject().value(QStringLiteral("original")).toString().toLatin1()),
			QByteArray::fromHex(it->toObject().value(QStringLiteral("bytes")).toString().toLatin1()) };
		if (ok && !p.bytes.isEmpty() && p.bytes.size() == p.original.size()) {
			patch(db, address, p.original, p.bytes); // also merges runs a hand edit made overlap
		}
	}
	for (const QJsonValue &v : o.value(QStringLiteral("breakpoints")).toArray()) {
		bool ok = false;
		const quint64 a = v.toString().toULongLong(&ok, 0);
		if (ok && !db.breakpoints.contains(a)) {
			db.breakpoints << a;
		}
	}
	db.arch = o.value(QStringLiteral("arch")).toString();
	db.sha256 = o.value(QStringLiteral("sha256")).toString();
	return db;
}

void patch(Db &db, quint64 address, const QByteArray &current, const QByteArray &bytes)
{
	// Byte by byte: the first original wins, so patching a patch still reverts to the file.
	QMap<quint64, std::pair<char, char>> bytesAt;
	for (auto it = db.patches.cbegin(); it != db.patches.cend(); ++it) {
		for (int i = 0; i < it->bytes.size(); ++i) {
			bytesAt.insert(it.key() + quint64(i), { it->original.at(i), it->bytes.at(i) });
		}
	}
	for (int i = 0; i < bytes.size() && i < current.size(); ++i) {
		const quint64 a = address + quint64(i);
		const char was = bytesAt.contains(a) ? bytesAt.value(a).first : current.at(i);
		if (was == bytes.at(i)) {
			bytesAt.remove(a);
		} else {
			bytesAt.insert(a, { was, bytes.at(i) });
		}
	}
	db.patches.clear();
	for (auto it = bytesAt.cbegin(); it != bytesAt.cend(); ++it) {
		auto last = db.patches.isEmpty() ? db.patches.end() : std::prev(db.patches.end());
		if (last != db.patches.end() && last.key() + quint64(last->bytes.size()) == it.key()) {
			last->original.append(it->first);
			last->bytes.append(it->second);
		} else {
			db.patches.insert(it.key(), Patch { QByteArray(1, it->first), QByteArray(1, it->second) });
		}
	}
}

QByteArray original(const Db &db, quint64 address, const QByteArray &current)
{
	QByteArray out = current;
	for (auto it = db.patches.cbegin(); it != db.patches.cend(); ++it) {
		for (int i = 0; i < it->original.size(); ++i) {
			const quint64 a = it.key() + quint64(i);
			if (a >= address && a < address + quint64(out.size())) {
				out[qsizetype(a - address)] = it->original.at(i);
			}
		}
	}
	return out;
}

bool isPatched(const Db &db, quint64 address, int size)
{
	auto it = db.patches.upperBound(address);
	if (it != db.patches.cbegin()) {
		--it; // the run starting at or before address
	}
	for (; it != db.patches.cend() && it.key() < address + quint64(size); ++it) {
		if (it.key() + quint64(it->bytes.size()) > address) {
			return true;
		}
	}
	return false;
}

QString sidecarPath(const QString &binary)
{
	return binary + QStringLiteral(".ryteidb");
}

QString dataPath(const QString &sha256)
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/reverse/") + sha256 + QStringLiteral(".ryteidb");
}

QString hashOf(const QByteArray &data)
{
	return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

Db load(const QString &binary, const QString &sha256, QString *path, QString *error)
{
	path->clear();
	for (const QString &candidate : { sidecarPath(binary), dataPath(sha256) }) {
		QFile f(candidate);
		if (!f.exists()) {
			continue;
		}
		*path = candidate;
		if (!f.open(QIODevice::ReadOnly)) {
			*error = readError(candidate, f.errorString());
			return {};
		}
		QString why;
		Db db = fromJson(f.readAll(), &why);
		if (!why.isEmpty()) {
			*error = readError(candidate, why);
		}
		return db;
	}
	return {};
}

bool save(const Db &db, const QString &binary, QString *path, QString *error)
{
	const QByteArray json = toJson(db);
	QStringList tried;
	// Stay where it was found; a new database goes beside the binary first.
	QStringList targets { sidecarPath(binary), dataPath(db.sha256) };
	if (*path == targets.last()) {
		targets.removeFirst();
	}
	for (const QString &target : std::as_const(targets)) {
		if (target == dataPath(db.sha256)) {
			QDir().mkpath(QFileInfo(target).absolutePath()); // RYTE's own folder; never folders beside the binary
		}
		QSaveFile f(target); // all or nothing: a failed write leaves the old notes intact
		if (f.open(QIODevice::WriteOnly) && f.write(json) == json.size() && f.commit()) {
			*path = target;
			return true;
		}
		tried << QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(target), f.errorString());
	}
	*error = tried.join(QStringLiteral("; "));
	return false;
}

} // namespace AnalysisDb
