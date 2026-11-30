#include "core/ContentLength.h"

#include <QList>

namespace ContentLength {

QByteArray frame(const QByteArray &body)
{
	return "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

bool take(QByteArray &buffer, QByteArray *body)
{
	while (true) {
		const qsizetype headerEnd = buffer.indexOf("\r\n\r\n");
		if (headerEnd < 0) {
			return false;
		}
		// 64-bit and checked: the length comes from another program.
		qint64 length = -1;
		for (const QByteArray &line : buffer.left(headerEnd).split('\n')) {
			const QByteArray trimmed = line.trimmed();
			if (trimmed.toLower().startsWith("content-length:")) {
				bool ok = false;
				const qint64 n = trimmed.mid(15).trimmed().toLongLong(&ok);
				length = ok && n >= 0 ? n : -1;
			}
		}
		const qsizetype start = headerEnd + 4;
		if (length < 0) {
			buffer.remove(0, start);
			continue;
		}
		if (qint64(buffer.size() - start) < length) {
			return false;
		}
		*body = buffer.mid(start, qsizetype(length));
		buffer.remove(0, start + qsizetype(length));
		return true;
	}
}

}
