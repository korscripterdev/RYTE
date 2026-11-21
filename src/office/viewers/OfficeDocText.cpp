// Read-only Office › DOCX and HWPX text, and Markdown / HTML out.
#include "office/viewers/OfficeDoc.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDocInternal.h"

#include <QRegularExpression>
#include <QXmlStreamReader>

using namespace Office::Internal;

namespace Office {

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

} // namespace Office
