#include "core/TextCodec.h"

#include <QCoreApplication>
#include <QStringConverter>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <iconv.h>
#endif

namespace TextCodec {

namespace {

struct Legacy
{
	const char *id;
	unsigned codePage;    // Windows
	const char *iconvName; // macOS / Linux
	const char *label;
};

// Legacy encodings, in the order of VS Code's list where they overlap.
const Legacy kLegacy[] = {
	{ "windows1252", 1252, "WINDOWS-1252", QT_TRANSLATE_NOOP("TextCodec", "Western (Windows 1252)") },
	{ "iso88591", 28591, "ISO-8859-1", QT_TRANSLATE_NOOP("TextCodec", "Western (ISO 8859-1)") },
	{ "iso885915", 28605, "ISO-8859-15", QT_TRANSLATE_NOOP("TextCodec", "Western (ISO 8859-15)") },
	{ "cp949", 949, "CP949", QT_TRANSLATE_NOOP("TextCodec", "Korean (EUC-KR / CP949)") },
	{ "shiftjis", 932, "SHIFT_JIS", QT_TRANSLATE_NOOP("TextCodec", "Japanese (Shift JIS)") },
	{ "eucjp", 20932, "EUC-JP", QT_TRANSLATE_NOOP("TextCodec", "Japanese (EUC-JP)") },
	{ "gbk", 936, "GBK", QT_TRANSLATE_NOOP("TextCodec", "Simplified Chinese (GBK)") },
	{ "gb18030", 54936, "GB18030", QT_TRANSLATE_NOOP("TextCodec", "Simplified Chinese (GB 18030)") },
	{ "big5", 950, "BIG5", QT_TRANSLATE_NOOP("TextCodec", "Traditional Chinese (Big5)") },
	{ "windows1251", 1251, "WINDOWS-1251", QT_TRANSLATE_NOOP("TextCodec", "Cyrillic (Windows 1251)") },
	{ "koi8r", 20866, "KOI8-R", QT_TRANSLATE_NOOP("TextCodec", "Cyrillic (KOI8-R)") },
	{ "windows1250", 1250, "WINDOWS-1250", QT_TRANSLATE_NOOP("TextCodec", "Central European (Windows 1250)") },
	{ "windows1253", 1253, "WINDOWS-1253", QT_TRANSLATE_NOOP("TextCodec", "Greek (Windows 1253)") },
	{ "windows1254", 1254, "WINDOWS-1254", QT_TRANSLATE_NOOP("TextCodec", "Turkish (Windows 1254)") },
	{ "windows1255", 1255, "WINDOWS-1255", QT_TRANSLATE_NOOP("TextCodec", "Hebrew (Windows 1255)") },
	{ "windows1256", 1256, "WINDOWS-1256", QT_TRANSLATE_NOOP("TextCodec", "Arabic (Windows 1256)") },
	{ "windows1258", 1258, "WINDOWS-1258", QT_TRANSLATE_NOOP("TextCodec", "Vietnamese (Windows 1258)") },
	{ "windows874", 874, "CP874", QT_TRANSLATE_NOOP("TextCodec", "Thai (Windows 874)") },
};

const Legacy *legacy(const QString &id)
{
	for (const Legacy &l : kLegacy) {
		if (id == QLatin1String(l.id)) {
			return &l;
		}
	}
	return nullptr;
}

bool isValidUtf8(const QByteArray &data)
{
	QStringDecoder decoder(QStringConverter::Utf8);
	const QString decoded = decoder.decode(data); // decode() is lazy: converting runs it
	return !decoder.hasError();
}

#ifdef Q_OS_WIN
QString fromCodePage(const QByteArray &data, unsigned codePage)
{
	if (data.isEmpty()) {
		return {};
	}
	const int n = MultiByteToWideChar(codePage, 0, data.constData(), int(data.size()), nullptr, 0);
	QString out(n, Qt::Uninitialized);
	MultiByteToWideChar(codePage, 0, data.constData(), int(data.size()), reinterpret_cast<wchar_t *>(out.data()), n);
	return out;
}

QByteArray toCodePage(const QString &text, unsigned codePage, bool *lossy)
{
	if (text.isEmpty()) {
		return {};
	}
	const auto *wide = reinterpret_cast<const wchar_t *>(text.utf16());
	BOOL usedDefault = FALSE;
	// UTF-7/8 and some code pages don't accept the "used default char" flag.
	const bool flag = codePage != 65000 && codePage != 65001 && codePage != 54936;
	const int n = WideCharToMultiByte(codePage, 0, wide, int(text.size()), nullptr, 0, nullptr, flag ? &usedDefault : nullptr);
	QByteArray out(n, Qt::Uninitialized);
	WideCharToMultiByte(codePage, 0, wide, int(text.size()), out.data(), n, nullptr, flag ? &usedDefault : nullptr);
	if (lossy) {
		*lossy = usedDefault;
	}
	return out;
}
#else
QByteArray convert(const QByteArray &data, const char *from, const char *to, bool *lossy)
{
	iconv_t cd = iconv_open(to, from);
	if (cd == iconv_t(-1)) {
		if (lossy) {
			*lossy = true;
		}
		return data;
	}
	QByteArray out;
	out.resize(data.size() * 4 + 16);
	char *in = const_cast<char *>(data.constData());
	size_t inLeft = size_t(data.size());
	char *outPtr = out.data();
	size_t outLeft = size_t(out.size());
	bool bad = false;
	while (inLeft > 0) {
		if (iconv(cd, &in, &inLeft, &outPtr, &outLeft) == size_t(-1)) {
			if (errno == E2BIG) {
				const qsizetype used = outPtr - out.data();
				out.resize(out.size() * 2);
				outPtr = out.data() + used;
				outLeft = size_t(out.size() - used);
				continue;
			}
			// Skip a byte that can't be converted.
			bad = true;
			++in;
			--inLeft;
		}
	}
	iconv_close(cd);
	out.resize(outPtr - out.data());
	if (lossy) {
		*lossy = bad;
	}
	return out;
}
#endif

QString systemLegacyId()
{
#ifdef Q_OS_WIN
	const unsigned acp = GetACP();
	for (const Legacy &l : kLegacy) {
		if (l.codePage == acp) {
			return QString::fromLatin1(l.id);
		}
	}
#endif
	return QStringLiteral("windows1252");
}

} // namespace

QList<Encoding> all()
{
	QList<Encoding> list = {
		{ QStringLiteral("utf8"), QStringLiteral("UTF-8") },
		{ QStringLiteral("utf8bom"), QCoreApplication::translate("TextCodec", "UTF-8 with BOM") },
		{ QStringLiteral("utf16le"), QStringLiteral("UTF-16 LE") },
		{ QStringLiteral("utf16be"), QStringLiteral("UTF-16 BE") },
	};
	for (const Legacy &l : kLegacy) {
		list << Encoding { QString::fromLatin1(l.id), QCoreApplication::translate("TextCodec", l.label) };
	}
	return list;
}

QString label(const QString &id)
{
	for (const Encoding &e : all()) {
		if (e.id == id) {
			return e.label;
		}
	}
	return id;
}

QString detect(const QByteArray &data, bool guess)
{
	if (data.startsWith("\xEF\xBB\xBF")) {
		return QStringLiteral("utf8bom");
	}
	if (data.startsWith("\xFF\xFE")) {
		return QStringLiteral("utf16le");
	}
	if (data.startsWith("\xFE\xFF")) {
		return QStringLiteral("utf16be");
	}
	if (!guess || isValidUtf8(data)) {
		return QStringLiteral("utf8");
	}
	return systemLegacyId();
}

QString decode(const QByteArray &bytes, const QString &id)
{
	QByteArray data = bytes;
	if (id == QLatin1String("utf8") || id == QLatin1String("utf8bom")) {
		if (data.startsWith("\xEF\xBB\xBF")) {
			data.remove(0, 3);
		}
		return QString::fromUtf8(data);
	}
	if (id == QLatin1String("utf16le") || id == QLatin1String("utf16be")) {
		if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF")) {
			data.remove(0, 2);
		}
		QStringDecoder decoder(id == QLatin1String("utf16le") ? QStringConverter::Utf16LE : QStringConverter::Utf16BE);
		return QString(decoder.decode(data));
	}
	const Legacy *l = legacy(id);
	if (!l) {
		return QString::fromUtf8(data);
	}
#ifdef Q_OS_WIN
	return fromCodePage(data, l->codePage);
#else
	return QString::fromUtf8(convert(data, l->iconvName, "UTF-8", nullptr));
#endif
}

QByteArray encode(const QString &text, const QString &id)
{
	if (id == QLatin1String("utf8bom")) {
		return QByteArray("\xEF\xBB\xBF") + text.toUtf8();
	}
	if (id == QLatin1String("utf16le") || id == QLatin1String("utf16be")) {
		QStringEncoder encoder(id == QLatin1String("utf16le") ? QStringConverter::Utf16LE : QStringConverter::Utf16BE, QStringConverter::Flag::WriteBom);
		return QByteArray(encoder.encode(text));
	}
	const Legacy *l = legacy(id);
	if (!l) {
		return text.toUtf8();
	}
#ifdef Q_OS_WIN
	return toCodePage(text, l->codePage, nullptr);
#else
	return convert(text.toUtf8(), "UTF-8", l->iconvName, nullptr);
#endif
}

bool canEncode(const QString &text, const QString &id)
{
	const Legacy *l = legacy(id);
	if (!l) {
		return true; // Unicode encodings hold every character
	}
	bool lossy = false;
#ifdef Q_OS_WIN
	toCodePage(text, l->codePage, &lossy);
#else
	convert(text.toUtf8(), "UTF-8", l->iconvName, &lossy);
#endif
	return !lossy;
}

} // namespace TextCodec
