#include "core/Aes.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>

namespace {

constexpr uint8_t kSbox[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76, 0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0,
	0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0,
	0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8, 0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5,
	0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c,
	0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79, 0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a, 0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e,
	0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e, 0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

uint32_t subWord(uint32_t w)
{
	return uint32_t(kSbox[w >> 24]) << 24 | uint32_t(kSbox[(w >> 16) & 0xff]) << 16 | uint32_t(kSbox[(w >> 8) & 0xff]) << 8 | kSbox[w & 0xff];
}

uint8_t xtime(uint8_t x)
{
	return uint8_t((x << 1) ^ ((x & 0x80) ? 0x1b : 0));
}

QByteArray pbkdf2Sha1(const QByteArray &password, const QByteArray &salt, int rounds, int length)
{
	QByteArray out;
	for (quint32 block = 1; out.size() < length; ++block) {
		QByteArray s = salt;
		s.append(char(block >> 24)).append(char(block >> 16)).append(char(block >> 8)).append(char(block));
		QByteArray u = QMessageAuthenticationCode::hash(s, password, QCryptographicHash::Sha1);
		QByteArray t = u;
		for (int i = 1; i < rounds; ++i) {
			u = QMessageAuthenticationCode::hash(u, password, QCryptographicHash::Sha1);
			for (int j = 0; j < t.size(); ++j) {
				t[j] = char(t[j] ^ u[j]);
			}
		}
		out += t;
	}
	return out.left(length);
}

uint32_t crcByte(uint32_t crc, uint8_t b)
{
	static const auto table = [] {
		std::array<uint32_t, 256> t {};
		for (uint32_t n = 0; n < 256; ++n) {
			uint32_t c = n;
			for (int k = 0; k < 8; ++k) {
				c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			}
			t[n] = c;
		}
		return t;
	}();
	return table[(crc ^ b) & 0xff] ^ (crc >> 8);
}

} // namespace

Aes256::Aes256(const QByteArray &key)
{
	static const uint8_t rcon[] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40 };
	for (int i = 0; i < 8; ++i) {
		m_roundKeys[i] = uint32_t(uint8_t(key.at(4 * i))) << 24 | uint32_t(uint8_t(key.at(4 * i + 1))) << 16 | uint32_t(uint8_t(key.at(4 * i + 2))) << 8
			| uint8_t(key.at(4 * i + 3));
	}
	for (int i = 8; i < 60; ++i) {
		uint32_t t = m_roundKeys[i - 1];
		if (i % 8 == 0) {
			t = subWord((t << 8) | (t >> 24)) ^ (uint32_t(rcon[i / 8 - 1]) << 24);
		} else if (i % 8 == 4) {
			t = subWord(t);
		}
		m_roundKeys[i] = m_roundKeys[i - 8] ^ t;
	}
}

void Aes256::encryptBlock(const uint8_t in[16], uint8_t out[16]) const
{
	uint8_t s[16];
	for (int i = 0; i < 16; ++i) {
		s[i] = uint8_t(in[i] ^ (m_roundKeys[i / 4] >> (24 - 8 * (i % 4))));
	}
	for (int round = 1; round <= 14; ++round) {
		uint8_t t[16];
		// SubBytes and ShiftRows (column-major state: byte i is row i%4, column i/4).
		for (int c = 0; c < 4; ++c) {
			for (int r = 0; r < 4; ++r) {
				t[c * 4 + r] = kSbox[s[((c + r) % 4) * 4 + r]];
			}
		}
		if (round < 14) { // MixColumns
			for (int c = 0; c < 4; ++c) {
				uint8_t *col = t + c * 4;
				const uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
				const uint8_t all = a0 ^ a1 ^ a2 ^ a3;
				col[0] = uint8_t(a0 ^ all ^ xtime(a0 ^ a1));
				col[1] = uint8_t(a1 ^ all ^ xtime(a1 ^ a2));
				col[2] = uint8_t(a2 ^ all ^ xtime(a2 ^ a3));
				col[3] = uint8_t(a3 ^ all ^ xtime(a3 ^ a0));
			}
		}
		for (int i = 0; i < 16; ++i) {
			s[i] = uint8_t(t[i] ^ (m_roundKeys[round * 4 + i / 4] >> (24 - 8 * (i % 4))));
		}
	}
	std::copy(s, s + 16, out);
}

namespace ZipAes {

Keys derive(const QByteArray &password, const QByteArray &salt)
{
	const QByteArray k = pbkdf2Sha1(password, salt, 1000, 66);
	return Keys { k.left(32), k.mid(32, 32), k.mid(64, 2) };
}

QByteArray ctr(const QByteArray &key, const QByteArray &data)
{
	const Aes256 aes(key);
	QByteArray out(data.size(), Qt::Uninitialized);
	uint8_t counter[16] = {};
	uint8_t stream[16];
	quint64 n = 0;
	for (qsizetype i = 0; i < data.size(); ++i) {
		if (i % 16 == 0) {
			++n; // little-endian, from 1
			for (int b = 0; b < 8; ++b) {
				counter[b] = uint8_t(n >> (8 * b));
			}
			aes.encryptBlock(counter, stream);
		}
		out[i] = char(uint8_t(data.at(i)) ^ stream[i % 16]);
	}
	return out;
}

QByteArray mac(const QByteArray &key, const QByteArray &encrypted)
{
	return QMessageAuthenticationCode::hash(encrypted, key, QCryptographicHash::Sha1).left(10);
}

} // namespace ZipAes

ZipCrypto::ZipCrypto(const QByteArray &password)
{
	for (char c : password) {
		update(uint8_t(c));
	}
}

void ZipCrypto::update(uint8_t p)
{
	m_k0 = crcByte(m_k0, p);
	m_k1 = (m_k1 + (m_k0 & 0xff)) * 134775813u + 1;
	m_k2 = crcByte(m_k2, uint8_t(m_k1 >> 24));
}

uint8_t ZipCrypto::streamByte() const
{
	const uint16_t t = uint16_t(m_k2 | 2);
	return uint8_t((t * (t ^ 1)) >> 8);
}

uint8_t ZipCrypto::decryptByte(uint8_t c)
{
	const uint8_t p = c ^ streamByte();
	update(p);
	return p;
}

uint8_t ZipCrypto::encryptByte(uint8_t p)
{
	const uint8_t c = p ^ streamByte();
	update(p);
	return c;
}
