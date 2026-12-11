#include "docker/DevContainer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <functional>

namespace DevContainer {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("DevContainer", text);
}

// JSON with comments (// and /* */) and trailing commas, as devcontainer.json allows, made plain JSON.
QByteArray plainJson(const QByteArray &in)
{
	QByteArray out;
	out.reserve(in.size());
	bool string = false;
	for (qsizetype i = 0; i < in.size(); ++i) {
		const char c = in[i];
		const char next = i + 1 < in.size() ? in[i + 1] : '\0';
		if (string) {
			out += c;
			if (c == '\\' && i + 1 < in.size()) out += in[++i];
			else if (c == '"') string = false;
		} else if (c == '"') {
			string = true;
			out += c;
		} else if (c == '/' && next == '/') {
			while (i < in.size() && in[i] != '\n') ++i;
			out += '\n';
		} else if (c == '/' && next == '*') {
			i += 2;
			while (i + 1 < in.size() && !(in[i] == '*' && in[i + 1] == '/')) ++i;
			++i;
			out += ' ';
		} else if (c == ',') {
			qsizetype j = i + 1; // a comma before only space and a closing bracket goes
			while (j < in.size() && QChar::isSpace(uchar(in[j]))) ++j;
			if (j < in.size() && (in[j] == '}' || in[j] == ']')) continue;
			out += c;
		} else {
			out += c;
		}
	}
	return out;
}

QString hash(const QString &folder)
{
	return QString::fromLatin1(QCryptographicHash::hash(QDir::cleanPath(folder).toUtf8(), QCryptographicHash::Sha256).toHex().left(10));
}

QString slug(const QString &folder)
{
	QString s = QFileInfo(folder).fileName().toLower();
	s.replace(QRegularExpression(QStringLiteral("[^a-z0-9_.-]+")), QStringLiteral("-"));
	return s.left(40);
}

QString shellQuote(const QString &s)
{
	return QLatin1Char('\'') + QString(s).replace(QLatin1Char('\''), QLatin1String("'\\''")) + QLatin1Char('\'');
}

// A command given as a string (a shell line), an array (one program and its arguments) or an
// object (several commands, run one after another here).
QString shellLine(const QJsonValue &v)
{
	if (v.isString()) return v.toString();
	if (v.isArray()) {
		QStringList words;
		for (const QJsonValue &w : v.toArray()) words << shellQuote(w.toString());
		return words.join(QLatin1Char(' '));
	}
	if (v.isObject()) {
		QStringList lines;
		const QJsonObject o = v.toObject();
		for (auto it = o.begin(); it != o.end(); ++it) lines << shellLine(it.value());
		lines.removeAll(QString());
		return lines.join(QStringLiteral(" && "));
	}
	return {};
}

Pairs pairs(const QJsonValue &v, const std::function<QString(QString)> &expand)
{
	Pairs out;
	const QJsonObject o = v.toObject();
	for (auto it = o.begin(); it != o.end(); ++it) out.append({ it.key(), expand(it.value().toVariant().toString()) });
	return out;
}

} // namespace

QString configFile(const QString &folder)
{
	for (const QString &name : { QStringLiteral(".devcontainer/devcontainer.json"), QStringLiteral(".devcontainer.json") }) {
		const QString path = QDir(folder).filePath(name);
		if (QFileInfo(path).isFile()) return path;
	}
	return {};
}

bool parse(const QByteArray &text, const QString &folder, const QString &file, Config *out, QString *error)
{
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(plainJson(text), &parseError);
	if (!doc.isObject()) {
		*error = tr("%1 is not valid JSON: %2").arg(QFileInfo(file).fileName(), parseError.errorString());
		return false;
	}
	const QJsonObject o = doc.object();
	if (o.contains(QStringLiteral("dockerComposeFile"))) {
		*error = tr("Dev containers that use Docker Compose (dockerComposeFile) are not supported yet.");
		return false;
	}
	Config c;
	const QString root = QDir::cleanPath(folder);
	c.workspaceFolder = o.value(QStringLiteral("workspaceFolder")).toString();
	if (c.workspaceFolder.isEmpty()) c.workspaceFolder = QStringLiteral("/workspaces/") + QFileInfo(root).fileName();
	const auto expand = [&](QString s) {
		s.replace(QStringLiteral("${localWorkspaceFolder}"), root);
		s.replace(QStringLiteral("${localWorkspaceFolderBasename}"), QFileInfo(root).fileName());
		s.replace(QStringLiteral("${containerWorkspaceFolder}"), c.workspaceFolder);
		static const QRegularExpression localEnv(QStringLiteral("\\$\\{localEnv:([A-Za-z_][A-Za-z0-9_]*)(?::([^}]*))?\\}"));
		for (auto m = localEnv.match(s); m.hasMatch(); m = localEnv.match(s)) {
			const QString value = qEnvironmentVariable(m.captured(1).toUtf8().constData(), m.captured(2));
			s.replace(m.capturedStart(), m.capturedLength(), value);
		}
		return s;
	};
	c.workspaceFolder = expand(c.workspaceFolder);
	c.name = o.value(QStringLiteral("name")).toString();
	c.image = expand(o.value(QStringLiteral("image")).toString());
	const QJsonObject build = o.value(QStringLiteral("build")).toObject();
	QString dockerfile = build.value(QStringLiteral("dockerfile")).toString(o.value(QStringLiteral("dockerFile")).toString());
	if (!dockerfile.isEmpty()) {
		// Both are relative to the folder that holds devcontainer.json.
		const QDir base = QFileInfo(file).absoluteDir();
		c.dockerfile = QDir::cleanPath(base.absoluteFilePath(expand(dockerfile)));
		c.context = QDir::cleanPath(base.absoluteFilePath(expand(build.value(QStringLiteral("context")).toString(o.value(QStringLiteral("context")).toString(QStringLiteral("."))))));
		c.buildArgs = pairs(build.value(QStringLiteral("args")), expand);
	}
	if (c.image.isEmpty() && c.dockerfile.isEmpty()) {
		*error = tr("%1 names neither an image nor a Dockerfile.").arg(QFileInfo(file).fileName());
		return false;
	}
	c.remoteUser = o.value(QStringLiteral("remoteUser")).toString(o.value(QStringLiteral("containerUser")).toString());
	c.containerEnv = pairs(o.value(QStringLiteral("containerEnv")), expand);
	c.remoteEnv = pairs(o.value(QStringLiteral("remoteEnv")), expand);
	for (const QJsonValue &a : o.value(QStringLiteral("runArgs")).toArray()) c.runArgs << expand(a.toString());
	for (const QJsonValue &p : o.value(QStringLiteral("forwardPorts")).toArray()) {
		const QString port = p.isDouble() ? QString::number(p.toInt()) : p.toString();
		static const QRegularExpression number(QStringLiteral("^\\d{1,5}$"));
		if (number.match(port).hasMatch()) c.forwardPorts << port; // "service:port" belongs to Compose
	}
	c.postCreateCommand = expand(shellLine(o.value(QStringLiteral("postCreateCommand"))));
	c.overrideCommand = o.value(QStringLiteral("overrideCommand")).toBool(true);
	*out = c;
	return true;
}

QString containerName(const QString &folder)
{
	return QStringLiteral("ryte-%1-%2").arg(slug(folder), hash(folder));
}

QString imageTag(const QString &folder)
{
	return QStringLiteral("ryte-devcontainer-%1-%2").arg(slug(folder), hash(folder));
}

QStringList buildArguments(const Config &c, const QString &folder)
{
	QStringList a { QStringLiteral("build"), QStringLiteral("-f"), c.dockerfile, QStringLiteral("-t"), imageTag(folder) };
	for (const auto &[key, value] : c.buildArgs) a << QStringLiteral("--build-arg") << key + QLatin1Char('=') + value;
	a << c.context;
	return a;
}

QStringList runArguments(const Config &c, const QString &folder, const QString &image)
{
	QStringList a { QStringLiteral("run"), QStringLiteral("-d"), QStringLiteral("--name"), containerName(folder),
		QStringLiteral("--label"), QStringLiteral("ryte.devcontainer=") + QDir::cleanPath(folder),
		QStringLiteral("-v"), QDir::toNativeSeparators(QDir::cleanPath(folder)) + QLatin1Char(':') + c.workspaceFolder, QStringLiteral("-w"), c.workspaceFolder };
	for (const auto &[key, value] : c.containerEnv) a << QStringLiteral("-e") << key + QLatin1Char('=') + value;
	for (const QString &p : c.forwardPorts) a << QStringLiteral("-p") << QStringLiteral("127.0.0.1:%1:%1").arg(p);
	a << c.runArgs;
	if (c.overrideCommand) {
		// Keep the container running whatever the image's own command is (as the Dev Containers CLI does).
		a << QStringLiteral("--entrypoint") << QStringLiteral("/bin/sh") << image << QStringLiteral("-c")
		  << QStringLiteral("trap 'exit 0' TERM; while sleep 1000 & wait $!; do :; done");
	} else {
		a << image;
	}
	return a;
}

QStringList execOptions(const Config &c)
{
	QStringList a;
	if (!c.remoteUser.isEmpty()) a << QStringLiteral("-u") << c.remoteUser;
	for (const auto &[key, value] : c.remoteEnv) a << QStringLiteral("-e") << key + QLatin1Char('=') + value;
	return a;
}

} // namespace DevContainer
