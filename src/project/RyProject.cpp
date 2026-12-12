#include "project/RyProject.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

namespace RyProject {

namespace {

const QStringList kPathKinds { QStringLiteral("sources"), QStringLiteral("scenes"), QStringLiteral("assets"), QStringLiteral("docs") };
const QStringList kStudios { QStringLiteral("code"), QStringLiteral("dev"), QStringLiteral("designer"), QStringLiteral("hack") };
const QStringList kKnownKeys { QStringLiteral("formatVersion"), QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("type"),
	QStringLiteral("studios"), QStringLiteral("paths"), QStringLiteral("build"), QStringLiteral("plugins"), QStringLiteral("dependencies") };

bool looksSecret(const QString &key)
{
	static const QRegularExpression secret(QStringLiteral("pass(word|wd)?$|secret|token|api[_-]?key|private[_-]?key|credential"),
		QRegularExpression::CaseInsensitiveOption);
	return secret.match(key).hasMatch();
}

// Drops secret-looking keys at any depth; names what was dropped.
QJsonValue withoutSecrets(const QJsonValue &value, const QString &where, QStringList *dropped)
{
	if (value.isObject()) {
		QJsonObject out;
		const QJsonObject o = value.toObject();
		for (auto it = o.begin(); it != o.end(); ++it) {
			if (looksSecret(it.key())) {
				if (dropped) {
					*dropped << where + it.key();
				}
				continue;
			}
			out.insert(it.key(), withoutSecrets(it.value(), where + it.key() + QLatin1Char('.'), dropped));
		}
		return out;
	}
	if (value.isArray()) {
		QJsonArray out;
		const QJsonArray a = value.toArray();
		for (int i = 0; i < a.size(); ++i) {
			out.append(withoutSecrets(a.at(i), where + QStringLiteral("%1.").arg(i), dropped));
		}
		return out;
	}
	return value;
}

// Older formats → the current one. Version 0 is a manifest written before formatVersion existed
// (a flat "folders" list).
void migrate(QJsonObject &o, int from, QStringList *warnings)
{
	if (from < 1) {
		if (o.contains(QStringLiteral("folders")) && !o.contains(QStringLiteral("paths"))) {
			o.insert(QStringLiteral("paths"), QJsonObject { { QStringLiteral("sources"), o.value(QStringLiteral("folders")) } });
		}
		o.remove(QStringLiteral("folders"));
		warnings->append(QStringLiteral("Converted from format version 0."));
	}
	o.insert(QStringLiteral("formatVersion"), kFormatVersion);
}

} // namespace

bool isProjectFile(const QString &path)
{
	return QFileInfo(path).suffix().compare(kSuffix, Qt::CaseInsensitive) == 0;
}

QStringList knownTypes()
{
	return { QStringLiteral("app"), QStringLiteral("game"), QStringLiteral("library"), QStringLiteral("web"), QStringLiteral("design"),
		QStringLiteral("document"), QStringLiteral("other") };
}

Manifest create(const QString &name, const QString &type)
{
	Manifest m;
	m.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	m.name = name;
	m.type = knownTypes().contains(type) ? type : QStringLiteral("other");
	return m;
}

QString resolveInside(const QString &projectRoot, const QString &relative)
{
	const QString rel = QDir::fromNativeSeparators(relative.trimmed());
	static const QRegularExpression drive(QStringLiteral("^[A-Za-z]:"));
	if (rel.isEmpty() || rel.contains(QChar(0)) || QDir::isAbsolutePath(rel) || rel.startsWith(QLatin1Char('/')) || drive.match(rel).hasMatch()) {
		return QString();
	}
	const QString root = QDir::cleanPath(QFileInfo(projectRoot).absoluteFilePath());
	const QString joined = QDir::cleanPath(root + QLatin1Char('/') + rel);
	if (joined != root && !joined.startsWith(root + QLatin1Char('/'))) {
		return QString(); // ".." climbs out
	}
	// A symlink inside may still point outside: compare the real paths when it exists.
	const QFileInfo info(joined);
	if (info.exists()) {
		const QString realRoot = QFileInfo(root).canonicalFilePath();
		const QString real = info.canonicalFilePath();
		if (!realRoot.isEmpty() && real != realRoot && !real.startsWith(realRoot + QLatin1Char('/'))) {
			return QString();
		}
	}
	return joined;
}

LoadResult parse(const QByteArray &json, const QString &projectRoot, Manifest *out)
{
	LoadResult r;
	if (json.size() > kMaxBytes) {
		r.error = QStringLiteral("The project file is larger than %1 KB.").arg(kMaxBytes / 1024);
		return r;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		r.error = parseError.error != QJsonParseError::NoError
			? QStringLiteral("The project file is not valid JSON (%1 at offset %2).").arg(parseError.errorString()).arg(parseError.offset)
			: QStringLiteral("The project file must be a JSON object.");
		return r;
	}
	QJsonObject o = doc.object();
	const QJsonValue version = o.value(QStringLiteral("formatVersion"));
	if (!version.isUndefined() && !version.isDouble()) {
		r.error = QStringLiteral("formatVersion must be a number.");
		return r;
	}
	r.fromVersion = version.isUndefined() ? 0 : version.toInt();
	if (r.fromVersion > kFormatVersion) {
		r.error = QStringLiteral("This project was made by a newer RYTE (format %1; this RYTE reads up to %2).").arg(r.fromVersion).arg(kFormatVersion);
		return r;
	}
	if (r.fromVersion < kFormatVersion) {
		migrate(o, r.fromVersion, &r.warnings);
		r.migrated = true;
	}
	Manifest m;
	m.formatVersion = kFormatVersion;
	m.name = o.value(QStringLiteral("name")).toString().trimmed().left(200);
	if (m.name.isEmpty()) {
		r.error = QStringLiteral("The project has no name.");
		return r;
	}
	m.id = o.value(QStringLiteral("id")).toString();
	if (QUuid::fromString(m.id).isNull()) {
		m.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		r.warnings << QStringLiteral("The project had no valid id; a new one was made.");
	}
	m.type = o.value(QStringLiteral("type")).toString();
	if (!knownTypes().contains(m.type)) {
		if (!m.type.isEmpty()) {
			r.warnings << QStringLiteral("Unknown project type \"%1\"; treated as other.").arg(m.type);
		}
		m.type = QStringLiteral("other");
	}
	const QJsonObject studios = o.value(QStringLiteral("studios")).toObject();
	for (const QString &s : kStudios) {
		if (studios.contains(s)) {
			m.studios[s] = studios.value(s).toBool();
		}
	}
	const QJsonObject paths = o.value(QStringLiteral("paths")).toObject();
	for (const QString &kind : kPathKinds) {
		for (const QJsonValue &v : paths.value(kind).toArray()) {
			const QString p = v.toString();
			if (resolveInside(projectRoot, p).isEmpty()) {
				r.warnings << QStringLiteral("Ignored %1 path \"%2\": it must be a relative path inside the project.").arg(kind, p.left(200));
				continue;
			}
			m.paths[kind] << QDir::cleanPath(QDir::fromNativeSeparators(p));
		}
	}
	QStringList dropped;
	m.build = withoutSecrets(o.value(QStringLiteral("build")).toObject(), QStringLiteral("build."), &dropped).toObject();
	m.plugins = withoutSecrets(o.value(QStringLiteral("plugins")).toArray(), QStringLiteral("plugins."), &dropped).toArray();
	m.dependencies = withoutSecrets(o.value(QStringLiteral("dependencies")).toArray(), QStringLiteral("dependencies."), &dropped).toArray();
	for (auto it = o.begin(); it != o.end(); ++it) {
		if (!kKnownKeys.contains(it.key())) {
			if (looksSecret(it.key())) {
				dropped << it.key();
			} else {
				m.extra.insert(it.key(), withoutSecrets(it.value(), it.key() + QLatin1Char('.'), &dropped));
			}
		}
	}
	if (!dropped.isEmpty()) {
		r.warnings << QStringLiteral("Ignored keys that look like secrets (keep them out of the project file): %1").arg(dropped.join(QStringLiteral(", ")));
	}
	*out = m;
	r.ok = true;
	return r;
}

LoadResult load(const QString &path, Manifest *out)
{
	LoadResult r;
	const QFileInfo info(path);
	if (!info.isFile()) {
		r.error = QStringLiteral("%1 is not a file.").arg(path);
		return r;
	}
	if (info.size() > kMaxBytes) {
		r.error = QStringLiteral("The project file is larger than %1 KB.").arg(kMaxBytes / 1024);
		return r;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		r.error = f.errorString();
		return r;
	}
	return parse(f.read(kMaxBytes + 1), info.absolutePath(), out);
}

QByteArray toJson(const Manifest &m)
{
	QJsonObject o = m.extra;
	o.insert(QStringLiteral("formatVersion"), kFormatVersion);
	o.insert(QStringLiteral("id"), m.id);
	o.insert(QStringLiteral("name"), m.name);
	o.insert(QStringLiteral("type"), m.type);
	QJsonObject studios;
	for (auto it = m.studios.cbegin(); it != m.studios.cend(); ++it) {
		studios.insert(it.key(), it.value());
	}
	o.insert(QStringLiteral("studios"), studios);
	QJsonObject paths;
	for (const QString &kind : kPathKinds) {
		paths.insert(kind, QJsonArray::fromStringList(m.paths.value(kind)));
	}
	o.insert(QStringLiteral("paths"), paths);
	o.insert(QStringLiteral("build"), m.build);
	o.insert(QStringLiteral("plugins"), m.plugins);
	o.insert(QStringLiteral("dependencies"), m.dependencies);
	return QJsonDocument(withoutSecrets(o, QString(), nullptr).toObject()).toJson(QJsonDocument::Indented);
}

bool save(const QString &path, const Manifest &manifest, QString *error)
{
	QSaveFile f(path);
	const QByteArray data = toJson(manifest);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		if (error) {
			*error = f.errorString();
		}
		return false;
	}
	return true;
}

QString findIn(const QString &folder)
{
	const QStringList found = QDir(folder).entryList({ QStringLiteral("*.") + kSuffix }, QDir::Files);
	return found.size() == 1 ? QDir(folder).filePath(found.first()) : QString();
}

QString createForFolder(const QString &folder, QString *error)
{
	const QDir dir(folder);
	if (!dir.exists()) {
		*error = QStringLiteral("%1 does not exist.").arg(folder);
		return QString();
	}
	if (!dir.entryList({ QStringLiteral("*.") + kSuffix }, QDir::Files).isEmpty()) {
		*error = QStringLiteral("This folder already has a .%1 file.").arg(kSuffix);
		return QString();
	}
	Manifest m = create(QFileInfo(dir.absolutePath()).fileName(), QStringLiteral("other"));
	QStringList seen; // case-insensitive file systems answer both "assets" and "Assets"
	const auto pick = [&](const QString &kind, const QStringList &candidates) {
		for (const QString &c : candidates) {
			const QFileInfo info(dir.filePath(c));
			if (info.isDir() && !seen.contains(info.canonicalFilePath())) {
				seen << info.canonicalFilePath();
				m.paths[kind] << QFileInfo(info.canonicalFilePath()).fileName();
			}
		}
	};
	pick(QStringLiteral("sources"), { QStringLiteral("src"), QStringLiteral("source"), QStringLiteral("lib"), QStringLiteral("app"), QStringLiteral("include") });
	pick(QStringLiteral("assets"), { QStringLiteral("assets"), QStringLiteral("Assets"), QStringLiteral("resources"), QStringLiteral("res") });
	pick(QStringLiteral("docs"), { QStringLiteral("docs"), QStringLiteral("doc") });
	pick(QStringLiteral("scenes"), { QStringLiteral("scenes"), QStringLiteral("Scenes") });
	if (m.paths.value(QStringLiteral("sources")).isEmpty()) {
		m.paths[QStringLiteral("sources")] << QStringLiteral(".");
	}
	const QString path = dir.filePath(m.name + QLatin1Char('.') + kSuffix);
	return save(path, m, error) ? path : QString();
}

} // namespace RyProject
