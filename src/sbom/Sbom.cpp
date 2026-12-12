#include "sbom/Sbom.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QVersionNumber>
#include <QXmlStreamReader>

namespace Sbom {

namespace {

QByteArray readFile(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString unquoted(QString s)
{
	s = s.trimmed();
	if (s.size() >= 2 && (s.startsWith(QLatin1Char('"')) || s.startsWith(QLatin1Char('\''))) && s.endsWith(s.at(0))) {
		s = s.mid(1, s.size() - 2);
	}
	return s;
}

// "^1.2.3", ">=1.2", "==2.0", "v1.4.0" -> the version number part.
QString bare(const QString &version)
{
	static const QRegularExpression re(QStringLiteral("(\\d+(?:\\.\\d+)*)"));
	const auto m = re.match(version);
	return m.hasMatch() ? m.captured(1) : QString();
}

// A TOML file as section -> list of (key, raw value), multi-line arrays joined.
QList<QPair<QString, QPair<QString, QString>>> toml(const QString &text)
{
	QList<QPair<QString, QPair<QString, QString>>> out;
	QString section;
	const QStringList lines = text.split(QLatin1Char('\n'));
	for (int i = 0; i < lines.size(); ++i) {
		QString l = lines.at(i).trimmed();
		if (l.isEmpty() || l.startsWith(QLatin1Char('#'))) {
			continue;
		}
		if (l.startsWith(QLatin1Char('['))) {
			section = l.mid(1, l.indexOf(QLatin1Char(']')) - 1).trimmed();
			if (l.startsWith(QLatin1String("[["))) {
				section = l.mid(2, l.indexOf(QLatin1String("]]")) - 2).trimmed();
				out.append({ section, { QStringLiteral("[[") , QString() } }); // a new array-of-tables entry
			}
			continue;
		}
		const int eq = l.indexOf(QLatin1Char('='));
		if (eq < 0) {
			continue;
		}
		const QString key = unquoted(l.left(eq));
		QString value = l.mid(eq + 1).trimmed();
		if (value.startsWith(QLatin1Char('['))) {
			while (value.count(QLatin1Char('[')) > value.count(QLatin1Char(']')) && i + 1 < lines.size()) {
				value += QLatin1Char(' ') + lines.at(++i).trimmed();
			}
		}
		out.append({ section, { key, value } });
	}
	return out;
}

QStringList tomlStrings(const QString &array)
{
	QStringList out;
	static const QRegularExpression str(QStringLiteral("\"([^\"]*)\"|'([^']*)'"));
	for (auto it = str.globalMatch(array); it.hasNext();) {
		const auto m = it.next();
		out << (m.captured(1).isEmpty() ? m.captured(2) : m.captured(1));
	}
	return out;
}

Package pythonRequirement(const QString &spec)
{
	static const QRegularExpression re(QStringLiteral("^\\s*([A-Za-z0-9][A-Za-z0-9._-]*)\\s*(?:\\[[^\\]]*\\])?\\s*(?:(==|>=|~=|<=|>|<|!=)\\s*([^;,\\s]+))?"));
	Package p;
	const auto m = re.match(spec);
	if (m.hasMatch()) {
		p.name = m.captured(1);
		p.version = m.captured(2) == QLatin1String("==") ? m.captured(3) : m.captured(2) + m.captured(3);
		p.ecosystem = QStringLiteral("PyPI");
	}
	return p;
}

QString licenseText(const QJsonValue &v)
{
	if (v.isString()) {
		return v.toString();
	}
	if (v.isObject()) {
		return v.toObject().value(QLatin1String("type")).toString();
	}
	if (v.isArray()) {
		QStringList all;
		for (const QJsonValue &x : v.toArray()) {
			all << licenseText(x);
		}
		return all.join(QStringLiteral(" OR "));
	}
	return {};
}

void addFrom(QList<Package> &all, QList<Package> found, const QString &manifest)
{
	for (Package &p : found) {
		p.manifest = manifest;
		all << p;
	}
}

} // namespace

QList<Package> fromPackageJson(const QByteArray &json, const QByteArray &lock)
{
	QList<Package> out;
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	const QJsonObject lockPackages = QJsonDocument::fromJson(lock).object().value(QLatin1String("packages")).toObject();
	const QJsonObject lockDeps = QJsonDocument::fromJson(lock).object().value(QLatin1String("dependencies")).toObject(); // lockfile v1
	for (const char *section : { "dependencies", "devDependencies" }) {
		const QJsonObject deps = o.value(QLatin1String(section)).toObject();
		for (auto it = deps.begin(); it != deps.end(); ++it) {
			Package p;
			p.name = it.key();
			p.ecosystem = QStringLiteral("npm");
			p.dev = QLatin1String(section) == QLatin1String("devDependencies");
			const QJsonObject locked = lockPackages.value(QStringLiteral("node_modules/") + p.name).toObject();
			p.version = locked.value(QLatin1String("version")).toString();
			if (p.version.isEmpty()) {
				p.version = lockDeps.value(p.name).toObject().value(QLatin1String("version")).toString();
			}
			if (p.version.isEmpty()) {
				p.version = it.value().toString();
			}
			p.license = licenseText(locked.value(QLatin1String("license")));
			out << p;
		}
	}
	return out;
}

QList<Package> fromRequirements(const QString &text)
{
	QList<Package> out;
	for (QString l : text.split(QLatin1Char('\n'))) {
		l = l.section(QLatin1Char('#'), 0, 0).trimmed();
		if (l.isEmpty() || l.startsWith(QLatin1Char('-')) || l.contains(QLatin1String("://"))) {
			continue;
		}
		const Package p = pythonRequirement(l);
		if (!p.name.isEmpty()) {
			out << p;
		}
	}
	return out;
}

QList<Package> fromPyproject(const QString &text)
{
	QList<Package> out;
	for (const auto &e : toml(text)) {
		const QString &section = e.first;
		const QString &key = e.second.first;
		const QString &value = e.second.second;
		if (section == QLatin1String("project") && key == QLatin1String("dependencies")) {
			for (const QString &spec : tomlStrings(value)) {
				const Package p = pythonRequirement(spec);
				if (!p.name.isEmpty()) {
					out << p;
				}
			}
		} else if (section.startsWith(QLatin1String("project.optional-dependencies"))) {
			for (const QString &spec : tomlStrings(value)) {
				Package p = pythonRequirement(spec);
				p.dev = true;
				if (!p.name.isEmpty()) {
					out << p;
				}
			}
		} else if ((section == QLatin1String("tool.poetry.dependencies") || section.startsWith(QLatin1String("tool.poetry.group"))) && key != QLatin1String("python")) {
			Package p;
			p.name = key;
			p.ecosystem = QStringLiteral("PyPI");
			p.version = value.startsWith(QLatin1Char('{')) ? QString() : unquoted(value);
			p.dev = section.startsWith(QLatin1String("tool.poetry.group"));
			out << p;
		}
	}
	return out;
}

QList<Package> fromCargo(const QString &manifest, const QString &lock)
{
	QHash<QString, QString> locked;
	QString name;
	for (const auto &e : toml(lock)) {
		if (e.first != QLatin1String("package")) {
			continue;
		}
		if (e.second.first == QLatin1String("name")) {
			name = unquoted(e.second.second);
		} else if (e.second.first == QLatin1String("version") && !name.isEmpty()) {
			locked.insert(name, unquoted(e.second.second));
		}
	}
	QList<Package> out;
	static const QRegularExpression version(QStringLiteral("version\\s*=\\s*\"([^\"]+)\""));
	for (const auto &e : toml(manifest)) {
		const bool dev = e.first == QLatin1String("dev-dependencies") || e.first == QLatin1String("build-dependencies");
		if (e.first != QLatin1String("dependencies") && !dev && !e.first.endsWith(QLatin1String(".dependencies"))) {
			continue;
		}
		Package p;
		p.name = e.second.first;
		p.ecosystem = QStringLiteral("crates.io");
		p.dev = dev;
		const QString v = e.second.second;
		p.version = locked.value(p.name, v.startsWith(QLatin1Char('{')) ? version.match(v).captured(1) : unquoted(v));
		out << p;
	}
	return out;
}

QList<Package> fromGoMod(const QString &text)
{
	QList<Package> out;
	bool block = false;
	for (QString l : text.split(QLatin1Char('\n'))) {
		const bool indirect = l.contains(QLatin1String("// indirect"));
		l = l.section(QLatin1String("//"), 0, 0).trimmed();
		if (l.startsWith(QLatin1String("require ("))) {
			block = true;
			continue;
		}
		if (block && l == QLatin1String(")")) {
			block = false;
			continue;
		}
		QStringList w;
		if (block) {
			w = l.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		} else if (l.startsWith(QLatin1String("require "))) {
			w = l.mid(8).split(QLatin1Char(' '), Qt::SkipEmptyParts);
		}
		if (w.size() >= 2) {
			Package p;
			p.name = w.at(0);
			p.version = w.at(1);
			p.ecosystem = QStringLiteral("Go");
			p.dev = indirect;
			out << p;
		}
	}
	return out;
}

QList<Package> fromVcpkg(const QByteArray &json)
{
	QList<Package> out;
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	QHash<QString, QString> overrides;
	for (const QJsonValue &v : o.value(QLatin1String("overrides")).toArray()) {
		overrides.insert(v.toObject().value(QLatin1String("name")).toString(), v.toObject().value(QLatin1String("version")).toString());
	}
	for (const QJsonValue &v : o.value(QLatin1String("dependencies")).toArray()) {
		Package p;
		p.name = v.isString() ? v.toString() : v.toObject().value(QLatin1String("name")).toString();
		p.version = overrides.value(p.name, v.toObject().value(QLatin1String("version>=")).toString());
		p.ecosystem = QStringLiteral("vcpkg");
		if (!p.name.isEmpty()) {
			out << p;
		}
	}
	return out;
}

QList<Package> fromCMake(const QString &text)
{
	QList<Package> out;
	static const QRegularExpression declare(QStringLiteral("FetchContent_Declare\\s*\\(\\s*(\\w+)([^)]*)\\)"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression tag(QStringLiteral("(?:GIT_TAG|URL)\\s+(\\S+)"));
	for (auto it = declare.globalMatch(text); it.hasNext();) {
		const auto m = it.next();
		Package p;
		p.name = m.captured(1);
		p.ecosystem = QStringLiteral("CMake");
		const QString source = tag.match(m.captured(2)).captured(1);
		p.version = source.contains(QLatin1Char('/')) ? bare(QFileInfo(source).fileName()) : source;
		out << p;
	}
	return out;
}

QList<Package> scan(const QString &root)
{
	QList<Package> all;
	QStringList dirs { root };
	static const QStringList skip { QStringLiteral("node_modules"), QStringLiteral("build"), QStringLiteral("target"), QStringLiteral("dist"), QStringLiteral("vendor"), QStringLiteral("venv"), QStringLiteral(".venv") };
	// The folder and its direct subfolders (monorepos keep a manifest per package).
	for (const QFileInfo &d : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		if (!skip.contains(d.fileName()) && !d.fileName().startsWith(QLatin1Char('.'))) {
			dirs << d.filePath();
		}
	}
	const QDir base(root);
	for (const QString &dir : dirs) {
		const QDir d(dir);
		for (const auto &project : d.entryList({QStringLiteral("*.csproj"),QStringLiteral("Directory.Packages.props")}, QDir::Files)) {
			auto packages = fromCsproj(QString::fromUtf8(readFile(d.filePath(project))));
			for (auto &package : packages) {package.manifest = base.relativeFilePath(d.filePath(project)); all << package;}
		}
		auto rel = [&](const QString &name) { return base.relativeFilePath(d.filePath(name)); };
		if (d.exists(QStringLiteral("package.json"))) {
			QList<Package> found = fromPackageJson(readFile(d.filePath(QStringLiteral("package.json"))), readFile(d.filePath(QStringLiteral("package-lock.json"))));
			for (Package &p : found) {
				if (p.license.isEmpty()) {
					const QJsonObject installed = QJsonDocument::fromJson(readFile(d.filePath(QStringLiteral("node_modules/") + p.name + QStringLiteral("/package.json")))).object();
					p.license = licenseText(installed.value(QLatin1String("license")));
					if (!installed.isEmpty() && (p.version.isEmpty() || !p.version.at(0).isDigit())) {
						p.version = installed.value(QLatin1String("version")).toString();
					}
				}
			}
			addFrom(all, found, rel(QStringLiteral("package.json")));
		}
		for (const QFileInfo &f : d.entryInfoList({ QStringLiteral("requirements*.txt") }, QDir::Files)) {
			addFrom(all, fromRequirements(QString::fromUtf8(readFile(f.filePath()))), rel(f.fileName()));
		}
		if (d.exists(QStringLiteral("pyproject.toml"))) {
			addFrom(all, fromPyproject(QString::fromUtf8(readFile(d.filePath(QStringLiteral("pyproject.toml"))))), rel(QStringLiteral("pyproject.toml")));
		}
		if (d.exists(QStringLiteral("Cargo.toml"))) {
			addFrom(all, fromCargo(QString::fromUtf8(readFile(d.filePath(QStringLiteral("Cargo.toml")))), QString::fromUtf8(readFile(d.filePath(QStringLiteral("Cargo.lock"))))), rel(QStringLiteral("Cargo.toml")));
		}
		if (d.exists(QStringLiteral("go.mod"))) {
			addFrom(all, fromGoMod(QString::fromUtf8(readFile(d.filePath(QStringLiteral("go.mod"))))), rel(QStringLiteral("go.mod")));
		}
		if (d.exists(QStringLiteral("vcpkg.json"))) {
			addFrom(all, fromVcpkg(readFile(d.filePath(QStringLiteral("vcpkg.json")))), rel(QStringLiteral("vcpkg.json")));
		}
		if (d.exists(QStringLiteral("CMakeLists.txt"))) {
			addFrom(all, fromCMake(QString::fromUtf8(readFile(d.filePath(QStringLiteral("CMakeLists.txt"))))), rel(QStringLiteral("CMakeLists.txt")));
		}
	}
	return all;
}

QString registryUrl(const Package &p)
{
	if (p.ecosystem == QLatin1String("NuGet")) return QStringLiteral("https://api.nuget.org/v3-flatcontainer/%1/index.json").arg(QString::fromLatin1(QUrl::toPercentEncoding(p.name.toLower())));
	const QString name = QString::fromUtf8(QUrl::toPercentEncoding(p.name, "@/"));
	if (p.ecosystem == QLatin1String("npm")) {
		return QStringLiteral("https://registry.npmjs.org/%1/latest").arg(name);
	}
	if (p.ecosystem == QLatin1String("PyPI")) {
		return QStringLiteral("https://pypi.org/pypi/%1/json").arg(name);
	}
	if (p.ecosystem == QLatin1String("crates.io")) {
		return QStringLiteral("https://crates.io/api/v1/crates/%1").arg(name);
	}
	if (p.ecosystem == QLatin1String("Go")) {
		QString escaped; // the module proxy writes capitals as "!" + lowercase
		for (const QChar c : p.name) {
			escaped += c.isUpper() ? QLatin1Char('!') + c.toLower() : QString(c);
		}
		return QStringLiteral("https://proxy.golang.org/%1/@latest").arg(escaped);
	}
	return {};
}

void readRegistry(Package &p, const QByteArray &answer)
{
	if (p.ecosystem == QLatin1String("NuGet")) {
		const auto versions = QJsonDocument::fromJson(answer).object().value("versions").toArray();
		for (const auto &version : versions) { const auto value = version.toString(); if (!value.contains(QLatin1Char('-')) && QVersionNumber::fromString(value) > QVersionNumber::fromString(p.latest)) p.latest = value; }
		return;
	}
	const QJsonObject o = QJsonDocument::fromJson(answer).object();
	QString license;
	if (p.ecosystem == QLatin1String("npm")) {
		p.latest = o.value(QLatin1String("version")).toString();
		license = licenseText(o.value(QLatin1String("license")));
	} else if (p.ecosystem == QLatin1String("PyPI")) {
		const QJsonObject info = o.value(QLatin1String("info")).toObject();
		p.latest = info.value(QLatin1String("version")).toString();
		license = info.value(QLatin1String("license_expression")).toString();
		if (license.isEmpty()) {
			license = info.value(QLatin1String("license")).toString().section(QLatin1Char('\n'), 0, 0).left(60);
		}
		if (license.isEmpty()) {
			for (const QJsonValue &c : info.value(QLatin1String("classifiers")).toArray()) {
				if (c.toString().startsWith(QLatin1String("License ::"))) {
					license = c.toString().section(QStringLiteral(" :: "), -1);
				}
			}
		}
	} else if (p.ecosystem == QLatin1String("crates.io")) {
		p.latest = o.value(QLatin1String("crate")).toObject().value(QLatin1String("max_stable_version")).toString();
		const QJsonArray versions = o.value(QLatin1String("versions")).toArray();
		if (!versions.isEmpty()) {
			license = versions.first().toObject().value(QLatin1String("license")).toString();
		}
	} else if (p.ecosystem == QLatin1String("Go")) {
		p.latest = o.value(QLatin1String("Version")).toString();
	}
	if (p.license.isEmpty()) {
		p.license = license;
	}
}

QByteArray osvQuery(const QList<Package> &packages, QList<int> *indexes)
{
	QJsonArray queries;
	indexes->clear();
	for (int i = 0; i < packages.size(); ++i) {
		const Package &p = packages.at(i);
		const QString v = p.ecosystem == QLatin1String("Go") ? p.version : bare(p.version);
		if (v.isEmpty() || p.ecosystem == QLatin1String("vcpkg") || p.ecosystem == QLatin1String("CMake")) {
			continue;
		}
		queries.append(QJsonObject { { QStringLiteral("package"), QJsonObject { { QStringLiteral("name"), p.name }, { QStringLiteral("ecosystem"), p.ecosystem } } }, { QStringLiteral("version"), v } });
		indexes->append(i);
	}
	return QJsonDocument(QJsonObject { { QStringLiteral("queries"), queries } }).toJson(QJsonDocument::Compact);
}

void readOsv(QList<Package> &packages, const QList<int> &indexes, const QByteArray &answer)
{
	const QJsonArray results = QJsonDocument::fromJson(answer).object().value(QLatin1String("results")).toArray();
	for (int i = 0; i < results.size() && i < indexes.size(); ++i) {
		QStringList ids;
		for (const QJsonValue &v : results.at(i).toObject().value(QLatin1String("vulns")).toArray()) {
			ids << v.toObject().value(QLatin1String("id")).toString();
		}
		packages[indexes.at(i)].vulnerabilities = ids;
	}
}

bool outdated(const Package &p)
{
	const QVersionNumber have = QVersionNumber::fromString(bare(p.version));
	const QVersionNumber latest = QVersionNumber::fromString(bare(p.latest));
	return !have.isNull() && !latest.isNull() && latest > have;
}

QByteArray cycloneDx(const QList<Package> &packages, const QString &projectName)
{
	static const QHash<QString, QString> purlTypes { { QStringLiteral("npm"), QStringLiteral("npm") }, { QStringLiteral("PyPI"), QStringLiteral("pypi") },
		{ QStringLiteral("crates.io"), QStringLiteral("cargo") }, { QStringLiteral("Go"), QStringLiteral("golang") }, { QStringLiteral("vcpkg"), QStringLiteral("vcpkg") },
		{ QStringLiteral("CMake"), QStringLiteral("generic") } };
	QJsonArray components;
	for (const Package &p : packages) {
		QJsonObject c { { QStringLiteral("type"), QStringLiteral("library") }, { QStringLiteral("name"), p.name } };
		const QString v = p.ecosystem == QLatin1String("Go") ? p.version : bare(p.version);
		if (!v.isEmpty()) {
			c.insert(QStringLiteral("version"), v);
		}
		c.insert(QStringLiteral("purl"), QStringLiteral("pkg:%1/%2%3").arg(purlTypes.value(p.ecosystem, QStringLiteral("generic")), p.name, v.isEmpty() ? QString() : QLatin1Char('@') + v));
		if (!p.license.isEmpty()) {
			c.insert(QStringLiteral("licenses"), QJsonArray { QJsonObject { { QStringLiteral("expression"), p.license } } });
		}
		if (p.dev) {
			c.insert(QStringLiteral("scope"), QStringLiteral("optional"));
		}
		components.append(c);
	}
	const QJsonObject doc {
		{ QStringLiteral("bomFormat"), QStringLiteral("CycloneDX") },
		{ QStringLiteral("specVersion"), QStringLiteral("1.5") },
		{ QStringLiteral("serialNumber"), QStringLiteral("urn:uuid:") + QUuid::createUuid().toString(QUuid::WithoutBraces) },
		{ QStringLiteral("version"), 1 },
		{ QStringLiteral("metadata"), QJsonObject { { QStringLiteral("component"), QJsonObject { { QStringLiteral("type"), QStringLiteral("application") }, { QStringLiteral("name"), projectName } } } } },
		{ QStringLiteral("components"), components },
	};
	return QJsonDocument(doc).toJson(QJsonDocument::Indented);
}

QList<Package> fromCsproj(const QString &xml)
{
	QList<Package> result; QXmlStreamReader reader(xml);
	while (!reader.atEnd()) {
		reader.readNext();
		if (!reader.isStartElement() || (reader.name() != QLatin1String("PackageReference") && reader.name() != QLatin1String("PackageVersion"))) continue;
		const auto attributes = reader.attributes(); Package package;
		package.name = attributes.value(QLatin1String("Include")).toString();
		if (package.name.isEmpty()) package.name = attributes.value(QLatin1String("Update")).toString();
		package.version = attributes.value(QLatin1String("Version")).toString(); package.ecosystem = QStringLiteral("NuGet");
		while (!reader.atEnd()) { reader.readNext(); if (reader.isEndElement() && (reader.name() == QLatin1String("PackageReference") || reader.name() == QLatin1String("PackageVersion"))) break; if (reader.isStartElement() && reader.name() == QLatin1String("Version")) package.version = reader.readElementText(); }
		if (!package.name.isEmpty()) result << package;
	}
	return reader.hasError() ? QList<Package>() : result;
}
QStringList updateCommand(const Package &p)
{
	static const QRegularExpression name(QStringLiteral("^(?:@[A-Za-z0-9_.-]+/)?[A-Za-z0-9_][A-Za-z0-9_.-]*$"));
	static const QRegularExpression version(QStringLiteral("^[0-9][A-Za-z0-9_.+-]*$"));
	const bool go = p.ecosystem == QLatin1String("Go");
	const bool validName = go ? QRegularExpression(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_./~-]*$")).match(p.name).hasMatch() && !p.name.contains(QStringLiteral("..")) : name.match(p.name).hasMatch();
	if (!validName || !version.match(p.latest.startsWith(QLatin1Char('v')) ? p.latest.mid(1) : p.latest).hasMatch()) return {};
	if (p.ecosystem == QLatin1String("npm")) return {QStringLiteral("npm"),QStringLiteral("install"),p.name+QLatin1Char('@')+p.latest,p.dev?QStringLiteral("--save-dev"):QStringLiteral("--save")};
	if (p.ecosystem == QLatin1String("PyPI")) return {QStringLiteral("python3"),QStringLiteral("-m"),QStringLiteral("pip"),QStringLiteral("install"),QStringLiteral("--upgrade"),p.name+QStringLiteral("==")+p.latest};
	if (p.ecosystem == QLatin1String("crates.io")) return {QStringLiteral("cargo"),QStringLiteral("add"),p.name+QLatin1Char('@')+p.latest};
	if (p.ecosystem == QLatin1String("Go")) return {QStringLiteral("go"),QStringLiteral("get"),p.name+QLatin1Char('@')+(p.latest.startsWith(QLatin1Char('v'))?p.latest:QStringLiteral("v")+p.latest)};
	if (p.ecosystem == QLatin1String("NuGet")) return {QStringLiteral("dotnet"),QStringLiteral("add"),p.manifest,QStringLiteral("package"),p.name,QStringLiteral("--version"),p.latest};
	return {};
}

} // namespace Sbom
