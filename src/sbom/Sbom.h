#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// The packages a project depends on, read from its manifests: package.json (+ lock file and
// node_modules), requirements*.txt, pyproject.toml, Cargo.toml (+ Cargo.lock), go.mod,
// vcpkg.json and CMake FetchContent. The online part (licenses, newest versions, OSV
// vulnerabilities) is built and read here; SbomView sends the requests.
namespace Sbom {

struct Package
{
	QString name;
	QString version;   // resolved when a lock file says so, else what the manifest asks for
	QString ecosystem; // npm, PyPI, crates.io, Go, vcpkg, CMake (OSV's names where it has them)
	QString manifest;  // relative path of the file it came from
	QString license;
	QString latest;
	QStringList vulnerabilities; // OSV ids
	bool dev = false;
};

QList<Package> scan(const QString &root);

// Readers for single manifests (tests use them directly).
QList<Package> fromPackageJson(const QByteArray &json, const QByteArray &lock);
QList<Package> fromRequirements(const QString &text);
QList<Package> fromPyproject(const QString &text);
QList<Package> fromCargo(const QString &toml, const QString &lock);
QList<Package> fromGoMod(const QString &text);
QList<Package> fromVcpkg(const QByteArray &json);
QList<Package> fromCMake(const QString &text);

// The registry URL with the newest version and license, and how to read its answer.
QString registryUrl(const Package &p); // empty when the ecosystem has none
void readRegistry(Package &p, const QByteArray &answer);
// One OSV querybatch body for all packages that have a version, and its answer.
QByteArray osvQuery(const QList<Package> &packages, QList<int> *indexes);
void readOsv(QList<Package> &packages, const QList<int> &indexes, const QByteArray &answer);

bool outdated(const Package &p);
QList<Package> fromCsproj(const QString &xml);
QStringList updateCommand(const Package &package);
// CycloneDX 1.5 JSON.
QByteArray cycloneDx(const QList<Package> &packages, const QString &projectName);

} // namespace Sbom
