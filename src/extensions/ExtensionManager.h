#pragma once

#include "extensions/ExtensionHost.h"
#include "extensions/ExtensionManifest.h"
#include "lsp/LspClient.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

struct ExtensionInfo {
	enum Location { User, Development, Workspace };

	ExtensionManifest manifest;
	QString path;
	Location location = User;
	bool enabled = true;
	bool active = false;
	QString error;           // the manifest could not be read
	QString activationError; // activate() threw
	QStringList grantedPermissions;
};

// A provider an extension registered (ryte.languages.register…Provider).
struct ExtensionProvider {
	QString id;
	QString kind; // completion, hover, definition, formatting, inlineCompletion
	QString extension;
	QStringList selector; // language ids, or "*"
	QStringList triggerCharacters;
};

// Finds, installs, packages, enables and runs extensions, applies what they
// contribute (settings, themes, snippets, languages, language servers, commands,
// key bindings, menus, views) and answers the extension host's requests. Requests
// about the window (editors, dialogs, views) are passed to the UI handler.
class ExtensionManager : public QObject
{
	Q_OBJECT

public:
	static ExtensionManager &instance();

	// Scans the extension folders and applies declarative contributions. Call once
	// before the main window is created (grammars must be known before editors open).
	void initialize();
	// After the window is shown: activates "*" and "onStartupFinished" extensions.
	void startup();
	void shutdown();

	static QString extensionsDir();        // installed extensions
	QList<ExtensionInfo> extensions() const { return m_extensions; }
	const ExtensionInfo *find(const QString &id) const;
	bool isAvailable() const;               // the extension host is installed

	void setWorkspaceFolders(const QStringList &folders);
	QStringList developmentFolders() const;
	void addDevelopmentFolder(const QString &folder);
	void removeDevelopmentFolder(const QString &folder);

	// Management (true on success; errorMessage explains failures).
	bool setEnabled(const QString &id, bool enabled);
	bool uninstall(const QString &id, QString *errorMessage);
	// .rytex / .vsix / .zip file, or a folder with a manifest. installedId receives the extension id.
	bool install(const QString &packageOrFolder, QString *installedId, QString *errorMessage);
	void installFromUrl(const QUrl &url, std::function<void(bool ok, const QString &idOrError)> done);
	static bool package(const QString &folder, const QString &outputFile, QString *errorMessage);
	void reload(); // rescans everything and restarts the extension host
	void reloadExtension(const QString &id);

	// Activation
	void activate(const QString &id, std::function<void(bool ok)> done = {});
	void activateByEvent(const QString &event);
	void languageOpened(const QString &languageId);
	void viewOpened(const QString &viewId);

	// Commands contributed in manifests or registered at runtime.
	bool ownsCommand(const QString &command) const;
	QString commandOwner(const QString &command) const;
	void executeCommand(const QString &command, const QJsonArray &args, ExtensionHost::Reply done = {});

	// Language features from extensions.
	QList<ExtensionProvider> providers(const QString &kind, const QString &languageId) const;
	void provide(const ExtensionProvider &provider, const QJsonObject &params, ExtensionHost::Reply done);
	QStringList completionTriggerCharacters(const QString &languageId) const;
	bool hasProviders(const QString &kind, const QString &languageId) const;
	// The same, as language server results (ExtensionFeatures.cpp); done() is always called once.
	void completions(const QString &path, const QString &languageId, int line, int character, const QString &triggerCharacter,
		std::function<void(QList<LspCompletionItem>, bool incomplete)> done);
	void hover(const QString &path, const QString &languageId, int line, int character, std::function<void(QString markdown)> done);
	void definitions(const QString &path, const QString &languageId, int line, int character, std::function<void(QList<LspLocation>)> done);
	void formatting(const QString &path, const QString &languageId, int tabSize, bool insertSpaces, std::function<void(QList<LspTextEdit>)> done);
	void inlineCompletions(const QString &path, const QString &languageId, int line, int character, bool explicitRequest,
		std::function<void(QList<LspInlineCompletion>)> done);

	// Tree views and webviews registered by extensions.
	bool hasTreeView(const QString &viewId) const { return m_treeViews.contains(viewId); }
	void treeChildren(const QString &viewId, const QString &handle, ExtensionHost::Reply done);
	void treeExecute(const QString &viewId, const QString &handle, const QString &command, const QJsonArray &args);
	void webviewMessage(const QString &panelId, const QJsonValue &message);
	void webviewDisposed(const QString &panelId);

	// Tells extensions about events (configuration, editors, documents, theme).
	void sendEvent(const QString &name, const QJsonObject &data);

	using UiHandler = std::function<bool(const QString &method, const QJsonObject &params, const ExtensionHost::Reply &reply)>;
	void setUiHandler(UiHandler handler) { m_uiHandler = std::move(handler); }
	// Asks the user to allow a permission (network, process, filesystem); true = allowed.
	using PermissionPrompt = std::function<bool(const ExtensionInfo &extension, const QString &permission, const QString &detail)>;
	void setPermissionPrompt(PermissionPrompt prompt) { m_permissionPrompt = std::move(prompt); }

	// Context keys from the window for when-clauses (set by the main window).
	using ContextProvider = std::function<QVariant(const QString &key)>;
	void setContextProvider(ContextProvider provider) { m_contextProvider = std::move(provider); }
	bool when(const QString &clause) const;

	ExtensionHost *host() { return &m_host; }
	QString hostLog() const { return m_hostLog.join(QLatin1Char('\n')); }

	// Templates for new extensions (resources/extension-templates).
	struct Template {
		QString id;
		QString name;
		QString description;
	};
	static QList<Template> templates();
	// Copies a template to folder/name, filling in the names; returns the new folder.
	static QString createFromTemplate(const QString &templateId, const QString &parentFolder, const QString &name, const QString &displayName,
		const QString &publisher, QString *errorMessage);

signals:
	void extensionsChanged();     // list, enabled state or activation changed
	void contributionsChanged();  // commands, key bindings, menus or views changed
	void commandsRegistered();    // runtime commands changed
	void log(const QString &level, const QString &extension, const QString &message);
	void output(const QString &extension, const QString &channel, const QString &text, bool newline, bool clear, bool show);
	void restartRequired(const QString &reason);

private:
	ExtensionManager();
	void scan();
	void scanFolder(const QString &folder, ExtensionInfo::Location location, QList<ExtensionInfo> *out);
	void loadOne(const QString &folder, ExtensionInfo::Location location, QList<ExtensionInfo> *out);
	void applyContributions();
	void watchDevelopmentFolders();
	void checkWorkspaceContains();
	void loadState();
	void saveState();
	ExtensionInfo *findMutable(const QString &id);
	QJsonObject activationInfo(const ExtensionInfo &e) const;
	QJsonObject l10nBundle(const ExtensionInfo &e) const;
	void deactivate(const QString &id, std::function<void()> done);
	QString storageDir(const QString &id) const;
	QString workspaceStorageDir(const QString &id) const;

	void handleRequest(const QString &method, const QJsonObject &params, const ExtensionHost::Reply &reply);
	bool requirePermission(const QString &extensionId, const QString &permission, const QString &detail);
	bool pathAllowed(const QString &extensionId, const QString &path, bool write);
	QJsonValue configurationSection(const QString &section) const;
	void fetch(const QString &extensionId, const QJsonObject &params, const ExtensionHost::Reply &reply);
	void exec(const QString &extensionId, const QJsonObject &params, const ExtensionHost::Reply &reply);
	void findFiles(const QJsonObject &params, const ExtensionHost::Reply &reply);
	QString secretsFile(const QString &id) const;
	QJsonObject readSecrets(const QString &id) const;
	void writeSecrets(const QString &id, const QJsonObject &secrets) const;

	QList<ExtensionInfo> m_extensions;
	QSet<QString> m_disabled;
	QHash<QString, QStringList> m_permissions; // granted, by extension id
	QStringList m_workspaceFolders;
	ExtensionHost m_host;
	bool m_started = false;
	QHash<QString, QList<std::function<void(bool)>>> m_activating;
	QHash<QString, QString> m_runtimeCommands; // command -> extension
	QHash<QString, ExtensionProvider> m_providers;
	QHash<QString, QString> m_treeViews;      // view id -> extension
	QHash<QString, QString> m_webviews;       // panel id -> extension
	QSet<QString> m_firedEvents;
	UiHandler m_uiHandler;
	PermissionPrompt m_permissionPrompt;
	ContextProvider m_contextProvider;
	QFileSystemWatcher m_devWatcher;
	QTimer m_devReload;
	QSet<QString> m_devChanged;
	int m_devRetries = 0;
	QStringList m_hostLog;
	class ExtensionLog *m_log = nullptr; // ryte.log: writing, categories, listeners
	QNetworkAccessManager m_network;
	QStringList m_grammarFiles; // grammars known at startup (others need a restart)
};
