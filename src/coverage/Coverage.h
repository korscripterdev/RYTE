#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// Line coverage of a project, read from a report the project's own tools wrote:
//   LCOV (.info): lcov, llvm-cov export -format=lcov, gcovr --lcov, Jest / c8 / nyc,
//                 cargo llvm-cov, and RYTE's own Python tracer
//   Cobertura XML: coverage.py / pytest-cov (coverage xml), gcovr --xml, .NET coverlet
//   Go: go test -coverprofile=coverage.out
struct FileCoverage {
	QString path;              // absolute when the file was found, else as the report names it
	QMap<int, qint64> lines;   // 1-based line -> times it ran (0: never)
	bool found = false;        // the file exists on this machine
	int covered() const;
	int total() const { return int(lines.size()); }
};

class Coverage
{
public:
	QList<FileCoverage> files; // sorted by path
	QString report;            // the file it was read from

	// Reads any of the formats above; relative names are looked up under root, the report's
	// folder and the source folders a Cobertura report lists.
	static bool load(const QString &reportPath, const QString &root, Coverage *out, QString *error);
	static bool parseLcov(const QString &text, const QStringList &dirs, Coverage *out);
	static bool parseCobertura(const QByteArray &xml, const QStringList &dirs, Coverage *out, QString *error);
	static bool parseGo(const QString &text, const QString &root, Coverage *out);
	// Report files the usual tools leave in a project, newest first.
	static QStringList findReports(const QString &root);

	const FileCoverage *file(const QString &path) const;
	void totals(int *covered, int *total) const;

	// RYTE's Python line tracer: python tracer.py <out.info> <root> run <script> [args…]
	// or python tracer.py <out.info> <root> module <name> [args…]. Writes LCOV.
	static QByteArray pythonTracer();

private:
	FileCoverage &entry(const QString &name, const QStringList &dirs);
	void finish();

	QHash<QString, int> m_index;
};
