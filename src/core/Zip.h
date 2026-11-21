#pragma once

#include <QByteArray>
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
	quint16 method = 0; // 0 stored, 8 deflated
	quint32 crc = 0;
	qint64 compressedSize = 0;
	qint64 size = 0;
	qint64 localHeader = 0;
};

class Archive
{
public:
	bool open(const QString &path, QString *error); // reads the whole file (limit 512 MB)
	bool openData(const QByteArray &data, QString *error);
	const QList<Entry> &entries() const { return m_entries; }
	bool contains(const QString &name) const;
	// The entry's contents, checked against its CRC-32; empty with `error` set on failure.
	QByteArray read(const QString &name, QString *error, qint64 maxEntryBytes = 64LL * 1024 * 1024) const;

private:
	QByteArray m_data;
	QList<Entry> m_entries;
};

} // namespace Zip
