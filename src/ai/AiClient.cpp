#include "ai/AiClient.h"

#include "core/Secrets.h"
#include "core/Settings.h"
#include "log/Log.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QNetworkReply>
#include <QUrl>

namespace Ai {

QList<Provider> providers()
{
	const QJsonArray list = QJsonArray::fromVariantList(Settings::value(QStringLiteral("ai.providers")).toList());
	if (list.isEmpty()) {
		return defaultProviders();
	}
	QList<Provider> out;
	for (const QJsonValue &v : list) {
		const Provider p = providerFromJson(v.toObject());
		if (!p.id.isEmpty() && !p.baseUrl.isEmpty()) {
			out.append(p);
		}
	}
	return out.isEmpty() ? defaultProviders() : out;
}

Provider provider(const QString &id)
{
	const QList<Provider> all = providers();
	for (const Provider &p : all) {
		if (p.id == id) {
			return p;
		}
	}
	return all.value(0);
}

void saveProvider(const Provider &changed)
{
	QJsonArray list;
	bool found = false;
	for (const Provider &p : providers()) {
		if (p.id == changed.id) {
			list.append(providerToJson(changed));
			found = true;
		} else {
			list.append(providerToJson(p));
		}
	}
	if (!found) {
		list.append(providerToJson(changed));
	}
	Settings::setValue(QStringLiteral("ai.providers"), list.toVariantList());
}

QString keychainName(const Provider &p)
{
	return QStringLiteral("ai/") + p.id;
}

QString apiKey(const Provider &p)
{
	const QString stored = Secrets::get(keychainName(p));
	if (!stored.isEmpty()) {
		return stored;
	}
	return p.keyEnv.isEmpty() ? QString() : qEnvironmentVariable(p.keyEnv.toUtf8().constData()).trimmed();
}

Client::Client(QObject *parent)
	: QObject(parent)
{
}

QNetworkRequest Client::request(const Provider &provider, const QString &path) const
{
	return networkRequest(provider, path);
}

QNetworkRequest networkRequest(const Provider &provider, const QString &path)
{
	QNetworkRequest r(QUrl(provider.baseUrl + path));
	r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE/%1").arg(QCoreApplication::applicationVersion()));
	const QString key = apiKey(provider);
	if (provider.kind == Kind::Anthropic) {
		r.setRawHeader("x-api-key", key.toUtf8());
		r.setRawHeader("anthropic-version", "2023-06-01");
	} else if (!key.isEmpty()) {
		r.setRawHeader("Authorization", "Bearer " + key.toUtf8());
	}
	if (provider.id == QLatin1String("openrouter")) {
		r.setRawHeader("X-Title", "RYTE"); // OpenRouter shows apps by name
	}
	return r;
}

void Client::send(const Provider &provider, const QJsonObject &body)
{
	abort();
	if (provider.model.isEmpty()) {
		emit failed(QCoreApplication::translate("Ai", "Choose a model for %1 first (type its name or press the list button).").arg(provider.name));
		return;
	}
	if (looksLikeApiKey(provider.model)) {
		emit failed(QCoreApplication::translate("Ai", "The model box of %1 holds an API key, not a model name. Put the key in AI: Set API Key… and type a model name (press the list button to see them).").arg(provider.name));
		return;
	}
	// Model IDs never contain spaces; "Gemini 2.5 Flash" is the name a website shows, not the ID.
	if (provider.model.contains(QLatin1Char(' '))) {
		emit failed(QCoreApplication::translate("Ai", "\u201c%1\u201d is a display name, not a model ID: IDs have no spaces (for example gemini-2.5-flash, gpt-4o-mini, claude-sonnet-4-5). Press the list button next to the model box to pick one %2 offers.")
				.arg(provider.model, provider.name));
		return;
	}
	if (provider.needsKey && apiKey(provider).isEmpty()) {
		emit failed(QCoreApplication::translate("Ai", "No API key for %1. Use AI: Set API Key… or set %2.").arg(provider.name, provider.keyEnv));
		return;
	}
	QNetworkRequest r = request(provider, chatPath(provider.kind));
	r.setTransferTimeout(300000);
	m_parser = std::make_unique<StreamParser>(provider.kind);
	const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
	// What was asked of whom, how big and how long; never the conversation or the key itself.
	const QJsonObject about { { QStringLiteral("provider"), provider.id }, { QStringLiteral("model"), provider.model },
		{ QStringLiteral("host"), r.url().host() }, { QStringLiteral("requestBytes"), int(payload.size()) } };
	if (provider.needsKey) {
		Log::write(Log::Level::Debug, QStringLiteral("Authentication"), QStringLiteral("API key for %1").arg(provider.name),
			{ QStringLiteral("ai"), Log::describeSecret(apiKey(provider)) });
	}
	RYTE_LOG_INFO("AI").field(QStringLiteral("provider"), provider.id).field(QStringLiteral("model"), provider.model)
		.field(QStringLiteral("requestBytes"), int(payload.size())) << "Request to " << provider.name;
	QElapsedTimer started;
	started.start();
	m_reply = m_network.post(r, payload);
	QNetworkReply *reply = m_reply;
	connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
		if (reply != m_reply) {
			return;
		}
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (status >= 400) {
			return; // read the error body when it is complete
		}
		m_parser->feed(reply->readAll());
		const QString text = m_parser->takeText();
		if (!text.isEmpty()) {
			emit textDelta(text);
		}
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply, about, started] {
		reply->deleteLater();
		if (reply != m_reply) {
			return;
		}
		m_reply = nullptr;
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		QJsonObject result = about;
		result.insert(QStringLiteral("status"), status);
		result.insert(QStringLiteral("ms"), double(started.elapsed()));
		if (reply->error() == QNetworkReply::OperationCanceledError) {
			Log::write(Log::Level::Info, QStringLiteral("AI"), QStringLiteral("Request stopped"), { QStringLiteral("ai"), result });
			return;
		}
		if (status >= 400 || (reply->error() != QNetworkReply::NoError && status == 0)) {
			const QByteArray body = reply->readAll();
			const QString message = body.isEmpty() ? reply->errorString() : errorMessage(body);
			Log::Fields f { QStringLiteral("ai"), result };
			f.errorCode = status ? QStringLiteral("HTTP%1").arg(status) : QStringLiteral("Network%1").arg(int(reply->error()));
			Log::write(Log::Level::Warning, QStringLiteral("AI"), QStringLiteral("Request failed: %1").arg(message.left(500)), f);
			emit failed(status ? QStringLiteral("%1 (HTTP %2)").arg(message).arg(status) : message);
			return;
		}
		m_parser->feed(reply->readAll() + '\n');
		const QString text = m_parser->takeText();
		if (!text.isEmpty()) {
			emit textDelta(text);
		}
		if (!m_parser->error().isEmpty()) {
			Log::Fields f { QStringLiteral("ai"), result };
			f.errorCode = QStringLiteral("AIStreamError");
			Log::write(Log::Level::Warning, QStringLiteral("AI"), QStringLiteral("Answer unreadable: %1").arg(m_parser->error().left(500)), f);
			emit failed(m_parser->error());
			return;
		}
		result.insert(QStringLiteral("toolCalls"), int(m_parser->toolCalls().size()));
		result.insert(QStringLiteral("stopReason"), m_parser->stopReason());
		Log::write(Log::Level::Info, QStringLiteral("AI"), QStringLiteral("Answer received"), { QStringLiteral("ai"), result });
		emit finished(m_parser->toolCalls(), m_parser->stopReason());
	});
}

void Client::abort()
{
	if (QNetworkReply *r = m_reply) {
		m_reply = nullptr;
		r->abort();
	}
}

void Client::listModels(const Provider &provider, std::function<void(QStringList, QString)> done)
{
	QNetworkReply *reply = m_network.get(request(provider, modelsPath(provider.kind)));
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		const QByteArray body = reply->readAll();
		if (reply->error() != QNetworkReply::NoError) {
			done({}, body.isEmpty() ? reply->errorString() : errorMessage(body));
			return;
		}
		done(parseModels(body), QString());
	});
}

} // namespace Ai
