// Read-only Office › HWP 5 through the OLE compound file reader.
#include "office/viewers/OfficeDoc.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDocInternal.h"

#include <QCollator>
#include <QFile>
#include <QSet>

using namespace Office::Internal;

namespace Office {

namespace {

quint32 le32(const QByteArray &d, qint64 at)
{
	return at >= 0 && at + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + at) : 0xffffffffu;
}
quint16 le16(const QByteArray &d, qint64 at)
{
	return at >= 0 && at + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + at) : 0;
}
constexpr quint32 kEnd = 0xfffffffe;
constexpr quint32 kFree = 0xffffffff;

} // namespace

bool CompoundFile::open(const QByteArray &data, QString *error)
{
	m_data = data;
	if (!data.startsWith(QByteArray::fromHex("d0cf11e0a1b11ae1"))) {
		*error = QStringLiteral("Not an OLE compound file");
		return false;
	}
	const int shift = le16(data, 0x1e);
	const int miniShift = le16(data, 0x20);
	if (shift < 7 || shift > 16 || miniShift < 2 || miniShift > shift) {
		*error = QStringLiteral("Bad sector size");
		return false;
	}
	m_sectorSize = 1 << shift;
	m_miniSize = 1 << miniShift;
	m_cutoff = le32(data, 0x38);
	const auto sector = [&](quint32 id) { return qint64(id + 1) * m_sectorSize; };
	// The FAT: its sector ids are in the header (109) and then in a chain of DIFAT sectors.
	QList<quint32> fatSectors;
	for (int i = 0; i < 109; ++i) {
		const quint32 id = le32(data, 0x4c + i * 4);
		if (id < kEnd) {
			fatSectors << id;
		}
	}
	quint32 difat = le32(data, 0x44);
	QSet<quint32> seen;
	while (difat < kEnd && !seen.contains(difat) && sector(difat) < data.size()) {
		seen.insert(difat);
		const int per = m_sectorSize / 4 - 1;
		for (int i = 0; i < per; ++i) {
			const quint32 id = le32(data, sector(difat) + i * 4);
			if (id < kEnd) {
				fatSectors << id;
			}
		}
		difat = le32(data, sector(difat) + per * 4);
	}
	m_fat.clear();
	for (const quint32 s : std::as_const(fatSectors)) {
		for (int i = 0; i < m_sectorSize / 4; ++i) {
			m_fat << le32(data, sector(s) + i * 4);
		}
	}
	// Directory entries.
	const QByteArray dir = chain(le32(data, 0x30), quint64(-1), false);
	m_entries.clear();
	for (qint64 at = 0; at + 128 <= dir.size(); at += 128) {
		Entry e;
		const int nameBytes = qMin(64, int(le16(dir, at + 0x40)));
		e.name = QString::fromUtf16(reinterpret_cast<const char16_t *>(dir.constData() + at), qMax(0, nameBytes / 2 - 1));
		e.type = uchar(dir.at(at + 0x42));
		e.left = le32(dir, at + 0x44);
		e.right = le32(dir, at + 0x48);
		e.child = le32(dir, at + 0x4c);
		e.start = le32(dir, at + 0x74);
		e.size = le32(dir, at + 0x78);
		m_entries << e;
	}
	if (m_entries.isEmpty() || m_entries.first().type != 5) {
		*error = QStringLiteral("The compound file has no root");
		return false;
	}
	// The mini stream (small streams) lives in the root entry's chain; its FAT in its own chain.
	m_ministream = chain(m_entries.first().start, m_entries.first().size, false);
	const QByteArray miniFat = chain(le32(data, 0x3c), quint64(-1), false);
	m_miniFat.clear();
	for (qint64 i = 0; i + 4 <= miniFat.size(); i += 4) {
		m_miniFat << le32(miniFat, i);
	}
	m_paths.clear();
	walk(m_entries.first().child, QString(), 0);
	return true;
}

QByteArray CompoundFile::chain(quint32 start, quint64 size, bool mini) const
{
	QByteArray out;
	const QList<quint32> &fat = mini ? m_miniFat : m_fat;
	const QByteArray &src = mini ? m_ministream : m_data;
	const int unit = mini ? m_miniSize : m_sectorSize;
	QSet<quint32> seen;
	quint32 id = start;
	while (id < kEnd && !seen.contains(id) && quint64(out.size()) < size && out.size() < 512LL * 1024 * 1024) {
		seen.insert(id); // a loop in a damaged file ends here
		const qint64 at = mini ? qint64(id) * unit : qint64(id + 1) * unit; // sector 0 follows the 512-byte header
		if (at >= src.size()) {
			break;
		}
		out += src.mid(at, unit);
		id = id < quint32(fat.size()) ? fat.at(id) : kEnd;
	}
	return size == quint64(-1) ? out : out.left(qint64(qMin<quint64>(size, quint64(out.size()))));
}

void CompoundFile::walk(quint32 index, const QString &prefix, int depth)
{
	// Siblings form a tree (left / right); each storage's children hang from `child`.
	if (index >= quint32(m_entries.size()) || depth > 64) {
		return;
	}
	const Entry &e = m_entries.at(index);
	walk(e.left, prefix, depth + 1);
	walk(e.right, prefix, depth + 1);
	const QString path = prefix + e.name;
	if (m_paths.contains(path)) {
		return;
	}
	m_paths.insert(path, int(index));
	if (e.type == 1) {
		walk(e.child, path + QLatin1Char('/'), depth + 1);
	}
}

QStringList CompoundFile::streams() const
{
	QStringList out;
	for (auto it = m_paths.cbegin(); it != m_paths.cend(); ++it) {
		if (m_entries.at(it.value()).type == 2) {
			out << it.key();
		}
	}
	out.sort();
	return out;
}

QByteArray CompoundFile::stream(const QString &path) const
{
	const int i = m_paths.value(path, -1);
	if (i < 0 || m_entries.at(i).type != 2) {
		return {};
	}
	const Entry &e = m_entries.at(i);
	return chain(e.start, e.size, e.size < m_cutoff);
}

bool readHwp(const QString &path, TextDocument *doc, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly) || f.size() > 512LL * 1024 * 1024) {
		*error = f.isOpen() ? QStringLiteral("The file is larger than 512 MB") : f.errorString();
		return false;
	}
	CompoundFile cfb;
	if (!cfb.open(f.readAll(), error)) {
		return false;
	}
	const QByteArray header = cfb.stream(QStringLiteral("FileHeader"));
	if (!header.startsWith("HWP Document File")) {
		*error = QStringLiteral("Not an HWP 5 document (HWP 3 and older are not supported)");
		return false;
	}
	const quint32 flags = le32(header, 36);
	if (flags & 0x2) {
		*error = QStringLiteral("The document is protected with a password");
		return false;
	}
	if (flags & 0x4) {
		*error = QStringLiteral("This is a distribution document (배포용 문서); its text is encrypted");
		return false;
	}
	const bool compressed = flags & 0x1;
	QStringList sections;
	for (const QString &s : cfb.streams()) {
		if (s.startsWith(QLatin1String("BodyText/Section"))) {
			sections << s;
		}
	}
	QCollator c;
	c.setNumericMode(true);
	std::sort(sections.begin(), sections.end(), [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
	TextDocument d;
	for (const QString &s : std::as_const(sections)) {
		QByteArray data = cfb.stream(s);
		if (compressed) {
			bool ok = false;
			data = Zip::inflate(data, 256LL * 1024 * 1024, &ok);
			if (!ok) {
				*error = QStringLiteral("%1 could not be unpacked").arg(s);
				return false;
			}
		}
		// Records: a 32-bit header (tag, level, size; size 0xfff means a 32-bit size follows).
		for (qint64 at = 0; at + 4 <= data.size();) {
			const quint32 h = le32(data, at);
			const int tag = int(h & 0x3ff);
			qint64 size = h >> 20;
			at += 4;
			if (size == 0xfff) {
				size = le32(data, at);
				at += 4;
			}
			if (size < 0 || at + size > data.size()) {
				break;
			}
			if (tag == 67) { // HWPTAG_PARA_TEXT
				QString text;
				for (qint64 i = 0; i + 2 <= size;) {
					const quint16 ch = le16(data, at + i);
					i += 2;
					if (ch >= 32) {
						text += QChar(ch);
						continue;
					}
					// Controls: most fill 8 characters (an id and its data), a few just one.
					static const QSet<int> single { 0, 10, 13, 24, 25, 26, 27, 28, 29, 30, 31 };
					if (!single.contains(ch)) {
						i += 14;
						if (ch == 9) {
							text += QLatin1Char('\t');
						}
					} else if (ch == 10) {
						text += QLatin1Char('\n');
					}
				}
				Paragraph p;
				p.runs << Run { text, false, false, false };
				d.blocks << Block { false, p, {} };
			}
			at += size;
		}
	}
	d.warnings << QStringLiteral("Only the text is shown: tables appear as their paragraphs; formatting and pictures are left out");
	*doc = d;
	return true;
}

} // namespace Office
