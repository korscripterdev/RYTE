#pragma once

#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

// Known vulnerabilities in a project's dependencies: the exact versions come from the lock files
// (package-lock.json, pnpm-lock.yaml, yarn.lock, requirements.txt, poetry.lock, Pipfile.lock,
// Cargo.lock, go.sum, composer.lock) and are looked up on OSV.dev, which collects the GitHub,
// PyPI, RustSec, Go and other advisory databases. Only names and versions are sent.
namespace Dependencies {

struct Package
{
	QString ecosystem; // as OSV names it: npm, PyPI, crates.io, Go, Packagist
	QString name;
	QString version;
	QString file;      // the lock file it was read from
	int line = 0;      // 0-based, where it is in that file
	bool direct = false; // named in the manifest (package.json, pyproject.toml …), not only pulled in
};

// Every lock file in root (and in folders up to two levels down, for monorepos).
QStringList lockFiles(const QString &root);
QList<Package> parseLockFile(const QString &path);
QList<Package> parseLockText(const QString &fileName, const QString &text); // fileName picks the format

struct Vulnerability
{
	QString id;        // GHSA-…, PYSEC-…, RUSTSEC-…, GO-…
	QStringList aliases; // CVE-…
	QString summary;
	QString severity;  // critical, high, moderate, low, or empty when unknown
	QStringList fixedVersions; // for this package
	QString url;       // the advisory page
};
// One OSV vulnerability record, with the fixed versions of the named package.
Vulnerability parseVulnerability(const QJsonObject &osv, const QString &ecosystem, const QString &package);
int severityRank(const QString &severity); // critical 4 … low 1, unknown 0

struct Finding
{
	Package package;
	Vulnerability vulnerability;
};

class Checker : public QObject
{
	Q_OBJECT

public:
	explicit Checker(QObject *parent = nullptr);
	// Queries OSV for the packages (in batches) and the details of each vulnerability found.
	void check(const QList<Package> &packages, std::function<void(QList<Finding>, QString error)> done);

private:
	QNetworkAccessManager m_network;
};

} // namespace Dependencies
