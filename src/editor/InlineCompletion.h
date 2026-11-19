#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>

#include "ai/AiProtocol.h"

// Inline suggestions (ghost text): what probably comes after the caret.
namespace InlineCompletion {

struct Context
{
	QString languageId;
	QString before;            // the current line up to the caret
	QString after;             // the rest of the line
	QStringList lines;         // the whole document
	int line = 0;              // caret line
	QList<QStringList> others; // other open documents in the same language
};

struct Proposal
{
	QString text;   // may span lines ('\n')
	QString source; // "analogy", "repeat", "model"
	int score = 0;
};

// Local, offline proposals: lines that repeat a nearby pattern with the
// differences carried over, and a token model learned from the open files.
QList<Proposal> propose(const Context &context, int maxResults = 3);

// Optional AI completion with any provider of the AI chat (ai.inlineSuggest.provider) and a
// model of its own (ai.inlineSuggest.model); Ollama fills in the middle when the model can.
class AiProvider : public QObject
{
	Q_OBJECT

public:
	using Callback = std::function<void(QString text, QString error)>;

	static AiProvider &instance();
	bool isEnabled() const;
	// The provider id in use ("chat" resolved to the chat's provider), empty when off.
	static QString providerId();
	// ai.inlineSuggest.model, else the older per-provider setting, else the chat's model.
	static QString modelFor(const Ai::Provider &provider);
	// prefix / suffix: the document text before and after the caret.
	void complete(const QString &languageId, const QString &fileName, const QString &prefix, const QString &suffix,
		QObject *receiver, Callback callback);
	void cancel(QObject *receiver);

signals:
	void statusChanged(const QString &message);

private:
	AiProvider();
	void completeWithChat(const Ai::Provider &provider, const QString &languageId, const QString &fileName, const QString &prefix,
		const QString &suffix, QObject *receiver, Callback callback);
	void completeWithOllama(const Ai::Provider &provider, const QString &languageId, const QString &fileName, const QString &prefix,
		const QString &suffix, QObject *receiver, Callback callback);
	void send(QNetworkRequest request, const QJsonObject &body, const QString &name, QObject *receiver, Callback callback,
		std::function<QString(const QByteArray &)> parse, std::function<bool(const QString &)> retry = {});
	QNetworkAccessManager *m_network = nullptr;
	QHash<QObject *, QPointer<QNetworkReply>> m_pending;
};

// Removes code fences and text the model repeated from around the caret.
QString cleanAiText(QString text, const QString &before, const QString &after);

} // namespace InlineCompletion
