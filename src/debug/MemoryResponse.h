#pragma once
#include <QByteArray>
#include <QJsonObject>

namespace DebugMemory {
// DAP may return a readable prefix, but never interpret data for a different address.
inline bool read(const QJsonObject &body, quint64 expectedAddress, int count, QByteArray *out)
{
	out->clear();
	const auto addressText = body.value("address").toString();
	bool ok = false;
	const auto address = addressText.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)
		? addressText.mid(2).toULongLong(&ok,16) : addressText.toULongLong(&ok,10);
	if (!ok || address != expectedAddress || count < 1 || !body.value("data").isString()) return false;
	const auto decoded = QByteArray::fromBase64Encoding(body.value("data").toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
	if (!decoded || decoded.decoded.isEmpty() || decoded.decoded.size() > count) return false;
	*out = decoded.decoded; return true;
}
inline bool wrote(const QJsonObject &body, int count)
{
	return count > 0 && body.value("offset").toDouble(0) == 0
		&& (!body.contains("bytesWritten") || body.value("bytesWritten").toDouble(-1) == count);
}
}
