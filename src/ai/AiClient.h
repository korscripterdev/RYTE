#pragma once

#include "ai/AiProtocol.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QNetworkReply>

#include <functional>
#include <memory>

class QNetworkReply;

namespace Ai {

// The providers in Settings › AI (ai.providers), or the built-in list when it is empty.
QList<Provider> providers();
Provider provider(const QString &id);
void saveProvider(const Provider &p); // e.g. a newly typed model name
// The API key: RYTE's entry in the system keychain, else the provider's environment variable.
QString apiKey(const Provider &p);
QString keychainName(const Provider &p);

// A request to the provider with its key and headers (path relative to the base URL).
QNetworkRequest networkRequest(const Provider &p, const QString &path);

// One streaming request at a time.
class Client : public QObject
{
	Q_OBJECT

public:
	explicit Client(QObject *parent = nullptr);
	void send(const Provider &provider, const QJsonObject &body);
	void abort();
	bool busy() const { return m_reply != nullptr; }
	void listModels(const Provider &provider, std::function<void(QStringList models, QString error)> done);

signals:
	void textDelta(const QString &text);
	void finished(const QList<Ai::ToolCall> &toolCalls, const QString &stopReason);
	void failed(const QString &error);

private:
	QNetworkRequest request(const Provider &provider, const QString &path) const;

	QNetworkAccessManager m_network;
	QPointer<QNetworkReply> m_reply;
	std::unique_ptr<StreamParser> m_parser;
};

} // namespace Ai
