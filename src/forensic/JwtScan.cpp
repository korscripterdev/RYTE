#include "forensic/JwtScan.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>

namespace Jwt {

namespace {
QByteArray b64url(const QString &part)
{
	return QByteArray::fromBase64(part.toUtf8(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}
} // namespace

Token parse(const QString &jwt)
{
	Token t;
	const QStringList parts = jwt.trimmed().split(QLatin1Char('.'));
	if (parts.size() < 2 || parts.size() > 3) {
		return t; // a JWT is header.payload.signature (signature empty for alg:none)
	}
	const QByteArray headerBytes = b64url(parts[0]);
	const QByteArray payloadBytes = b64url(parts[1]);
	const QJsonDocument header = QJsonDocument::fromJson(headerBytes);
	const QJsonDocument payload = QJsonDocument::fromJson(payloadBytes);
	if (!header.isObject() || !payload.isObject()) {
		return t;
	}
	t.alg = header.object().value(QStringLiteral("alg")).toString();
	t.header = QString::fromUtf8(header.toJson(QJsonDocument::Indented)).trimmed();
	t.payload = QString::fromUtf8(payload.toJson(QJsonDocument::Indented)).trimmed();
	t.signingInput = (parts[0] + QLatin1Char('.') + parts[1]).toUtf8();
	t.signature = parts.size() == 3 ? b64url(parts[2]) : QByteArray();
	const QJsonValue exp = payload.object().value(QStringLiteral("exp"));
	if (exp.isDouble()) {
		t.exp = qint64(exp.toDouble());
	}
	t.ok = true;
	return t;
}

bool algNone(const QString &alg)
{
	return alg.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0;
}

bool isHmac(const QString &alg)
{
	return alg == QLatin1String("HS256") || alg == QLatin1String("HS384") || alg == QLatin1String("HS512");
}

QString crackHmac(const Token &token, const QStringList &words)
{
	if (!isHmac(token.alg) || token.signature.isEmpty()) {
		return {};
	}
	const QCryptographicHash::Algorithm algo = token.alg == QLatin1String("HS384") ? QCryptographicHash::Sha384
		: token.alg == QLatin1String("HS512")                                      ? QCryptographicHash::Sha512
																				    : QCryptographicHash::Sha256;
	for (const QString &w : words) {
		QMessageAuthenticationCode mac(algo, w.toUtf8());
		mac.addData(token.signingInput);
		if (mac.result() == token.signature) {
			return w;
		}
	}
	return {};
}

} // namespace Jwt
