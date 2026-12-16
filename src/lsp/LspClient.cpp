#include "lsp/LspClient.h"

#include "core/ContentLength.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <memory>
#include <QUrl>

LspClient::LspClient(const QString &serverId, const QString &program, const QStringList &arguments,
	const QString &rootPath, QObject *parent)
	: QObject(parent)
	, m_serverId(serverId)
	, m_program(program)
	, m_arguments(arguments)
	, m_rootPath(rootPath)
{
	connect(&m_process, &QProcess::readyReadStandardOutput, this, &LspClient::onReadyRead);
	connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
		const QString err = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
		if (!err.isEmpty()) {
			emit logMessage(QStringLiteral("[%1] %2").arg(m_serverId, err));
		}
	});
	connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
		if (!m_shuttingDown) {
			emit stopped(m_process.errorString());
		}
	});
	connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
		m_initialized = false;
		if (!m_shuttingDown) {
			emit stopped(tr("%1 exited with code %2").arg(m_serverId).arg(code));
		}
	});
}

LspClient::~LspClient()
{
	shutdown();
}

QString LspClient::toUri(const QString &path)
{
	return QUrl::fromLocalFile(QDir::cleanPath(path)).toString(QUrl::FullyEncoded);
}

QString LspClient::toPath(const QString &uri)
{
	return QDir::cleanPath(QUrl(uri).toLocalFile());
}

void LspClient::start()
{
	m_process.setWorkingDirectory(m_rootPath);
	m_process.setProgram(m_program);
	m_process.setArguments(m_arguments);
	m_process.start();

	const QJsonObject capabilities {
		{ "textDocument", QJsonObject {
			{ "synchronization", QJsonObject { { "didSave", true }, { "dynamicRegistration", false } } },
			{ "completion", QJsonObject {
				{ "completionItem", QJsonObject {
					{ "snippetSupport", true },
					{ "documentationFormat", QJsonArray { "plaintext", "markdown" } },
					{ "commitCharactersSupport", true },
					{ "deprecatedSupport", true },
					{ "preselectSupport", true },
					{ "labelDetailsSupport", true },
					{ "insertReplaceSupport", true },
					{ "resolveSupport", QJsonObject { { "properties", QJsonArray { "documentation", "detail", "additionalTextEdits" } } } },
				} },
				{ "completionItemKind", QJsonObject { { "valueSet", [] {
					QJsonArray kinds;
					for (int i = 1; i <= 25; ++i) {
						kinds << i;
					}
					return kinds;
				}() } } },
				{ "contextSupport", true },
			} },
			{ "hover", QJsonObject { { "contentFormat", QJsonArray { "plaintext", "markdown" } } } },
			{ "definition", QJsonObject { { "linkSupport", false } } },
			{ "declaration", QJsonObject { { "linkSupport", false } } },
			{ "typeDefinition", QJsonObject { { "linkSupport", false } } },
			{ "implementation", QJsonObject { { "linkSupport", false } } },
			{ "formatting", QJsonObject { { "dynamicRegistration", false } } },
			{ "documentSymbol", QJsonObject { { "hierarchicalDocumentSymbolSupport", true } } },
			{ "signatureHelp", QJsonObject { { "signatureInformation", QJsonObject {
				{ "parameterInformation", QJsonObject { { "labelOffsetSupport", true } } },
				{ "documentationFormat", QJsonArray { "plaintext", "markdown" } } } } } },
			{ "references", QJsonObject {} },
			{ "documentHighlight", QJsonObject { { "dynamicRegistration", false } } },
			{ "rename", QJsonObject { { "prepareSupport", false } } },
			{ "codeAction", QJsonObject { { "codeActionLiteralSupport", QJsonObject {
				{ "codeActionKind", QJsonObject { { "valueSet", QJsonArray { "", "quickfix", "refactor", "refactor.extract",
					"refactor.inline", "refactor.rewrite", "source", "source.organizeImports", "source.fixAll" } } } } } } } },
			{ "publishDiagnostics", QJsonObject { { "relatedInformation", false } } },
			{ "semanticTokens", QJsonObject {
				{ "requests", QJsonObject { { "full", true }, { "range", false } } },
				{ "tokenTypes", QJsonArray { "namespace", "type", "class", "enum", "interface", "struct", "typeParameter", "parameter", "variable",
					"property", "enumMember", "event", "function", "method", "macro", "keyword", "modifier", "comment", "string", "number", "regexp",
					"operator", "decorator", "label", "concept" } },
				{ "tokenModifiers", QJsonArray { "declaration", "definition", "readonly", "static", "deprecated", "abstract", "async", "modification",
					"documentation", "defaultLibrary" } },
				{ "formats", QJsonArray { "relative" } },
				{ "overlappingTokenSupport", false },
				{ "multilineTokenSupport", false },
			} },
			{ "inlayHint", QJsonObject { { "dynamicRegistration", false } } },
			{ "codeLens", QJsonObject { { "dynamicRegistration", false } } },
			{ "callHierarchy", QJsonObject { { "dynamicRegistration", false } } },
			{ "typeHierarchy", QJsonObject { { "dynamicRegistration", false } } },
			{ "inlineCompletion", QJsonObject { { "dynamicRegistration", false } } },
		} },
		{ "workspace", QJsonObject {
			{ "configuration", true },
			{ "applyEdit", true },
			{ "workspaceEdit", QJsonObject { { "documentChanges", true } } },
			{ "workspaceFolders", true },
			{ "symbol", QJsonObject { { "dynamicRegistration", false } } },
			{ "semanticTokens", QJsonObject { { "refreshSupport", true } } },
			{ "inlayHint", QJsonObject { { "refreshSupport", true } } },
			{ "codeLens", QJsonObject { { "refreshSupport", true } } },
		} },
		{ "window", QJsonObject { { "workDoneProgress", true } } },
		{ "general", QJsonObject { { "positionEncodings", QJsonArray { "utf-16" } } } },
	};

	const QJsonObject params {
		// A server elsewhere cannot see this process; with a pid it would exit when that pid is not alive there.
		{ "processId", m_target.active() ? QJsonValue(QJsonValue::Null) : QJsonValue(static_cast<qint64>(QCoreApplication::applicationPid())) },
		{ "clientInfo", QJsonObject { { "name", "RYTE" }, { "version", QStringLiteral(RYTE_VERSION) } } },
		{ "rootUri", toUri(m_rootPath) },
		{ "rootPath", m_target.toRemote(m_rootPath) },
		{ "workspaceFolders", [this] { QJsonArray folders; for (const auto &path : m_workspaceFolders.isEmpty()?QStringList{m_rootPath}:m_workspaceFolders) folders.append(QJsonObject{{"uri",toUri(path)},{"name",QFileInfo(path).fileName()}}); return folders; }() },
		{ "capabilities", capabilities },
	};
	QJsonObject initParams = params;
	if (!m_initializationOptions.isEmpty()) {
		initParams["initializationOptions"] = m_initializationOptions;
	}

	sendRequest(QStringLiteral("initialize"), initParams, [this](const QJsonValue &result) {
		m_serverCapabilities = result.toObject().value(QStringLiteral("capabilities")).toObject();
		const QJsonObject legend = m_serverCapabilities.value(QStringLiteral("semanticTokensProvider")).toObject().value(QStringLiteral("legend")).toObject();
		m_tokenTypes.clear();
		m_tokenModifiers.clear();
		for (const QJsonValue &v : legend.value(QStringLiteral("tokenTypes")).toArray()) {
			m_tokenTypes << v.toString();
		}
		for (const QJsonValue &v : legend.value(QStringLiteral("tokenModifiers")).toArray()) {
			m_tokenModifiers << v.toString();
		}
		m_initialized = true;
		sendMessage(QJsonObject { { "jsonrpc", "2.0" }, { "method", "initialized" }, { "params", QJsonObject() } });
		const QList<QJsonObject> queued = m_queue;
		m_queue.clear();
		for (const QJsonObject &msg : queued) {
			sendMessage(msg);
		}
		emit logMessage(tr("[%1] ready").arg(m_serverId));
		emit ready();
	}, true);
}

void LspClient::shutdown()
{
	if (m_process.state() == QProcess::NotRunning) {
		return;
	}
	m_shuttingDown = true;
	if (m_initialized) {
		sendMessage(QJsonObject { { "jsonrpc", "2.0" }, { "id", m_nextId++ }, { "method", "shutdown" } });
		sendMessage(QJsonObject { { "jsonrpc", "2.0" }, { "method", "exit" } });
		m_process.waitForFinished(800);
	}
	if (m_process.state() != QProcess::NotRunning) {
		m_process.kill();
		m_process.waitForFinished(500);
	}
}

void LspClient::sendMessage(const QJsonObject &message)
{
	const QByteArray body = m_target.mapUris(QJsonDocument(message).toJson(QJsonDocument::Compact), true);
	m_process.write(ContentLength::frame(body));
}

void LspClient::sendNotification(const QString &method, const QJsonValue &params)
{
	const QJsonObject msg { { "jsonrpc", "2.0" }, { "method", method }, { "params", params } };
	if (!m_initialized) {
		m_queue << msg;
		return;
	}
	sendMessage(msg);
}

int LspClient::sendRequest(const QString &method, const QJsonValue &params, std::function<void(const QJsonValue &)> handler, bool beforeInit)
{
	const int id = m_nextId++;
	m_pending.insert(id, std::move(handler));
	const QJsonObject msg { { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", params } };
	if (!m_initialized && !beforeInit) {
		m_queue << msg;
	} else {
		sendMessage(msg);
	}
	return id;
}

void LspClient::onReadyRead()
{
	m_buffer += m_process.readAllStandardOutput();
	QByteArray body;
	while (ContentLength::take(m_buffer, &body)) {
		const QJsonDocument doc = QJsonDocument::fromJson(m_target.mapUris(body, false));
		if (doc.isObject()) {
			handleMessage(doc.object());
		}
	}
}

void LspClient::handleMessage(const QJsonObject &message)
{
	const QJsonValue id = message.value("id");
	const QString method = message.value("method").toString();

	// Response to one of our requests.
	if (method.isEmpty() && !id.isUndefined()) {
		const int requestId = id.toInt();
		auto handler = m_pending.take(requestId);
		if (message.contains("error")) {
			emit logMessage(QStringLiteral("[%1] %2").arg(m_serverId, message.value("error").toObject().value("message").toString()));
			if (handler && !m_initialized) {
				emit stopped(message.value("error").toObject().value("message").toString());
			}
			if (handler && m_initialized) {
				handler(QJsonValue());
			}
			return;
		}
		if (handler) {
			handler(message.value("result"));
		}
		return;
	}

	// Request from the server: answer the ones servers commonly block on.
	if (!id.isUndefined()) {
		QJsonValue result;
		if (method == QLatin1String("workspace/configuration")) {
			QJsonArray items;
			for (const QJsonValue &item : message.value("params").toObject().value("items").toArray()) {
				const QString section = item.toObject().value("section").toString();
				items.append(m_configProvider ? m_configProvider(section) : QJsonValue());
			}
			result = items;
		} else if (method == QLatin1String("workspace/applyEdit")) {
			emit applyEditRequested(parseWorkspaceEdit(message.value("params").toObject().value("edit").toObject()));
			result = QJsonObject { { "applied", true } };
		} else if (method == QLatin1String("workspace/semanticTokens/refresh")) {
			emit refreshRequested(QStringLiteral("semanticTokens"));
		} else if (method == QLatin1String("workspace/inlayHint/refresh")) {
			emit refreshRequested(QStringLiteral("inlayHint"));
		} else if (method == QLatin1String("workspace/codeLens/refresh")) {
			emit refreshRequested(QStringLiteral("codeLens"));
		} else if (method == QLatin1String("workspace/workspaceFolders")) {
			QJsonArray folders;for(const auto &path:m_workspaceFolders.isEmpty()?QStringList{m_rootPath}:m_workspaceFolders)folders.append(QJsonObject{{"uri",toUri(path)},{"name",QFileInfo(path).fileName()}});result=folders;
		}
		sendMessage(QJsonObject { { "jsonrpc", "2.0" }, { "id", id }, { "result", result } });
		return;
	}

	if (method == QLatin1String("textDocument/publishDiagnostics")) {
		const QJsonObject params = message.value("params").toObject();
		QList<LspDiagnostic> diags;
		for (const QJsonValue &v : params.value("diagnostics").toArray()) {
			const QJsonObject d = v.toObject();
			const QJsonObject range = d.value("range").toObject();
			LspDiagnostic diag;
			diag.line = range.value("start").toObject().value("line").toInt();
			diag.character = range.value("start").toObject().value("character").toInt();
			diag.endLine = range.value("end").toObject().value("line").toInt();
			diag.endCharacter = range.value("end").toObject().value("character").toInt();
			diag.severity = d.value("severity").toInt(1);
			for (const QJsonValue &tag : d.value("tags").toArray())
				if (tag.toInt() == 1) // DiagnosticTag.Unnecessary
					diag.unnecessary = true;
			diag.message = d.value("message").toString();
			diag.source = d.value("source").toString();
			diags << diag;
		}
		emit diagnosticsPublished(toPath(params.value("uri").toString()), diags);
	} else if (method == QLatin1String("window/logMessage") || method == QLatin1String("window/showMessage")) {
		emit logMessage(QStringLiteral("[%1] %2").arg(m_serverId, message.value("params").toObject().value("message").toString()));
	}
}

QJsonObject LspClient::textDocumentPosition(const QString &path, int line, int character) const
{
	return QJsonObject {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
		{ "position", QJsonObject { { "line", line }, { "character", character } } },
	};
}

void LspClient::openDocument(const QString &path, const QString &languageId, const QString &text)
{
	m_versions[path] = 1;
	sendNotification(QStringLiteral("textDocument/didOpen"), QJsonObject {
		{ "textDocument", QJsonObject {
			{ "uri", toUri(path) },
			{ "languageId", languageId },
			{ "version", 1 },
			{ "text", text },
		} },
	});
}

void LspClient::changeDocument(const QString &path, const QString &text)
{
	const int version = ++m_versions[path];
	sendNotification(QStringLiteral("textDocument/didChange"), QJsonObject {
		{ "textDocument", QJsonObject { { "uri", toUri(path) }, { "version", version } } },
		{ "contentChanges", QJsonArray { QJsonObject { { "text", text } } } },
	});
}

void LspClient::saveDocument(const QString &path)
{
	sendNotification(QStringLiteral("textDocument/didSave"), QJsonObject {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
	});
}

void LspClient::closeDocument(const QString &path)
{
	m_versions.remove(path);
	sendNotification(QStringLiteral("textDocument/didClose"), QJsonObject {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
	});
}

QList<LspTextEdit> LspClient::parseTextEdits(const QJsonValue &value)
{
	QList<LspTextEdit> edits;
	for (const QJsonValue &v : value.toArray()) {
		const QJsonObject o = v.toObject();
		const QJsonObject range = o.value("range").toObject();
		LspTextEdit e;
		e.startLine = range.value("start").toObject().value("line").toInt();
		e.startCharacter = range.value("start").toObject().value("character").toInt();
		e.endLine = range.value("end").toObject().value("line").toInt();
		e.endCharacter = range.value("end").toObject().value("character").toInt();
		e.newText = o.value("newText").toString();
		edits << e;
	}
	return edits;
}

namespace {
QString markupText(const QJsonValue &value)
{
	if (value.isString()) {
		return value.toString();
	}
	return value.toObject().value("value").toString();
}

LspTextEdit rangeEdit(const QJsonObject &range)
{
	LspTextEdit e;
	e.startLine = range.value("start").toObject().value("line").toInt();
	e.startCharacter = range.value("start").toObject().value("character").toInt();
	e.endLine = range.value("end").toObject().value("line").toInt();
	e.endCharacter = range.value("end").toObject().value("character").toInt();
	return e;
}
} // namespace

LspCompletionItem LspClient::parseCompletionItem(const QJsonObject &o)
{
	LspCompletionItem item;
	item.raw = o;
	item.label = o.value("label").toString().trimmed();
	item.detail = o.value("detail").toString();
	const QJsonObject labelDetails = o.value("labelDetails").toObject();
	item.labelDetail = (labelDetails.value("detail").toString() + QLatin1Char(' ') + labelDetails.value("description").toString()).trimmed();
	item.kind = o.value("kind").toInt();
	item.filterText = o.value("filterText").toString(item.label);
	item.insertText = o.value("insertText").toString(item.label);
	item.isSnippet = o.value("insertTextFormat").toInt() == 2;
	item.sortText = o.value("sortText").toString();
	item.documentation = markupText(o.value("documentation"));
	item.preselect = o.value("preselect").toBool();
	item.deprecated = o.value("deprecated").toBool();
	for (const QJsonValue &tag : o.value("tags").toArray()) {
		if (tag.toInt() == 1) {
			item.deprecated = true;
		}
	}
	for (const QJsonValue &c : o.value("commitCharacters").toArray()) {
		item.commitCharacters << c.toString();
	}
	item.additionalEdits = parseTextEdits(o.value("additionalTextEdits"));
	const QJsonObject textEdit = o.value("textEdit").toObject();
	if (!textEdit.isEmpty()) {
		QJsonObject range = textEdit.value("range").toObject();
		if (range.isEmpty()) {
			// InsertReplaceEdit: replace the whole word like VS Code's default.
			range = textEdit.value("replace").toObject();
		}
		item.hasEdit = true;
		item.edit = rangeEdit(range);
		item.edit.newText = textEdit.value("newText").toString();
		item.insertText = item.edit.newText;
	}
	return item;
}

void LspClient::requestCompletion(const QString &path, int line, int character, std::function<void(QList<LspCompletionItem>)> callback)
{
	requestCompletionList(path, line, character, QString(), [callback](QList<LspCompletionItem> items, bool) { callback(items); });
}

void LspClient::requestCompletionList(const QString &path, int line, int character, const QString &triggerCharacter,
	std::function<void(QList<LspCompletionItem>, bool)> callback)
{
	QJsonObject params = textDocumentPosition(path, line, character);
	params["context"] = triggerCharacter.isEmpty() ? QJsonObject { { "triggerKind", 1 } }
												   : QJsonObject { { "triggerKind", 2 }, { "triggerCharacter", triggerCharacter } };
	sendRequest(QStringLiteral("textDocument/completion"), params, [callback](const QJsonValue &result) {
		const QJsonObject list = result.toObject();
		const QJsonArray items = result.isArray() ? result.toArray() : list.value("items").toArray();
		// CompletionList.itemDefaults (LSP 3.17): commit characters and edit ranges shared by every item.
		const QJsonObject defaults = list.value("itemDefaults").toObject();
		QList<LspCompletionItem> out;
		out.reserve(items.size());
		for (const QJsonValue &v : items) {
			QJsonObject o = v.toObject();
			if (!defaults.isEmpty()) {
				if (!o.contains("commitCharacters") && defaults.contains("commitCharacters")) {
					o["commitCharacters"] = defaults.value("commitCharacters");
				}
				if (!o.contains("insertTextFormat") && defaults.contains("insertTextFormat")) {
					o["insertTextFormat"] = defaults.value("insertTextFormat");
				}
				if (!o.contains("textEdit") && defaults.contains("editRange")) {
					QJsonObject range = defaults.value("editRange").toObject();
					if (range.contains("replace")) {
						range = range.value("replace").toObject();
					}
					o["textEdit"] = QJsonObject { { "range", range }, { "newText", o.value("textEditText").toString(o.value("insertText").toString(o.value("label").toString())) } };
				}
			}
			out << parseCompletionItem(o);
		}
		callback(out, list.value("isIncomplete").toBool());
	});
}

void LspClient::resolveCompletion(const LspCompletionItem &item, std::function<void(LspCompletionItem)> callback)
{
	const QJsonObject provider = m_serverCapabilities.value(QStringLiteral("completionProvider")).toObject();
	if (!provider.value(QStringLiteral("resolveProvider")).toBool() || item.raw.isEmpty()) {
		callback(item);
		return;
	}
	sendRequest(QStringLiteral("completionItem/resolve"), item.raw, [item, callback](const QJsonValue &result) {
		const QJsonObject o = result.toObject();
		if (o.isEmpty()) {
			callback(item);
			return;
		}
		LspCompletionItem resolved = item;
		const LspCompletionItem fresh = parseCompletionItem(o);
		if (!fresh.detail.isEmpty()) {
			resolved.detail = fresh.detail;
		}
		if (!fresh.documentation.isEmpty()) {
			resolved.documentation = fresh.documentation;
		}
		if (!fresh.additionalEdits.isEmpty()) {
			resolved.additionalEdits = fresh.additionalEdits;
		}
		resolved.raw = o;
		callback(resolved);
	});
}

QStringList LspClient::completionTriggerCharacters() const
{
	QStringList out;
	const QJsonObject provider = m_serverCapabilities.value(QStringLiteral("completionProvider")).toObject();
	for (const QJsonValue &v : provider.value(QStringLiteral("triggerCharacters")).toArray()) {
		out << v.toString();
	}
	return out;
}

void LspClient::requestInlineCompletion(const QString &path, int line, int character, bool explicitRequest,
	std::function<void(QList<LspInlineCompletion>)> callback)
{
	if (!hasCapability(QStringLiteral("inlineCompletionProvider"))) {
		callback({});
		return;
	}
	QJsonObject params = textDocumentPosition(path, line, character);
	params["context"] = QJsonObject { { "triggerKind", explicitRequest ? 1 : 2 } };
	sendRequest(QStringLiteral("textDocument/inlineCompletion"), params, [callback](const QJsonValue &result) {
		const QJsonArray items = result.isArray() ? result.toArray() : result.toObject().value("items").toArray();
		QList<LspInlineCompletion> out;
		for (const QJsonValue &v : items) {
			const QJsonObject o = v.toObject();
			LspInlineCompletion c;
			const QJsonValue insert = o.value("insertText");
			c.text = insert.isString() ? insert.toString() : insert.toObject().value("value").toString();
			if (o.contains("range")) {
				c.hasRange = true;
				c.range = rangeEdit(o.value("range").toObject());
			}
			if (!c.text.isEmpty()) {
				out << c;
			}
		}
		callback(out);
	});
}

void LspClient::requestHover(const QString &path, int line, int character, std::function<void(QString)> callback)
{
	sendRequest(QStringLiteral("textDocument/hover"), textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		const QJsonValue contents = result.toObject().value("contents");
		QString text;
		if (contents.isString()) {
			text = contents.toString();
		} else if (contents.isArray()) {
			QStringList parts;
			for (const QJsonValue &v : contents.toArray()) {
				parts << (v.isString() ? v.toString() : v.toObject().value("value").toString());
			}
			text = parts.join(QStringLiteral("\n\n"));
		} else {
			text = contents.toObject().value("value").toString();
		}
		callback(text.trimmed());
	});
}

void LspClient::requestDefinition(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback, const QString &method)
{
	sendRequest(method, textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		QList<LspLocation> out;
		QJsonArray arr = result.isArray() ? result.toArray() : QJsonArray { result };
		for (const QJsonValue &v : arr) {
			const QJsonObject o = v.toObject();
			if (o.isEmpty()) {
				continue;
			}
			const QString uri = o.contains("targetUri") ? o.value("targetUri").toString() : o.value("uri").toString();
			const QJsonObject range = o.contains("targetSelectionRange") ? o.value("targetSelectionRange").toObject() : o.value("range").toObject();
			LspLocation loc;
			loc.path = toPath(uri);
			loc.line = range.value("start").toObject().value("line").toInt();
			loc.character = range.value("start").toObject().value("character").toInt();
			out << loc;
		}
		callback(out);
	});
}

void LspClient::requestFormatting(const QString &path, int tabSize, bool insertSpaces, std::function<void(QList<LspTextEdit>)> callback)
{
	const QJsonObject params {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
		{ "options", QJsonObject { { "tabSize", tabSize }, { "insertSpaces", insertSpaces } } },
	};
	sendRequest(QStringLiteral("textDocument/formatting"), params, [callback](const QJsonValue &result) {
		callback(parseTextEdits(result));
	});
}

void LspClient::requestRangeFormatting(const QString &path, int startLine, int startCharacter, int endLine, int endCharacter, int tabSize,
	bool insertSpaces, std::function<void(QList<LspTextEdit>)> callback)
{
	const QJsonObject params {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
		{ "range", QJsonObject {
			{ "start", QJsonObject { { "line", startLine }, { "character", startCharacter } } },
			{ "end", QJsonObject { { "line", endLine }, { "character", endCharacter } } } } },
		{ "options", QJsonObject { { "tabSize", tabSize }, { "insertSpaces", insertSpaces } } },
	};
	sendRequest(QStringLiteral("textDocument/rangeFormatting"), params, [callback](const QJsonValue &result) {
		callback(parseTextEdits(result));
	});
}

LspWorkspaceEdit LspClient::parseWorkspaceEdit(const QJsonObject &edit)
{
	LspWorkspaceEdit out;
	const QJsonObject changes = edit.value("changes").toObject();
	for (auto it = changes.constBegin(); it != changes.constEnd(); ++it) {
		out[toPath(it.key())] += parseTextEdits(it.value());
	}
	for (const QJsonValue &v : edit.value("documentChanges").toArray()) {
		const QJsonObject change = v.toObject();
		if (change.contains("textDocument")) {
			out[toPath(change.value("textDocument").toObject().value("uri").toString())] += parseTextEdits(change.value("edits"));
		}
	}
	return out;
}

namespace {

LspSymbol parseSymbol(const QJsonObject &o)
{
	LspSymbol s;
	s.name = o.value("name").toString();
	s.detail = o.value("detail").toString();
	s.kind = o.value("kind").toInt();
	QJsonObject range = o.value("selectionRange").toObject();
	if (range.isEmpty()) {
		range = o.value("location").toObject().value("range").toObject();
	}
	const QJsonObject full = o.contains("range") ? o.value("range").toObject() : o.value("location").toObject().value("range").toObject();
	s.line = range.value("start").toObject().value("line").toInt();
	s.character = range.value("start").toObject().value("character").toInt();
	s.endLine = full.value("end").toObject().value("line").toInt(s.line);
	for (const QJsonValue &c : o.value("children").toArray()) {
		s.children << parseSymbol(c.toObject());
	}
	return s;
}

QList<LspLocation> parseLocations(const QJsonValue &result)
{
	QList<LspLocation> out;
	for (const QJsonValue &v : result.toArray()) {
		const QJsonObject o = v.toObject();
		const QJsonObject range = o.value("range").toObject();
		LspLocation loc;
		loc.path = LspClient::toPath(o.value("uri").toString());
		loc.line = range.value("start").toObject().value("line").toInt();
		loc.character = range.value("start").toObject().value("character").toInt();
		loc.endLine = range.value("end").toObject().value("line").toInt();
		loc.endCharacter = range.value("end").toObject().value("character").toInt();
		out << loc;
	}
	return out;
}

} // namespace

void LspClient::requestSymbols(const QString &path, std::function<void(QList<LspSymbol>)> callback)
{
	sendRequest(QStringLiteral("textDocument/documentSymbol"), QJsonObject { { "textDocument", QJsonObject { { "uri", toUri(path) } } } },
		[callback](const QJsonValue &result) {
			QList<LspSymbol> out;
			for (const QJsonValue &v : result.toArray()) {
				out << parseSymbol(v.toObject());
			}
			callback(out);
		});
}

void LspClient::requestSignatureHelp(const QString &path, int line, int character, std::function<void(QList<LspSignature>, int)> callback)
{
	sendRequest(QStringLiteral("textDocument/signatureHelp"), textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		const QJsonObject o = result.toObject();
		QList<LspSignature> out;
		const int activeSignature = o.value("activeSignature").toInt();
		const int defaultParam = o.value("activeParameter").toInt();
		for (const QJsonValue &v : o.value("signatures").toArray()) {
			const QJsonObject sig = v.toObject();
			LspSignature s;
			s.label = sig.value("label").toString();
			const QJsonValue doc = sig.value("documentation");
			s.documentation = doc.isString() ? doc.toString() : doc.toObject().value("value").toString();
			const int param = sig.contains("activeParameter") ? sig.value("activeParameter").toInt() : defaultParam;
			const QJsonArray params = sig.value("parameters").toArray();
			if (param >= 0 && param < params.size()) {
				const QJsonValue label = params.at(param).toObject().value("label");
				if (label.isArray()) {
					s.activeStart = label.toArray().at(0).toInt();
					s.activeEnd = label.toArray().at(1).toInt();
				} else {
					s.activeStart = s.label.indexOf(label.toString());
					s.activeEnd = s.activeStart < 0 ? -1 : s.activeStart + int(label.toString().size());
				}
			}
			out << s;
		}
		callback(out, activeSignature);
	});
}

void LspClient::requestReferences(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback)
{
	QJsonObject params = textDocumentPosition(path, line, character);
	params["context"] = QJsonObject { { "includeDeclaration", true } };
	sendRequest(QStringLiteral("textDocument/references"), params, [callback](const QJsonValue &result) { callback(parseLocations(result)); });
}

void LspClient::requestDocumentHighlights(const QString &path, int line, int character, std::function<void(QList<LspHighlight>)> callback)
{
	sendRequest(QStringLiteral("textDocument/documentHighlight"), textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		QList<LspHighlight> out;
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject range = v.toObject().value(QStringLiteral("range")).toObject();
			const QJsonObject start = range.value(QStringLiteral("start")).toObject();
			const QJsonObject end = range.value(QStringLiteral("end")).toObject();
			out << LspHighlight { start.value(QStringLiteral("line")).toInt(), start.value(QStringLiteral("character")).toInt(),
				end.value(QStringLiteral("line")).toInt(), end.value(QStringLiteral("character")).toInt(), v.toObject().value(QStringLiteral("kind")).toInt(1) };
		}
		callback(out);
	});
}

void LspClient::requestRename(const QString &path, int line, int character, const QString &newName, std::function<void(LspWorkspaceEdit, QString)> callback)
{
	QJsonObject params = textDocumentPosition(path, line, character);
	params["newName"] = newName;
	sendRequest(QStringLiteral("textDocument/rename"), params, [callback](const QJsonValue &result) {
		if (!result.isObject()) {
			callback({}, LspClient::tr("The symbol can't be renamed here"));
			return;
		}
		callback(parseWorkspaceEdit(result.toObject()), QString());
	});
}

void LspClient::requestCodeActions(const QString &path, int line, int character, int endLine, int endCharacter,
	const QList<LspDiagnostic> &diagnostics, std::function<void(QList<LspCodeAction>)> callback)
{
	QJsonArray diags;
	for (const LspDiagnostic &d : diagnostics) {
		diags.append(QJsonObject {
			{ "range", QJsonObject {
				{ "start", QJsonObject { { "line", d.line }, { "character", d.character } } },
				{ "end", QJsonObject { { "line", d.endLine }, { "character", d.endCharacter } } } } },
			{ "severity", d.severity },
			{ "message", d.message },
			{ "source", d.source },
		});
	}
	const QJsonObject params {
		{ "textDocument", QJsonObject { { "uri", toUri(path) } } },
		{ "range", QJsonObject {
			{ "start", QJsonObject { { "line", line }, { "character", character } } },
			{ "end", QJsonObject { { "line", endLine }, { "character", endCharacter } } } } },
		{ "context", QJsonObject { { "diagnostics", diags } } },
	};
	sendRequest(QStringLiteral("textDocument/codeAction"), params, [callback](const QJsonValue &result) {
		QList<LspCodeAction> out;
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject o = v.toObject();
			LspCodeAction a;
			a.title = o.value("title").toString();
			if (o.value("command").isString()) {
				a.command = o; // bare Command
			} else {
				a.kind = o.value("kind").toString();
				a.preferred = o.value("isPreferred").toBool();
				a.edit = parseWorkspaceEdit(o.value("edit").toObject());
				a.command = o.value("command").toObject();
			}
			out << a;
		}
		callback(out);
	});
}

namespace {

LspHierarchyItem parseHierarchyItem(const QJsonObject &o)
{
	LspHierarchyItem item;
	item.name = o.value(QStringLiteral("name")).toString();
	item.detail = o.value(QStringLiteral("detail")).toString();
	item.kind = o.value(QStringLiteral("kind")).toInt();
	item.path = LspClient::toPath(o.value(QStringLiteral("uri")).toString());
	const QJsonObject start = o.value(QStringLiteral("selectionRange")).toObject().value(QStringLiteral("start")).toObject();
	item.line = start.value(QStringLiteral("line")).toInt();
	item.character = start.value(QStringLiteral("character")).toInt();
	item.raw = o;
	return item;
}

QString labelText(const QJsonValue &label)
{
	if (label.isString()) {
		return label.toString();
	}
	QString out;
	for (const QJsonValue &part : label.toArray()) {
		out += part.toObject().value(QStringLiteral("value")).toString();
	}
	return out;
}

} // namespace

void LspClient::requestSemanticTokens(const QString &path, std::function<void(QList<LspSemanticToken>)> callback)
{
	const QJsonObject params { { "textDocument", QJsonObject { { "uri", toUri(path) } } } };
	sendRequest(QStringLiteral("textDocument/semanticTokens/full"), params, [this, callback](const QJsonValue &result) {
		QList<LspSemanticToken> tokens;
		const QJsonArray data = result.toObject().value(QStringLiteral("data")).toArray();
		int line = 0;
		int start = 0;
		for (int i = 0; i + 4 < data.size(); i += 5) {
			const int deltaLine = data.at(i).toInt();
			const int deltaStart = data.at(i + 1).toInt();
			line += deltaLine;
			start = deltaLine == 0 ? start + deltaStart : deltaStart;
			LspSemanticToken t;
			t.line = line;
			t.start = start;
			t.length = data.at(i + 2).toInt();
			t.type = m_tokenTypes.value(data.at(i + 3).toInt());
			const int mods = data.at(i + 4).toInt();
			for (int b = 0; b < m_tokenModifiers.size() && b < 31; ++b) {
				if (mods & (1 << b)) {
					t.modifiers << m_tokenModifiers.at(b);
				}
			}
			tokens << t;
		}
		callback(tokens);
	});
}

void LspClient::requestInlayHints(const QString &path, int startLine, int endLine, std::function<void(QList<LspInlayHint>)> callback)
{
	const QJsonObject params { { "textDocument", QJsonObject { { "uri", toUri(path) } } },
		{ "range", QJsonObject { { "start", QJsonObject { { "line", startLine }, { "character", 0 } } }, { "end", QJsonObject { { "line", endLine }, { "character", 0 } } } } } };
	sendRequest(QStringLiteral("textDocument/inlayHint"), params, [callback](const QJsonValue &result) {
		QList<LspInlayHint> hints;
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject o = v.toObject();
			LspInlayHint h;
			const QJsonObject pos = o.value(QStringLiteral("position")).toObject();
			h.line = pos.value(QStringLiteral("line")).toInt();
			h.character = pos.value(QStringLiteral("character")).toInt();
			h.label = labelText(o.value(QStringLiteral("label")));
			h.kind = o.value(QStringLiteral("kind")).toInt();
			h.paddingLeft = o.value(QStringLiteral("paddingLeft")).toBool();
			h.paddingRight = o.value(QStringLiteral("paddingRight")).toBool();
			const QJsonValue tip = o.value(QStringLiteral("tooltip"));
			h.tooltip = tip.isString() ? tip.toString() : tip.toObject().value(QStringLiteral("value")).toString();
			if (!h.label.isEmpty()) {
				hints << h;
			}
		}
		callback(hints);
	});
}

void LspClient::requestCodeLenses(const QString &path, std::function<void(QList<LspCodeLens>)> callback)
{
	const QJsonObject params { { "textDocument", QJsonObject { { "uri", toUri(path) } } } };
	const bool canResolve = m_serverCapabilities.value(QStringLiteral("codeLensProvider")).toObject().value(QStringLiteral("resolveProvider")).toBool();
	QPointer<LspClient> self(this);
	sendRequest(QStringLiteral("textDocument/codeLens"), params, [self, callback, canResolve](const QJsonValue &result) {
		if (!self) {
			return;
		}
		auto lenses = std::make_shared<QList<LspCodeLens>>();
		auto pending = std::make_shared<int>(0);
		auto finish = [lenses, callback] {
			QList<LspCodeLens> done;
			for (const LspCodeLens &l : std::as_const(*lenses)) {
				if (!l.title.isEmpty()) {
					done << l;
				}
			}
			callback(done);
		};
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject o = v.toObject();
			LspCodeLens lens;
			const QJsonObject start = o.value(QStringLiteral("range")).toObject().value(QStringLiteral("start")).toObject();
			lens.line = start.value(QStringLiteral("line")).toInt();
			lens.character = start.value(QStringLiteral("character")).toInt();
			lens.command = o.value(QStringLiteral("command")).toObject();
			lens.title = lens.command.value(QStringLiteral("title")).toString();
			lens.raw = o;
			lenses->append(lens);
		}
		// Lenses without a command are filled in by codeLens/resolve.
		for (int i = 0; i < lenses->size(); ++i) {
			if (!(*lenses)[i].command.isEmpty() || !canResolve) {
				continue;
			}
			++*pending;
			self->sendRequest(QStringLiteral("codeLens/resolve"), (*lenses)[i].raw, [lenses, pending, i, finish](const QJsonValue &resolved) {
				const QJsonObject command = resolved.toObject().value(QStringLiteral("command")).toObject();
				(*lenses)[i].command = command;
				(*lenses)[i].title = command.value(QStringLiteral("title")).toString();
				if (--*pending == 0) {
					finish();
				}
			});
		}
		if (*pending == 0) {
			finish();
		}
	});
}

void LspClient::prepareHierarchy(const QString &kind, const QString &path, int line, int character, std::function<void(QList<LspHierarchyItem>)> callback)
{
	const QString method = kind == QLatin1String("type") ? QStringLiteral("textDocument/prepareTypeHierarchy") : QStringLiteral("textDocument/prepareCallHierarchy");
	sendRequest(method, textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		QList<LspHierarchyItem> items;
		for (const QJsonValue &v : result.toArray()) {
			items << parseHierarchyItem(v.toObject());
		}
		callback(items);
	});
}

void LspClient::requestHierarchy(const QString &direction, const LspHierarchyItem &item, std::function<void(QList<QPair<LspHierarchyItem, QList<LspLocation>>>)> callback)
{
	const bool calls = direction.endsWith(QLatin1String("Calls"));
	const QString method = (calls ? QStringLiteral("callHierarchy/") : QStringLiteral("typeHierarchy/")) + direction;
	sendRequest(method, QJsonObject { { "item", item.raw } }, [direction, item, callback](const QJsonValue &result) {
		QList<QPair<LspHierarchyItem, QList<LspLocation>>> out;
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject o = v.toObject();
			if (direction == QLatin1String("incomingCalls") || direction == QLatin1String("outgoingCalls")) {
				const LspHierarchyItem other = parseHierarchyItem(o.value(direction == QLatin1String("incomingCalls") ? QStringLiteral("from") : QStringLiteral("to")).toObject());
				QList<LspLocation> sites;
				// Incoming: the ranges are in the caller; outgoing: in the item itself.
				const QString sitePath = direction == QLatin1String("incomingCalls") ? other.path : item.path;
				for (const QJsonValue &r : o.value(QStringLiteral("fromRanges")).toArray()) {
					const QJsonObject start = r.toObject().value(QStringLiteral("start")).toObject();
					LspLocation loc;
					loc.path = sitePath;
					loc.line = start.value(QStringLiteral("line")).toInt();
					loc.character = start.value(QStringLiteral("character")).toInt();
					sites << loc;
				}
				out << qMakePair(other, sites);
			} else {
				out << qMakePair(parseHierarchyItem(o), QList<LspLocation>());
			}
		}
		callback(out);
	});
}

void LspClient::requestWorkspaceSymbols(const QString &query, std::function<void(QList<LspHierarchyItem>)> callback)
{
	sendRequest(QStringLiteral("workspace/symbol"), QJsonObject { { "query", query } }, [callback](const QJsonValue &result) {
		QList<LspHierarchyItem> items;
		for (const QJsonValue &v : result.toArray()) {
			const QJsonObject o = v.toObject();
			LspHierarchyItem item;
			item.name = o.value(QStringLiteral("name")).toString();
			item.detail = o.value(QStringLiteral("containerName")).toString();
			item.kind = o.value(QStringLiteral("kind")).toInt();
			const QJsonObject location = o.value(QStringLiteral("location")).toObject();
			item.path = LspClient::toPath(location.value(QStringLiteral("uri")).toString());
			const QJsonObject start = location.value(QStringLiteral("range")).toObject().value(QStringLiteral("start")).toObject();
			item.line = start.value(QStringLiteral("line")).toInt();
			item.character = start.value(QStringLiteral("character")).toInt();
			items << item;
		}
		callback(items);
	});
}

void LspClient::executeCommand(const QJsonObject &command)
{
	if (command.isEmpty()) {
		return;
	}
	sendRequest(QStringLiteral("workspace/executeCommand"),
		QJsonObject { { "command", command.value("command") }, { "arguments", command.value("arguments") } },
		[](const QJsonValue &) {});
}

void LspClient::executeCommandWithResult(const QString &command, const QJsonArray &arguments, std::function<void(const QJsonValue &)> callback)
{
	sendRequest(QStringLiteral("workspace/executeCommand"), QJsonObject { { "command", command }, { "arguments", arguments } },
		[callback](const QJsonValue &result) { callback(result); });
}

void LspClient::notifyConfigurationChanged()
{
	if (m_initialized) {
		// Servers that pull settings re-request them; others read "settings" directly.
		const QJsonValue settings = m_configProvider ? m_configProvider(QString()) : QJsonValue(QJsonObject());
		sendNotification(QStringLiteral("workspace/didChangeConfiguration"), QJsonObject { { "settings", settings.isNull() ? QJsonValue(QJsonObject()) : settings } });
	}
}

void LspClient::setWorkspaceFolders(const QStringList &folders)
{
	QStringList next=folders;if(next.isEmpty())next<<m_rootPath;next.removeDuplicates();
	const auto before=m_workspaceFolders.isEmpty()?QStringList{m_rootPath}:m_workspaceFolders;if(next==before)return;
	QJsonArray added,removed;for(const auto &path:next)if(!before.contains(path))added.append(QJsonObject{{"uri",toUri(path)},{"name",QFileInfo(path).fileName()}});for(const auto &path:before)if(!next.contains(path))removed.append(QJsonObject{{"uri",toUri(path)},{"name",QFileInfo(path).fileName()}});
	m_workspaceFolders=next;
	if(isReady())sendNotification(QStringLiteral("workspace/didChangeWorkspaceFolders"),QJsonObject{{"event",QJsonObject{{"added",added},{"removed",removed}}}});
}
