#include "office/viewers/OfficeDoc.h"

#include <QFile>
#include <QtEndian>

#include <cstring>

// Office 97–2003 binary files: Word (.doc, MS-DOC), Excel (.xls, BIFF8, MS-XLS) and PowerPoint
// (.ppt, MS-PPT). All three are OLE compound files (CompoundFile). Text, sheet values and slide
// text are read; formatting is not. Encrypted files are refused with a plain message.
namespace Office {

namespace {

quint16 u16(const QByteArray &d, qint64 at)
{
	return at >= 0 && at + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + at) : 0;
}
quint32 u32(const QByteArray &d, qint64 at)
{
	return at >= 0 && at + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + at) : 0;
}
double f64(const QByteArray &d, qint64 at)
{
	if (at < 0 || at + 8 > d.size()) {
		return 0;
	}
	double v;
	std::memcpy(&v, d.constData() + at, 8); // little-endian on every platform RYTE builds for
	return v;
}

// Windows-1252: Latin-1 except 0x80–0x9F.
QChar cp1252(uchar c)
{
	static const char16_t high[32] = { 0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D,
		0x8F, 0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178 };
	return c >= 0x80 && c < 0xA0 ? QChar(high[c - 0x80]) : QChar(c);
}

bool openCompound(const QString &path, CompoundFile *cfb, QString *error)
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
	return cfb->open(f.readAll(), error);
}

// ---- Word ---------------------------------------------------------------------------------

// The text of a .doc as Word stores it: paragraphs end in \r, table cells in \a (0x07).
QString wordText(const QByteArray &word, const QByteArray &table, qint64 fcClx, qint64 lcbClx, qint64 ccpText, QString *error)
{
	if (fcClx < 0 || lcbClx <= 0 || fcClx + lcbClx > table.size()) {
		*error = QStringLiteral("The document's piece table is missing");
		return QString();
	}
	qint64 at = fcClx;
	const qint64 end = fcClx + lcbClx;
	// Skip property runs (Prc, clxt 1) to the piece table (Pcdt, clxt 2).
	while (at < end && uchar(table.at(at)) == 0x01) {
		const qint64 cb = qint16(u16(table, at + 1));
		at += 3 + qMax<qint64>(0, cb);
	}
	if (at >= end || uchar(table.at(at)) != 0x02) {
		*error = QStringLiteral("The document's piece table is damaged");
		return QString();
	}
	const qint64 lcb = u32(table, at + 1);
	const qint64 plc = at + 5;
	if (lcb < 16 || plc + lcb > table.size()) {
		*error = QStringLiteral("The document's piece table is damaged");
		return QString();
	}
	const qint64 pieces = (lcb - 4) / 12;
	QString out;
	for (qint64 i = 0; i < pieces && out.size() < ccpText; ++i) {
		const qint64 cpStart = u32(table, plc + i * 4);
		const qint64 cpEnd = u32(table, plc + (i + 1) * 4);
		const qint64 pcd = plc + (pieces + 1) * 4 + i * 8;
		const quint32 fcRaw = u32(table, pcd + 2);
		const bool compressed = fcRaw & 0x40000000u;
		qint64 fc = fcRaw & 0x3FFFFFFFu;
		qint64 count = qMin(cpEnd - cpStart, ccpText - out.size());
		if (count <= 0) {
			continue;
		}
		if (compressed) {
			fc /= 2;
			if (fc + count > word.size()) {
				break;
			}
			for (qint64 k = 0; k < count; ++k) {
				out += cp1252(uchar(word.at(fc + k)));
			}
		} else {
			if (fc + count * 2 > word.size()) {
				break;
			}
			out += QString::fromUtf16(reinterpret_cast<const char16_t *>(word.constData() + fc), count);
		}
	}
	return out;
}

// Field codes (\x13 instruction \x14 result \x15) keep only their result; other marks become
// text or disappear.
QString cleanWordText(const QString &raw)
{
	QString out;
	out.reserve(raw.size());
	QList<bool> inInstruction; // one per open field
	for (const QChar c : raw) {
		const ushort u = c.unicode();
		if (u == 0x13) {
			inInstruction << true;
			continue;
		}
		if (u == 0x14) {
			if (!inInstruction.isEmpty()) {
				inInstruction.last() = false;
			}
			continue;
		}
		if (u == 0x15) {
			if (!inInstruction.isEmpty()) {
				inInstruction.removeLast();
			}
			continue;
		}
		if (!inInstruction.isEmpty() && inInstruction.last()) {
			continue;
		}
		switch (u) {
		case 0x01: case 0x08: case 0x02: case 0x05: case 0x1F:
			break; // picture, drawing, footnote / comment mark, optional hyphen
		case 0x0B:
			out += QLatin1Char('\n');
			break;
		case 0x0C:
			out += QLatin1Char('\r'); // a page or section break ends the paragraph
			break;
		case 0x1E:
			out += QLatin1Char('-');
			break;
		case 0xA0:
			out += QLatin1Char(' ');
			break;
		default:
			out += c;
		}
	}
	return out;
}

} // namespace

bool readDoc(const QString &path, TextDocument *doc, QString *error)
{
	CompoundFile cfb;
	if (!openCompound(path, &cfb, error)) {
		return false;
	}
	const QByteArray word = cfb.stream(QStringLiteral("WordDocument"));
	if (word.size() < 0x200 || u16(word, 0) != 0xA5EC) {
		*error = QStringLiteral("Not a Word 97–2003 document");
		return false;
	}
	const quint16 nFib = u16(word, 2);
	const quint16 flags = u16(word, 0x0A);
	if (flags & 0x0100) {
		*error = QStringLiteral("The document is encrypted (password protected)");
		return false;
	}
	if (nFib < 101) {
		*error = QStringLiteral("Word 6 and Word 95 documents are not supported (only Word 97 and later)");
		return false;
	}
	const QByteArray table = cfb.stream((flags & 0x0200) ? QStringLiteral("1Table") : QStringLiteral("0Table"));
	// FIB: FibBase (32 bytes), csw + fibRgW, cslw + fibRgLw, cbRgFcLcb + fibRgFcLcbBlob.
	qint64 at = 32;
	const int csw = u16(word, at);
	at += 2 + csw * 2;
	const int cslw = u16(word, at);
	const qint64 lw = at + 2;
	at = lw + cslw * 4;
	const qint64 ccpText = qint32(u32(word, lw + 3 * 4));
	const qint64 blob = at + 2;
	const qint64 fcClx = u32(word, blob + 33 * 8);
	const qint64 lcbClx = u32(word, blob + 33 * 8 + 4);
	if (ccpText <= 0 || ccpText > 64LL * 1024 * 1024) {
		*error = QStringLiteral("The document's text length is not valid");
		return false;
	}
	const QString raw = wordText(word, table, fcClx, lcbClx, ccpText, error);
	if (raw.isNull()) {
		return false;
	}
	const QString text = cleanWordText(raw);

	TextDocument d;
	d.title = QString();
	// Table cells end with \a, a row with one more \a right after its last cell.
	QList<QStringList> rows;
	QStringList row;
	QString paragraph;
	bool lastWasCell = false;
	const auto flushParagraph = [&] {
		if (!rows.isEmpty()) {
			d.blocks << Block { true, {}, rows };
			rows.clear();
		}
		Paragraph p;
		if (!paragraph.isEmpty()) {
			p.runs << Run { paragraph };
		}
		d.blocks << Block { false, p, {} };
		paragraph.clear();
	};
	for (const QChar c : text) {
		if (c == QChar(0x07)) {
			if (lastWasCell && paragraph.isEmpty()) {
				rows << row; // end of the row
				row.clear();
				lastWasCell = false;
				continue;
			}
			row << paragraph;
			paragraph.clear();
			lastWasCell = true;
			continue;
		}
		if (c == QLatin1Char('\r')) {
			if (lastWasCell || !row.isEmpty()) {
				paragraph += QLatin1Char('\n'); // a paragraph inside a cell
				continue;
			}
			flushParagraph();
			continue;
		}
		lastWasCell = false;
		paragraph += c;
	}
	if (!row.isEmpty()) {
		rows << row;
	}
	if (!rows.isEmpty() || !paragraph.isEmpty()) {
		flushParagraph();
	}
	// Drop the trailing empty paragraph Word always ends with.
	while (!d.blocks.isEmpty() && !d.blocks.last().isTable && d.blocks.last().paragraph.plain().isEmpty()) {
		d.blocks.removeLast();
	}
	d.warnings << QStringLiteral("Formatting of Word 97–2003 documents is not read (text and tables only)");
	*doc = d;
	return true;
}

// ---- Excel ---------------------------------------------------------------------------------

namespace {

struct Record {
	quint16 type = 0;
	qint64 offset = 0; // of the data
	qint64 size = 0;
};

QList<Record> records(const QByteArray &s, qint64 from, bool untilEof)
{
	QList<Record> out;
	qint64 at = from;
	while (at + 4 <= s.size()) {
		Record r { u16(s, at), at + 4, u16(s, at + 2) };
		if (r.offset + r.size > s.size()) {
			break;
		}
		out << r;
		at = r.offset + r.size;
		if (untilEof && r.type == 0x000A) {
			break;
		}
		if (out.size() > 4'000'000) {
			break;
		}
	}
	return out;
}

// Reads BIFF8 strings that may run on into CONTINUE records: each continuation starts with a new
// option byte for the characters.
class StringReader
{
public:
	StringReader(const QByteArray &s, const QList<Record> &parts) : m_s(s), m_parts(parts) { }
	bool atEnd() const { return m_part >= m_parts.size(); }
	quint8 byte()
	{
		ensure();
		if (atEnd()) {
			m_failed = true;
			return 0;
		}
		const quint8 b = quint8(m_s.at(m_parts[m_part].offset + m_pos));
		++m_pos;
		return b;
	}
	quint16 word() { const quint16 lo = byte(); return quint16(lo | (byte() << 8)); }
	quint32 dword() { const quint32 lo = word(); return lo | (quint32(word()) << 16); }
	void skip(qint64 n)
	{
		while (n > 0 && !atEnd()) {
			ensure();
			if (atEnd()) {
				break;
			}
			const qint64 left = m_parts[m_part].size - m_pos;
			const qint64 take = qMin(left, n);
			m_pos += take;
			n -= take;
		}
	}
	QString unicodeString()
	{
		const int cch = word();
		quint8 flags = byte();
		int runs = 0;
		qint64 ext = 0;
		if (flags & 0x08) {
			runs = word();
		}
		if (flags & 0x04) {
			ext = dword();
		}
		QString out;
		out.reserve(cch);
		bool high = flags & 0x01;
		while (out.size() < cch && !atEnd() && !m_failed) {
			if (m_pos >= m_parts[m_part].size) {
				// Characters continue in the next record, with their own option byte.
				++m_part;
				m_pos = 0;
				if (atEnd()) {
					break;
				}
				high = byte() & 0x01;
				continue;
			}
			if (high) {
				out += QChar(char16_t(word()));
			} else {
				out += QChar(char16_t(byte()));
			}
		}
		skip(qint64(runs) * 4 + ext);
		return out;
	}
	bool failed() const { return m_failed; }

private:
	void ensure()
	{
		while (!atEnd() && m_pos >= m_parts[m_part].size) {
			++m_part;
			m_pos = 0;
		}
	}
	const QByteArray &m_s;
	QList<Record> m_parts;
	int m_part = 0;
	qint64 m_pos = 0;
	bool m_failed = false;
};

double rkValue(quint32 rk)
{
	double v;
	if (rk & 0x02) {
		v = double(qint32(rk) >> 2);
	} else {
		const quint64 bits = quint64(rk & 0xFFFFFFFCu) << 32;
		std::memcpy(&v, &bits, 8);
	}
	return (rk & 0x01) ? v / 100.0 : v;
}

QString numberText(double v)
{
	if (v == double(qint64(v)) && qAbs(v) < 1e15) {
		return QString::number(qint64(v));
	}
	return QString::number(v, 'g', 15);
}

QString shortString(const QByteArray &s, qint64 at, qint64 end)
{
	const int cch = quint8(s.at(at));
	const bool high = quint8(s.at(at + 1)) & 0x01;
	QString out;
	for (int i = 0; i < cch; ++i) {
		const qint64 p = at + 2 + (high ? i * 2 : i);
		if (p + (high ? 2 : 1) > end) {
			break;
		}
		out += high ? QChar(char16_t(u16(s, p))) : QChar(char16_t(uchar(s.at(p))));
	}
	return out;
}

QString errorText(int code)
{
	switch (code) {
	case 0x00: return QStringLiteral("#NULL!");
	case 0x07: return QStringLiteral("#DIV/0!");
	case 0x0F: return QStringLiteral("#VALUE!");
	case 0x17: return QStringLiteral("#REF!");
	case 0x1D: return QStringLiteral("#NAME?");
	case 0x24: return QStringLiteral("#NUM!");
	case 0x2A: return QStringLiteral("#N/A");
	default: return QStringLiteral("#ERROR");
	}
}

} // namespace

bool readXls(const QString &path, QList<Sheet> *sheets, QString *error)
{
	CompoundFile cfb;
	if (!openCompound(path, &cfb, error)) {
		return false;
	}
	QByteArray s = cfb.stream(QStringLiteral("Workbook"));
	if (s.isEmpty()) {
		if (!cfb.stream(QStringLiteral("Book")).isEmpty()) {
			*error = QStringLiteral("Excel 5 and Excel 95 workbooks are not supported (only Excel 97 and later)");
		} else {
			*error = QStringLiteral("Not an Excel 97–2003 workbook");
		}
		return false;
	}
	if (u16(s, 0) != 0x0809 || u16(s, 4) != 0x0600) {
		*error = QStringLiteral("Not an Excel 97–2003 (BIFF8) workbook");
		return false;
	}
	const QList<Record> globals = records(s, 0, true);
	QStringList sst;
	struct SheetRef {
		QString name;
		qint64 offset;
	};
	QList<SheetRef> refs;
	for (int i = 0; i < globals.size(); ++i) {
		const Record &r = globals[i];
		if (r.type == 0x002F) {
			*error = QStringLiteral("The workbook is encrypted (password protected)");
			return false;
		}
		if (r.type == 0x0085 && r.size >= 8) {
			const quint32 pos = u32(s, r.offset);
			const int kind = quint8(s.at(r.offset + 5));
			if (kind == 0) { // worksheets only, not charts or macro sheets
				refs << SheetRef { shortString(s, r.offset + 6, r.offset + r.size), pos };
			}
		} else if (r.type == 0x00FC && r.size >= 8) {
			QList<Record> parts { Record { r.type, r.offset + 8, r.size - 8 } };
			for (int k = i + 1; k < globals.size() && globals[k].type == 0x003C; ++k) {
				parts << globals[k];
			}
			const quint32 unique = u32(s, r.offset + 4);
			StringReader reader(s, parts);
			for (quint32 k = 0; k < unique && !reader.atEnd() && !reader.failed() && sst.size() < 2'000'000; ++k) {
				sst << reader.unicodeString();
			}
		}
	}
	constexpr int kMaxRows = 5000, kMaxCols = 200;
	QList<Sheet> out;
	for (const SheetRef &ref : refs) {
		Sheet sheet;
		sheet.name = ref.name;
		if (ref.offset <= 0 || ref.offset >= s.size()) {
			out << sheet;
			continue;
		}
		const auto put = [&](int row, int col, const QString &text) {
			if (row >= kMaxRows || col >= kMaxCols) {
				sheet.truncated = true;
				return;
			}
			while (sheet.rows.size() <= row) {
				sheet.rows << QStringList();
			}
			QStringList &r = sheet.rows[row];
			while (r.size() <= col) {
				r << QString();
			}
			r[col] = text;
		};
		const QList<Record> cells = records(s, ref.offset, true);
		int pendingRow = -1, pendingCol = -1; // a string FORMULA's result follows in a STRING record
		for (const Record &r : cells) {
			const qint64 o = r.offset;
			switch (r.type) {
			case 0x00FD: // LABELSST
				if (r.size >= 10) {
					const quint32 idx = u32(s, o + 6);
					put(u16(s, o), u16(s, o + 2), idx < quint32(sst.size()) ? sst[int(idx)] : QString());
				}
				break;
			case 0x0203: // NUMBER
				if (r.size >= 14) {
					put(u16(s, o), u16(s, o + 2), numberText(f64(s, o + 6)));
				}
				break;
			case 0x027E: // RK
				if (r.size >= 10) {
					put(u16(s, o), u16(s, o + 2), numberText(rkValue(u32(s, o + 6))));
				}
				break;
			case 0x00BD: { // MULRK
				if (r.size < 6) {
					break;
				}
				const int row = u16(s, o);
				const int first = u16(s, o + 2);
				const int n = int((r.size - 6) / 6);
				for (int k = 0; k < n; ++k) {
					put(row, first + k, numberText(rkValue(u32(s, o + 4 + k * 6 + 2))));
				}
				break;
			}
			case 0x0204: // LABEL (older writers)
				if (r.size >= 9) {
					const int cch = u16(s, o + 6);
					const bool high = quint8(s.at(o + 8)) & 1;
					QString text;
					for (int k = 0; k < cch && o + 9 + (high ? k * 2 + 2 : k + 1) <= o + r.size; ++k) {
						text += high ? QChar(char16_t(u16(s, o + 9 + k * 2))) : QChar(char16_t(uchar(s.at(o + 9 + k))));
					}
					put(u16(s, o), u16(s, o + 2), text);
				}
				break;
			case 0x0205: // BOOLERR
				if (r.size >= 8) {
					const int value = quint8(s.at(o + 6));
					const bool isError = quint8(s.at(o + 7));
					put(u16(s, o), u16(s, o + 2), isError ? errorText(value) : (value ? QStringLiteral("TRUE") : QStringLiteral("FALSE")));
				}
				break;
			case 0x0006: // FORMULA: the last calculated result
				if (r.size >= 14) {
					const int row = u16(s, o), col = u16(s, o + 2);
					if (u16(s, o + 12) == 0xFFFF) {
						const int kind = quint8(s.at(o + 6));
						if (kind == 0) {
							pendingRow = row;
							pendingCol = col;
						} else if (kind == 1) {
							put(row, col, quint8(s.at(o + 8)) ? QStringLiteral("TRUE") : QStringLiteral("FALSE"));
						} else if (kind == 2) {
							put(row, col, errorText(quint8(s.at(o + 8))));
						}
					} else {
						put(row, col, numberText(f64(s, o + 6)));
					}
				}
				break;
			case 0x0207: // STRING, after a FORMULA with a text result
				if (pendingRow >= 0 && r.size >= 3) {
					StringReader reader(s, { Record { r.type, o, r.size } });
					const int cch = reader.word();
					const bool high = reader.byte() & 1;
					QString text;
					for (int k = 0; k < cch && !reader.atEnd(); ++k) {
						text += high ? QChar(char16_t(reader.word())) : QChar(char16_t(reader.byte()));
					}
					put(pendingRow, pendingCol, text);
					pendingRow = pendingCol = -1;
				}
				break;
			default:
				break;
			}
		}
		out << sheet;
	}
	if (out.isEmpty()) {
		*error = QStringLiteral("The workbook has no worksheets");
		return false;
	}
	*sheets = out;
	return true;
}

// ---- PowerPoint ----------------------------------------------------------------------------

namespace {

struct PptWalker {
	const QByteArray &s;
	QList<Slide> slides;
	QList<Slide> fromDrawings; // text found in slide containers, when the list has none
	int depth = 0;
	bool inSlideList = false;
	int listInstance = -1;
	bool encrypted = false;

	static QStringList paragraphs(const QString &text)
	{
		QStringList out;
		for (QString p : text.split(QLatin1Char('\r'))) {
			p.replace(QChar(0x0B), QLatin1Char('\n'));
			if (!p.trimmed().isEmpty()) {
				out << p;
			}
		}
		return out;
	}

	QString atomText(quint16 type, qint64 at, qint64 len) const
	{
		if (type == 0x0FA0) {
			return QString::fromUtf16(reinterpret_cast<const char16_t *>(s.constData() + at), len / 2);
		}
		QString out;
		for (qint64 k = 0; k < len; ++k) {
			out += cp1252(uchar(s.at(at + k)));
		}
		return out;
	}

	void walk(qint64 at, qint64 end, Slide *drawingSlide)
	{
		if (++depth > 64) {
			--depth;
			return;
		}
		while (at + 8 <= end) {
			const quint16 verInst = u16(s, at);
			const quint16 type = u16(s, at + 2);
			const qint64 len = u32(s, at + 4);
			const qint64 body = at + 8;
			if (body + len > end || len < 0) {
				break;
			}
			const bool container = (verInst & 0x000F) == 0x000F;
			if (type == 0x2F14) {
				encrypted = true;
			}
			if (type == 0x0FF0) { // SlideListWithText
				const bool was = inSlideList;
				const int wasInstance = listInstance;
				inSlideList = true;
				listInstance = verInst >> 4;
				walk(body, body + len, nullptr);
				inSlideList = was;
				listInstance = wasInstance;
			} else if (type == 0x03EE && container) { // a Slide: text in its drawing
				Slide slide;
				walk(body, body + len, &slide);
				fromDrawings << slide;
			} else if (container) {
				walk(body, body + len, drawingSlide);
			} else if (inSlideList && listInstance == 0 && type == 0x03F3) { // SlidePersistAtom
				slides << Slide();
			} else if ((type == 0x0FA0 || type == 0x0FA8) && len > 0) {
				const QStringList paras = paragraphs(atomText(type, body, len));
				if (inSlideList && listInstance == 0 && !slides.isEmpty()) {
					slides.last().paragraphs << paras;
				} else if (drawingSlide) {
					drawingSlide->paragraphs << paras;
				}
			}
			at = body + len;
		}
		--depth;
	}
};

} // namespace

bool readPpt(const QString &path, QList<Slide> *slides, QString *error)
{
	CompoundFile cfb;
	if (!openCompound(path, &cfb, error)) {
		return false;
	}
	if (!cfb.stream(QStringLiteral("EncryptedSummary")).isEmpty()) {
		*error = QStringLiteral("The presentation is encrypted (password protected)");
		return false;
	}
	const QByteArray s = cfb.stream(QStringLiteral("PowerPoint Document"));
	if (s.size() < 8) {
		*error = QStringLiteral("Not a PowerPoint 97–2003 presentation");
		return false;
	}
	PptWalker w { s };
	w.walk(0, s.size(), nullptr);
	if (w.encrypted) {
		*error = QStringLiteral("The presentation is encrypted (password protected)");
		return false;
	}
	bool listHasText = false;
	for (const Slide &sl : w.slides) {
		listHasText = listHasText || !sl.paragraphs.isEmpty();
	}
	QList<Slide> out = listHasText ? w.slides : w.fromDrawings;
	if (out.isEmpty()) {
		out = w.slides;
	}
	if (out.isEmpty()) {
		*error = QStringLiteral("No slides were found");
		return false;
	}
	*slides = out;
	return true;
}

} // namespace Office
