#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>

struct DockerContainer {
	QString id, name, image, state, status, ports, project; // project: the Compose project, if any
	bool running() const { return state == QLatin1String("running"); }
};

struct DockerImage {
	QString id, repository, tag, size, created;
	QString reference() const; // "repo:tag", or the id for an untagged image
};

// Talks to Docker through the docker command-line tool (its --format '{{json .}}' output),
// so whatever the CLI is set up for works: Docker Desktop, OrbStack, Colima, a remote
// DOCKER_HOST or a context.
class Docker : public QObject
{
	Q_OBJECT

public:
	using Done = std::function<void(int exitCode, const QString &out, const QString &err)>;

	explicit Docker(QObject *parent = nullptr);
	static QString findTool(); // full path of docker, empty when it is not installed
	QString tool() const { return m_tool; }
	void setTool(const QString &path) { m_tool = path; } // tests

	void run(const QStringList &args, Done done);
	void containers(std::function<void(const QList<DockerContainer> &, const QString &error)> done);
	void images(std::function<void(const QList<DockerImage> &, const QString &error)> done);

	// One JSON object a line, as docker ps / images --format '{{json .}}' writes them.
	static QList<DockerContainer> parseContainers(const QString &out);
	static QList<DockerImage> parseImages(const QString &out);
	// The compose files in a folder (compose.yaml, docker-compose.yml, …), first match only.
	static QString composeFile(const QString &folder);

private:
	QString m_tool;
};
