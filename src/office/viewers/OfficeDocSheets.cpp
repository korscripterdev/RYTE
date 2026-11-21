// Read-only Office › XLSX sheets as tables (CSV out) and PPTX slide text.
#include "office/viewers/OfficeDoc.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDocInternal.h"

#include <QHash>
#include <QRegularExpression>
#include <QXmlStreamReader>

using namespace Office::Internal;

namespace Office {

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
