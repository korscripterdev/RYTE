#include "office/OfficeDoc.h"

#include "core/Zip.h"

#include <QCollator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <QtEndian>

namespace Office {

QString Paragraph::plain() const
{
	QString out;
	for (const Run &r : runs) {
		out += r.text;
	}
	return out;
}

namespace {

QString docTitle(const Zip::Archive &zip)
{
	QString error;
	QXmlStreamReader xml(zip.read(QStringLiteral("docProps/core.xml"), &error));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("title")) {
			return xml.readElementText().trimmed();
		}
	}
	return QString();
}

bool on(const QXmlStreamAttributes &a)
{
	const QString v = a.value(QStringLiteral("w:val")).toString();
	return v.isEmpty() || (v != QLatin1String("0") && v != QLatin1String("false") && v != QLatin1String("none"));
}

// Relationship id → target, resolved against the folder of the part that owns them.
QHash<QString, QString> relationships(const Zip::Archive &zip, const QString &relsPath, const QString &baseFolder)
{
	QHash<QString, QString> out;
	QString error;
	QXmlStreamReader xml(zip.read(relsPath, &error));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship")) {
			QString target = xml.attributes().value(QStringLiteral("Target")).toString();
			target = target.startsWith(QLatin1Char('/')) ? target.mid(1) : baseFolder + target;
			// "../" inside a package: resolve it, never leave the package.
			QStringList parts;
			for (const QString &p : target.split(QLatin1Char('/'))) {
				if (p == QLatin1String("..")) {
					if (!parts.isEmpty()) {
						parts.removeLast();
					}
				} else if (!p.isEmpty() && p != QLatin1String(".")) {
					parts << p;
				}
			}
			out.insert(xml.attributes().value(QStringLiteral("Id")).toString(), parts.join(QLatin1Char('/')));
		}
	}
	return out;
}

QStringList sortedNumbered(const Zip::Archive &zip, const QRegularExpression &re)
{
	QStringList out;
	for (const Zip::Entry &e : zip.entries()) {
		if (re.match(e.name).hasMatch()) {
			out << e.name;
		}
	}
	QCollator c;
	c.setNumericMode(true);
	std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
	return out;
}

QString escape(const QString &s)
{
	return s.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

} // namespace

bool readDocx(const QString &path, TextDocument *doc, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	const QByteArray body = zip.read(QStringLiteral("word/document.xml"), error);
	if (body.isEmpty()) {
		return false;
	}
	TextDocument d;
	d.title = docTitle(zip);
	QXmlStreamReader xml(body);
	Paragraph para;
	Run run;
	bool inRun = false;
	int tableDepth = 0;
	QList<QStringList> rows;
	QStringList row;
	QString cell;
	bool images = false;
	while (!xml.atEnd()) {
		const auto token = xml.readNext();
		const auto name = xml.name();
		if (token == QXmlStreamReader::StartElement) {
			if (name == QLatin1String("p")) {
				para = Paragraph();
			} else if (name == QLatin1String("pStyle")) {
				// "Heading1", "heading 2", "Title": the number is the level.
				const QString style = xml.attributes().value(QStringLiteral("w:val")).toString();
				static const QRegularExpression heading(QStringLiteral("^(?:heading|제목)\\s*(\\d)$"), QRegularExpression::CaseInsensitiveOption);
				const auto m = heading.match(style);
				if (m.hasMatch()) {
					para.heading = qBound(1, m.captured(1).toInt(), 6);
				} else if (style.compare(QLatin1String("Title"), Qt::CaseInsensitive) == 0) {
					para.heading = 1;
				}
			} else if (name == QLatin1String("numPr")) {
				para.listItem = true;
			} else if (name == QLatin1String("r")) {
				run = Run();
				inRun = true;
			} else if (inRun && name == QLatin1String("b")) {
				run.bold = on(xml.attributes());
			} else if (inRun && name == QLatin1String("i")) {
				run.italic = on(xml.attributes());
			} else if (inRun && name == QLatin1String("u")) {
				run.underline = on(xml.attributes());
			} else if (name == QLatin1String("t") && xml.namespaceUri().contains(QLatin1String("wordprocessingml"))) {
				run.text += xml.readElementText();
			} else if (name == QLatin1String("tab")) {
				run.text += QLatin1Char('\t');
			} else if (name == QLatin1String("br")) {
				run.text += QLatin1Char('\n');
			} else if (name == QLatin1String("tbl")) {
				if (++tableDepth == 1) {
					rows.clear();
				}
			} else if (name == QLatin1String("tr") && tableDepth == 1) {
				row.clear();
			} else if (name == QLatin1String("tc") && tableDepth == 1) {
				cell.clear();
			} else if (name == QLatin1String("drawing") || name == QLatin1String("pict")) {
				images = true;
			}
		} else if (token == QXmlStreamReader::EndElement) {
			if (name == QLatin1String("r")) {
				if (!run.text.isEmpty()) {
					para.runs << run;
				}
				inRun = false;
			} else if (name == QLatin1String("p")) {
				if (tableDepth > 0) {
					cell += (cell.isEmpty() ? QString() : QStringLiteral("\n")) + para.plain();
				} else {
					d.blocks << Block { false, para, {} };
				}
			} else if (name == QLatin1String("tc") && tableDepth == 1) {
				row << cell;
			} else if (name == QLatin1String("tr") && tableDepth == 1) {
				rows << row;
			} else if (name == QLatin1String("tbl")) {
				if (--tableDepth == 0) {
					d.blocks << Block { true, {}, rows };
				}
			}
		}
	}
	if (xml.hasError()) {
		*error = xml.errorString();
		return false;
	}
	if (images) {
		d.warnings << QStringLiteral("Pictures are not shown");
	}
	*doc = d;
	return true;
}

bool readHwpx(const QString &path, TextDocument *doc, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	const QStringList sections = sortedNumbered(zip, QRegularExpression(QStringLiteral("^Contents/section\\d+\\.xml$")));
	if (sections.isEmpty()) {
		*error = QStringLiteral("Not an HWPX document (no Contents/section0.xml)");
		return false;
	}
	TextDocument d;
	for (const QString &section : sections) {
		QXmlStreamReader xml(zip.read(section, error));
		Paragraph para;
		int tableDepth = 0;
		QList<QStringList> rows;
		QStringList row;
		QString cell;
		int pDepth = 0;
		bool heldTable = false;
		while (!xml.atEnd()) {
			const auto token = xml.readNext();
			const auto name = xml.name();
			if (token == QXmlStreamReader::StartElement) {
				if (name == QLatin1String("p")) {
					if (pDepth++ == 0 || tableDepth > 0) {
						para = Paragraph();
					}
				} else if (name == QLatin1String("t")) {
					para.runs << Run { xml.readElementText(QXmlStreamReader::IncludeChildElements), false, false, false };
				} else if (name == QLatin1String("tbl")) {
					if (++tableDepth == 1) {
						rows.clear();
					}
				} else if (name == QLatin1String("tr") && tableDepth == 1) {
					row.clear();
				} else if (name == QLatin1String("tc") && tableDepth == 1) {
					cell.clear();
				} else if (name == QLatin1String("lineBreak")) {
					para.runs << Run { QStringLiteral("\n"), false, false, false };
				} else if (name == QLatin1String("tab")) {
					para.runs << Run { QStringLiteral("\t"), false, false, false };
				}
			} else if (token == QXmlStreamReader::EndElement) {
				if (name == QLatin1String("p")) {
					--pDepth;
					if (tableDepth > 0) {
						cell += (cell.isEmpty() ? QString() : QStringLiteral("\n")) + para.plain();
					} else if (pDepth == 0 && !(heldTable && para.plain().isEmpty())) {
						d.blocks << Block { false, para, {} }; // a paragraph that only held a table adds nothing
					}
					if (pDepth == 0) {
						heldTable = false;
					}
				} else if (name == QLatin1String("tc") && tableDepth == 1) {
					row << cell;
				} else if (name == QLatin1String("tr") && tableDepth == 1) {
					rows << row;
				} else if (name == QLatin1String("tbl") && --tableDepth == 0) {
					d.blocks << Block { true, {}, rows };
					para = Paragraph(); // the paragraph that held the table
					heldTable = true;
				}
			}
		}
		if (xml.hasError()) {
			*error = section + QStringLiteral(": ") + xml.errorString();
			return false;
		}
	}
	d.warnings << QStringLiteral("Character formatting and pictures are not shown");
	*doc = d;
	return true;
}

// ---------------------------------------------------------------------------
// OLE compound files and HWP 5
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

QString toHtml(const TextDocument &doc)
{
	QString out = QStringLiteral("<html><head><meta charset=\"utf-8\"><title>%1</title><style>body{font-family:system-ui,sans-serif;max-width:46em;margin:2em auto;line-height:1.55}"
								 "table{border-collapse:collapse;margin:1em 0}td{border:1px solid #8888;padding:4px 8px;vertical-align:top}</style></head><body>\n")
					  .arg(doc.title.toHtmlEscaped());
	bool inList = false;
	for (const Block &b : doc.blocks) {
		if (inList && (b.isTable || !b.paragraph.listItem)) {
			out += QStringLiteral("</ul>\n");
			inList = false;
		}
		if (b.isTable) {
			out += QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"5\">\n"); // attributes: Qt's text view ignores CSS borders
			for (const QStringList &row : b.rows) {
				out += QStringLiteral("<tr>");
				for (const QString &cell : row) {
					out += QStringLiteral("<td>%1</td>").arg(escape(cell));
				}
				out += QStringLiteral("</tr>\n");
			}
			out += QStringLiteral("</table>\n");
			continue;
		}
		QString text;
		for (const Run &r : b.paragraph.runs) {
			QString t = escape(r.text);
			if (r.bold) t = QStringLiteral("<b>%1</b>").arg(t);
			if (r.italic) t = QStringLiteral("<i>%1</i>").arg(t);
			if (r.underline) t = QStringLiteral("<u>%1</u>").arg(t);
			text += t;
		}
		if (b.paragraph.listItem) {
			if (!inList) {
				out += QStringLiteral("<ul>\n");
				inList = true;
			}
			out += QStringLiteral("<li>%1</li>\n").arg(text);
		} else if (b.paragraph.heading > 0) {
			out += QStringLiteral("<h%1>%2</h%1>\n").arg(b.paragraph.heading).arg(text);
		} else {
			out += QStringLiteral("<p>%1</p>\n").arg(text.isEmpty() ? QStringLiteral("&nbsp;") : text);
		}
	}
	if (inList) {
		out += QStringLiteral("</ul>\n");
	}
	return out + QStringLiteral("</body></html>\n");
}

QString toMarkdown(const TextDocument &doc)
{
	QStringList out;
	const auto md = [](const QString &s) {
		// Characters Markdown would read as formatting get a backslash.
		QString out;
		for (const QChar c : s) {
			if (QStringLiteral("\\`*_[]#|").contains(c)) {
				out += QLatin1Char('\\');
			}
			out += c;
		}
		return out;
	};
	for (const Block &b : doc.blocks) {
		if (b.isTable) {
			for (int r = 0; r < b.rows.size(); ++r) {
				QStringList cells;
				for (const QString &cell : b.rows.at(r)) {
					cells << md(cell).replace(QLatin1Char('\n'), QLatin1Char(' '));
				}
				out << QStringLiteral("| %1 |").arg(cells.join(QStringLiteral(" | ")));
				if (r == 0) {
					out << QStringLiteral("|%1").arg(QStringLiteral(" --- |").repeated(qMax<qsizetype>(1, cells.size())));
				}
			}
			out << QString();
			continue;
		}
		QString text;
		for (const Run &r : b.paragraph.runs) {
			QString t = md(r.text);
			if (!t.trimmed().isEmpty()) {
				if (r.bold) t = QStringLiteral("**%1**").arg(t);
				if (r.italic) t = QStringLiteral("*%1*").arg(t);
			}
			text += t;
		}
		if (b.paragraph.heading > 0) {
			out << QString(b.paragraph.heading, QLatin1Char('#')) + QLatin1Char(' ') + text << QString();
		} else if (b.paragraph.listItem) {
			out << QStringLiteral("- ") + text;
		} else {
			out << text << QString();
		}
	}
	return out.join(QLatin1Char('\n')).trimmed() + QLatin1Char('\n');
}

// ---------------------------------------------------------------------------
// Spreadsheets and slides
// ---------------------------------------------------------------------------

bool readXlsx(const QString &path, QList<Sheet> *out, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	QStringList shared;
	{
		QString ignored;
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/sharedStrings.xml"), &ignored));
		QString current;
		bool inSi = false;
		while (!xml.atEnd()) {
			const auto token = xml.readNext();
			if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("si")) {
				current.clear();
				inSi = true;
			} else if (token == QXmlStreamReader::StartElement && inSi && xml.name() == QLatin1String("t")) {
				current += xml.readElementText();
			} else if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("rPh")) {
				xml.skipCurrentElement(); // phonetic hints are not part of the text
			} else if (token == QXmlStreamReader::EndElement && xml.name() == QLatin1String("si")) {
				shared << current;
				inSi = false;
			}
		}
	}
	const QHash<QString, QString> rels = relationships(zip, QStringLiteral("xl/_rels/workbook.xml.rels"), QStringLiteral("xl/"));
	QList<QPair<QString, QString>> sheets; // name, part
	{
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/workbook.xml"), error));
		while (!xml.atEnd()) {
			if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("sheet")) {
				const auto a = xml.attributes();
				sheets << qMakePair(a.value(QStringLiteral("name")).toString(), rels.value(a.value(QStringLiteral("r:id")).toString()));
			}
		}
	}
	if (sheets.isEmpty()) {
		*error = QStringLiteral("No sheets found");
		return false;
	}
	constexpr int kRows = 5000;
	constexpr int kCols = 200;
	QList<Sheet> result;
	for (const auto &s : std::as_const(sheets)) {
		Sheet sheet;
		sheet.name = s.first;
		QXmlStreamReader xml(zip.read(s.second, error));
		int rowIndex = -1;
		int col = 0;
		QString type;
		QString value;
		while (!xml.atEnd()) {
			const auto token = xml.readNext();
			const auto name = xml.name();
			if (token == QXmlStreamReader::StartElement && name == QLatin1String("row")) {
				const int r = xml.attributes().value(QStringLiteral("r")).toInt();
				rowIndex = r > 0 ? r - 1 : rowIndex + 1;
				col = 0;
			} else if (token == QXmlStreamReader::StartElement && name == QLatin1String("c")) {
				const QString ref = xml.attributes().value(QStringLiteral("r")).toString();
				type = xml.attributes().value(QStringLiteral("t")).toString();
				value.clear();
				if (!ref.isEmpty()) {
					col = 0;
					for (const QChar ch : ref) {
						if (!ch.isLetter()) {
							break;
						}
						col = col * 26 + (ch.toUpper().unicode() - 'A' + 1);
					}
					--col;
				}
			} else if (token == QXmlStreamReader::StartElement && (name == QLatin1String("v") || (name == QLatin1String("t") && type == QLatin1String("inlineStr")))) {
				value += xml.readElementText();
			} else if (token == QXmlStreamReader::EndElement && name == QLatin1String("c")) {
				if (rowIndex >= kRows || col >= kCols || col < 0 || rowIndex < 0) {
					sheet.truncated = sheet.truncated || rowIndex >= kRows || col >= kCols;
				} else {
					QString text = value;
					if (type == QLatin1String("s")) {
						text = shared.value(value.toInt());
					} else if (type == QLatin1String("b")) {
						text = value == QLatin1String("1") ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
					}
					while (sheet.rows.size() <= rowIndex) {
						sheet.rows << QStringList();
					}
					QStringList &row = sheet.rows[rowIndex];
					while (row.size() <= col) {
						row << QString();
					}
					row[col] = text;
				}
				++col;
			}
		}
		result << sheet;
	}
	*out = result;
	return true;
}

QString toCsv(const Sheet &sheet)
{
	QStringList lines;
	for (const QStringList &row : sheet.rows) {
		QStringList cells;
		for (QString cell : row) {
			if (cell.contains(QLatin1Char(',')) || cell.contains(QLatin1Char('"')) || cell.contains(QLatin1Char('\n'))) {
				cell = QLatin1Char('"') + cell.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
			}
			cells << cell;
		}
		lines << cells.join(QLatin1Char(','));
	}
	return lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

bool readPptx(const QString &path, QList<Slide> *out, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	const QHash<QString, QString> rels = relationships(zip, QStringLiteral("ppt/_rels/presentation.xml.rels"), QStringLiteral("ppt/"));
	QStringList parts;
	{
		QXmlStreamReader xml(zip.read(QStringLiteral("ppt/presentation.xml"), error));
		while (!xml.atEnd()) {
			if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("sldId")) {
				parts << rels.value(xml.attributes().value(QStringLiteral("r:id")).toString());
			}
		}
	}
	if (parts.isEmpty()) {
		parts = sortedNumbered(zip, QRegularExpression(QStringLiteral("^ppt/slides/slide\\d+\\.xml$")));
	}
	if (parts.isEmpty()) {
		*error = QStringLiteral("No slides found");
		return false;
	}
	QList<Slide> slides;
	for (const QString &part : std::as_const(parts)) {
		Slide slide;
		QString ignored;
		QXmlStreamReader xml(zip.read(part, &ignored));
		QString para;
		while (!xml.atEnd()) {
			const auto token = xml.readNext();
			if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("p") && xml.prefix() == QLatin1String("a")) {
				para.clear();
			} else if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("t") && xml.prefix() == QLatin1String("a")) {
				para += xml.readElementText();
			} else if (token == QXmlStreamReader::StartElement && xml.name() == QLatin1String("br")) {
				para += QLatin1Char('\n');
			} else if (token == QXmlStreamReader::EndElement && xml.name() == QLatin1String("p") && xml.prefix() == QLatin1String("a")) {
				if (!para.trimmed().isEmpty()) {
					slide.paragraphs << para;
				}
			}
		}
		slides << slide;
	}
	*out = slides;
	return true;
}

QString slidesToMarkdown(const QList<Slide> &slides)
{
	QStringList out;
	for (int i = 0; i < slides.size(); ++i) {
		const QStringList &p = slides.at(i).paragraphs;
		out << QStringLiteral("## %1. %2").arg(i + 1).arg(p.isEmpty() ? QStringLiteral("(no text)") : p.first());
		for (int k = 1; k < p.size(); ++k) {
			out << QStringLiteral("- ") + QString(p.at(k)).replace(QLatin1Char('\n'), QLatin1Char(' '));
		}
		out << QString();
	}
	return out.join(QLatin1Char('\n'));
}

} // namespace Office
