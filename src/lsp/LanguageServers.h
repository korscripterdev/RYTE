#pragma once

#include "lsp/LspClient.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QSet>

struct ServerSpec {
	QString id;
	QString name;
	QString requirement; // runtime the user must have, e.g. "Java 21+"
};

// A language server contributed by an extension ("contributes.languageServers").
struct ExtensionServer {
	QString id;
	QString name;
	QStringList languages;
	QString program; // absolute, or a command on PATH
	QStringList arguments;
};

// Finds, installs (on first use) and runs language servers for the open workspace.
class LanguageServers : public QObject
{
	Q_OBJECT

public:
	static LanguageServers &instance();

	static QList<ServerSpec> specs();
	static QString serverForLanguage(const QString &languageId);
	static QString installRoot();
	static void setExtensionServers(const QList<ExtensionServer> &servers);

	void setWorkspace(const QString &rootPath);
	QString workspace() const { return m_root; }

	// Returns a running client, or nullptr while it is starting/installing (clientReady fires later).
	LspClient *clientFor(const QString &languageId);
	QList<LspClient *> symbolClients();
	QString statusFor(const QString &serverId) const;  // state key: idle, installing, starting, ready, stopped, install-failed, not-installed
	QString statusText(const QString &serverId) const; // translated, for display

	void install(const QString &serverId);
	void restart(const QString &serverId);
	void stopAll();
	void restartAll(); // stops every server and forgets failures; editors start them again

	bool autoInstall() const;
	void setAutoInstall(bool enabled);

	// Settings a server asks for through workspace/configuration.
	QJsonValue configurationFor(const QString &serverId, const QString &section) const;
	// Resolves the command line for a server; false if it is not available yet.
	bool resolve(const QString &serverId, QString *program, QStringList *arguments) const;

signals:
	void clientReady(const QString &serverId, LspClient *client);
	void diagnosticsChanged(const QString &path, const QList<LspDiagnostic> &diagnostics);
	void statusChanged(const QString &serverId, const QString &status);
	void logMessage(const QString &message);
	void notify(const QString &message);
	// A download for an install: bytes so far and in all (0 when unknown).
	void downloadProgress(qint64 received, qint64 total);

private:
	void connectSettings();
	LanguageServers();
	void startServer(const QString &serverId);
	void setStatus(const QString &serverId, const QString &status, const QString &detail = QString());
	// The server's command names and arguments on an SSH host or in a container (false: not supported there).
	bool remoteCommand(const QString &serverId, QStringList *commands, QStringList *arguments) const;

	// Install helpers
	void download(const QUrl &url, const QString &destination, std::function<void(bool, QString)> done);
	void fetchJson(const QUrl &url, std::function<void(QJsonDocument)> done);
	void runStep(const QString &program, const QStringList &args, const QString &cwd, std::function<void(bool, QString)> done);
	void runStepWith(const QString &program, const QStringList &args, const QString &cwd, const QHash<QString, QString> &extraEnv,
		std::function<void(bool, QString)> done);
	void extract(const QString &archive, const QString &destination, std::function<void(bool, QString)> done);
	void installFinished(const QString &serverId, bool ok, const QString &error);

	QString m_root;
	QNetworkAccessManager m_network;
	QHash<QString, QPointer<LspClient>> m_clients;
	QHash<QString, QString> m_status;
	QHash<QString, QString> m_statusDetail;
	QSet<QString> m_installing;
	QSet<QString> m_failed;
};
