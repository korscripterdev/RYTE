#include "ai/AiProtocol.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <utility>

namespace Ai {

QList<Provider> defaultProviders()
{
	const auto p = [](const char *id, const char *name, Kind kind, const char *url, const char *env, bool key = true) {
		Provider r;
		r.id = QString::fromLatin1(id);
		r.name = QString::fromLatin1(name);
		r.kind = kind;
		r.baseUrl = QString::fromLatin1(url);
		r.keyEnv = QString::fromLatin1(env);
		r.needsKey = key;
		return r;
	};
	return {
		p("anthropic", "Anthropic (Claude)", Kind::Anthropic, "https://api.anthropic.com", "ANTHROPIC_API_KEY"),
		p("openai", "OpenAI", Kind::OpenAI, "https://api.openai.com/v1", "OPENAI_API_KEY"),
		p("google", "Google AI Studio (Gemini)", Kind::OpenAI, "https://generativelanguage.googleapis.com/v1beta/openai", "GEMINI_API_KEY"),
		p("openrouter", "OpenRouter", Kind::OpenAI, "https://openrouter.ai/api/v1", "OPENROUTER_API_KEY"),
		p("nvidia", "NVIDIA NIM", Kind::OpenAI, "https://integrate.api.nvidia.com/v1", "NVIDIA_API_KEY"),
		p("xai", "xAI (Grok)", Kind::OpenAI, "https://api.x.ai/v1", "XAI_API_KEY"),
		p("ollama", "Ollama (this computer)", Kind::OpenAI, "http://localhost:11434/v1", "", false),
	};
}

Provider providerFromJson(const QJsonObject &o)
{
	Provider p;
	p.id = o.value(QStringLiteral("id")).toString();
	p.name = o.value(QStringLiteral("name")).toString(p.id);
	p.kind = o.value(QStringLiteral("kind")).toString() == QLatin1String("anthropic") ? Kind::Anthropic : Kind::OpenAI;
	p.baseUrl = o.value(QStringLiteral("baseUrl")).toString();
	while (p.baseUrl.endsWith(QLatin1Char('/'))) {
		p.baseUrl.chop(1);
	}
	p.model = o.value(QStringLiteral("model")).toString().trimmed(); // a pasted name can bring a line break
	p.keyEnv = o.value(QStringLiteral("keyEnv")).toString();
	p.needsKey = o.value(QStringLiteral("needsKey")).toBool(true);
	return p;
}

QJsonObject providerToJson(const Provider &p)
{
	QJsonObject o {
		{ QStringLiteral("id"), p.id },
		{ QStringLiteral("name"), p.name },
		{ QStringLiteral("kind"), p.kind == Kind::Anthropic ? QStringLiteral("anthropic") : QStringLiteral("openai") },
		{ QStringLiteral("baseUrl"), p.baseUrl },
		{ QStringLiteral("model"), p.model.trimmed() },
		{ QStringLiteral("keyEnv"), p.keyEnv },
	};
	if (!p.needsKey) {
		o.insert(QStringLiteral("needsKey"), false);
	}
	return o;
}

QJsonObject messageToJson(const Message &m)
{
	QJsonObject o { { QStringLiteral("role"), m.role }, { QStringLiteral("text"), m.text } };
	if (!m.toolCalls.isEmpty()) {
		QJsonArray calls;
		for (const ToolCall &c : m.toolCalls) {
			calls.append(QJsonObject { { QStringLiteral("id"), c.id }, { QStringLiteral("name"), c.name }, { QStringLiteral("arguments"), c.arguments } });
		}
		o.insert(QStringLiteral("toolCalls"), calls);
	}
	if (m.role == QLatin1String("tool")) {
		o.insert(QStringLiteral("toolCallId"), m.toolCallId);
		o.insert(QStringLiteral("toolName"), m.toolName);
		o.insert(QStringLiteral("isError"), m.isError);
		if (!m.imagePath.isEmpty()) o.insert(QStringLiteral("image"), m.imagePath);
	}
	return o;
}

Message messageFromJson(const QJsonObject &o)
{
	Message m;
	m.role = o.value(QStringLiteral("role")).toString();
	m.text = o.value(QStringLiteral("text")).toString();
	for (const QJsonValue &v : o.value(QStringLiteral("toolCalls")).toArray()) {
		const QJsonObject c = v.toObject();
		m.toolCalls.append({ c.value(QStringLiteral("id")).toString(), c.value(QStringLiteral("name")).toString(), c.value(QStringLiteral("arguments")).toObject() });
	}
	m.toolCallId = o.value(QStringLiteral("toolCallId")).toString();
	m.toolName = o.value(QStringLiteral("toolName")).toString();
	m.isError = o.value(QStringLiteral("isError")).toBool();
	m.imagePath = o.value(QStringLiteral("image")).toString();
	return m;
}

QString chatPath(Kind kind)
{
	return kind == Kind::Anthropic ? QStringLiteral("/v1/messages") : QStringLiteral("/chat/completions");
}

QString modelsPath(Kind kind)
{
	return kind == Kind::Anthropic ? QStringLiteral("/v1/models") : QStringLiteral("/models");
}

QStringList parseModels(const QByteArray &json)
{
	// Both APIs answer {"data": [{"id": …}, …]}; Ollama's native list uses "models" with "name".
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	QStringList out;
	for (const QJsonValue &v : o.value(QStringLiteral("data")).toArray()) {
		out << v.toObject().value(QStringLiteral("id")).toString();
	}
	for (const QJsonValue &v : o.value(QStringLiteral("models")).toArray()) {
		out << v.toObject().value(QStringLiteral("name")).toString();
	}
	out.removeAll(QString());
	out.sort(Qt::CaseInsensitive);
	return out;
}

namespace {

// The pictures to send: only the newest few, since each costs about a thousand tokens.
QSet<int> recentImages(const QList<Message> &messages)
{
	QSet<int> out;
	for (int i = int(messages.size()) - 1; i >= 0 && out.size() < 3; --i) {
		if (!messages[i].imagePath.isEmpty() && QFileInfo::exists(messages[i].imagePath)) out.insert(i);
	}
	return out;
}

QString imageType(const QString &path)
{
	return path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive) ? QStringLiteral("image/png") : QStringLiteral("image/jpeg");
}

QByteArray imageBase64(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll().toBase64() : QByteArray();
}

} // namespace

QJsonObject requestBody(const Provider &provider, const QList<Message> &messages, const QList<Tool> &tools, const Options &options)
{
	const QSet<int> images = recentImages(messages);
	QJsonObject body { { QStringLiteral("model"), provider.model }, { QStringLiteral("stream"), options.stream } };
	if (options.temperature >= 0) {
		body.insert(QStringLiteral("temperature"), options.temperature);
	}
	QJsonArray out;
	if (provider.kind == Kind::Anthropic) {
		body.insert(QStringLiteral("max_tokens"), options.maxTokens);
		if (!options.system.isEmpty()) {
			body.insert(QStringLiteral("system"), options.system);
		}
		for (int i = 0; i < messages.size(); ++i) {
			const Message &m = messages[i];
			if (m.role == QLatin1String("tool")) {
				// Tool results are user content; consecutive ones share one message.
				QJsonObject result { { QStringLiteral("type"), QStringLiteral("tool_result") }, { QStringLiteral("tool_use_id"), m.toolCallId },
					{ QStringLiteral("content"), m.text }, { QStringLiteral("is_error"), m.isError } };
				if (images.contains(i)) {
					result.insert(QStringLiteral("content"), QJsonArray { QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), m.text } },
																 QJsonObject { { QStringLiteral("type"), QStringLiteral("image") },
																	 { QStringLiteral("source"), QJsonObject { { QStringLiteral("type"), QStringLiteral("base64") },
																									 { QStringLiteral("media_type"), imageType(m.imagePath) },
																									 { QStringLiteral("data"), QString::fromLatin1(imageBase64(m.imagePath)) } } } } });
				}
				QJsonObject last = out.isEmpty() ? QJsonObject() : out.last().toObject();
				if (last.value(QStringLiteral("role")).toString() == QLatin1String("user") && last.value(QStringLiteral("content")).isArray()) {
					QJsonArray content = last.value(QStringLiteral("content")).toArray();
					content.append(result);
					last.insert(QStringLiteral("content"), content);
					out.replace(out.size() - 1, last);
				} else {
					out.append(QJsonObject { { QStringLiteral("role"), QStringLiteral("user") }, { QStringLiteral("content"), QJsonArray { result } } });
				}
				continue;
			}
			if (m.role == QLatin1String("assistant") && !m.toolCalls.isEmpty()) {
				QJsonArray content;
				if (!m.text.isEmpty()) {
					content.append(QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), m.text } });
				}
				for (const ToolCall &c : m.toolCalls) {
					content.append(QJsonObject { { QStringLiteral("type"), QStringLiteral("tool_use") }, { QStringLiteral("id"), c.id },
						{ QStringLiteral("name"), c.name }, { QStringLiteral("input"), c.arguments } });
				}
				out.append(QJsonObject { { QStringLiteral("role"), m.role }, { QStringLiteral("content"), content } });
				continue;
			}
			out.append(QJsonObject { { QStringLiteral("role"), m.role }, { QStringLiteral("content"), m.text } });
		}
		if (!tools.isEmpty()) {
			QJsonArray t;
			for (const Tool &tool : tools) {
				t.append(QJsonObject { { QStringLiteral("name"), tool.name }, { QStringLiteral("description"), tool.description },
					{ QStringLiteral("input_schema"), tool.schema } });
			}
			body.insert(QStringLiteral("tools"), t);
		}
	} else {
		body.insert(QStringLiteral("max_tokens"), options.maxTokens);
		if (!options.system.isEmpty()) {
			out.append(QJsonObject { { QStringLiteral("role"), QStringLiteral("system") }, { QStringLiteral("content"), options.system } });
		}
		// Chat Completions takes pictures only from the user, so they follow the tool results as one user message.
		QJsonArray pictures;
		const auto flushPictures = [&] {
			if (pictures.isEmpty()) return;
			pictures.prepend(QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), QStringLiteral("Pictures from the tool results above.") } });
			out.append(QJsonObject { { QStringLiteral("role"), QStringLiteral("user") }, { QStringLiteral("content"), pictures } });
			pictures = QJsonArray();
		};
		for (int i = 0; i < messages.size(); ++i) {
			const Message &m = messages[i];
			if (m.role == QLatin1String("tool")) {
				out.append(QJsonObject { { QStringLiteral("role"), QStringLiteral("tool") }, { QStringLiteral("tool_call_id"), m.toolCallId },
					{ QStringLiteral("content"), m.text } });
				if (images.contains(i)) {
					pictures.append(QJsonObject { { QStringLiteral("type"), QStringLiteral("image_url") },
						{ QStringLiteral("image_url"), QJsonObject { { QStringLiteral("url"), QStringLiteral("data:%1;base64,%2").arg(imageType(m.imagePath), QString::fromLatin1(imageBase64(m.imagePath))) } } } });
				}
				continue;
			}
			flushPictures();
			QJsonObject o { { QStringLiteral("role"), m.role }, { QStringLiteral("content"), m.text } };
			if (!m.toolCalls.isEmpty()) {
				QJsonArray calls;
				for (const ToolCall &c : m.toolCalls) {
					calls.append(QJsonObject { { QStringLiteral("id"), c.id }, { QStringLiteral("type"), QStringLiteral("function") },
						{ QStringLiteral("function"), QJsonObject { { QStringLiteral("name"), c.name },
														  { QStringLiteral("arguments"), QString::fromUtf8(QJsonDocument(c.arguments).toJson(QJsonDocument::Compact)) } } } });
				}
				o.insert(QStringLiteral("tool_calls"), calls);
			}
			out.append(o);
		}
		flushPictures();
		if (!tools.isEmpty()) {
			QJsonArray t;
			for (const Tool &tool : tools) {
				t.append(QJsonObject { { QStringLiteral("type"), QStringLiteral("function") },
					{ QStringLiteral("function"), QJsonObject { { QStringLiteral("name"), tool.name }, { QStringLiteral("description"), tool.description },
													  { QStringLiteral("parameters"), tool.schema } } } });
			}
			body.insert(QStringLiteral("tools"), t);
		}
	}
	body.insert(QStringLiteral("messages"), out);
	return body;
}

StreamParser::StreamParser(Kind kind)
	: m_kind(kind)
{
}

void StreamParser::feed(const QByteArray &bytes)
{
	m_buffer += bytes;
	int nl;
	while ((nl = int(m_buffer.indexOf('\n'))) >= 0) {
		QByteArray l = m_buffer.left(nl);
		m_buffer.remove(0, nl + 1);
		if (l.endsWith('\r')) {
			l.chop(1);
		}
		line(l);
	}
}

void StreamParser::line(const QByteArray &l)
{
	if (!l.startsWith("data:")) {
		return; // "event:" lines repeat what the data's "type" says; blank lines end events
	}
	const QByteArray data = l.mid(5).trimmed();
	if (data == "[DONE]") {
		m_finished = true;
		return;
	}
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
	if (err.error == QJsonParseError::NoError && doc.isObject()) {
		event(doc.object());
	}
}

void StreamParser::event(const QJsonObject &o)
{
	if (o.contains(QStringLiteral("error"))) {
		const QJsonValue e = o.value(QStringLiteral("error"));
		m_error = e.isObject() ? e.toObject().value(QStringLiteral("message")).toString() : e.toString();
		m_finished = true;
		return;
	}
	if (m_kind == Kind::Anthropic) {
		const QString type = o.value(QStringLiteral("type")).toString();
		const int index = o.value(QStringLiteral("index")).toInt();
		if (type == QLatin1String("content_block_start")) {
			const QJsonObject block = o.value(QStringLiteral("content_block")).toObject();
			if (block.value(QStringLiteral("type")).toString() == QLatin1String("tool_use")) {
				m_callIndex.insert(index, int(m_calls.size()));
				m_calls.append({ block.value(QStringLiteral("id")).toString(), block.value(QStringLiteral("name")).toString(), QString() });
			}
		} else if (type == QLatin1String("content_block_delta")) {
			const QJsonObject delta = o.value(QStringLiteral("delta")).toObject();
			const QString dtype = delta.value(QStringLiteral("type")).toString();
			if (dtype == QLatin1String("text_delta")) {
				m_text += delta.value(QStringLiteral("text")).toString();
			} else if (dtype == QLatin1String("input_json_delta") && m_callIndex.contains(index)) {
				m_calls[m_callIndex.value(index)].json += delta.value(QStringLiteral("partial_json")).toString();
			}
		} else if (type == QLatin1String("message_delta")) {
			const QString reason = o.value(QStringLiteral("delta")).toObject().value(QStringLiteral("stop_reason")).toString();
			if (!reason.isEmpty()) {
				m_stopReason = reason;
			}
		} else if (type == QLatin1String("message_stop")) {
			m_finished = true;
		}
		return;
	}
	// OpenAI-compatible chunks.
	const QJsonObject choice = o.value(QStringLiteral("choices")).toArray().at(0).toObject();
	const QJsonObject delta = choice.value(QStringLiteral("delta")).toObject();
	m_text += delta.value(QStringLiteral("content")).toString();
	for (const QJsonValue &v : delta.value(QStringLiteral("tool_calls")).toArray()) {
		const QJsonObject c = v.toObject();
		const int index = c.value(QStringLiteral("index")).toInt(int(m_calls.size()));
		if (!m_callIndex.contains(index)) {
			m_callIndex.insert(index, int(m_calls.size()));
			m_calls.append(PendingCall {});
		}
		PendingCall &call = m_calls[m_callIndex.value(index)];
		if (c.contains(QStringLiteral("id"))) {
			call.id = c.value(QStringLiteral("id")).toString();
		}
		const QJsonObject fn = c.value(QStringLiteral("function")).toObject();
		if (fn.contains(QStringLiteral("name"))) {
			call.name += fn.value(QStringLiteral("name")).toString();
		}
		call.json += fn.value(QStringLiteral("arguments")).toString();
	}
	const QString reason = choice.value(QStringLiteral("finish_reason")).toString();
	if (!reason.isEmpty()) {
		m_stopReason = reason;
	}
}

QString StreamParser::takeText()
{
	return std::exchange(m_text, QString());
}

QList<ToolCall> StreamParser::toolCalls() const
{
	QList<ToolCall> out;
	for (int i = 0; i < m_calls.size(); ++i) {
		const PendingCall &c = m_calls.at(i);
		if (c.name.isEmpty()) {
			continue;
		}
		const QJsonObject args = QJsonDocument::fromJson(c.json.toUtf8()).object();
		out.append({ c.id.isEmpty() ? QStringLiteral("call_%1").arg(i) : c.id, c.name, args });
	}
	return out;
}

QString errorMessage(const QByteArray &body)
{
	const QJsonObject o = QJsonDocument::fromJson(body).object();
	const QJsonValue e = o.value(QStringLiteral("error"));
	if (e.isObject()) {
		return e.toObject().value(QStringLiteral("message")).toString();
	}
	if (e.isString()) {
		return e.toString();
	}
	if (o.contains(QStringLiteral("message"))) {
		return o.value(QStringLiteral("message")).toString();
	}
	return QString::fromUtf8(body.left(300)).trimmed();
}

QString answerText(Kind kind, const QByteArray &body, bool *refused)
{
	const QJsonObject o = QJsonDocument::fromJson(body).object();
	if (refused) {
		*refused = false;
	}
	QString text;
	if (kind == Kind::Anthropic) {
		if (o.value(QStringLiteral("stop_reason")).toString() == QLatin1String("refusal")) {
			if (refused) {
				*refused = true;
			}
			return QString();
		}
		for (const QJsonValue &block : o.value(QStringLiteral("content")).toArray()) {
			if (block.toObject().value(QStringLiteral("type")).toString() == QLatin1String("text")) {
				text += block.toObject().value(QStringLiteral("text")).toString();
			}
		}
		return text;
	}
	const QJsonObject choice = o.value(QStringLiteral("choices")).toArray().at(0).toObject();
	if (choice.value(QStringLiteral("finish_reason")).toString() == QLatin1String("content_filter")) {
		if (refused) {
			*refused = true;
		}
		return QString();
	}
	const QJsonValue content = choice.value(QStringLiteral("message")).toObject().value(QStringLiteral("content"));
	if (content.isArray()) {
		// Some services send content parts instead of one string.
		for (const QJsonValue &part : content.toArray()) {
			text += part.toObject().value(QStringLiteral("text")).toString();
		}
		return text;
	}
	return content.toString();
}

bool looksLikeApiKey(const QString &text)
{
	// Known key prefixes (OpenAI, Anthropic, Google, xAI, NVIDIA, Groq, Hugging Face, Replicate, Perplexity).
	static const QRegularExpression prefixed(QStringLiteral("^(sk-|AIza|AQ\\.|xai-|nvapi-|gsk_|hf_|r8_|pplx-)[A-Za-z0-9_\\-.]{16,}$"));
	if (prefixed.match(text).hasMatch()) {
		return true;
	}
	// Otherwise a long token mixing upper case, lower case and digits, with no path or tag
	// separators: model names are lower case ("gpt-4o", "anthropic/claude-…", "llama3:8b").
	if (text.size() < 30 || text.contains(QLatin1Char('/')) || text.contains(QLatin1Char(':')) || text.contains(QLatin1Char(' '))) {
		return false;
	}
	bool upper = false, lower = false, digit = false;
	for (const QChar c : text) {
		upper = upper || c.isUpper();
		lower = lower || c.isLower();
		digit = digit || c.isDigit();
	}
	// Mixed-case model names are word lists ("Meta-Llama-3.1-70B-Instruct"); keys have few separators.
	return upper && lower && digit && text.count(QLatin1Char('-')) + text.count(QLatin1Char('.')) <= 2;
}

QString suggestedModel(const QString &error)
{
	// "… is no longer available. Please update your code to use models/gemini-3.5-flash-lite …",
	// "… has been deprecated, use gpt-4o instead": the replacement a provider names. Model IDs hold a digit.
	static const QRegularExpression re(QStringLiteral(R"re((?:\buse|\btry|switch to|migrate to)\s+(?:the\s+)?(?:model\s+)?[`'"]?(?:models/)?([A-Za-z][\w.\-]*\d[\w.\-]*?)[`'"]?(?=[\s,;)]|\.(?:\s|$)|$))re"),
		QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch m = re.match(error);
	return m.hasMatch() ? m.captured(1) : QString();
}

} // namespace Ai
