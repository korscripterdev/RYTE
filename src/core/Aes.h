#pragma once

// AES-256 (FIPS-197), encryption direction only: enough for counter (CTR) mode, which ZIP AES
// (WinZip AE-2) uses for both encrypting and decrypting.
#include <QByteArray>

#include <array>
#include <cstdint>

class Aes256
{
public:
	explicit Aes256(const QByteArray &key); // 32 bytes
	void encryptBlock(const uint8_t in[16], uint8_t out[16]) const;

private:
	std::array<uint32_t, 60> m_roundKeys {};
};

// ZIP AES: PBKDF2-HMAC-SHA1 (1000 rounds) keys, AES-256 in CTR mode with a little-endian counter
// starting at 1, and an HMAC-SHA1 (first 10 bytes) over the encrypted data.
namespace ZipAes {

struct Keys
{
	QByteArray aes;      // 32 bytes
	QByteArray mac;      // 32 bytes
	QByteArray verifier; // 2 bytes, stored after the salt to catch a wrong password early
};

Keys derive(const QByteArray &password, const QByteArray &salt);
// The same call encrypts and decrypts.
QByteArray ctr(const QByteArray &key, const QByteArray &data);
QByteArray mac(const QByteArray &key, const QByteArray &encrypted); // 10 bytes

} // namespace ZipAes

// The traditional PKWARE ZIP cipher ("ZipCrypto"): weak, but every unzip tool reads it.
class ZipCrypto
{
public:
	explicit ZipCrypto(const QByteArray &password);
	uint8_t decryptByte(uint8_t c);
	uint8_t encryptByte(uint8_t p);

private:
	void update(uint8_t p);
	uint8_t streamByte() const;
	uint32_t m_k0 = 0x12345678, m_k1 = 0x23456789, m_k2 = 0x34567890;
};
