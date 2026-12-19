#include "reverse/PointerScan.h"

namespace PointerScan {

namespace {
quint64 readPtr(const char *p, int ptrSize)
{
	quint64 v = 0;
	for (int i = 0; i < ptrSize; ++i) {
		v |= quint64(quint8(p[i])) << (8 * i); // little-endian
	}
	return v;
}
} // namespace

QList<Hit> pointersInto(quint64 base, const QByteArray &buf, quint64 target, quint64 maxOffset, int ptrSize, int limit)
{
	QList<Hit> hits;
	if (ptrSize != 4 && ptrSize != 8) {
		return hits;
	}
	const quint64 lo = target >= maxOffset ? target - maxOffset : 0;
	const char *data = buf.constData();
	const qsizetype n = buf.size();
	for (qsizetype i = 0; i + ptrSize <= n; i += ptrSize) { // aligned slots
		const quint64 value = readPtr(data + i, ptrSize);
		if (value >= lo && value <= target) {
			hits.append({ base + quint64(i), qint64(target - value) });
			if (hits.size() >= limit) {
				break;
			}
		}
	}
	return hits;
}

} // namespace PointerScan
