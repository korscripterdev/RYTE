// Word documents › writing a QTextDocument as DOCX (styles, numbering, theme, tables, pictures).
#include "office/document/DocxIO.h"

#include "core/Zip.h"
#include "office/document/DocxIOInternal.h"
#include "office/viewers/OfficeDoc.h"

#include <QBuffer>
#include <QHash>
#include <QImage>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>

#include <functional>

using namespace DocxIO::Internal;

namespace DocxIO {

namespace {

// ---- Export ---------------------------------------------------------------------------------

QString esc(const QString &s)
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
			if (c.unicode() >= 0x20 || c == QLatin1Char('\t') || c == QLatin1Char('\n')) {
				out += c;
			}
		}
	}
	return out;
}

QString hex(const QColor &c)
{
	return c.name().mid(1).toUpper();
}

class Exporter
{
public:
	explicit Exporter(const QTextDocument &doc) : m_doc(doc) { }

	QByteArray run()
	{
		QString body;
		frame(m_doc.rootFrame(), body);
		Zip::Writer zip;
		zip.add(QStringLiteral("[Content_Types].xml"), contentTypes().toUtf8());
		zip.add(QStringLiteral("_rels/.rels"),
			QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
							  "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
							  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
							  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
							  "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" Target=\"docProps/app.xml\"/>"
							  "</Relationships>"));
		QString doc = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
									 "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
									 "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
									 "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" "
									 "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
									 "xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><w:body>");
		doc += body;
		doc += QStringLiteral("<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" "
							  "w:header=\"720\" w:footer=\"720\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
		zip.add(QStringLiteral("word/document.xml"), doc.toUtf8());
		zip.add(QStringLiteral("word/styles.xml"), styles().toUtf8());
		zip.add(QStringLiteral("word/numbering.xml"), numbering().toUtf8());
		zip.add(QStringLiteral("word/_rels/document.xml.rels"), relationships().toUtf8());
		for (const auto &m : std::as_const(m_media)) {
			zip.add(QStringLiteral("word/media/") + m.first, m.second, false);
		}
		const QString title = esc(m_doc.metaInformation(QTextDocument::DocumentTitle));
		zip.add(QStringLiteral("docProps/core.xml"),
			QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
						   "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
						   "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>%1</dc:title><dc:creator>RYTE</dc:creator></cp:coreProperties>")
				.arg(title)
				.toUtf8());
		zip.add(QStringLiteral("docProps/app.xml"),
			QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
							  "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\"><Application>RYTE</Application></Properties>"));
		return zip.finish();
	}

private:
	void frame(QTextFrame *f, QString &out)
	{
		for (auto it = f->begin(); !it.atEnd(); ++it) {
			if (QTextFrame *childFrame = it.currentFrame()) {
				if (auto *table = qobject_cast<QTextTable *>(childFrame)) {
					writeTable(table, out);
				} else {
					frame(childFrame, out);
				}
			} else if (it.currentBlock().isValid()) {
				block(it.currentBlock(), out);
			}
		}
	}

	void writeTable(QTextTable *table, QString &out)
	{
		const int rows = table->rows(), cols = table->columns();
		out += QStringLiteral("<w:tbl><w:tblPr><w:tblStyle w:val=\"TableGrid\"/><w:tblW w:w=\"5000\" w:type=\"pct\"/>"
							  "<w:tblBorders><w:top w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/><w:left w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/>"
							  "<w:bottom w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/><w:right w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/>"
							  "<w:insideH w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/><w:insideV w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"999999\"/></w:tblBorders>"
							  "<w:tblLook w:val=\"04A0\"/></w:tblPr><w:tblGrid>");
		const int colWidth = 9026 / qMax(1, cols); // the text width of A4 with 1-inch margins
		for (int c = 0; c < cols; ++c) {
			out += QStringLiteral("<w:gridCol w:w=\"%1\"/>").arg(colWidth);
		}
		out += QStringLiteral("</w:tblGrid>");
		for (int r = 0; r < rows; ++r) {
			out += QStringLiteral("<w:tr>");
			for (int c = 0; c < cols;) {
				const QTextTableCell cell = table->cellAt(r, c);
				const int span = qMax(1, cell.columnSpan());
				if (cell.column() != c) {
					++c; // inside a column span written already
					continue;
				}
				out += QStringLiteral("<w:tc><w:tcPr><w:tcW w:w=\"%1\" w:type=\"dxa\"/>").arg(colWidth * span);
				if (span > 1) {
					out += QStringLiteral("<w:gridSpan w:val=\"%1\"/>").arg(span);
				}
				if (cell.rowSpan() > 1) {
					out += cell.row() == r ? QStringLiteral("<w:vMerge w:val=\"restart\"/>") : QStringLiteral("<w:vMerge/>");
				}
				const QBrush bg = cell.format().background();
				if (bg.style() != Qt::NoBrush) {
					out += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"%1\"/>").arg(hex(bg.color()));
				}
				out += QStringLiteral("</w:tcPr>");
				if (cell.row() != r) {
					out += QStringLiteral("<w:p/>"); // the rest of a vertical merge
				} else {
					QString inner;
					bool endsWithTable = false;
					for (auto it = cell.begin(); !it.atEnd(); ++it) {
						if (QTextFrame *f = it.currentFrame()) {
							if (auto *t = qobject_cast<QTextTable *>(f)) {
								writeTable(t, inner);
								endsWithTable = true;
							}
						} else if (it.currentBlock().isValid()) {
							block(it.currentBlock(), inner);
							endsWithTable = false;
						}
					}
					if (inner.isEmpty() || endsWithTable) {
						inner += QStringLiteral("<w:p/>"); // a cell must end with a paragraph
					}
					out += inner;
				}
				out += QStringLiteral("</w:tc>");
				c += span;
			}
			out += QStringLiteral("</w:tr>");
		}
		out += QStringLiteral("</w:tbl>");
	}

	int listId(QTextList *list)
	{
		auto it = m_lists.constFind(list);
		if (it != m_lists.cend()) {
			return it.value();
		}
		const int id = int(m_lists.size()) + 1;
		m_lists.insert(list, id);
		m_listStyles.insert(id, list->format().style());
		return id;
	}

	void block(const QTextBlock &b, QString &out)
	{
		const QTextBlockFormat bf = b.blockFormat();
		out += QStringLiteral("<w:p><w:pPr>");
		const QString style = bf.property(kStyleProperty).toString();
		const int heading = bf.headingLevel();
		if (style == QLatin1String("title")) {
			out += QStringLiteral("<w:pStyle w:val=\"Title\"/>");
		} else if (heading > 0) {
			out += QStringLiteral("<w:pStyle w:val=\"Heading%1\"/>").arg(qBound(1, heading, 6));
		} else if (style == QLatin1String("quote")) {
			out += QStringLiteral("<w:pStyle w:val=\"Quote\"/>");
		} else if (style == QLatin1String("code")) {
			out += QStringLiteral("<w:pStyle w:val=\"Code\"/>");
		} else if (b.textList()) {
			out += QStringLiteral("<w:pStyle w:val=\"ListParagraph\"/>");
		}
		if (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) {
			out += QStringLiteral("<w:pageBreakBefore/>");
		}
		if (QTextList *list = b.textList()) {
			out += QStringLiteral("<w:numPr><w:ilvl w:val=\"%1\"/><w:numId w:val=\"%2\"/></w:numPr>").arg(qBound(0, list->format().indent() - 1, 8)).arg(listId(list));
		}
		if (bf.background().style() != Qt::NoBrush) {
			out += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"%1\"/>").arg(hex(bf.background().color()));
		}
		QString spacing;
		if (bf.hasProperty(QTextFormat::BlockTopMargin)) {
			spacing += QStringLiteral(" w:before=\"%1\"").arg(pxToTwips(bf.topMargin()));
		}
		if (bf.hasProperty(QTextFormat::BlockBottomMargin)) {
			spacing += QStringLiteral(" w:after=\"%1\"").arg(pxToTwips(bf.bottomMargin()));
		}
		if (bf.hasProperty(QTextFormat::LineHeight)) {
			const int type = bf.lineHeightType();
			if (type == QTextBlockFormat::ProportionalHeight) {
				spacing += QStringLiteral(" w:line=\"%1\" w:lineRule=\"auto\"").arg(int(bf.lineHeight() * 2.4 + 0.5));
			} else if (type == QTextBlockFormat::FixedHeight) {
				spacing += QStringLiteral(" w:line=\"%1\" w:lineRule=\"exact\"").arg(pxToTwips(bf.lineHeight()));
			} else if (type == QTextBlockFormat::MinimumHeight) {
				spacing += QStringLiteral(" w:line=\"%1\" w:lineRule=\"atLeast\"").arg(pxToTwips(bf.lineHeight()));
			}
		}
		if (!spacing.isEmpty()) {
			out += QStringLiteral("<w:spacing%1/>").arg(spacing);
		}
		if (!b.textList() && (bf.leftMargin() != 0 || bf.rightMargin() != 0 || bf.textIndent() != 0)) {
			QString ind = QStringLiteral("<w:ind w:left=\"%1\" w:right=\"%2\"").arg(pxToTwips(bf.leftMargin())).arg(pxToTwips(bf.rightMargin()));
			if (bf.textIndent() > 0) {
				ind += QStringLiteral(" w:firstLine=\"%1\"").arg(pxToTwips(bf.textIndent()));
			} else if (bf.textIndent() < 0) {
				ind += QStringLiteral(" w:hanging=\"%1\"").arg(pxToTwips(-bf.textIndent()));
			}
			out += ind + QStringLiteral("/>");
		}
		const Qt::Alignment al = bf.alignment() & Qt::AlignHorizontal_Mask;
		if (al & Qt::AlignHCenter) {
			out += QStringLiteral("<w:jc w:val=\"center\"/>");
		} else if (al & Qt::AlignRight) {
			out += QStringLiteral("<w:jc w:val=\"right\"/>");
		} else if (al & Qt::AlignJustify) {
			out += QStringLiteral("<w:jc w:val=\"both\"/>");
		}
		out += QStringLiteral("</w:pPr>");
		QString openLink;
		for (auto it = b.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (!frag.isValid()) {
				continue;
			}
			const QTextCharFormat cf = frag.charFormat();
			const QString href = cf.isAnchor() ? cf.anchorHref() : QString();
			if (href != openLink) {
				if (!openLink.isEmpty()) {
					out += QStringLiteral("</w:hyperlink>");
				}
				if (!href.isEmpty()) {
					if (href.startsWith(QLatin1Char('#'))) {
						out += QStringLiteral("<w:hyperlink w:anchor=\"%1\">").arg(esc(href.mid(1)));
					} else {
						out += QStringLiteral("<w:hyperlink r:id=\"%1\">").arg(linkId(href));
					}
				}
				openLink = href;
			}
			if (cf.isImageFormat()) {
				out += image(cf.toImageFormat());
				continue;
			}
			out += run(frag.text(), cf);
		}
		if (!openLink.isEmpty()) {
			out += QStringLiteral("</w:hyperlink>");
		}
		out += QStringLiteral("</w:p>");
	}

	QString runProps(const QTextCharFormat &cf) const
	{
		QString p;
		const QStringList families = cf.fontFamilies().toStringList();
		if (!families.isEmpty() && !families.first().isEmpty()) {
			const QString f = esc(families.first());
			p += QStringLiteral("<w:rFonts w:ascii=\"%1\" w:hAnsi=\"%1\" w:eastAsia=\"%1\" w:cs=\"%1\"/>").arg(f);
		}
		if (cf.hasProperty(QTextFormat::FontWeight) && cf.fontWeight() >= QFont::DemiBold) {
			p += QStringLiteral("<w:b/>");
		}
		if (cf.fontItalic()) {
			p += QStringLiteral("<w:i/>");
		}
		if (cf.fontStrikeOut()) {
			p += QStringLiteral("<w:strike/>");
		}
		if (cf.hasProperty(QTextFormat::ForegroundBrush) && cf.foreground().style() != Qt::NoBrush) {
			p += QStringLiteral("<w:color w:val=\"%1\"/>").arg(hex(cf.foreground().color()));
		}
		if (cf.hasProperty(QTextFormat::FontPointSize) && cf.fontPointSize() > 0) {
			const int half = int(cf.fontPointSize() * 2 + 0.5);
			p += QStringLiteral("<w:sz w:val=\"%1\"/><w:szCs w:val=\"%1\"/>").arg(half);
		}
		if (cf.fontUnderline()) {
			p += QStringLiteral("<w:u w:val=\"single\"/>");
		}
		if (cf.hasProperty(QTextFormat::BackgroundBrush) && cf.background().style() != Qt::NoBrush) {
			p += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"%1\"/>").arg(hex(cf.background().color()));
		}
		if (cf.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
			p += QStringLiteral("<w:vertAlign w:val=\"superscript\"/>");
		} else if (cf.verticalAlignment() == QTextCharFormat::AlignSubScript) {
			p += QStringLiteral("<w:vertAlign w:val=\"subscript\"/>");
		}
		return p.isEmpty() ? QString() : QStringLiteral("<w:rPr>") + p + QStringLiteral("</w:rPr>");
	}

	QString run(const QString &text, const QTextCharFormat &cf) const
	{
		const QString props = runProps(cf);
		QString out;
		QString piece;
		const auto flush = [&] {
			if (!piece.isEmpty()) {
				out += QStringLiteral("<w:r>") + props + QStringLiteral("<w:t xml:space=\"preserve\">") + esc(piece) + QStringLiteral("</w:t></w:r>");
				piece.clear();
			}
		};
		for (const QChar c : text) {
			if (c == QLatin1Char('\t')) {
				flush();
				out += QStringLiteral("<w:r>") + props + QStringLiteral("<w:tab/></w:r>");
			} else if (c == QChar::LineSeparator || c == QLatin1Char('\n')) {
				flush();
				out += QStringLiteral("<w:r>") + props + QStringLiteral("<w:br/></w:r>");
			} else if (c == QChar::ObjectReplacementCharacter) {
				continue;
			} else {
				piece += c;
			}
		}
		flush();
		return out;
	}

	QString image(const QTextImageFormat &f)
	{
		const QString name = f.name();
		QImage img;
		const QVariant res = m_doc.resource(QTextDocument::ImageResource, QUrl(name));
		if (res.canConvert<QImage>()) {
			img = res.value<QImage>();
		}
		if (img.isNull() && res.canConvert<QPixmap>()) {
			img = res.value<QPixmap>().toImage();
		}
		if (img.isNull()) {
			img.load(QUrl(name).isLocalFile() ? QUrl(name).toLocalFile() : name);
		}
		if (img.isNull()) {
			return QString();
		}
		QByteArray png;
		QBuffer buf(&png);
		buf.open(QIODevice::WriteOnly);
		img.save(&buf, "PNG");
		const int n = int(m_media.size()) + 1;
		const QString file = QStringLiteral("image%1.png").arg(n);
		m_media << qMakePair(file, png);
		const QString rid = QStringLiteral("rIdImg%1").arg(n);
		m_relations << QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" Target=\"media/%2\"/>").arg(rid, file);
		const double w = f.width() > 0 ? f.width() : img.width();
		const double h = f.height() > 0 ? f.height() : (f.width() > 0 ? img.height() * f.width() / qMax(1, img.width()) : img.height());
		const qint64 cx = qint64(w * 9525), cy = qint64(h * 9525);
		return QStringLiteral("<w:r><w:drawing><wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\"><wp:extent cx=\"%1\" cy=\"%2\"/>"
							  "<wp:docPr id=\"%3\" name=\"Picture %3\"/><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
							  "<pic:pic><pic:nvPicPr><pic:cNvPr id=\"%3\" name=\"%4\"/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip r:embed=\"%5\"/>"
							  "<a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"%1\" cy=\"%2\"/></a:xfrm>"
							  "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>")
			.arg(cx)
			.arg(cy)
			.arg(n)
			.arg(file, rid);
	}

	QString linkId(const QString &href)
	{
		if (!m_links.contains(href)) {
			const QString id = QStringLiteral("rIdLink%1").arg(m_links.size() + 1);
			m_links.insert(href, id);
			m_relations << QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink\" Target=\"%2\" TargetMode=\"External\"/>")
							   .arg(id, esc(href));
		}
		return m_links.value(href);
	}

	QString contentTypes() const
	{
		QString s = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
								   "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
								   "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
								   "<Default Extension=\"png\" ContentType=\"image/png\"/>"
								   "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
								   "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
								   "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>"
								   "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
								   "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
								   "</Types>");
		return s;
	}

	QString relationships() const
	{
		QString s = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
								   "<Relationship Id=\"rIdStyles\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
								   "<Relationship Id=\"rIdNumbering\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Target=\"numbering.xml\"/>");
		for (const QString &r : m_relations) {
			s += r;
		}
		return s + QStringLiteral("</Relationships>");
	}

	QString styles() const
	{
		QString family = m_doc.defaultFont().family();
		if (family.isEmpty()) {
			family = QStringLiteral("Calibri");
		}
		const int half = qMax(16, int((m_doc.defaultFont().pointSizeF() > 0 ? m_doc.defaultFont().pointSizeF() : 11) * 2 + 0.5));
		QString s = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
								   "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"%1\" w:hAnsi=\"%1\" w:eastAsia=\"%1\" w:cs=\"%1\"/>"
								   "<w:sz w:val=\"%2\"/><w:szCs w:val=\"%2\"/><w:lang w:val=\"en-US\" w:eastAsia=\"ko-KR\"/></w:rPr></w:rPrDefault>"
								   "<w:pPrDefault><w:pPr><w:spacing w:after=\"120\" w:line=\"276\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
								   "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>")
						.arg(esc(family))
						.arg(half);
		s += QStringLiteral("<w:style w:type=\"paragraph\" w:styleId=\"Title\"><w:name w:val=\"Title\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/>"
							"<w:qFormat/><w:pPr><w:spacing w:after=\"240\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"52\"/></w:rPr></w:style>");
		const int sizes[6] = { 40, 32, 28, 24, 22, 22 };
		for (int i = 1; i <= 6; ++i) {
			s += QStringLiteral("<w:style w:type=\"paragraph\" w:styleId=\"Heading%1\"><w:name w:val=\"heading %1\"/><w:basedOn w:val=\"Normal\"/>"
								"<w:next w:val=\"Normal\"/><w:qFormat/><w:pPr><w:keepNext/><w:spacing w:before=\"240\" w:after=\"120\"/><w:outlineLvl w:val=\"%2\"/></w:pPr>"
								"<w:rPr><w:b/><w:sz w:val=\"%3\"/></w:rPr></w:style>")
					 .arg(i)
					 .arg(i - 1)
					 .arg(sizes[i - 1]);
		}
		s += QStringLiteral("<w:style w:type=\"paragraph\" w:styleId=\"Quote\"><w:name w:val=\"Quote\"/><w:basedOn w:val=\"Normal\"/><w:qFormat/>"
							"<w:pPr><w:ind w:left=\"720\" w:right=\"720\"/></w:pPr><w:rPr><w:i/><w:color w:val=\"595959\"/></w:rPr></w:style>"
							"<w:style w:type=\"paragraph\" w:styleId=\"Code\"><w:name w:val=\"Code\"/><w:basedOn w:val=\"Normal\"/>"
							"<w:pPr><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F2F2F2\"/><w:spacing w:after=\"0\"/></w:pPr>"
							"<w:rPr><w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\"/><w:sz w:val=\"20\"/></w:rPr></w:style>"
							"<w:style w:type=\"paragraph\" w:styleId=\"ListParagraph\"><w:name w:val=\"List Paragraph\"/><w:basedOn w:val=\"Normal\"/>"
							"<w:pPr><w:ind w:left=\"720\"/></w:pPr></w:style>"
							"<w:style w:type=\"character\" w:styleId=\"Hyperlink\"><w:name w:val=\"Hyperlink\"/><w:rPr><w:color w:val=\"0563C1\"/><w:u w:val=\"single\"/></w:rPr></w:style>"
							"<w:style w:type=\"table\" w:styleId=\"TableGrid\"><w:name w:val=\"Table Grid\"/><w:tblPr><w:tblBorders>"
							"<w:top w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:left w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/>"
							"<w:bottom w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:right w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/>"
							"<w:insideH w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:insideV w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/>"
							"</w:tblBorders></w:tblPr></w:style></w:styles>");
		return s;
	}

	QString numbering() const
	{
		QString s = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
								   "<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
		QString nums;
		for (auto it = m_listStyles.cbegin(); it != m_listStyles.cend(); ++it) {
			const int id = it.key();
			const QTextListFormat::Style style = it.value();
			s += QStringLiteral("<w:abstractNum w:abstractNumId=\"%1\"><w:multiLevelType w:val=\"hybridMultilevel\"/>").arg(id);
			for (int lvl = 0; lvl < 9; ++lvl) {
				QString fmt, text;
				switch (style) {
				case QTextListFormat::ListDecimal: fmt = QStringLiteral("decimal"); text = QStringLiteral("%%1."); break;
				case QTextListFormat::ListLowerAlpha: fmt = QStringLiteral("lowerLetter"); text = QStringLiteral("%%1."); break;
				case QTextListFormat::ListUpperAlpha: fmt = QStringLiteral("upperLetter"); text = QStringLiteral("%%1."); break;
				case QTextListFormat::ListLowerRoman: fmt = QStringLiteral("lowerRoman"); text = QStringLiteral("%%1."); break;
				case QTextListFormat::ListUpperRoman: fmt = QStringLiteral("upperRoman"); text = QStringLiteral("%%1."); break;
				default:
					fmt = QStringLiteral("bullet");
					text = style == QTextListFormat::ListCircle ? QStringLiteral("◦") : style == QTextListFormat::ListSquare ? QStringLiteral("▪") : QStringLiteral("•");
				}
				if (fmt != QLatin1String("bullet")) {
					text = QStringLiteral("%") + QString::number(lvl + 1) + QStringLiteral(".");
				}
				s += QStringLiteral("<w:lvl w:ilvl=\"%1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"%2\"/><w:lvlText w:val=\"%3\"/><w:lvlJc w:val=\"left\"/>"
									"<w:pPr><w:ind w:left=\"%4\" w:hanging=\"360\"/></w:pPr></w:lvl>")
						 .arg(lvl)
						 .arg(fmt, esc(text))
						 .arg(720 * (lvl + 1));
			}
			s += QStringLiteral("</w:abstractNum>");
			nums += QStringLiteral("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"%1\"/></w:num>").arg(id);
		}
		return s + nums + QStringLiteral("</w:numbering>");
	}

	const QTextDocument &m_doc;
	QHash<QTextList *, int> m_lists;
	QMap<int, QTextListFormat::Style> m_listStyles;
	QList<QPair<QString, QByteArray>> m_media;
	QStringList m_relations;
	QHash<QString, QString> m_links;
};

} // namespace

QByteArray toDocx(const QTextDocument &doc)
{
	return Exporter(doc).run();
}

} // namespace DocxIO
