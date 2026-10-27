#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// Text encodings for opening and saving files, like VS Code's "Reopen with
// Encoding" / "Save with Encoding". UTF encodings use Qt; legacy code pages use
// the system (Win32 code pages on Windows, iconv elsewhere).
namespace TextCodec {

struct Encoding
{
	QString id;    // "utf8", "utf8bom", "utf16le", "cp949", …
	QString label; // "UTF-8", "Korean (EUC-KR / CP949)", …
};

QList<Encoding> all();
QString label(const QString &id);

// Picks the encoding of file bytes: a BOM, valid UTF-8, or (when guessing is on)
// the system's legacy code page; "utf8" otherwise.
QString detect(const QByteArray &data, bool guess);
// For bytes that are not UTF-8: which legacy encoding (EUC-KR / CP949, Shift JIS, GBK,
// Big5, Windows 1252 …) decodes them without errors into the most natural text.
QString guessLegacy(const QByteArray &data);

QString decode(const QByteArray &data, const QString &id); // BOM already stripped or not, both work
QByteArray encode(const QString &text, const QString &id); // includes the BOM for *bom / utf16 ids
bool canEncode(const QString &text, const QString &id);

} // namespace TextCodec
