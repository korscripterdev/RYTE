#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// The two wire formats every AI service speaks: OpenAI-compatible chat completions (OpenAI,
// OpenRouter, Google AI Studio, NVIDIA NIM, xAI Grok, Ollama, LM Studio …) and Anthropic's
// Messages API. Pure data handling, so it is unit-tested without a network.
namespace Ai {

enum class Kind { OpenAI, Anthropic };

struct Provider {
	QString id;
	QString name;
	Kind kind = Kind::OpenAI;
	QString baseUrl;
	QString model;	// typed by the user; nothing is hard-coded
	QString keyEnv; // environment variable used when no key is stored
	bool needsKey = true;
};

QList<Provider> defaultProviders();
Provider providerFromJson(const QJsonObject &o);
QJsonObject providerToJson(const Provider &p);

struct ToolCall {
	QString id;
	QString name;
	QJsonObject arguments;
};

struct Message {
	QString role; // "user", "assistant" or "tool"
	QString text;
	QList<ToolCall> toolCalls; // assistant
	QString toolCallId;		   // tool result
	QString toolName;
	bool isError = false;
	QString imagePath; // tool result: a picture the model sees (JPEG or PNG; the newest few are sent)
};

QJsonObject messageToJson(const Message &m);
Message messageFromJson(const QJsonObject &o);

struct Tool {
	QString name;
	QString description;
	QJsonObject schema; // JSON Schema of the arguments
};

struct Options {
	QString system;
	double temperature = -1; // < 0: the model's default
	int maxTokens = 8192;
	bool stream = true;
};

// The request body (and the path to post it to, relative to the provider's base URL).
QJsonObject requestBody(const Provider &provider, const QList<Message> &messages, const QList<Tool> &tools, const Options &options);
QString chatPath(Kind kind);
QString modelsPath(Kind kind);
QStringList parseModels(const QByteArray &json);

// Server-sent events of a streaming answer, fed in whatever pieces the network delivers.
class StreamParser
{
public:
	explicit StreamParser(Kind kind);
	void feed(const QByteArray &bytes);
	QString takeText(); // text that arrived since the last call
	QList<ToolCall> toolCalls() const;
	bool finished() const { return m_finished; }
	QString error() const { return m_error; }
	QString stopReason() const { return m_stopReason; }

private:
	void line(const QByteArray &line);
	void event(const QJsonObject &o);

	struct PendingCall {
		QString id;
		QString name;
		QString json;
	};
	Kind m_kind;
	QByteArray m_buffer;
	QString m_text;
	QList<PendingCall> m_calls;
	QHash<int, int> m_callIndex; // provider's index -> m_calls position
	bool m_finished = false;
	QString m_error;
	QString m_stopReason;
};

// Whole (non-streaming) answers, and error bodies of failed requests.
QString errorMessage(const QByteArray &body);
// The text of a non-streaming answer; *refused is set when the model declined.
QString answerText(Kind kind, const QByteArray &body, bool *refused = nullptr);

// True when text looks like an API key rather than a model name (pasted into the wrong box).
bool looksLikeApiKey(const QString &text);

// The model a provider's error message tells you to use instead ("use models/gemini-3.5-flash-lite"); empty when none.
QString suggestedModel(const QString &error);

} // namespace Ai
