#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Inspect a JSON Web Token: decode header and payload, flag the "alg: none" unsigned-token trap and
// expiry problems, and dictionary-crack an HMAC (HS256/384/512) signing secret. Pure logic.
namespace Jwt {

struct Token
{
	bool ok = false;
	QString alg;
	QString header;          // decoded JSON text
	QString payload;         // decoded JSON text
	QByteArray signingInput; // "header.payload" as sent
	QByteArray signature;    // decoded signature bytes
	qint64 exp = -1;         // "exp" claim (unix seconds), -1 if absent
};

Token parse(const QString &jwt);
bool algNone(const QString &alg);
bool isHmac(const QString &alg); // HS256 / HS384 / HS512

// The first word whose HMAC secret reproduces the token's signature, or empty. HMAC algs only.
QString crackHmac(const Token &token, const QStringList &words);

} // namespace Jwt
