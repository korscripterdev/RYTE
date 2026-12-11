#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

// The parts of a dev container configuration (.devcontainer/devcontainer.json, the format VS Code
// and the Dev Containers CLI use) that RYTE runs with the docker CLI: an image or a Dockerfile, the
// folder mounted into the container, environment, ports, extra docker run arguments and the
// command run once after the container is created. Docker Compose configurations are not supported.
namespace DevContainer {

using Pairs = QList<QPair<QString, QString>>;

struct Config
{
	QString name;
	QString image;
	QString dockerfile; // absolute, when the container is built
	QString context;	// absolute build context
	Pairs buildArgs;
	QString workspaceFolder; // in the container
	QString remoteUser;		 // who runs commands (remoteUser, else containerUser)
	Pairs containerEnv;
	Pairs remoteEnv;
	QStringList runArgs;
	QStringList forwardPorts;
	QString postCreateCommand; // one shell line
	bool overrideCommand = true;
};

// The configuration file of a folder, empty when there is none.
QString configFile(const QString &folder);
// Reads the file's JSON with comments and trailing commas. False with `error` set when it cannot run.
bool parse(const QByteArray &text, const QString &folder, const QString &file, Config *out, QString *error);

// Stable names for a folder: the container and the image built for it.
QString containerName(const QString &folder);
QString imageTag(const QString &folder);

QStringList buildArguments(const Config &config, const QString &folder);
QStringList runArguments(const Config &config, const QString &folder, const QString &image);
// docker exec options for commands in the container (user and remoteEnv), before the container name.
QStringList execOptions(const Config &config);

} // namespace DevContainer
