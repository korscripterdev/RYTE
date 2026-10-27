#include "project/ProjectScripts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace ProjectScripts {

namespace {

QString readText(const QString &path)
{
	QFile f(path);
	return f.size() < 2 * 1024 * 1024 && f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString packageRunner(const QString &dir)
{
	// The package manager whose lock file is here (or in a parent, for workspaces).
	for (QDir d(dir); ; ) {
		if (d.exists(QStringLiteral("pnpm-lock.yaml"))) {
			return QStringLiteral("pnpm run");
		}
		if (d.exists(QStringLiteral("yarn.lock"))) {
			return QStringLiteral("yarn run");
		}
		if (d.exists(QStringLiteral("bun.lockb")) || d.exists(QStringLiteral("bun.lock"))) {
			return QStringLiteral("bun run");
		}
		if (d.exists(QStringLiteral("package-lock.json")) || !d.cdUp() || d.isRoot()) {
			return QStringLiteral("npm run");
		}
	}
}

void scan(const QString &dir, const QString &root, QList<Script> &out)
{
	const QString rel = QDir(root).relativeFilePath(dir);
	const QString where = rel == QLatin1String(".") ? QString() : rel + QStringLiteral(" · ");
	const auto add = [&](const QString &group, const QString &name, const QString &command, const QString &detail, const QString &manifest) {
		out << Script { group, name, command, dir, where + detail, manifest };
	};
	// package.json
	if (const QString path = QDir(dir).filePath(QStringLiteral("package.json")); QFileInfo::exists(path)) {
		const QJsonObject scripts = QJsonDocument::fromJson(readText(path).toUtf8()).object().value(QStringLiteral("scripts")).toObject();
		const QString runner = packageRunner(dir);
		for (auto it = scripts.constBegin(); it != scripts.constEnd(); ++it) {
			add(QStringLiteral("npm"), it.key(), runner + QLatin1Char(' ') + it.key(), it.value().toString(), path);
		}
	}
	// Makefile targets (not pattern rules, variables or special targets).
	for (const QString &name : { QStringLiteral("Makefile"), QStringLiteral("makefile"), QStringLiteral("GNUmakefile") }) {
		const QString path = QDir(dir).filePath(name);
		if (!QFileInfo::exists(path)) {
			continue;
		}
		static const QRegularExpression target(QStringLiteral("^([A-Za-z0-9][A-Za-z0-9_./-]*)\\s*:(?![=:])"), QRegularExpression::MultilineOption);
		QStringList seen;
		auto it = target.globalMatch(readText(path));
		while (it.hasNext()) {
			const QString t = it.next().captured(1);
			if (!seen.contains(t) && !t.contains(QLatin1Char('%'))) {
				seen << t;
				add(QStringLiteral("make"), t, QStringLiteral("make ") + t, QString(), path);
			}
		}
		break;
	}
	// justfile recipes
	for (const QString &name : { QStringLiteral("justfile"), QStringLiteral("Justfile"), QStringLiteral(".justfile") }) {
		const QString path = QDir(dir).filePath(name);
		if (!QFileInfo::exists(path)) {
			continue;
		}
		static const QRegularExpression recipe(QStringLiteral("^@?([A-Za-z0-9_-]+)(?:\\s+[^:=\\n]*)?:(?!=)"), QRegularExpression::MultilineOption);
		auto it = recipe.globalMatch(readText(path));
		while (it.hasNext()) {
			const QString r = it.next().captured(1);
			add(QStringLiteral("just"), r, QStringLiteral("just ") + r, QString(), path);
		}
		break;
	}
	// Taskfile.yml (go-task): the keys under "tasks:".
	for (const QString &name : { QStringLiteral("Taskfile.yml"), QStringLiteral("Taskfile.yaml") }) {
		const QString path = QDir(dir).filePath(name);
		if (!QFileInfo::exists(path)) {
			continue;
		}
		bool inTasks = false;
		int indent = -1;
		for (const QString &line : readText(path).split(QLatin1Char('\n'))) {
			if (line.startsWith(QLatin1String("tasks:"))) {
				inTasks = true;
				continue;
			}
			if (!inTasks || line.trimmed().isEmpty() || line.trimmed().startsWith(QLatin1Char('#'))) {
				continue;
			}
			const int lead = int(line.indexOf(line.trimmed()));
			if (lead == 0) {
				break; // the next top-level key
			}
			if (indent < 0) {
				indent = lead;
			}
			if (lead == indent && line.trimmed().endsWith(QLatin1Char(':'))) {
				const QString task = line.trimmed().chopped(1).remove(QLatin1Char('"')).remove(QLatin1Char('\''));
				add(QStringLiteral("task"), task, QStringLiteral("task ") + task, QString(), path);
			}
		}
		break;
	}
	// composer.json scripts
	if (const QString path = QDir(dir).filePath(QStringLiteral("composer.json")); QFileInfo::exists(path)) {
		const QJsonObject scripts = QJsonDocument::fromJson(readText(path).toUtf8()).object().value(QStringLiteral("scripts")).toObject();
		for (auto it = scripts.constBegin(); it != scripts.constEnd(); ++it) {
			add(QStringLiteral("composer"), it.key(), QStringLiteral("composer run-script ") + it.key(),
				it.value().isString() ? it.value().toString() : QString(), path);
		}
	}
	// deno.json(c) tasks
	for (const QString &name : { QStringLiteral("deno.json"), QStringLiteral("deno.jsonc") }) {
		const QString path = QDir(dir).filePath(name);
		if (!QFileInfo::exists(path)) {
			continue;
		}
		QString text = readText(path);
		text.remove(QRegularExpression(QStringLiteral("^\\s*//.*$"), QRegularExpression::MultilineOption));
		const QJsonObject tasks = QJsonDocument::fromJson(text.toUtf8()).object().value(QStringLiteral("tasks")).toObject();
		for (auto it = tasks.constBegin(); it != tasks.constEnd(); ++it) {
			add(QStringLiteral("deno"), it.key(), QStringLiteral("deno task ") + it.key(),
				it.value().isString() ? it.value().toString() : it.value().toObject().value(QStringLiteral("command")).toString(), path);
		}
		break;
	}
	// Cargo and Go: the commands everyone runs.
	if (const QString path = QDir(dir).filePath(QStringLiteral("Cargo.toml")); QFileInfo::exists(path)) {
		for (const QString &c : { QStringLiteral("build"), QStringLiteral("run"), QStringLiteral("test"), QStringLiteral("check"), QStringLiteral("clippy"),
				 QStringLiteral("fmt"), QStringLiteral("doc --open"), QStringLiteral("build --release") }) {
			add(QStringLiteral("cargo"), c, QStringLiteral("cargo ") + c, QString(), path);
		}
	}
	if (const QString path = QDir(dir).filePath(QStringLiteral("go.mod")); QFileInfo::exists(path)) {
		for (const QString &c : { QStringLiteral("build ./..."), QStringLiteral("run ."), QStringLiteral("test ./..."), QStringLiteral("vet ./..."),
				 QStringLiteral("mod tidy"), QStringLiteral("generate ./...") }) {
			add(QStringLiteral("go"), c, QStringLiteral("go ") + c, QString(), path);
		}
	}
}

} // namespace

QList<Script> find(const QString &root)
{
	QList<Script> out;
	if (root.isEmpty() || !QDir(root).exists()) {
		return out;
	}
	static const QStringList skipped = { QStringLiteral("node_modules"), QStringLiteral(".git"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("target"), QStringLiteral("vendor"), QStringLiteral(".venv"), QStringLiteral("venv") };
	scan(root, root, out);
	// Packages of a monorepo: up to two levels below.
	const QFileInfoList first = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const QFileInfo &a : first) {
		if (skipped.contains(a.fileName()) || a.fileName().startsWith(QLatin1Char('.'))) {
			continue;
		}
		scan(a.absoluteFilePath(), root, out);
		for (const QFileInfo &b : QDir(a.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			if (!skipped.contains(b.fileName()) && !b.fileName().startsWith(QLatin1Char('.'))) {
				scan(b.absoluteFilePath(), root, out);
			}
		}
	}
	return out;
}

QStringList manifests(const QString &root)
{
	QStringList files;
	for (const Script &s : find(root)) {
		if (!files.contains(s.manifest)) {
			files << s.manifest;
		}
	}
	return files;
}

} // namespace ProjectScripts
