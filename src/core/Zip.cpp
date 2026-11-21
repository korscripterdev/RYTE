#include "core/Zip.h"

#include <QSaveFile>

#include <QFile>
#include <QtEndian>

#include <array>

namespace Zip {

namespace {

// A DEFLATE decoder after Mark Adler's "puff": canonical Huffman tables, decoded bit by bit.
constexpr int kMaxBits = 15;

struct Huffman {
	short count[kMaxBits + 1] = {};
	short symbol[288] = {};
};

class Inflater
{
public:
	Inflater(const QByteArray &in, qint64 maxBytes)
		: m_in(reinterpret_cast<const uchar *>(in.constData()))
		, m_size(in.size())
		, m_max(maxBytes)
	{
	}
	bool run()
	{
		int last = 0;
		do {
			last = bits(1);
			const int type = bits(2);
			if (m_failed) {
				return false;
			}
			if (type == 0) {
				stored();
			} else if (type == 1) {
				fixed();
			} else if (type == 2) {
				dynamic();
			} else {
				m_failed = true;
			}
		} while (!last && !m_failed);
		return !m_failed;
	}
	QByteArray out;

private:
	int bits(int need)
	{
		long val = m_bitBuf;
		while (m_bitCount < need) {
			if (m_pos >= m_size) {
				m_failed = true;
				return 0;
			}
			val |= long(m_in[m_pos++]) << m_bitCount;
			m_bitCount += 8;
		}
		m_bitBuf = int(val >> need);
		m_bitCount -= need;
		return int(val & ((1L << need) - 1));
	}
	bool put(char c)
	{
		if (out.size() >= m_max) {
			m_failed = true;
			return false;
		}
		out.append(c);
		return true;
	}
	void stored()
	{
		m_bitBuf = 0;
		m_bitCount = 0;
		if (m_pos + 4 > m_size) {
			m_failed = true;
			return;
		}
		const unsigned len = m_in[m_pos] | (m_in[m_pos + 1] << 8);
		const unsigned nlen = m_in[m_pos + 2] | (m_in[m_pos + 3] << 8);
		m_pos += 4;
		if (len != (~nlen & 0xffff) || m_pos + len > unsigned(m_size) || out.size() + len > m_max) {
			m_failed = true;
			return;
		}
		out.append(reinterpret_cast<const char *>(m_in + m_pos), len);
		m_pos += len;
	}
	int decode(const Huffman &h)
	{
		int code = 0, first = 0, index = 0;
		for (int len = 1; len <= kMaxBits; ++len) {
			code |= bits(1);
			if (m_failed) {
				return -1;
			}
			const int count = h.count[len];
			if (code - count < first) {
				return h.symbol[index + (code - first)];
			}
			index += count;
			first += count;
			first <<= 1;
			code <<= 1;
		}
		m_failed = true;
		return -1;
	}
	static int construct(Huffman &h, const short *length, int n)
	{
		for (int len = 0; len <= kMaxBits; ++len) {
			h.count[len] = 0;
		}
		for (int s = 0; s < n; ++s) {
			h.count[length[s]]++;
		}
		if (h.count[0] == n) {
			return 0;
		}
		int left = 1;
		for (int len = 1; len <= kMaxBits; ++len) {
			left <<= 1;
			left -= h.count[len];
			if (left < 0) {
				return left; // over-subscribed
			}
		}
		short offs[kMaxBits + 1];
		offs[1] = 0;
		for (int len = 1; len < kMaxBits; ++len) {
			offs[len + 1] = short(offs[len] + h.count[len]);
		}
		for (int s = 0; s < n; ++s) {
			if (length[s] != 0) {
				h.symbol[offs[length[s]]++] = short(s);
			}
		}
		return left;
	}
	void codes(const Huffman &lencode, const Huffman &distcode)
	{
		static const short lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
		static const short lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
		static const short dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193,
			12289, 16385, 24577 };
		static const short dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
		for (;;) {
			int symbol = decode(lencode);
			if (m_failed || symbol < 0) {
				m_failed = true;
				return;
			}
			if (symbol < 256) {
				if (!put(char(symbol))) {
					return;
				}
			} else if (symbol == 256) {
				return;
			} else {
				symbol -= 257;
				if (symbol >= 29) {
					m_failed = true;
					return;
				}
				const int len = lbase[symbol] + bits(lext[symbol]);
				const int dsym = decode(distcode);
				if (m_failed || dsym < 0 || dsym >= 30) {
					m_failed = true;
					return;
				}
				const qint64 dist = dbase[dsym] + bits(dext[dsym]);
				if (m_failed || dist > out.size()) {
					m_failed = true; // back-reference before the start
					return;
				}
				for (int i = 0; i < len; ++i) {
					if (!put(out.at(out.size() - dist))) {
						return;
					}
				}
			}
		}
	}
	void fixed()
	{
		struct Tables {
			Huffman lencode, distcode;
		};
		// Built once; C++ makes the first initialisation of a local static thread-safe.
		static const Tables tables = [] {
			Tables t;
			short lengths[288];
			int s = 0;
			for (; s < 144; ++s) lengths[s] = 8;
			for (; s < 256; ++s) lengths[s] = 9;
			for (; s < 280; ++s) lengths[s] = 7;
			for (; s < 288; ++s) lengths[s] = 8;
			construct(t.lencode, lengths, 288);
			for (s = 0; s < 30; ++s) lengths[s] = 5;
			construct(t.distcode, lengths, 30);
			return t;
		}();
		codes(tables.lencode, tables.distcode);
	}
	void dynamic()
	{
		static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
		const int nlen = bits(5) + 257;
		const int ndist = bits(5) + 1;
		const int ncode = bits(4) + 4;
		if (m_failed || nlen > 286 || ndist > 30) {
			m_failed = true;
			return;
		}
		short lengths[320] = {};
		int index = 0;
		for (; index < ncode; ++index) {
			lengths[order[index]] = short(bits(3));
		}
		Huffman lencode, distcode;
		if (construct(lencode, lengths, 19) != 0) {
			m_failed = true;
			return;
		}
		index = 0;
		while (index < nlen + ndist && !m_failed) {
			int symbol = decode(lencode);
			if (symbol < 0) {
				m_failed = true;
				return;
			}
			if (symbol < 16) {
				lengths[index++] = short(symbol);
			} else {
				int len = 0;
				if (symbol == 16) {
					if (index == 0) {
						m_failed = true;
						return;
					}
					len = lengths[index - 1];
					symbol = 3 + bits(2);
				} else if (symbol == 17) {
					symbol = 3 + bits(3);
				} else {
					symbol = 11 + bits(7);
				}
				if (index + symbol > nlen + ndist) {
					m_failed = true;
					return;
				}
				while (symbol--) {
					lengths[index++] = short(len);
				}
			}
		}
		if (m_failed || lengths[256] == 0) {
			m_failed = true;
			return;
		}
		const int err = construct(lencode, lengths, nlen);
		if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1)) {
			m_failed = true;
			return;
		}
		const int derr = construct(distcode, lengths + nlen, ndist);
		if (derr < 0 || (derr > 0 && ndist - distcode.count[0] != 1)) {
			m_failed = true;
			return;
		}
		codes(lencode, distcode);
	}

	const uchar *m_in;
	qint64 m_size;
	qint64 m_pos = 0;
	qint64 m_max;
	int m_bitBuf = 0;
	int m_bitCount = 0;
	bool m_failed = false;
};

quint16 u16(const QByteArray &d, qint64 at)
{
	return at + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + at) : 0;
}
quint32 u32(const QByteArray &d, qint64 at)
{
	return at + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + at) : 0;
}

} // namespace

QByteArray inflate(const QByteArray &deflated, qint64 maxBytes, bool *ok)
{
	Inflater in(deflated, maxBytes);
	*ok = in.run();
	return *ok ? in.out : QByteArray();
}

quint32 crc32(const QByteArray &data)
{
	static const auto table = [] {
		std::array<quint32, 256> t {};
		for (quint32 i = 0; i < 256; ++i) {
			quint32 c = i;
			for (int k = 0; k < 8; ++k) {
				c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
			}
			t[i] = c;
		}
		return t;
	}();
	quint32 crc = 0xffffffffu;
	for (const char ch : data) {
		crc = table[(crc ^ uchar(ch)) & 0xff] ^ (crc >> 8);
	}
	return crc ^ 0xffffffffu;
}

bool Archive::open(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	if (f.size() > 512LL * 1024 * 1024) {
		*error = QStringLiteral("The file is larger than 512 MB");
		return false;
	}
	return openData(f.readAll(), error);
}

bool Archive::openData(const QByteArray &data, QString *error)
{
	m_data = data;
	m_entries.clear();
	// The end-of-central-directory record: in the last 64 KB + 22 bytes.
	qint64 eocd = -1;
	for (qint64 i = data.size() - 22; i >= qMax<qint64>(0, data.size() - 65557); --i) {
		if (u32(data, i) == 0x06054b50) {
			eocd = i;
			break;
		}
	}
	if (eocd < 0) {
		*error = QStringLiteral("Not a ZIP file (or a damaged one)");
		return false;
	}
	const int count = u16(data, eocd + 10);
	qint64 at = u32(data, eocd + 16);
	if (count > 100000) {
		*error = QStringLiteral("Too many entries");
		return false;
	}
	for (int i = 0; i < count; ++i) {
		if (u32(data, at) != 0x02014b50) {
			*error = QStringLiteral("The ZIP directory is damaged");
			return false;
		}
		Entry e;
		e.method = u16(data, at + 10);
		e.crc = u32(data, at + 16);
		e.compressedSize = u32(data, at + 20);
		e.size = u32(data, at + 24);
		const int nameLen = u16(data, at + 28);
		const int extraLen = u16(data, at + 30);
		const int commentLen = u16(data, at + 32);
		e.localHeader = u32(data, at + 42);
		e.name = QString::fromUtf8(data.mid(at + 46, nameLen));
		at += 46 + nameLen + extraLen + commentLen;
		if (at > data.size()) {
			*error = QStringLiteral("The ZIP directory is damaged");
			return false;
		}
		m_entries << e;
	}
	return true;
}

bool Archive::contains(const QString &name) const
{
	for (const Entry &e : m_entries) {
		if (e.name == name) {
			return true;
		}
	}
	return false;
}

QByteArray Archive::read(const QString &name, QString *error, qint64 maxEntryBytes) const
{
	for (const Entry &e : m_entries) {
		if (e.name != name) {
			continue;
		}
		if (u32(m_data, e.localHeader) != 0x04034b50) {
			*error = QStringLiteral("%1: damaged entry").arg(name);
			return {};
		}
		const qint64 start = e.localHeader + 30 + u16(m_data, e.localHeader + 26) + u16(m_data, e.localHeader + 28);
		if (start + e.compressedSize > m_data.size()) {
			*error = QStringLiteral("%1: the file is cut short").arg(name);
			return {};
		}
		// Zip bombs: a size claimed past the limit, or a ratio no real document has.
		if (e.size > maxEntryBytes || (e.compressedSize > 0 && e.size / e.compressedSize > 1000)) {
			*error = QStringLiteral("%1 is too large once unpacked").arg(name);
			return {};
		}
		const QByteArray raw = m_data.mid(start, e.compressedSize);
		QByteArray out;
		if (e.method == 0) {
			out = raw;
		} else if (e.method == 8) {
			bool ok = false;
			out = inflate(raw, qMin(maxEntryBytes, e.size), &ok);
			if (!ok) {
				*error = QStringLiteral("%1: could not unpack (damaged, or larger than it says)").arg(name);
				return {};
			}
		} else {
			*error = QStringLiteral("%1: compression method %2 is not supported").arg(name).arg(e.method);
			return {};
		}
		if (out.size() != e.size || crc32(out) != e.crc) {
			*error = QStringLiteral("%1 fails its checksum").arg(name);
			return {};
		}
		return out;
	}
	*error = QStringLiteral("%1 is missing").arg(name);
	return {};
}

QByteArray deflate(const QByteArray &data)
{
	// qCompress: 4-byte big-endian size, then a zlib stream (2-byte header, deflate, 4-byte Adler-32).
	const QByteArray z = qCompress(data, 6);
	if (z.size() < 4 + 2 + 4) {
		return QByteArray();
	}
	return z.mid(6, z.size() - 6 - 4);
}

void Writer::add(const QString &name, const QByteArray &data, bool compress)
{
	Item item;
	item.name = name.toUtf8();
	item.crc = crc32(data);
	item.size = quint32(data.size());
	if (compress && data.size() > 64) {
		const QByteArray d = deflate(data);
		if (!d.isEmpty() && d.size() < data.size()) {
			item.data = d;
			item.method = 8;
		}
	}
	if (item.method == 0) {
		item.data = data;
	}
	m_items << item;
}

namespace {
void put16(QByteArray &out, quint16 v)
{
	out.append(char(v & 0xff)).append(char(v >> 8));
}
void put32(QByteArray &out, quint32 v)
{
	put16(out, quint16(v & 0xffff));
	put16(out, quint16(v >> 16));
}
} // namespace

QByteArray Writer::finish() const
{
	// A fixed DOS time (1 January 2024) keeps the output the same for the same contents.
	const quint16 time = 0;
	const quint16 date = quint16(((2024 - 1980) << 9) | (1 << 5) | 1);
	QByteArray out;
	QByteArray central;
	for (const Item &it : m_items) {
		const quint32 offset = quint32(out.size());
		put32(out, 0x04034b50);
		put16(out, 20);
		put16(out, 0x0800); // UTF-8 names
		put16(out, it.method);
		put16(out, time);
		put16(out, date);
		put32(out, it.crc);
		put32(out, quint32(it.data.size()));
		put32(out, it.size);
		put16(out, quint16(it.name.size()));
		put16(out, 0);
		out += it.name;
		out += it.data;

		put32(central, 0x02014b50);
		put16(central, 20);
		put16(central, 20);
		put16(central, 0x0800);
		put16(central, it.method);
		put16(central, time);
		put16(central, date);
		put32(central, it.crc);
		put32(central, quint32(it.data.size()));
		put32(central, it.size);
		put16(central, quint16(it.name.size()));
		put16(central, 0);
		put16(central, 0);
		put16(central, 0);
		put16(central, 0);
		put32(central, 0);
		put32(central, offset);
		central += it.name;
	}
	const quint32 centralOffset = quint32(out.size());
	out += central;
	put32(out, 0x06054b50);
	put16(out, 0);
	put16(out, 0);
	put16(out, quint16(m_items.size()));
	put16(out, quint16(m_items.size()));
	put32(out, quint32(central.size()));
	put32(out, centralOffset);
	put16(out, 0);
	return out;
}

bool Writer::save(const QString &path, QString *error) const
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(finish()) < 0 || !file.commit()) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	return true;
}

} // namespace Zip
