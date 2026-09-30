#include "fontview/FontDecoder.h"

#include <QCoreApplication>
#include <QHash>
#include <QtEndian>

#include <algorithm>

#ifdef RYTE_HAS_WOFF2
#include <woff2/decode.h>
#include <woff2/output.h>
#include <string>
#endif

namespace {

quint16 u16(const QByteArray &d, qsizetype at)
{
	if (at < 0 || at + 2 > d.size()) {
		return 0;
	}
	return qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(d.constData() + at));
}

quint32 u32(const QByteArray &d, qsizetype at)
{
	if (at < 0 || at + 4 > d.size()) {
		return 0;
	}
	return qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(d.constData() + at));
}

void put16(QByteArray &d, quint16 v)
{
	char b[2];
	qToBigEndian<quint16>(v, b);
	d.append(b, 2);
}

void put32(QByteArray &d, quint32 v)
{
	char b[4];
	qToBigEndian<quint32>(v, b);
	d.append(b, 4);
}

QString tagString(quint32 tag)
{
	QByteArray b(4, ' ');
	qToBigEndian<quint32>(tag, b.data());
	return QString::fromLatin1(b).trimmed();
}

bool decodeWoff1(const QByteArray &raw, QByteArray *out, QString *error)
{
	const quint32 flavor = u32(raw, 4);
	const quint16 numTables = u16(raw, 12);
	if (numTables == 0 || raw.size() < 44 + numTables * 20) {
		*error = QCoreApplication::translate("FontDecoder", "Corrupt WOFF header");
		return false;
	}

	struct Entry {
		quint32 tag, offset, compLength, origLength, checksum;
	};
	QList<Entry> entries;
	for (int i = 0; i < numTables; ++i) {
		const qsizetype at = 44 + i * 20;
		entries << Entry { u32(raw, at), u32(raw, at + 4), u32(raw, at + 8), u32(raw, at + 12), u32(raw, at + 16) };
	}

	int entrySelector = 0;
	while ((1 << (entrySelector + 1)) <= numTables) {
		++entrySelector;
	}
	const quint16 searchRange = static_cast<quint16>((1 << entrySelector) * 16);

	QByteArray sfnt;
	put32(sfnt, flavor);
	put16(sfnt, numTables);
	put16(sfnt, searchRange);
	put16(sfnt, static_cast<quint16>(entrySelector));
	put16(sfnt, static_cast<quint16>(numTables * 16 - searchRange));

	quint32 dataOffset = 12 + numTables * 16;
	QList<QByteArray> tableData;
	for (const Entry &e : entries) {
		if (static_cast<qsizetype>(e.offset) + e.compLength > raw.size()) {
			*error = QCoreApplication::translate("FontDecoder", "Corrupt WOFF table");
			return false;
		}
		QByteArray data = raw.mid(e.offset, e.compLength);
		if (e.compLength < e.origLength) {
			// qUncompress expects a 4-byte big-endian length prefix before the zlib stream.
			QByteArray prefixed;
			put32(prefixed, e.origLength);
			prefixed.append(data);
			data = qUncompress(prefixed);
			if (data.size() != static_cast<qsizetype>(e.origLength)) {
				*error = QCoreApplication::translate("FontDecoder", "Failed to inflate WOFF table %1").arg(tagString(e.tag));
				return false;
			}
		}
		put32(sfnt, e.tag);
		put32(sfnt, e.checksum);
		put32(sfnt, dataOffset);
		put32(sfnt, e.origLength);
		dataOffset += (e.origLength + 3) & ~3u;
		tableData << data;
	}
	for (QByteArray data : tableData) {
		while (data.size() % 4) {
			data.append('\0');
		}
		sfnt.append(data);
	}
	*out = sfnt;
	return true;
}

void parseSfnt(FontFileInfo *info)
{
	const QByteArray &d = info->sfnt;
	qsizetype base = 0;
	if (d.startsWith("ttcf")) {
		info->format = QCoreApplication::translate("FontDecoder", "Font Collection (%1 fonts)").arg(u32(d, 8));
		base = u32(d, 12);
	}
	const quint32 flavor = u32(d, base);
	if (info->format.isEmpty()) {
		info->format = flavor == 0x4F54544F ? QStringLiteral("OpenType (CFF)") : QStringLiteral("TrueType");
	}
	const quint16 numTables = u16(d, base + 4);
	QHash<QString, QPair<quint32, quint32>> tables;
	for (int i = 0; i < numTables; ++i) {
		const qsizetype at = base + 12 + i * 16;
		const QString tag = tagString(u32(d, at));
		tables.insert(tag, { u32(d, at + 8), u32(d, at + 12) });
		info->tables << tag;
	}
	info->isVariable = tables.contains(QStringLiteral("fvar"));

	if (tables.contains(QStringLiteral("maxp"))) {
		info->glyphCount = u16(d, tables.value(QStringLiteral("maxp")).first + 4);
	}
	if (tables.contains(QStringLiteral("head"))) {
		info->unitsPerEm = u16(d, tables.value(QStringLiteral("head")).first + 18);
	}

	if (!tables.contains(QStringLiteral("name"))) {
		return;
	}
	const qsizetype nameAt = tables.value(QStringLiteral("name")).first;
	const quint16 count = u16(d, nameAt + 2);
	const qsizetype strings = nameAt + u16(d, nameAt + 4);
	QMap<int, int> bestScore;
	for (int i = 0; i < count; ++i) {
		const qsizetype rec = nameAt + 6 + i * 12;
		const quint16 platform = u16(d, rec);
		const quint16 encoding = u16(d, rec + 2);
		const quint16 language = u16(d, rec + 4);
		const quint16 nameId = u16(d, rec + 6);
		const quint16 length = u16(d, rec + 8);
		const quint16 offset = u16(d, rec + 10);
		const QByteArray bytes = d.mid(strings + offset, length);

		int score = 0;
		QString value;
		if (platform == 3 && (encoding == 1 || encoding == 10)) {
			score = language == 0x409 ? 4 : 3;
		} else if (platform == 0) {
			score = 2;
		} else if (platform == 1 && encoding == 0) {
			score = 1;
		}
		if (score == 0 || score <= bestScore.value(nameId, 0)) {
			continue;
		}
		if (platform == 1) {
			value = QString::fromLatin1(bytes);
		} else {
			QString s;
			for (qsizetype k = 0; k + 1 < bytes.size(); k += 2) {
				s.append(QChar(u16(bytes, k)));
			}
			value = s;
		}
		bestScore[nameId] = score;
		info->names[nameId] = value;
	}
}

} // namespace

QString FontFileInfo::family() const
{
	const QString typographic = name(16);
	return typographic.isEmpty() ? name(1) : typographic;
}

QString FontFileInfo::style() const
{
	const QString typographic = name(17);
	return typographic.isEmpty() ? name(2) : typographic;
}

namespace FontDecoder {

bool woff2Supported()
{
#ifdef RYTE_HAS_WOFF2
	return true;
#else
	return false;
#endif
}

bool decode(const QByteArray &raw, FontFileInfo *out)
{
	if (raw.size() < 12) {
		out->error = QCoreApplication::translate("FontDecoder", "File is too small to be a font");
		return false;
	}
	if (raw.startsWith("wOFF")) {
		if (!decodeWoff1(raw, &out->sfnt, &out->error)) {
			return false;
		}
		parseSfnt(out);
		out->format = QStringLiteral("WOFF (%1)").arg(out->format);
		return true;
	}
	if (raw.startsWith("wOF2")) {
#ifdef RYTE_HAS_WOFF2
		const uint8_t *data = reinterpret_cast<const uint8_t *>(raw.constData());
		const size_t finalSize = woff2::ComputeWOFF2FinalSize(data, raw.size());
		std::string buffer(std::min(finalSize, woff2::kDefaultMaxSize), '\0');
		woff2::WOFF2StringOut output(&buffer);
		if (!woff2::ConvertWOFF2ToTTF(data, raw.size(), &output)) {
			out->error = QCoreApplication::translate("FontDecoder", "Failed to decode WOFF2 data");
			return false;
		}
		buffer.resize(output.Size());
		out->sfnt = QByteArray(buffer.data(), static_cast<qsizetype>(buffer.size()));
		parseSfnt(out);
		out->format = QStringLiteral("WOFF2 (%1)").arg(out->format);
		return true;
#else
		out->error = QCoreApplication::translate("FontDecoder", "This build of RYTE was compiled without WOFF2 support");
		return false;
#endif
	}
	const quint32 magic = u32(raw, 0);
	if (magic != 0x00010000 && magic != 0x4F54544F && magic != 0x74727565 && !raw.startsWith("ttcf")) {
		out->error = QCoreApplication::translate("FontDecoder", "Unrecognized font format");
		return false;
	}
	out->sfnt = raw;
	parseSfnt(out);
	return true;
}

}
