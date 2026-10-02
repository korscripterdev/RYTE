#include "core/Tasks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>

namespace Tasks {

namespace {

// tasks.json is JSON with comments and trailing commas (JSONC).
QByteArray stripJsonc(const QByteArray &in)
{
	QByteArray out;
	out.reserve(in.size());
	bool string = false;
	for (int i = 0; i < in.size(); ++i) {
		const char c = in[i];
		if (string) {
			out += c;
			if (c == '\\' && i + 1 < in.size()) {
				out += in[++i];
			} else if (c == '"') {
				string = false;
			}
			continue;
		}
		if (c == '"') {
			string = true;
			out += c;
		} else if (c == '/' && i + 1 < in.size() && in[i + 1] == '/') {
			while (i < in.size() && in[i] != '\n') {
				++i;
			}
			out += '\n';
		} else if (c == '/' && i + 1 < in.size() && in[i + 1] == '*') {
			i += 2;
			while (i + 1 < in.size() && !(in[i] == '*' && in[i + 1] == '/')) {
				++i;
			}
			++i;
		} else {
			out += c;
		}
	}
	// Trailing commas before } or ].
	static const QRegularExpression trailing(QStringLiteral(",(\\s*[}\\]])"));
	return QString::fromUtf8(out).replace(trailing, QStringLiteral("\\1")).toUtf8();
}

QString osKey()
{
#if defined(Q_OS_WIN)
	return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
	return QStringLiteral("osx");
#else
	return QStringLiteral("linux");
#endif
}

QStringList stringList(const QJsonValue &v)
{
	QStringList out;
	if (v.isString()) {
		out << v.toString();
	} else {
		for (const QJsonValue &item : v.toArray()) {
			// Args may be { "value": "...", "quoting": ... } objects.
			out << (item.isObject() ? item.toObject().value(QStringLiteral("value")).toString() : item.toString());
		}
	}
	return out;
}

void apply(Task &task, const QJsonObject &o)
{
	if (o.contains(QStringLiteral("label"))) {
		task.label = o.value(QStringLiteral("label")).toString();
	}
	if (o.contains(QStringLiteral("type"))) {
		task.type = o.value(QStringLiteral("type")).toString();
	}
	if (o.contains(QStringLiteral("command"))) {
		const QJsonValue c = o.value(QStringLiteral("command"));
		task.command = c.isObject() ? c.toObject().value(QStringLiteral("value")).toString() : c.toString();
	}
	if (o.contains(QStringLiteral("args"))) {
		task.args = stringList(o.value(QStringLiteral("args")));
	}
	const QJsonObject options = o.value(QStringLiteral("options")).toObject();
	if (options.contains(QStringLiteral("cwd"))) {
		task.cwd = options.value(QStringLiteral("cwd")).toString();
	}
	const QJsonObject env = options.value(QStringLiteral("env")).toObject();
	for (auto it = env.constBegin(); it != env.constEnd(); ++it) {
		task.env.insert(it.key(), it.value().toString());
	}
	if (o.contains(QStringLiteral("group"))) {
		const QJsonValue g = o.value(QStringLiteral("group"));
		if (g.isString()) {
			task.group = g.toString();
		} else {
			task.group = g.toObject().value(QStringLiteral("kind")).toString();
			task.isDefault = g.toObject().value(QStringLiteral("isDefault")).toBool();
		}
	}
	if (o.contains(QStringLiteral("dependsOn"))) {
		task.dependsOn = stringList(o.value(QStringLiteral("dependsOn")));
	}
	if (o.contains(QStringLiteral("dependsOrder"))) {
		task.parallel = o.value(QStringLiteral("dependsOrder")).toString() == QLatin1String("parallel");
	}
	if (o.contains(QStringLiteral("detail"))) {
		task.detail = o.value(QStringLiteral("detail")).toString();
	}
	if (o.contains(QStringLiteral("problemMatcher"))) {
		task.problemMatcher = o.value(QStringLiteral("problemMatcher"));
	}
}

QString quoteArg(const QString &arg)
{
	if (arg.isEmpty()) {
		return QStringLiteral("\"\"");
	}
	if (!arg.contains(QLatin1Char(' ')) && !arg.contains(QLatin1Char('\t')) && !arg.contains(QLatin1Char('"'))) {
		return arg;
	}
	QString escaped = arg;
	escaped.replace(QLatin1Char('"'), QLatin1String("\\\""));
	return QLatin1Char('"') + escaped + QLatin1Char('"');
}

void collect(const QList<Task> &tasks, const Task &task, QList<const Task *> &order, QStringList &visiting)
{
	if (visiting.contains(task.label)) {
		return; // a cycle; run each task once
	}
	visiting << task.label;
	for (const QString &dep : task.dependsOn) {
		if (const Task *d = find(tasks, dep)) {
			collect(tasks, *d, order, visiting);
		}
	}
	if (!order.contains(&task)) {
		order << &task;
	}
}

} // namespace

QString filePath(const QString &root)
{
	const QString vscode = root + QStringLiteral("/.vscode/tasks.json");
	const QString ryte = root + QStringLiteral("/.ryte/tasks.json");
	return QFileInfo::exists(ryte) && !QFileInfo::exists(vscode) ? ryte : vscode;
}

QList<Task> load(const QString &root, QString *error)
{
	QList<Task> tasks;
	QFile f(filePath(root));
	if (root.isEmpty() || !f.open(QIODevice::ReadOnly)) {
		return tasks;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(stripJsonc(f.readAll()), &parseError);
	if (doc.isNull()) {
		if (error) {
			*error = parseError.errorString();
		}
		return tasks;
	}
	const QJsonObject top = doc.object();
	// Options at the top level apply to every task.
	Task base;
	base.type = QStringLiteral("shell");
	apply(base, QJsonObject { { QStringLiteral("options"), top.value(QStringLiteral("options")) } });
	apply(base, top.value(osKey()).toObject());
	for (const QJsonValue &v : top.value(QStringLiteral("tasks")).toArray()) {
		const QJsonObject o = v.toObject();
		Task task = base;
		task.label.clear();
		apply(task, o);
		apply(task, o.value(osKey()).toObject());
		if (task.label.isEmpty()) {
			task.label = task.command;
		}
		if (!task.label.isEmpty()) {
			tasks << task;
		}
	}
	return tasks;
}

const Task *find(const QList<Task> &tasks, const QString &label)
{
	for (const Task &t : tasks) {
		if (t.label == label) {
			return &t;
		}
	}
	return nullptr;
}

const Task *defaultTask(const QList<Task> &tasks, const QString &group)
{
	const Task *only = nullptr;
	int count = 0;
	for (const Task &t : tasks) {
		if (t.group == group) {
			if (t.isDefault) {
				return &t;
			}
			only = &t;
			++count;
		}
	}
	return count == 1 ? only : nullptr;
}

QString substitute(const QString &text, const Context &c)
{
	if (!text.contains(QLatin1String("${"))) {
		return text;
	}
	const QFileInfo file(c.file);
	QString out = text;
	const QList<QPair<QString, QString>> vars = {
		{ QStringLiteral("${workspaceFolder}"), QDir::toNativeSeparators(c.root) },
		{ QStringLiteral("${workspaceRoot}"), QDir::toNativeSeparators(c.root) },
		{ QStringLiteral("${workspaceFolderBasename}"), QFileInfo(c.root).fileName() },
		{ QStringLiteral("${file}"), QDir::toNativeSeparators(c.file) },
		{ QStringLiteral("${fileBasename}"), file.fileName() },
		{ QStringLiteral("${fileBasenameNoExtension}"), file.completeBaseName() },
		{ QStringLiteral("${fileDirname}"), QDir::toNativeSeparators(file.absolutePath()) },
		{ QStringLiteral("${fileExtname}"), file.suffix().isEmpty() ? QString() : QLatin1Char('.') + file.suffix() },
		{ QStringLiteral("${relativeFile}"), c.root.isEmpty() ? c.file : QDir::toNativeSeparators(QDir(c.root).relativeFilePath(c.file)) },
		{ QStringLiteral("${relativeFileDirname}"), c.root.isEmpty() ? file.absolutePath() : QDir::toNativeSeparators(QDir(c.root).relativeFilePath(file.absolutePath())) },
		{ QStringLiteral("${lineNumber}"), QString::number(c.line + 1) },
		{ QStringLiteral("${selectedText}"), c.selectedText },
		{ QStringLiteral("${cwd}"), QDir::toNativeSeparators(c.root) },
		{ QStringLiteral("${pathSeparator}"), QString(QDir::separator()) },
		{ QStringLiteral("${/}"), QString(QDir::separator()) },
	};
	for (const auto &v : vars) {
		out.replace(v.first, v.second);
	}
	static const QRegularExpression env(QStringLiteral("\\$\\{env:([^}]+)\\}"));
	QRegularExpressionMatch m;
	while ((m = env.match(out)).hasMatch()) {
		out.replace(m.capturedStart(), m.capturedLength(), QProcessEnvironment::systemEnvironment().value(m.captured(1)));
	}
	return out;
}

QList<QJsonValue> problemMatchers(const QList<Task> &tasks, const Task &task)
{
	QList<const Task *> order;
	QStringList visiting;
	collect(tasks, task, order, visiting);
	QList<QJsonValue> out;
	for (const Task *t : order) {
		if (!t->problemMatcher.isNull() && !t->problemMatcher.isUndefined()) {
			out << t->problemMatcher;
		}
	}
	return out;
}

QString commandLine(const QList<Task> &tasks, const Task &task, const Context &context, QString *cwd)
{
	QList<const Task *> order;
	QStringList visiting;
	collect(tasks, task, order, visiting);
	QStringList parts;
	for (const Task *t : order) {
		if (t->command.isEmpty()) {
			continue; // a task that only groups its dependencies
		}
		QString line = substitute(t->command, context);
		for (const QString &arg : t->args) {
			line += QLatin1Char(' ') + quoteArg(substitute(arg, context));
		}
		// Environment variables of the task, set for its command only.
		QStringList env;
		for (auto it = t->env.constBegin(); it != t->env.constEnd(); ++it) {
#ifdef Q_OS_WIN
			env << QStringLiteral("set \"%1=%2\"").arg(it.key(), substitute(it.value(), context));
#else
			env << QStringLiteral("%1=%2").arg(it.key(), quoteArg(substitute(it.value(), context)));
#endif
		}
		if (!env.isEmpty()) {
#ifdef Q_OS_WIN
			line = env.join(QStringLiteral(" && ")) + QStringLiteral(" && ") + line;
#else
			line = env.join(QLatin1Char(' ')) + QLatin1Char(' ') + line;
#endif
		}
		if (!t->cwd.isEmpty() && t != &task) {
			const QString dir = substitute(t->cwd, context);
#ifdef Q_OS_WIN
			line = QStringLiteral("pushd \"%1\" && %2 && popd").arg(QDir::toNativeSeparators(dir), line);
#else
			line = QStringLiteral("(cd %1 && %2)").arg(quoteArg(dir), line);
#endif
		}
		parts << line;
	}
	if (cwd) {
		*cwd = task.cwd.isEmpty() ? context.root : substitute(task.cwd, context);
	}
	// Dependencies run first; any failure stops the rest, like VS Code's sequence order.
	return parts.join(task.parallel ? QStringLiteral(" & ") : QStringLiteral(" && "));
}

QByteArray templateJson()
{
	return QByteArrayLiteral(R"({
	// See https://code.visualstudio.com/docs/editor/tasks for the format.
	// RYTE supports shell/process tasks, args, options.cwd/env, groups,
	// dependsOn and variables like ${workspaceFolder} and ${file}.
	"version": "2.0.0",
	"tasks": [
		{
			"label": "build",
			"type": "shell",
			"command": "echo",
			"args": ["Hello from tasks.json"],
			"group": { "kind": "build", "isDefault": true }
		}
	]
}
)");
}

} // namespace Tasks
