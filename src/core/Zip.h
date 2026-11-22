#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

// Reading ZIP files (and so DOCX, XLSX, PPTX, HWPX, which are ZIPs of XML) without an outside
// library: the central directory, stored and deflated entries, CRC-32 checks, and limits against
// zip bombs (an entry may not grow past `maxEntryBytes`, nor shrink to less than 1/1000).
namespace Zip {

// Raw DEFLATE (RFC 1951), as in ZIP entries and HWP streams. Empty with `ok` false on bad data or
// when the output would pass `maxBytes`.
QByteArray inflate(const QByteArray &deflated, qint64 maxBytes, bool *ok);
quint32 crc32(const QByteArray &data);

struct Entry {
	QString name;
	quint16 method = 0; // 0 stored, 8 deflated (for AES entries: the method inside the encryption)
	quint32 crc = 0;
	qint64 compressedSize = 0;
	qint64 size = 0;
	qint64 localHeader = 0;
	quint16 flags = 0;
	quint16 dosTime = 0;
	quint16 dosDate = 0;
	quint32 externalAttributes = 0; // Unix mode in the high 16 bits when made on Unix
	bool encrypted = false;
	int aesStrength = 0; // 1–3 for AES-128/192/256 (WinZip AE), 0 for ZipCrypto or none
	int aesVersion = 0;  // 1 or 2 (AE-2 stores no CRC)
	bool isDir() const { return name.endsWith(QLatin1Char('/')); }
};

enum class Encryption { None, Aes256, ZipCrypto };

class Archive
{
public:
	bool open(const QString &path, QString *error); // reads the whole file (limit 512 MB)
	bool openData(const QByteArray &data, QString *error);
	const QList<Entry> &entries() const { return m_entries; }
	bool contains(const QString &name) const;
	// The entry's contents, checked against its CRC-32 (and its HMAC for AES); empty with `error` set on
	// failure. Encrypted entries need `password`; `needsPassword` says when it was missing or wrong.
	QByteArray read(const QString &name, QString *error, qint64 maxEntryBytes = 64LL * 1024 * 1024, const QByteArray &password = QByteArray(),
		bool *needsPassword = nullptr) const;

private:
	QByteArray m_data;
	QList<Entry> m_entries;
};

// Writing ZIP files (DOCX, XLSX, PPTX, GLB-free packages): entries are deflated with Qt's zlib,
// stored when that does not make them smaller. Names are kept in order, as Office wants
// "[Content_Types].xml" first.
class Writer
{
public:
	// Entries added after this are encrypted (AES-256 as WinZip AE-2, or the old ZipCrypto).
	void setPassword(const QByteArray &password, Encryption encryption);
	// `modified` defaults to a fixed date so the same contents give the same file; `unixMode`
	// (e.g. 0755) keeps permissions for Unix unzip tools. Names ending in "/" are folders.
	void add(const QString &name, const QByteArray &data, bool compress = true, const QDateTime &modified = QDateTime(), quint32 unixMode = 0);
	qint64 totalSize() const; // bytes stored so far
	QByteArray finish() const;
	// Writes atomically (QSaveFile); false with `error` set when the file could not be written.
	bool save(const QString &path, QString *error) const;

private:
	struct Item {
		QByteArray name;
		QByteArray data; // as stored
		quint32 crc = 0;
		quint32 size = 0;
		quint16 method = 0;
		quint16 flags = 0x0800; // UTF-8 names
		quint16 time = 0;
		quint16 date = 0;
		quint32 unixMode = 0;
		QByteArray extra;
	};
	QList<Item> m_items;
	QByteArray m_password;
	Encryption m_encryption = Encryption::None;
};

// Raw DEFLATE of `data` (RFC 1951), from qCompress without the zlib header and checksum.
QByteArray deflate(const QByteArray &data);

} // namespace Zip
