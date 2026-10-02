#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QProcess>
#include <functional>

struct LspDiagnostic {
	int line = 0;
	int character = 0;
	int endLine = 0;
	int endCharacter = 0;
	int severity = 1; // 1 error, 2 warning, 3 info, 4 hint
	QString message;
	QString source;
};

struct LspTextEdit {
	int startLine = 0;
	int startCharacter = 0;
	int endLine = 0;
	int endCharacter = 0;
	QString newText;
};

struct LspCompletionItem {
	QString label;
	QString detail;
	QString insertText;
	QString filterText;
	int kind = 0;
	bool hasEdit = false;
	LspTextEdit edit;
	bool isSnippet = false;
};

struct LspLocation {
	QString path;
	int line = 0;
	int character = 0;
	int endLine = 0;
	int endCharacter = 0;
};

struct LspSymbol {
	QString name;
	QString detail;
	int kind = 0;
	int line = 0;
	int character = 0;
	int endLine = 0;
	QList<LspSymbol> children;
};

struct LspSignature {
	QString label;
	QString documentation;
	int activeStart = -1; // highlighted parameter inside label
	int activeEnd = -1;
};

using LspWorkspaceEdit = QHash<QString, QList<LspTextEdit>>; // path -> edits

struct LspCodeAction {
	QString title;
	QString kind;
	bool preferred = false;
	LspWorkspaceEdit edit;
	QJsonObject command;
};

// Minimal Language Server Protocol client speaking JSON-RPC over stdio.
class LspClient : public QObject
{
	Q_OBJECT

public:
	LspClient(const QString &serverId, const QString &program, const QStringList &arguments,
		const QString &rootPath, QObject *parent = nullptr);
	~LspClient() override;

	QString serverId() const { return m_serverId; }
	bool isReady() const { return m_initialized; }
	void start();
	void shutdown();

	static QString toUri(const QString &path);
	static QString toPath(const QString &uri);

	void openDocument(const QString &path, const QString &languageId, const QString &text);
	void changeDocument(const QString &path, const QString &text);
	void saveDocument(const QString &path);
	void closeDocument(const QString &path);

	void requestCompletion(const QString &path, int line, int character, std::function<void(QList<LspCompletionItem>)> callback);
	void requestHover(const QString &path, int line, int character, std::function<void(QString)> callback);
	// method: textDocument/definition, /declaration, /typeDefinition or /implementation.
	void requestDefinition(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback,
		const QString &method = QStringLiteral("textDocument/definition"));
	void requestFormatting(const QString &path, int tabSize, bool insertSpaces, std::function<void(QList<LspTextEdit>)> callback);

	void requestSymbols(const QString &path, std::function<void(QList<LspSymbol>)> callback);
	void requestSignatureHelp(const QString &path, int line, int character, std::function<void(QList<LspSignature>, int)> callback);
	void requestReferences(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback);
	void requestRename(const QString &path, int line, int character, const QString &newName, std::function<void(LspWorkspaceEdit, QString)> callback);
	void requestCodeActions(const QString &path, int line, int character, int endLine, int endCharacter,
		const QList<LspDiagnostic> &diagnostics, std::function<void(QList<LspCodeAction>)> callback);
	void executeCommand(const QJsonObject &command);
	void executeCommandWithResult(const QString &command, const QJsonArray &arguments, std::function<void(const QJsonValue &)> callback);
	void setInitializationOptions(const QJsonObject &options) { m_initializationOptions = options; }
	// Answers workspace/configuration requests: section name -> settings object.
	void setConfigurationProvider(std::function<QJsonValue(const QString &section)> provider) { m_configProvider = std::move(provider); }
	// Tells the server to pull its configuration again.
	void notifyConfigurationChanged();

	static QList<LspTextEdit> parseTextEdits(const QJsonValue &value);
	static LspWorkspaceEdit parseWorkspaceEdit(const QJsonObject &edit);

signals:
	void applyEditRequested(const LspWorkspaceEdit &edit);
	void ready();
	void diagnosticsPublished(const QString &path, const QList<LspDiagnostic> &diagnostics);
	void logMessage(const QString &message);
	void stopped(const QString &reason);

private:
	void sendMessage(const QJsonObject &message);
	void sendNotification(const QString &method, const QJsonValue &params);
	int sendRequest(const QString &method, const QJsonValue &params, std::function<void(const QJsonValue &)> handler, bool beforeInit = false);
	void handleMessage(const QJsonObject &message);
	void onReadyRead();
	QJsonObject textDocumentPosition(const QString &path, int line, int character) const;

	QString m_serverId;
	QString m_program;
	QStringList m_arguments;
	QString m_rootPath;
	QProcess m_process;
	QByteArray m_buffer;
	int m_nextId = 1;
	bool m_initialized = false;
	bool m_shuttingDown = false;
	QHash<int, std::function<void(const QJsonValue &)>> m_pending;
	QList<QJsonObject> m_queue; // messages sent before the server finished initializing
	QHash<QString, int> m_versions;
	QJsonObject m_initializationOptions;
	std::function<QJsonValue(const QString &)> m_configProvider;
};
