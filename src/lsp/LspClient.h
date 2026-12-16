#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QProcess>

#include "remote/ExecTarget.h"
#include <functional>

struct LspDiagnostic {
	int line = 0;
	int character = 0;
	int endLine = 0;
	int endCharacter = 0;
	int severity = 1; // 1 error, 2 warning, 3 info, 4 hint
	bool unnecessary = false; // LSP tag 1: unused code, rendered faded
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
	QString sortText;
	QString labelDetail;              // labelDetails.detail + description, shown after the label
	QString documentation;            // plain text or markdown
	QList<LspTextEdit> additionalEdits; // auto-imports and similar
	QStringList commitCharacters;
	bool preselect = false;
	bool deprecated = false;
	QJsonObject raw;                  // the server's item, for completionItem/resolve
};

struct LspInlineCompletion {
	QString text;
	bool hasRange = false;
	LspTextEdit range; // text replaces this range (newText unused)
};

struct LspLocation {
	QString path;
	int line = 0;
	int character = 0;
	int endLine = 0;
	int endCharacter = 0;
};

// textDocument/documentHighlight: where the symbol at a position is used (kind 2 read, 3 write).
struct LspHighlight {
	int line = 0;
	int character = 0;
	int endLine = 0;
	int endCharacter = 0;
	int kind = 1;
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

struct LspSemanticToken {
	int line = 0;
	int start = 0;  // UTF-16 offset in the line
	int length = 0;
	QString type;   // "function", "variable", ... (from the server's legend)
	QStringList modifiers;
};

struct LspInlayHint {
	int line = 0;
	int character = 0;
	QString label;
	int kind = 0; // 1 type, 2 parameter
	bool paddingLeft = false;
	bool paddingRight = false;
	QString tooltip;
};

struct LspCodeLens {
	int line = 0;
	int character = 0;
	QString title;
	QJsonObject command; // { title, command, arguments }
	QJsonObject raw;     // for codeLens/resolve
};

// An item of a call or type hierarchy; raw is sent back for incoming / outgoing calls etc.
struct LspHierarchyItem {
	QString name;
	QString detail;
	int kind = 0;
	QString path;
	int line = 0;
	int character = 0;
	QJsonObject raw;
};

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
	void setWorkspaceFolders(const QStringList &folders);
	static QString toPath(const QString &uri);

	void openDocument(const QString &path, const QString &languageId, const QString &text);
	void changeDocument(const QString &path, const QString &text);
	void saveDocument(const QString &path);
	void closeDocument(const QString &path);

	void requestCompletion(const QString &path, int line, int character, std::function<void(QList<LspCompletionItem>)> callback);
	// triggerCharacter empty: invoked. incomplete: the list must be asked again as the word grows.
	void requestCompletionList(const QString &path, int line, int character, const QString &triggerCharacter,
		std::function<void(QList<LspCompletionItem>, bool incomplete)> callback);
	// Fills documentation / detail / additional edits of an item (completionItem/resolve).
	void resolveCompletion(const LspCompletionItem &item, std::function<void(LspCompletionItem)> callback);
	QStringList completionTriggerCharacters() const;
	// textDocument/inlineCompletion (LSP 3.18): ghost text proposals.
	void requestInlineCompletion(const QString &path, int line, int character, bool explicitRequest,
		std::function<void(QList<LspInlineCompletion>)> callback);
	static LspCompletionItem parseCompletionItem(const QJsonObject &o);
	void requestHover(const QString &path, int line, int character, std::function<void(QString)> callback);
	// method: textDocument/definition, /declaration, /typeDefinition or /implementation.
	void requestDefinition(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback,
		const QString &method = QStringLiteral("textDocument/definition"));
	void requestFormatting(const QString &path, int tabSize, bool insertSpaces, std::function<void(QList<LspTextEdit>)> callback);
	void requestRangeFormatting(const QString &path, int startLine, int startCharacter, int endLine, int endCharacter, int tabSize,
		bool insertSpaces, std::function<void(QList<LspTextEdit>)> callback);

	void requestSymbols(const QString &path, std::function<void(QList<LspSymbol>)> callback);
	void requestSignatureHelp(const QString &path, int line, int character, std::function<void(QList<LspSignature>, int)> callback);
	void requestReferences(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback);
	void requestDocumentHighlights(const QString &path, int line, int character, std::function<void(QList<LspHighlight>)> callback);

	void requestRename(const QString &path, int line, int character, const QString &newName, std::function<void(LspWorkspaceEdit, QString)> callback);
	void requestCodeActions(const QString &path, int line, int character, int endLine, int endCharacter,
		const QList<LspDiagnostic> &diagnostics, std::function<void(QList<LspCodeAction>)> callback);
	void executeCommand(const QJsonObject &command);
	// What the server offers (from its initialize answer).
	bool hasCapability(const QString &name) const { return m_serverCapabilities.contains(name) && !m_serverCapabilities.value(name).isNull()
		&& m_serverCapabilities.value(name) != QJsonValue(false); }
	void requestSemanticTokens(const QString &path, std::function<void(QList<LspSemanticToken>)> callback);
	void requestInlayHints(const QString &path, int startLine, int endLine, std::function<void(QList<LspInlayHint>)> callback);
	void requestCodeLenses(const QString &path, std::function<void(QList<LspCodeLens>)> callback);
	// kind: "call" or "type". direction: "incomingCalls" / "outgoingCalls" / "supertypes" / "subtypes".
	void prepareHierarchy(const QString &kind, const QString &path, int line, int character, std::function<void(QList<LspHierarchyItem>)> callback);
	// Children of an item; ranges are the call sites (for calls).
	void requestHierarchy(const QString &direction, const LspHierarchyItem &item,
		std::function<void(QList<QPair<LspHierarchyItem, QList<LspLocation>>>)> callback);
	void requestWorkspaceSymbols(const QString &query, std::function<void(QList<LspHierarchyItem>)> callback);
	void executeCommandWithResult(const QString &command, const QJsonArray &arguments, std::function<void(const QJsonValue &)> callback);
	void setInitializationOptions(const QJsonObject &options) { m_initializationOptions = options; }
	// A server on an SSH host or in a container: file URIs are rewritten both ways.
	void setTarget(const ExecTarget::Target &target) { m_target = target; }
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
	// The server asks to fetch semantic tokens / inlay hints / code lenses again.
	void refreshRequested(const QString &what);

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
	QStringList m_workspaceFolders;
	QProcess m_process;
	ExecTarget::Target m_target;
	QByteArray m_buffer;
	int m_nextId = 1;
	bool m_initialized = false;
	bool m_shuttingDown = false;
	QHash<int, std::function<void(const QJsonValue &)>> m_pending;
	QList<QJsonObject> m_queue; // messages sent before the server finished initializing
	QHash<QString, int> m_versions;
	QJsonObject m_initializationOptions;
	QJsonObject m_serverCapabilities;
	QStringList m_tokenTypes;
	QStringList m_tokenModifiers;
	std::function<QJsonValue(const QString &)> m_configProvider;
};
