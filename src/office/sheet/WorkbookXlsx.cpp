// Workbooks › XLSX in (styles, shared strings and formulas, widths, merges, panes, hidden rows) and
// out.
#include "office/sheet/Workbook.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>
#include <climits>
#include <cmath>

namespace Sheets {

namespace {

QString builtinFormat(int id)
{
	static const QHash<int, QString> f {
		{ 0, QStringLiteral("General") }, { 1, QStringLiteral("0") }, { 2, QStringLiteral("0.00") }, { 3, QStringLiteral("#,##0") }, { 4, QStringLiteral("#,##0.00") },
		{ 9, QStringLiteral("0%") }, { 10, QStringLiteral("0.00%") }, { 11, QStringLiteral("0.00E+00") }, { 12, QStringLiteral("# ?/?") },
		{ 14, QStringLiteral("yyyy-mm-dd") }, { 15, QStringLiteral("d-mmm-yy") }, { 16, QStringLiteral("d-mmm") }, { 17, QStringLiteral("mmm-yy") },
		{ 18, QStringLiteral("h:mm AM/PM") }, { 19, QStringLiteral("h:mm:ss AM/PM") }, { 20, QStringLiteral("h:mm") }, { 21, QStringLiteral("h:mm:ss") },
		{ 22, QStringLiteral("yyyy-mm-dd h:mm") }, { 37, QStringLiteral("#,##0;(#,##0)") }, { 38, QStringLiteral("#,##0;[Red](#,##0)") },
		{ 39, QStringLiteral("#,##0.00;(#,##0.00)") }, { 40, QStringLiteral("#,##0.00;[Red](#,##0.00)") }, { 45, QStringLiteral("mm:ss") },
		{ 46, QStringLiteral("[h]:mm:ss") }, { 47, QStringLiteral("mm:ss.0") }, { 48, QStringLiteral("##0.0E+0") }, { 49, QStringLiteral("@") },
	};
	return f.value(id, QStringLiteral("General"));
}

QColor argb(const QString &v)
{
	if (v.size() == 8) {
		return QColor(QLatin1Char('#') + v.mid(2));
	}
	if (v.size() == 6) {
		return QColor(QLatin1Char('#') + v);
	}
	return QColor();
}

QString escXml(const QString &s)
{
	QString out;
	out.reserve(s.size());
	for (const QChar c : s) {
		switch (c.unicode()) {
		case '&': out += QStringLiteral("&amp;"); break;
		case '<': out += QStringLiteral("&lt;"); break;
		case '>': out += QStringLiteral("&gt;"); break;
		case '"': out += QStringLiteral("&quot;"); break;
		default:
			if (c.unicode() >= 0x20 || c == QLatin1Char('\t') || c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
				out += c;
			}
		}
	}
	return out;
}

QHash<QString, QString> rels(const Zip::Archive &zip, const QString &path, const QString &folder)
{
	QHash<QString, QString> out;
	QString e;
	QXmlStreamReader xml(zip.read(path, &e));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship")) {
			QString t = xml.attributes().value(QStringLiteral("Target")).toString();
			t = t.startsWith(QLatin1Char('/')) ? t.mid(1) : folder + t;
			out.insert(xml.attributes().value(QStringLiteral("Id")).toString(), t);
		}
	}
	return out;
}

} // namespace

bool readXlsx(const QString &path, Workbook *out, QStringList *warnings, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	QString e;
	const QByteArray workbookXml = zip.read(QStringLiteral("xl/workbook.xml"), &e);
	if (workbookXml.isEmpty()) {
		*error = QStringLiteral("Not an Excel workbook (no xl/workbook.xml)");
		return false;
	}
	const QHash<QString, QString> wbRels = rels(zip, QStringLiteral("xl/_rels/workbook.xml.rels"), QStringLiteral("xl/"));
	Workbook wb;
	wb.sheets.clear();

	// Shared strings.
	QStringList shared;
	{
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/sharedStrings.xml"), &e, 256LL * 1024 * 1024));
		QString cur;
		bool inSi = false, inRph = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			if (t == QXmlStreamReader::StartElement) {
				if (xml.name() == QLatin1String("si")) {
					inSi = true;
					cur.clear();
				} else if (xml.name() == QLatin1String("rPh")) {
					inRph = true; // phonetic guides are not part of the text
				} else if (xml.name() == QLatin1String("t") && inSi && !inRph) {
					cur += xml.readElementText();
				}
			} else if (t == QXmlStreamReader::EndElement) {
				if (xml.name() == QLatin1String("si")) {
					shared << cur;
					inSi = false;
				} else if (xml.name() == QLatin1String("rPh")) {
					inRph = false;
				}
			}
		}
	}

	// Styles: number formats, fonts, fills and the cell formats that combine them.
	QList<int> xfToStyle;
	{
		QHash<int, QString> numFmts;
		struct Font {
			bool b = false, i = false, u = false, s = false;
			QColor color;
			double size = 0;
			QString name;
		};
		QList<Font> fonts;
		QList<QColor> fills;
		QXmlStreamReader xml(zip.read(QStringLiteral("xl/styles.xml"), &e));
		QString section;
		Font font;
		QColor fill;
		bool inFill = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			const auto n = xml.name();
			if (t == QXmlStreamReader::StartElement) {
				const auto a = xml.attributes();
				if (n == QLatin1String("numFmt")) {
					numFmts.insert(a.value(QStringLiteral("numFmtId")).toInt(), a.value(QStringLiteral("formatCode")).toString());
				} else if (n == QLatin1String("fonts") || n == QLatin1String("fills") || n == QLatin1String("cellXfs") || n == QLatin1String("cellStyleXfs")
					|| n == QLatin1String("dxfs")) {
					section = n.toString();
				} else if (section == QLatin1String("fonts") && n == QLatin1String("font")) {
					font = Font();
				} else if (section == QLatin1String("fonts")) {
					if (n == QLatin1String("b")) font.b = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("i")) font.i = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("u")) font.u = a.value(QStringLiteral("val")) != QLatin1String("none");
					else if (n == QLatin1String("strike")) font.s = a.value(QStringLiteral("val")) != QLatin1String("0");
					else if (n == QLatin1String("sz")) font.size = a.value(QStringLiteral("val")).toDouble();
					else if (n == QLatin1String("name")) font.name = a.value(QStringLiteral("val")).toString();
					else if (n == QLatin1String("color")) font.color = argb(a.value(QStringLiteral("rgb")).toString());
				} else if (section == QLatin1String("fills") && n == QLatin1String("fill")) {
					fill = QColor();
					inFill = true;
				} else if (section == QLatin1String("fills") && inFill && n == QLatin1String("fgColor")) {
					fill = argb(a.value(QStringLiteral("rgb")).toString());
				} else if (section == QLatin1String("cellXfs") && n == QLatin1String("xf")) {
					Style st;
					const int fmt = a.value(QStringLiteral("numFmtId")).toInt();
					st.numberFormat = numFmts.contains(fmt) ? numFmts.value(fmt) : builtinFormat(fmt);
					const Font fo = fonts.value(a.value(QStringLiteral("fontId")).toInt());
					st.bold = fo.b;
					st.italic = fo.i;
					st.underline = fo.u;
					st.strike = fo.s;
					st.foreground = fo.color == QColor(Qt::black) ? QColor() : fo.color;
					st.fontSize = fo.size == 11 ? 0 : fo.size;
					st.fontFamily = (fo.name == QLatin1String("Calibri") || fo.name == QLatin1String("맑은 고딕")) ? QString() : fo.name;
					st.background = fills.value(a.value(QStringLiteral("fillId")).toInt());
					st.borders = a.value(QStringLiteral("borderId")).toInt() > 0;
					// <alignment> follows inside the xf
					xfToStyle << wb.styleIndex(st);
				} else if (section == QLatin1String("cellXfs") && n == QLatin1String("alignment") && !xfToStyle.isEmpty()) {
					Style st = wb.styles[xfToStyle.last()];
					const QString h = a.value(QStringLiteral("horizontal")).toString();
					st.align = h == QLatin1String("left") ? 1 : h == QLatin1String("center") ? 2 : h == QLatin1String("right") ? 3 : 0;
					const QString v = a.value(QStringLiteral("vertical")).toString();
					st.valign = v == QLatin1String("top") ? 0 : v == QLatin1String("center") ? 1 : 2;
					st.wrap = a.value(QStringLiteral("wrapText")) == QLatin1String("1");
					xfToStyle.last() = wb.styleIndex(st);
				}
			} else if (t == QXmlStreamReader::EndElement) {
				if (n == QLatin1String("font") && section == QLatin1String("fonts")) {
					fonts << font;
				} else if (n == QLatin1String("fill") && section == QLatin1String("fills")) {
					fills << fill;
					inFill = false;
				} else if (n == section) {
					section.clear();
				}
			}
		}
	}

	// Sheets in workbook order.
	QXmlStreamReader wx(workbookXml);
	struct Ref {
		QString name, target;
	};
	QList<Ref> refs;
	while (!wx.atEnd()) {
		if (wx.readNext() == QXmlStreamReader::StartElement && wx.name() == QLatin1String("sheet")) {
			const auto a = wx.attributes();
			refs << Ref { a.value(QStringLiteral("name")).toString(), wbRels.value(a.value(QStringLiteral("r:id")).toString()) };
		}
	}
	int formulas = 0;
	for (const Ref &ref : refs) {
		Sheet sheet;
		sheet.name = ref.name;
		const QByteArray data = zip.read(ref.target, &e, 512LL * 1024 * 1024);
		QXmlStreamReader xml(data);
		struct Shared {
			int row, col;
			QString formula;
		};
		QHash<QString, Shared> sharedFormulas;
		int row = 0, col = 0;
		QString type, formula, value, inlineText, sharedId;
		bool sharedFormula = false;
		int style = 0;
		bool inCell = false;
		while (!xml.atEnd()) {
			const auto t = xml.readNext();
			const auto n = xml.name();
			if (t == QXmlStreamReader::StartElement) {
				const auto a = xml.attributes();
				if (n == QLatin1String("c")) {
					inCell = true;
					if (!parseCell(a.value(QStringLiteral("r")).toString(), &row, &col)) {
						++col;
					}
					type = a.value(QStringLiteral("t")).toString();
					style = xfToStyle.value(a.value(QStringLiteral("s")).toInt(), 0);
					formula.clear();
					value.clear();
					inlineText.clear();
					sharedFormula = false;
					sharedId.clear();
				} else if (n == QLatin1String("row")) {
					row = a.value(QStringLiteral("r")).toInt() - 1;
					col = -1;
					if (a.value(QStringLiteral("hidden")) == QLatin1String("1")) {
						sheet.hiddenRows.insert(row);
					}
					if (a.value(QStringLiteral("customHeight")) == QLatin1String("1")) {
						sheet.rowHeights.insert(row, qRound(a.value(QStringLiteral("ht")).toDouble() * 96 / 72));
					}
				} else if (inCell && n == QLatin1String("f")) {
					const QString ft = a.value(QStringLiteral("t")).toString();
					sharedId = a.value(QStringLiteral("si")).toString();
					sharedFormula = ft == QLatin1String("shared");
					formula = xml.readElementText();
					if (sharedFormula && !formula.isEmpty()) {
						sharedFormulas.insert(sharedId, Shared { row, col, formula });
					} else if (sharedFormula && sharedFormulas.contains(sharedId)) {
						const Shared s = sharedFormulas.value(sharedId);
						formula = shiftFormula(s.formula, row - s.row, col - s.col);
					}
				} else if (inCell && n == QLatin1String("v")) {
					value = xml.readElementText();
				} else if (inCell && n == QLatin1String("t")) {
					inlineText += xml.readElementText();
				} else if (n == QLatin1String("col")) {
					const int min = a.value(QStringLiteral("min")).toInt() - 1, max = qMin(a.value(QStringLiteral("max")).toInt() - 1, min + 512);
					const double w = a.value(QStringLiteral("width")).toDouble();
					if (a.value(QStringLiteral("customWidth")) == QLatin1String("1") || w > 0) {
						for (int c = min; c <= max; ++c) {
							sheet.colWidths.insert(c, qRound(w * 7 + 5));
						}
					}
				} else if (n == QLatin1String("mergeCell")) {
					QRect r;
					if (parseRange(a.value(QStringLiteral("ref")).toString(), &r)) {
						sheet.merges << r;
					}
				} else if (n == QLatin1String("pane")) {
					if (a.value(QStringLiteral("state")) == QLatin1String("frozen")) {
						sheet.frozenCols = a.value(QStringLiteral("xSplit")).toInt();
						sheet.frozenRows = a.value(QStringLiteral("ySplit")).toInt();
					}
				}
			} else if (t == QXmlStreamReader::EndElement && n == QLatin1String("c")) {
				inCell = false;
				Cell cell;
				cell.style = style;
				if (!formula.isEmpty()) {
					cell.input = QLatin1Char('=') + formula;
					++formulas;
				}
				if (type == QLatin1String("s")) {
					cell.value = Value::str(shared.value(value.toInt()));
				} else if (type == QLatin1String("inlineStr")) {
					cell.value = Value::str(inlineText);
				} else if (type == QLatin1String("str")) {
					cell.value = Value::str(value);
				} else if (type == QLatin1String("b")) {
					cell.value = Value::boolean(value == QLatin1String("1"));
				} else if (type == QLatin1String("e")) {
					cell.value = Value::error(value);
				} else if (!value.isEmpty()) {
					cell.value = Value::num(value.toDouble());
				}
				if (formula.isEmpty()) {
					switch (cell.value.type) {
					case Value::Text: cell.input = cell.value.text.startsWith(QLatin1Char('=')) || parseInput(cell.value.text).type != Value::Text ? QLatin1Char('\'') + cell.value.text : cell.value.text; break;
					case Value::Number: cell.input = valueText(cell.value); break;
					case Value::Bool: cell.input = cell.value.number ? QStringLiteral("TRUE") : QStringLiteral("FALSE"); break;
					case Value::Error: cell.input = cell.value.text; break;
					case Value::Empty: break;
					}
				}
				if (!cell.input.isEmpty() || cell.style != 0) {
					sheet.cells.insert(key(row, col), cell);
				}
			}
		}
		if (xml.hasError()) {
			*warnings << QStringLiteral("Sheet %1 could not be read completely: %2").arg(ref.name, xml.errorString());
		}
		wb.sheets << sheet;
	}
	if (wb.sheets.isEmpty()) {
		*error = QStringLiteral("The workbook has no sheets");
		return false;
	}
	for (const char *part : { "xl/charts/", "xl/pivotTables/", "xl/drawings/", "xl/vbaProject.bin" }) {
		for (const Zip::Entry &en : zip.entries()) {
			if (en.name.startsWith(QLatin1String(part))) {
				*warnings << QStringLiteral("Charts, pictures, pivot tables and macros of the workbook are not kept when it is saved");
				goto warned;
			}
		}
	}
warned:
	Q_UNUSED(formulas);
	recalculate(wb);
	*out = wb;
	return true;
}

QByteArray toXlsx(const Workbook &wb)
{
	Zip::Writer zip;
	QString types = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
								   "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
								   "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
								   "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
								   "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
								   "<Override PartName=\"/xl/sharedStrings.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml\"/>"
								   "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>");
	for (int i = 0; i < wb.sheets.size(); ++i) {
		types += QStringLiteral("<Override PartName=\"/xl/worksheets/sheet%1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>").arg(i + 1);
	}
	types += QStringLiteral("</Types>");
	zip.add(QStringLiteral("[Content_Types].xml"), types.toUtf8());
	zip.add(QStringLiteral("_rels/.rels"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
						  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
						  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
						  "</Relationships>"));
	zip.add(QStringLiteral("docProps/core.xml"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
						  "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:creator>RYTE</dc:creator></cp:coreProperties>"));
	QString workbook = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
									  "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
									  "<bookViews><workbookView activeTab=\"%1\"/></bookViews><sheets>")
							.arg(qBound(0, wb.active, int(wb.sheets.size()) - 1));
	QString workbookRels = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
	for (int i = 0; i < wb.sheets.size(); ++i) {
		workbook += QStringLiteral("<sheet name=\"%1\" sheetId=\"%2\" r:id=\"rId%2\"/>").arg(escXml(wb.sheets[i].name.left(31))).arg(i + 1);
		workbookRels += QStringLiteral("<Relationship Id=\"rId%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet%1.xml\"/>").arg(i + 1);
	}
	workbook += QStringLiteral("</sheets><calcPr calcId=\"191029\" fullCalcOnLoad=\"1\"/></workbook>");
	const int n = int(wb.sheets.size());
	workbookRels += QStringLiteral("<Relationship Id=\"rId%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
								   "<Relationship Id=\"rId%2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/sharedStrings\" Target=\"sharedStrings.xml\"/>"
								   "</Relationships>")
						.arg(n + 1)
						.arg(n + 2);
	zip.add(QStringLiteral("xl/workbook.xml"), workbook.toUtf8());
	zip.add(QStringLiteral("xl/_rels/workbook.xml.rels"), workbookRels.toUtf8());

	// Styles: one font, fill and xf per RYTE style.
	QStringList customFormats;
	QHash<QString, int> formatIds;
	const auto formatId = [&](const QString &f) -> int {
		static const QHash<QString, int> builtin { { QStringLiteral("General"), 0 }, { QStringLiteral("0"), 1 }, { QStringLiteral("0.00"), 2 },
			{ QStringLiteral("#,##0"), 3 }, { QStringLiteral("#,##0.00"), 4 }, { QStringLiteral("0%"), 9 }, { QStringLiteral("0.00%"), 10 },
			{ QStringLiteral("0.00E+00"), 11 }, { QStringLiteral("h:mm"), 20 }, { QStringLiteral("h:mm:ss"), 21 }, { QStringLiteral("@"), 49 } };
		if (builtin.contains(f)) {
			return builtin.value(f);
		}
		if (!formatIds.contains(f)) {
			formatIds.insert(f, 164 + int(customFormats.size()));
			customFormats << f;
		}
		return formatIds.value(f);
	};
	QString fonts, fills = QStringLiteral("<fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"), xfs;
	for (int i = 0; i < wb.styles.size(); ++i) {
		const Style &s = wb.styles[i];
		fonts += QStringLiteral("<font>") + (s.bold ? QStringLiteral("<b/>") : QString()) + (s.italic ? QStringLiteral("<i/>") : QString())
			+ (s.strike ? QStringLiteral("<strike/>") : QString()) + (s.underline ? QStringLiteral("<u/>") : QString())
			+ QStringLiteral("<sz val=\"%1\"/>").arg(s.fontSize > 0 ? s.fontSize : 11)
			+ (s.foreground.isValid() ? QStringLiteral("<color rgb=\"FF%1\"/>").arg(s.foreground.name().mid(1).toUpper()) : QStringLiteral("<color theme=\"1\"/>"))
			+ QStringLiteral("<name val=\"%1\"/></font>").arg(escXml(s.fontFamily.isEmpty() ? QStringLiteral("Calibri") : s.fontFamily));
		int fillId = 0;
		if (s.background.isValid()) {
			fills += QStringLiteral("<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF%1\"/><bgColor indexed=\"64\"/></patternFill></fill>").arg(s.background.name().mid(1).toUpper());
			fillId = 1 + i + 1; // after the two required fills, counted below
		}
		Q_UNUSED(fillId);
	}
	// Fill ids: 0 and 1 are required; styles with a background get theirs in order.
	int nextFill = 2;
	for (int i = 0; i < wb.styles.size(); ++i) {
		const Style &s = wb.styles[i];
		const int fill = s.background.isValid() ? nextFill++ : 0;
		const QString h = s.align == 1 ? QStringLiteral("left") : s.align == 2 ? QStringLiteral("center") : s.align == 3 ? QStringLiteral("right") : QString();
		const QString v = s.valign == 0 ? QStringLiteral("top") : s.valign == 1 ? QStringLiteral("center") : QString();
		QString align;
		if (!h.isEmpty() || !v.isEmpty() || s.wrap) {
			align = QStringLiteral("<alignment") + (h.isEmpty() ? QString() : QStringLiteral(" horizontal=\"%1\"").arg(h))
				+ (v.isEmpty() ? QString() : QStringLiteral(" vertical=\"%1\"").arg(v)) + (s.wrap ? QStringLiteral(" wrapText=\"1\"") : QString()) + QStringLiteral("/>");
		}
		xfs += QStringLiteral("<xf numFmtId=\"%1\" fontId=\"%2\" fillId=\"%3\" borderId=\"%4\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\"%5>%6</xf>")
				   .arg(formatId(s.numberFormat))
				   .arg(i)
				   .arg(fill)
				   .arg(s.borders ? 1 : 0)
				   .arg(align.isEmpty() ? QString() : QStringLiteral(" applyAlignment=\"1\""), align.isEmpty() ? QString() : align);
	}
	QString numFmts;
	for (int i = 0; i < customFormats.size(); ++i) {
		numFmts += QStringLiteral("<numFmt numFmtId=\"%1\" formatCode=\"%2\"/>").arg(164 + i).arg(escXml(customFormats[i]));
	}
	const QString styles = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">")
		+ (customFormats.isEmpty() ? QString() : QStringLiteral("<numFmts count=\"%1\">%2</numFmts>").arg(customFormats.size()).arg(numFmts))
		+ QStringLiteral("<fonts count=\"%1\">%2</fonts>").arg(wb.styles.size()).arg(fonts) + QStringLiteral("<fills count=\"%1\">%2</fills>").arg(nextFill).arg(fills)
		+ QStringLiteral("<borders count=\"2\"><border><left/><right/><top/><bottom/><diagonal/></border>"
						 "<border><left style=\"thin\"><color auto=\"1\"/></left><right style=\"thin\"><color auto=\"1\"/></right><top style=\"thin\"><color auto=\"1\"/></top>"
						 "<bottom style=\"thin\"><color auto=\"1\"/></bottom><diagonal/></border></borders>"
						 "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>")
		+ QStringLiteral("<cellXfs count=\"%1\">%2</cellXfs>").arg(wb.styles.size()).arg(xfs)
		+ QStringLiteral("<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>");
	zip.add(QStringLiteral("xl/styles.xml"), styles.toUtf8());

	QStringList sharedList;
	QHash<QString, int> sharedIndex;
	for (int si = 0; si < wb.sheets.size(); ++si) {
		const Sheet &sheet = wb.sheets[si];
		QList<quint64> keys = sheet.cells.keys();
		std::sort(keys.begin(), keys.end());
		const QRect used = sheet.usedRange();
		QString xml = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
									 "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">");
		xml += QStringLiteral("<dimension ref=\"%1\"/>").arg(used.isValid() ? rangeName(used) : QStringLiteral("A1"));
		xml += QStringLiteral("<sheetViews><sheetView workbookViewId=\"0\"%1>").arg(si == wb.active ? QStringLiteral(" tabSelected=\"1\"") : QString());
		if (sheet.frozenRows > 0 || sheet.frozenCols > 0) {
			xml += QStringLiteral("<pane xSplit=\"%1\" ySplit=\"%2\" topLeftCell=\"%3\" activePane=\"bottomRight\" state=\"frozen\"/>")
					   .arg(sheet.frozenCols)
					   .arg(sheet.frozenRows)
					   .arg(cellName(sheet.frozenRows, sheet.frozenCols));
		}
		xml += QStringLiteral("</sheetView></sheetViews><sheetFormatPr defaultRowHeight=\"15\"/>");
		if (!sheet.colWidths.isEmpty()) {
			QList<int> cols = sheet.colWidths.keys();
			std::sort(cols.begin(), cols.end());
			xml += QStringLiteral("<cols>");
			for (int c : cols) {
				xml += QStringLiteral("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>").arg(c + 1).arg(qMax(0.0, (sheet.colWidths.value(c) - 5) / 7.0), 0, 'f', 2);
			}
			xml += QStringLiteral("</cols>");
		}
		xml += QStringLiteral("<sheetData>");
		int currentRow = -1;
		QSet<int> rowsWithCells;
		for (quint64 k : keys) {
			rowsWithCells.insert(int(k >> 32));
		}
		QList<int> extraRows; // hidden or sized rows without cells
		for (int r : sheet.hiddenRows) {
			if (!rowsWithCells.contains(r)) extraRows << r;
		}
		for (auto it = sheet.rowHeights.cbegin(); it != sheet.rowHeights.cend(); ++it) {
			if (!rowsWithCells.contains(it.key()) && !extraRows.contains(it.key())) extraRows << it.key();
		}
		const auto rowOpen = [&](int r) {
			QString attrs = QStringLiteral(" r=\"%1\"").arg(r + 1);
			if (sheet.hiddenRows.contains(r)) attrs += QStringLiteral(" hidden=\"1\"");
			if (sheet.rowHeights.contains(r)) attrs += QStringLiteral(" ht=\"%1\" customHeight=\"1\"").arg(sheet.rowHeights.value(r) * 72.0 / 96, 0, 'f', 2);
			return QStringLiteral("<row") + attrs + QLatin1Char('>');
		};
		for (quint64 k : keys) {
			const Cell &c = sheet.cells[k];
			if (c.input.isEmpty() && c.style == 0) {
				continue;
			}
			const int r = int(k >> 32), col = int(k & 0xffffffff);
			if (r != currentRow) {
				if (currentRow >= 0) {
					xml += QStringLiteral("</row>");
				}
				xml += rowOpen(r);
				currentRow = r;
			}
			const QString ref = cellName(r, col);
			const QString s = c.style ? QStringLiteral(" s=\"%1\"").arg(c.style) : QString();
			if (c.isFormula()) {
				const QString f = escXml(c.input.mid(1));
				switch (c.value.type) {
				case Value::Number: xml += QStringLiteral("<c r=\"%1\"%2><f>%3</f><v>%4</v></c>").arg(ref, s, f, QString::number(c.value.number, 'g', 17)); break;
				case Value::Text: xml += QStringLiteral("<c r=\"%1\"%2 t=\"str\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, escXml(c.value.text)); break;
				case Value::Bool: xml += QStringLiteral("<c r=\"%1\"%2 t=\"b\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, c.value.number ? QStringLiteral("1") : QStringLiteral("0")); break;
				case Value::Error: xml += QStringLiteral("<c r=\"%1\"%2 t=\"e\"><f>%3</f><v>%4</v></c>").arg(ref, s, f, escXml(c.value.text)); break;
				case Value::Empty: xml += QStringLiteral("<c r=\"%1\"%2><f>%3</f></c>").arg(ref, s, f); break;
				}
				continue;
			}
			switch (c.value.type) {
			case Value::Number:
				xml += QStringLiteral("<c r=\"%1\"%2><v>%3</v></c>").arg(ref, s, QString::number(c.value.number, 'g', 17));
				break;
			case Value::Text: {
				auto it = sharedIndex.find(c.value.text);
				if (it == sharedIndex.end()) {
					it = sharedIndex.insert(c.value.text, int(sharedList.size()));
					sharedList << c.value.text;
				}
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"s\"><v>%3</v></c>").arg(ref, s).arg(it.value());
				break;
			}
			case Value::Bool:
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"b\"><v>%3</v></c>").arg(ref, s, c.value.number ? QStringLiteral("1") : QStringLiteral("0"));
				break;
			case Value::Error:
				xml += QStringLiteral("<c r=\"%1\"%2 t=\"e\"><v>%3</v></c>").arg(ref, s, escXml(c.value.text));
				break;
			case Value::Empty:
				xml += QStringLiteral("<c r=\"%1\"%2/>").arg(ref, s);
				break;
			}
		}
		if (currentRow >= 0) {
			xml += QStringLiteral("</row>");
		}
		std::sort(extraRows.begin(), extraRows.end());
		// Rows must be in order: rebuild when extra rows exist (rare: hidden empty rows).
		if (!extraRows.isEmpty()) {
			QString data = xml.mid(xml.indexOf(QLatin1String("<sheetData>")) + 11);
			xml.truncate(xml.indexOf(QLatin1String("<sheetData>")) + 11);
			static const QRegularExpression rowRe(QStringLiteral("<row r=\"(\\d+)\"[^>]*>.*?</row>"));
			QMap<int, QString> rowsXml;
			auto it = rowRe.globalMatch(data);
			while (it.hasNext()) {
				const auto m = it.next();
				rowsXml.insert(m.captured(1).toInt() - 1, m.captured(0));
			}
			for (int r : extraRows) {
				rowsXml.insert(r, rowOpen(r) + QStringLiteral("</row>"));
			}
			for (const QString &rx : rowsXml) {
				xml += rx;
			}
		}
		xml += QStringLiteral("</sheetData>");
		if (!sheet.merges.isEmpty()) {
			xml += QStringLiteral("<mergeCells count=\"%1\">").arg(sheet.merges.size());
			for (const QRect &m : sheet.merges) {
				xml += QStringLiteral("<mergeCell ref=\"%1\"/>").arg(rangeName(m));
			}
			xml += QStringLiteral("</mergeCells>");
		}
		xml += QStringLiteral("<pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/></worksheet>");
		zip.add(QStringLiteral("xl/worksheets/sheet%1.xml").arg(si + 1), xml.toUtf8());
	}
	QString sst = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<sst xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" count=\"%1\" uniqueCount=\"%1\">")
					  .arg(sharedList.size());
	for (const QString &s : sharedList) {
		const bool space = s.startsWith(QLatin1Char(' ')) || s.endsWith(QLatin1Char(' ')) || s.contains(QLatin1Char('\n'));
		sst += QStringLiteral("<si><t%1>%2</t></si>").arg(space ? QStringLiteral(" xml:space=\"preserve\"") : QString(), escXml(s));
	}
	sst += QStringLiteral("</sst>");
	zip.add(QStringLiteral("xl/sharedStrings.xml"), sst.toUtf8());
	return zip.finish();
}

} // namespace Sheets
