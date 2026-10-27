#include "security/Dependencies.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <memory>

namespace Dependencies {

namespace {

const QStringList kLockNames { QStringLiteral("package-lock.json"), QStringLiteral("npm-shrinkwrap.json"), QStringLiteral("pnpm-lock.yaml"),
	QStringLiteral("yarn.lock"), QStringLiteral("requirements.txt"), QStringLiteral("poetry.lock"), QStringLiteral("Pipfile.lock"),
	QStringLiteral("Cargo.lock"), QStringLiteral("go.sum"), QStringLiteral("composer.lock") };

QString readFile(const QString &path)
{
	QFile f(path);
	return f.size() < 64 * 1024 * 1024 && f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// Line of the first occurrence of needle, 0 when it is not there.
int lineOf(const QString &text, const QString &needle, qsizetype from = 0)
{
	const qsizetype at = text.indexOf(needle, from);
	return at < 0 ? 0 : int(QStringView(text).left(at).count(QLatin1Char('\n')));
}

// "name@1.2.3" / "@scope/name@1.2.3": the @ that separates the version is the last one that is
// not the first character.
QPair<QString, QString> splitAt(const QString &spec)
{
	const qsizetype at = spec.lastIndexOf(QLatin1Char('@'));
	if (at <= 0) {
		return { spec, QString() };
	}
	return { spec.left(at), spec.mid(at + 1) };
}

QSet<QString> manifestNames(const QString &dir, const QString &ecosystem)
{
	QSet<QString> names;
	if (ecosystem == QLatin1String("npm")) {
		const QJsonObject pkg = QJsonDocument::fromJson(readFile(dir + QStringLiteral("/package.json")).toUtf8()).object();
		for (const char *key : { "dependencies", "devDependencies", "optionalDependencies", "peerDependencies" }) {
			for (const QString &n : pkg.value(QString::fromLatin1(key)).toObject().keys()) {
				names.insert(n);
			}
		}
	} else if (ecosystem == QLatin1String("crates.io") || ecosystem == QLatin1String("PyPI")) {
		// [dependencies] / [tool.poetry.dependencies] / [project] dependencies = ["name>=1"]
		const QString toml = readFile(dir + (ecosystem == QLatin1String("PyPI") ? QStringLiteral("/pyproject.toml") : QStringLiteral("/Cargo.toml")));
		static const QRegularExpression section(QStringLiteral("^\\[([^\\]]+)\\]"), QRegularExpression::MultilineOption);
		static const QRegularExpression key(QStringLiteral("^\\s*([A-Za-z0-9_.-]+)\\s*="));
		static const QRegularExpression listed(QStringLiteral("[\"']([A-Za-z0-9_.-]+)"));
		QString current;
		for (const QString &line : toml.split(QLatin1Char('\n'))) {
			if (const QRegularExpressionMatch m = section.match(line); m.hasMatch()) {
				current = m.captured(1);
				continue;
			}
			if (current.endsWith(QLatin1String("dependencies"))) {
				if (const QRegularExpressionMatch m = key.match(line); m.hasMatch() && m.captured(1) != QLatin1String("python")) {
					names.insert(m.captured(1).toLower());
				}
			} else if (current == QLatin1String("project") && line.contains(QLatin1Char('"'))) {
				auto it = listed.globalMatch(line);
				while (it.hasNext()) {
					names.insert(it.next().captured(1).toLower());
				}
			}
		}
	} else if (ecosystem == QLatin1String("Go")) {
		static const QRegularExpression require(QStringLiteral("^\\s*(?:require\\s+)?([a-z0-9.-]+\\.[a-z]+/[^\\s]+)\\s+v[^\\s]+\\s*$"));
		for (const QString &line : readFile(dir + QStringLiteral("/go.mod")).split(QLatin1Char('\n'))) {
			if (const QRegularExpressionMatch m = require.match(line); m.hasMatch()) {
				names.insert(m.captured(1)); // "// indirect" lines don't match the $ after the version
			}
		}
	}
	return names;
}

QString cleanVersion(QString v)
{
	v = v.trimmed();
	if (v.startsWith(QLatin1String("=="))) {
		v = v.mid(2);
	}
	if (v.startsWith(QLatin1Char('v')) && v.size() > 1 && v.at(1).isDigit()) {
		v = v.mid(1);
	}
	return v.section(QLatin1Char('+'), 0, 0); // go: +incompatible
}

} // namespace

QStringList lockFiles(const QString &root)
{
	QStringList out;
	static const QStringList skipped = { QStringLiteral("node_modules"), QStringLiteral(".git"), QStringLiteral("vendor"), QStringLiteral("target"),
		QStringLiteral("build"), QStringLiteral("dist"), QStringLiteral(".venv"), QStringLiteral("venv") };
	const auto scanDir = [&out](const QString &dir) {
		for (const QString &name : kLockNames) {
			if (QFileInfo::exists(dir + QLatin1Char('/') + name)) {
				out << QDir::cleanPath(dir + QLatin1Char('/') + name);
			}
		}
	};
	if (root.isEmpty()) {
		return out;
	}
	scanDir(root);
	for (const QFileInfo &a : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		if (skipped.contains(a.fileName()) || a.fileName().startsWith(QLatin1Char('.'))) {
			continue;
		}
		scanDir(a.absoluteFilePath());
		for (const QFileInfo &b : QDir(a.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			if (!skipped.contains(b.fileName()) && !b.fileName().startsWith(QLatin1Char('.'))) {
				scanDir(b.absoluteFilePath());
			}
		}
	}
	return out;
}

QList<Package> parseLockFile(const QString &path)
{
	QList<Package> packages = parseLockText(QFileInfo(path).fileName(), readFile(path));
	if (packages.isEmpty()) {
		return packages;
	}
	const QSet<QString> direct = manifestNames(QFileInfo(path).absolutePath(), packages.first().ecosystem);
	for (Package &p : packages) {
		p.file = path;
		p.direct = p.direct || direct.contains(p.ecosystem == QLatin1String("npm") || p.ecosystem == QLatin1String("Go") ? p.name : p.name.toLower());
	}
	return packages;
}

QList<Package> parseLockText(const QString &fileName, const QString &text)
{
	QList<Package> out;
	QSet<QString> seen;
	const auto add = [&](const QString &ecosystem, const QString &name, const QString &version, int line, bool direct = false) {
		const QString v = cleanVersion(version);
		if (name.isEmpty() || v.isEmpty() || seen.contains(name + QLatin1Char('@') + v)) {
			return;
		}
		seen.insert(name + QLatin1Char('@') + v);
		out << Package { ecosystem, name, v, QString(), line, direct };
	};
	if (fileName == QLatin1String("package-lock.json") || fileName == QLatin1String("npm-shrinkwrap.json")) {
		const QJsonObject root = QJsonDocument::fromJson(text.toUtf8()).object();
		const QJsonObject packages = root.value(QStringLiteral("packages")).toObject();
		if (!packages.isEmpty()) { // lockfileVersion 2 and 3
			for (auto it = packages.constBegin(); it != packages.constEnd(); ++it) {
				const qsizetype at = it.key().lastIndexOf(QLatin1String("node_modules/"));
				if (at < 0 || it.value().toObject().value(QStringLiteral("link")).toBool()) {
					continue;
				}
				add(QStringLiteral("npm"), it.key().mid(at + 13), it.value().toObject().value(QStringLiteral("version")).toString(),
					lineOf(text, QLatin1Char('"') + it.key() + QLatin1Char('"')));
			}
		} else { // lockfileVersion 1: nested "dependencies"
			std::function<void(const QJsonObject &)> walk = [&](const QJsonObject &deps) {
				for (auto it = deps.constBegin(); it != deps.constEnd(); ++it) {
					const QJsonObject d = it.value().toObject();
					add(QStringLiteral("npm"), it.key(), d.value(QStringLiteral("version")).toString(), lineOf(text, QLatin1Char('"') + it.key() + QStringLiteral("\": {")));
					walk(d.value(QStringLiteral("dependencies")).toObject());
				}
			};
			walk(root.value(QStringLiteral("dependencies")).toObject());
		}
	} else if (fileName == QLatin1String("pnpm-lock.yaml")) {
		// packages:
		//   /name@1.2.3:            (v6)    /name/1.2.3:  (v5)    name@1.2.3: / '@s/n@1.2.3':  (v9)
		const QStringList lines = text.split(QLatin1Char('\n'));
		bool inPackages = false;
		static const QRegularExpression entry(QStringLiteral("^  ['\"]?/?([^'\"\\s]+?)(?:\\([^)]*\\))*['\"]?:\\s*$"));
		for (int i = 0; i < lines.size(); ++i) {
			const QString &l = lines.at(i);
			if (!l.startsWith(QLatin1Char(' ')) && !l.trimmed().isEmpty()) {
				inPackages = l.startsWith(QLatin1String("packages:")) || l.startsWith(QLatin1String("snapshots:"));
				continue;
			}
			const QRegularExpressionMatch m = entry.match(l);
			if (!inPackages || !m.hasMatch()) {
				continue;
			}
			const QString spec = m.captured(1);
			QPair<QString, QString> nv = splitAt(spec);
			if (nv.second.isEmpty()) { // v5: name/1.2.3
				const qsizetype slash = spec.lastIndexOf(QLatin1Char('/'));
				nv = { spec.left(slash), spec.mid(slash + 1) };
			}
			add(QStringLiteral("npm"), nv.first, nv.second, i);
		}
	} else if (fileName == QLatin1String("yarn.lock")) {
		// "a@^1.0.0", a@^1.2:       then    version "1.2.3"   (classic)  /  version: 1.2.3  (berry)
		const QStringList lines = text.split(QLatin1Char('\n'));
		QString name;
		int line = 0;
		static const QRegularExpression version(QStringLiteral("^\\s+version:?\\s+\"?([^\"\\s]+)\"?"));
		for (int i = 0; i < lines.size(); ++i) {
			const QString &l = lines.at(i);
			if (!l.isEmpty() && !l.startsWith(QLatin1Char(' ')) && !l.startsWith(QLatin1Char('#')) && l.endsWith(QLatin1Char(':'))) {
				QString first = l.section(QLatin1Char(','), 0, 0).trimmed();
				first.remove(QLatin1Char('"'));
				if (first.endsWith(QLatin1Char(':'))) {
					first.chop(1);
				}
				name = splitAt(first).first; // "@s/n@^1" and berry's "@s/n@npm:^1" both split at the last @
				line = i;
				continue;
			}
			if (const QRegularExpressionMatch m = version.match(l); m.hasMatch() && !name.isEmpty()) {
				if (name != QLatin1String("__metadata")) {
					add(QStringLiteral("npm"), name, m.captured(1), line);
				}
				name.clear();
			}
		}
	} else if (fileName == QLatin1String("requirements.txt")) {
		static const QRegularExpression pinned(QStringLiteral("^\\s*([A-Za-z0-9_.-]+)(?:\\[[^\\]]*\\])?\\s*==\\s*([^\\s;#]+)"));
		const QStringList lines = text.split(QLatin1Char('\n'));
		for (int i = 0; i < lines.size(); ++i) {
			if (const QRegularExpressionMatch m = pinned.match(lines.at(i)); m.hasMatch()) {
				add(QStringLiteral("PyPI"), m.captured(1).toLower(), m.captured(2), i, true);
			}
		}
	} else if (fileName == QLatin1String("poetry.lock") || fileName == QLatin1String("Cargo.lock")) {
		// [[package]] blocks of name = "…", version = "…" (Cargo: and source = "registry+…").
		const bool cargo = fileName == QLatin1String("Cargo.lock");
		static const QRegularExpression field(QStringLiteral("^(name|version|source)\\s*=\\s*\"([^\"]*)\""));
		const QStringList lines = text.split(QLatin1Char('\n'));
		QString name;
		QString version;
		QString source;
		int line = 0;
		const auto flush = [&] {
			// Cargo: crates without a registry source are the workspace's own and not on crates.io.
			if (!cargo || source.startsWith(QLatin1String("registry+"))) {
				add(cargo ? QStringLiteral("crates.io") : QStringLiteral("PyPI"), cargo ? name : name.toLower(), version, line);
			}
			name.clear();
			version.clear();
			source.clear();
		};
		for (int i = 0; i < lines.size(); ++i) {
			const QString l = lines.at(i).trimmed();
			if (l == QLatin1String("[[package]]")) {
				flush();
				line = i;
			} else if (l.startsWith(QLatin1Char('['))) {
				continue; // [package.dependencies] and the like
			} else if (const QRegularExpressionMatch m = field.match(l); m.hasMatch()) {
				QString &target = m.captured(1) == QLatin1String("name") ? name : m.captured(1) == QLatin1String("version") ? version : source;
				if (target.isEmpty()) {
					target = m.captured(2);
				}
			}
		}
		flush();
	} else if (fileName == QLatin1String("Pipfile.lock")) {
		const QJsonObject root = QJsonDocument::fromJson(text.toUtf8()).object();
		for (const char *group : { "default", "develop" }) {
			const QJsonObject deps = root.value(QString::fromLatin1(group)).toObject();
			for (auto it = deps.constBegin(); it != deps.constEnd(); ++it) {
				add(QStringLiteral("PyPI"), it.key().toLower(), it.value().toObject().value(QStringLiteral("version")).toString(), lineOf(text, QLatin1Char('"') + it.key() + QLatin1Char('"')));
			}
		}
	} else if (fileName == QLatin1String("go.sum")) {
		const QStringList lines = text.split(QLatin1Char('\n'));
		for (int i = 0; i < lines.size(); ++i) {
			const QStringList parts = lines.at(i).split(QLatin1Char(' '), Qt::SkipEmptyParts);
			if (parts.size() >= 2 && !parts.at(1).endsWith(QLatin1String("/go.mod"))) {
				add(QStringLiteral("Go"), parts.at(0), parts.at(1), i);
			}
		}
	} else if (fileName == QLatin1String("composer.lock")) {
		const QJsonObject root = QJsonDocument::fromJson(text.toUtf8()).object();
		for (const char *group : { "packages", "packages-dev" }) {
			for (const QJsonValue &v : root.value(QString::fromLatin1(group)).toArray()) {
				const QString name = v.toObject().value(QStringLiteral("name")).toString();
				add(QStringLiteral("Packagist"), name, v.toObject().value(QStringLiteral("version")).toString(), lineOf(text, QStringLiteral("\"name\": \"%1\"").arg(name)));
			}
		}
	}
	return out;
}

int severityRank(const QString &severity)
{
	const QString s = severity.toLower();
	return s == QLatin1String("critical") ? 4 : s == QLatin1String("high") ? 3 : (s == QLatin1String("moderate") || s == QLatin1String("medium")) ? 2
		: s == QLatin1String("low")                                                                                                       ? 1
																																		   : 0;
}

Vulnerability parseVulnerability(const QJsonObject &osv, const QString &ecosystem, const QString &package)
{
	Vulnerability v;
	v.id = osv.value(QStringLiteral("id")).toString();
	for (const QJsonValue &a : osv.value(QStringLiteral("aliases")).toArray()) {
		v.aliases << a.toString();
	}
	v.summary = osv.value(QStringLiteral("summary")).toString();
	if (v.summary.isEmpty()) {
		v.summary = osv.value(QStringLiteral("details")).toString().section(QLatin1Char('\n'), 0, 0).left(200);
	}
	v.severity = osv.value(QStringLiteral("database_specific")).toObject().value(QStringLiteral("severity")).toString().toLower();
	for (const QJsonValue &a : osv.value(QStringLiteral("affected")).toArray()) {
		const QJsonObject affected = a.toObject();
		const QJsonObject pkg = affected.value(QStringLiteral("package")).toObject();
		if (pkg.value(QStringLiteral("ecosystem")).toString() != ecosystem || pkg.value(QStringLiteral("name")).toString().compare(package, Qt::CaseInsensitive) != 0) {
			continue;
		}
		if (v.severity.isEmpty()) {
			v.severity = affected.value(QStringLiteral("ecosystem_specific")).toObject().value(QStringLiteral("severity")).toString().toLower();
		}
		for (const QJsonValue &r : affected.value(QStringLiteral("ranges")).toArray()) {
			for (const QJsonValue &e : r.toObject().value(QStringLiteral("events")).toArray()) {
				const QString fixed = e.toObject().value(QStringLiteral("fixed")).toString();
				if (!fixed.isEmpty() && !v.fixedVersions.contains(fixed)) {
					v.fixedVersions << fixed;
				}
			}
		}
	}
	if (severityRank(v.severity) == 0) {
		v.severity.clear();
	}
	for (const QJsonValue &r : osv.value(QStringLiteral("references")).toArray()) {
		if (r.toObject().value(QStringLiteral("type")).toString() == QLatin1String("ADVISORY")) {
			v.url = r.toObject().value(QStringLiteral("url")).toString();
			break;
		}
	}
	if (v.url.isEmpty()) {
		v.url = QStringLiteral("https://osv.dev/vulnerability/") + v.id;
	}
	return v;
}

Checker::Checker(QObject *parent)
	: QObject(parent)
{
}

void Checker::check(const QList<Package> &packages, std::function<void(QList<Finding>, QString)> done)
{
	if (packages.isEmpty()) {
		done({}, QString());
		return;
	}
	// One batch request for every package, then one request per distinct vulnerability.
	struct State
	{
		QList<Package> packages;
		QList<QStringList> ids; // per package
		int pendingBatches = 0;
		int pendingDetails = 0;
		QHash<QString, QJsonObject> details;
		QString error;
		std::function<void(QList<Finding>, QString)> done;
	};
	auto state = std::make_shared<State>();
	state->packages = packages;
	state->ids.resize(packages.size());
	state->done = done;
	const auto finish = [state] {
		QList<Finding> out;
		for (int i = 0; i < state->packages.size(); ++i) {
			const Package &p = state->packages.at(i);
			for (const QString &id : state->ids.at(i)) {
				if (state->details.contains(id)) {
					out << Finding { p, parseVulnerability(state->details.value(id), p.ecosystem, p.name) };
				}
			}
		}
		std::sort(out.begin(), out.end(), [](const Finding &a, const Finding &b) {
			return severityRank(a.vulnerability.severity) > severityRank(b.vulnerability.severity);
		});
		state->done(out, state->error);
	};
	const auto fetchDetails = [this, state, finish] {
		QSet<QString> unique;
		for (const QStringList &ids : std::as_const(state->ids)) {
			for (const QString &id : ids) {
				unique.insert(id);
			}
		}
		if (unique.isEmpty()) {
			finish();
			return;
		}
		state->pendingDetails = int(qMin<qsizetype>(unique.size(), 300));
		int sent = 0;
		for (const QString &id : std::as_const(unique)) {
			if (sent++ >= 300) {
				break;
			}
			QNetworkRequest request(QUrl(QStringLiteral("https://api.osv.dev/v1/vulns/") + id));
			request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE"));
			QNetworkReply *reply = m_network.get(request);
			connect(reply, &QNetworkReply::finished, this, [reply, state, id, finish] {
				reply->deleteLater();
				if (reply->error() == QNetworkReply::NoError) {
					state->details.insert(id, QJsonDocument::fromJson(reply->readAll()).object());
				}
				if (--state->pendingDetails == 0) {
					finish();
				}
			});
		}
	};
	for (int from = 0; from < packages.size(); from += 1000) {
		QJsonArray queries;
		for (int i = from; i < qMin(from + 1000, int(packages.size())); ++i) {
			const Package &p = packages.at(i);
			queries.append(QJsonObject { { "package", QJsonObject { { "ecosystem", p.ecosystem }, { "name", p.name } } }, { "version", p.version } });
		}
		QNetworkRequest request(QUrl(QStringLiteral("https://api.osv.dev/v1/querybatch")));
		request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
		request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE"));
		++state->pendingBatches;
		QNetworkReply *reply = m_network.post(request, QJsonDocument(QJsonObject { { "queries", queries } }).toJson(QJsonDocument::Compact));
		connect(reply, &QNetworkReply::finished, this, [reply, state, from, fetchDetails] {
			reply->deleteLater();
			if (reply->error() != QNetworkReply::NoError) {
				state->error = reply->errorString();
			} else {
				const QJsonArray results = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("results")).toArray();
				for (int i = 0; i < results.size() && from + i < state->ids.size(); ++i) {
					for (const QJsonValue &v : results.at(i).toObject().value(QStringLiteral("vulns")).toArray()) {
						state->ids[from + i] << v.toObject().value(QStringLiteral("id")).toString();
					}
				}
			}
			if (--state->pendingBatches == 0) {
				fetchDetails();
			}
		});
	}
}

} // namespace Dependencies
