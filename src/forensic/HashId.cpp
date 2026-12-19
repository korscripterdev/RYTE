#include "forensic/HashId.h"

#include <QRegularExpression>

namespace HashId {

QStringList identify(const QString &raw)
{
	const QString h = raw.trimmed();
	if (h.isEmpty()) {
		return {};
	}
	if (h.startsWith(QLatin1String("$2a$")) || h.startsWith(QLatin1String("$2b$")) || h.startsWith(QLatin1String("$2y$"))) {
		return { QStringLiteral("bcrypt") };
	}
	if (h.startsWith(QLatin1String("$1$"))) return { QStringLiteral("md5crypt") };
	if (h.startsWith(QLatin1String("$5$"))) return { QStringLiteral("sha256crypt") };
	if (h.startsWith(QLatin1String("$6$"))) return { QStringLiteral("sha512crypt") };
	if (h.startsWith(QLatin1String("$argon2"))) return { QStringLiteral("argon2") };

	static const QRegularExpression hex(QStringLiteral("^[0-9a-fA-F]+$"));
	if (hex.match(h).hasMatch()) {
		switch (h.size()) {
		case 32: return { QStringLiteral("MD5"), QStringLiteral("NTLM"), QStringLiteral("MD4") };
		case 40: return { QStringLiteral("SHA-1") };
		case 56: return { QStringLiteral("SHA-224") };
		case 64: return { QStringLiteral("SHA-256") };
		case 96: return { QStringLiteral("SHA-384") };
		case 128: return { QStringLiteral("SHA-512") };
		default: break;
		}
	}
	return {};
}

QCryptographicHash::Algorithm algorithmFor(const QString &name, bool *ok)
{
	if (ok) *ok = true;
	if (name == QLatin1String("MD5")) return QCryptographicHash::Md5;
	if (name == QLatin1String("MD4")) return QCryptographicHash::Md4;
	if (name == QLatin1String("SHA-1")) return QCryptographicHash::Sha1;
	if (name == QLatin1String("SHA-224")) return QCryptographicHash::Sha224;
	if (name == QLatin1String("SHA-256")) return QCryptographicHash::Sha256;
	if (name == QLatin1String("SHA-384")) return QCryptographicHash::Sha384;
	if (name == QLatin1String("SHA-512")) return QCryptographicHash::Sha512;
	if (ok) *ok = false; // bcrypt, NTLM, *crypt — not a plain Qt digest
	return QCryptographicHash::Sha256;
}

QString crack(const QString &hashHex, QCryptographicHash::Algorithm algo, const QStringList &words)
{
	const QByteArray target = QByteArray::fromHex(hashHex.trimmed().toLatin1());
	if (target.isEmpty()) {
		return {};
	}
	for (const QString &w : words) {
		if (QCryptographicHash::hash(w.toUtf8(), algo) == target) {
			return w;
		}
	}
	return {};
}

} // namespace HashId
