#include "lsp/LspClient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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
			emit stopped(QStringLiteral("%1 exited with code %2").arg(m_serverId).arg(code));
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
					{ "snippetSupport", false },
					{ "documentationFormat", QJsonArray { "plaintext", "markdown" } },
				} },
				{ "contextSupport", true },
			} },
			{ "hover", QJsonObject { { "contentFormat", QJsonArray { "plaintext", "markdown" } } } },
			{ "definition", QJsonObject { { "linkSupport", false } } },
			{ "formatting", QJsonObject { { "dynamicRegistration", false } } },
			{ "publishDiagnostics", QJsonObject { { "relatedInformation", false } } },
		} },
		{ "workspace", QJsonObject {
			{ "configuration", true },
			{ "workspaceFolders", true },
		} },
		{ "window", QJsonObject { { "workDoneProgress", true } } },
		{ "general", QJsonObject { { "positionEncodings", QJsonArray { "utf-16" } } } },
	};

	const QJsonObject params {
		{ "processId", static_cast<qint64>(QCoreApplication::applicationPid()) },
		{ "clientInfo", QJsonObject { { "name", "RYTE" }, { "version", QStringLiteral(RYTE_VERSION) } } },
		{ "rootUri", toUri(m_rootPath) },
		{ "rootPath", m_rootPath },
		{ "workspaceFolders", QJsonArray { QJsonObject { { "uri", toUri(m_rootPath) }, { "name", QFileInfo(m_rootPath).fileName() } } } },
		{ "capabilities", capabilities },
	};

	sendRequest(QStringLiteral("initialize"), params, [this](const QJsonValue &) {
		m_initialized = true;
		sendMessage(QJsonObject { { "jsonrpc", "2.0" }, { "method", "initialized" }, { "params", QJsonObject() } });
		const QList<QJsonObject> queued = m_queue;
		m_queue.clear();
		for (const QJsonObject &msg : queued) {
			sendMessage(msg);
		}
		emit logMessage(QStringLiteral("[%1] ready").arg(m_serverId));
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
	const QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
	m_process.write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n");
	m_process.write(body);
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
	while (true) {
		const int headerEnd = m_buffer.indexOf("\r\n\r\n");
		if (headerEnd < 0) {
			return;
		}
		int length = -1;
		for (const QByteArray &line : m_buffer.left(headerEnd).split('\n')) {
			const QByteArray trimmed = line.trimmed();
			if (trimmed.toLower().startsWith("content-length:")) {
				length = trimmed.mid(15).trimmed().toInt();
			}
		}
		if (length < 0) {
			m_buffer.remove(0, headerEnd + 4);
			continue;
		}
		if (m_buffer.size() < headerEnd + 4 + length) {
			return;
		}
		const QByteArray body = m_buffer.mid(headerEnd + 4, length);
		m_buffer.remove(0, headerEnd + 4 + length);
		const QJsonDocument doc = QJsonDocument::fromJson(body);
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
			const int count = message.value("params").toObject().value("items").toArray().size();
			for (int i = 0; i < count; ++i) {
				items.append(QJsonValue());
			}
			result = items;
		} else if (method == QLatin1String("workspace/workspaceFolders")) {
			result = QJsonArray { QJsonObject { { "uri", toUri(m_rootPath) }, { "name", QFileInfo(m_rootPath).fileName() } } };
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

void LspClient::requestCompletion(const QString &path, int line, int character, std::function<void(QList<LspCompletionItem>)> callback)
{
	sendRequest(QStringLiteral("textDocument/completion"), textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
		QJsonArray items = result.isArray() ? result.toArray() : result.toObject().value("items").toArray();
		QList<LspCompletionItem> out;
		out.reserve(items.size());
		for (const QJsonValue &v : items) {
			const QJsonObject o = v.toObject();
			LspCompletionItem item;
			item.label = o.value("label").toString().trimmed();
			item.detail = o.value("detail").toString();
			item.kind = o.value("kind").toInt();
			item.filterText = o.value("filterText").toString(item.label);
			item.insertText = o.value("insertText").toString(item.label);
			item.isSnippet = o.value("insertTextFormat").toInt() == 2;
			const QJsonObject textEdit = o.value("textEdit").toObject();
			if (!textEdit.isEmpty()) {
				QJsonObject range = textEdit.value("range").toObject();
				if (range.isEmpty()) {
					range = textEdit.value("replace").toObject();
				}
				item.hasEdit = true;
				item.edit.startLine = range.value("start").toObject().value("line").toInt();
				item.edit.startCharacter = range.value("start").toObject().value("character").toInt();
				item.edit.endLine = range.value("end").toObject().value("line").toInt();
				item.edit.endCharacter = range.value("end").toObject().value("character").toInt();
				item.edit.newText = textEdit.value("newText").toString();
				item.insertText = item.edit.newText;
			}
			out << item;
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

void LspClient::requestDefinition(const QString &path, int line, int character, std::function<void(QList<LspLocation>)> callback)
{
	sendRequest(QStringLiteral("textDocument/definition"), textDocumentPosition(path, line, character), [callback](const QJsonValue &result) {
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
