#include "docker/Docker.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>

namespace {

QList<QJsonObject> jsonLines(const QString &out)
{
	QList<QJsonObject> objects;
	for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed().toUtf8());
		if (doc.isObject()) {
			objects << doc.object();
		}
	}
	return objects;
}

QString label(const QString &labels, const QString &key)
{
	// "a=1,com.docker.compose.project=web,b=2"
	for (const QString &pair : labels.split(QLatin1Char(','))) {
		if (pair.startsWith(key + QLatin1Char('='))) {
			return pair.mid(key.size() + 1);
		}
	}
	return {};
}

} // namespace

QString DockerImage::reference() const
{
	if (repository.isEmpty() || repository == QLatin1String("<none>")) {
		return id;
	}
	return tag.isEmpty() || tag == QLatin1String("<none>") ? repository : repository + QLatin1Char(':') + tag;
}

Docker::Docker(QObject *parent)
	: QObject(parent)
	, m_tool(findTool())
{
}

QString Docker::findTool()
{
	QString path = QStandardPaths::findExecutable(QStringLiteral("docker"));
	if (path.isEmpty()) {
		// Apps started from the Dock don't get the shell's PATH.
		path = QStandardPaths::findExecutable(QStringLiteral("docker"),
			{ QStringLiteral("/usr/local/bin"), QStringLiteral("/opt/homebrew/bin"), QDir::homePath() + QStringLiteral("/.orbstack/bin"),
				QStringLiteral("/Applications/Docker.app/Contents/Resources/bin"), QDir::homePath() + QStringLiteral("/.docker/bin") });
	}
	return path;
}

void Docker::run(const QStringList &args, Done done)
{
	if (m_tool.isEmpty()) {
		done(-1, {}, tr("The docker command was not found. Install Docker Desktop, OrbStack, Colima or the Docker CLI."));
		return;
	}
	auto *p = new QProcess(this);
	connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
		p->deleteLater();
		done(status == QProcess::NormalExit ? code : -1, QString::fromUtf8(p->readAllStandardOutput()), QString::fromUtf8(p->readAllStandardError()).trimmed());
	});
	connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			p->deleteLater();
			done(-1, {}, p->errorString());
		}
	});
	p->start(m_tool, args);
	p->closeWriteChannel();
}

void Docker::containers(std::function<void(const QList<DockerContainer> &, const QString &)> done)
{
	run({ QStringLiteral("ps"), QStringLiteral("-a"), QStringLiteral("--no-trunc"), QStringLiteral("--format"), QStringLiteral("{{json .}}") },
		[done](int code, const QString &out, const QString &err) {
			done(parseContainers(out), code == 0 ? QString() : err);
		});
}

void Docker::images(std::function<void(const QList<DockerImage> &, const QString &)> done)
{
	run({ QStringLiteral("images"), QStringLiteral("--format"), QStringLiteral("{{json .}}") }, [done](int code, const QString &out, const QString &err) {
		done(parseImages(out), code == 0 ? QString() : err);
	});
}

QList<DockerContainer> Docker::parseContainers(const QString &out)
{
	QList<DockerContainer> list;
	for (const QJsonObject &o : jsonLines(out)) {
		DockerContainer c;
		c.id = o.value(QStringLiteral("ID")).toString();
		c.name = o.value(QStringLiteral("Names")).toString().section(QLatin1Char(','), 0, 0);
		c.image = o.value(QStringLiteral("Image")).toString();
		c.state = o.value(QStringLiteral("State")).toString().toLower();
		c.status = o.value(QStringLiteral("Status")).toString();
		c.ports = o.value(QStringLiteral("Ports")).toString();
		c.project = label(o.value(QStringLiteral("Labels")).toString(), QStringLiteral("com.docker.compose.project"));
		if (c.state.isEmpty()) { // older CLIs: only the status text ("Up 2 hours", "Exited (0) …")
			c.state = c.status.startsWith(QLatin1String("Up")) ? QStringLiteral("running") : QStringLiteral("exited");
		}
		if (!c.id.isEmpty()) {
			list << c;
		}
	}
	return list;
}

QList<DockerImage> Docker::parseImages(const QString &out)
{
	QList<DockerImage> list;
	for (const QJsonObject &o : jsonLines(out)) {
		DockerImage i;
		i.id = o.value(QStringLiteral("ID")).toString();
		i.repository = o.value(QStringLiteral("Repository")).toString();
		i.tag = o.value(QStringLiteral("Tag")).toString();
		i.size = o.value(QStringLiteral("Size")).toString();
		i.created = o.value(QStringLiteral("CreatedSince")).toString();
		if (!i.id.isEmpty()) {
			list << i;
		}
	}
	return list;
}

QString Docker::composeFile(const QString &folder)
{
	for (const char *name : { "compose.yaml", "compose.yml", "docker-compose.yaml", "docker-compose.yml" }) {
		const QString path = QDir(folder).filePath(QString::fromLatin1(name));
		if (QFileInfo::exists(path)) {
			return path;
		}
	}
	return {};
}
