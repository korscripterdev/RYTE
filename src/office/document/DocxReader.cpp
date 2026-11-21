// Word documents › reading DOCX into a QTextDocument: styles, numbering, tables with spans, pictures,
// links and page breaks.
#include "office/document/DocxIO.h"

#include "core/Zip.h"
#include "office/document/DocxIOInternal.h"
#include "office/viewers/OfficeDoc.h"

#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QXmlStreamReader>

#include <functional>

using namespace DocxIO::Internal;

namespace DocxIO {

namespace {

class Importer
{
public:
	Importer(const Zip::Archive &zip, QTextDocument *doc, QStringList *warnings) : m_zip(zip), m_doc(doc), m_warnings(warnings) { }

	bool run(QString *error)
	{
		QString e;
		const QByteArray body = m_zip.read(QStringLiteral("word/document.xml"), &e);
		if (body.isEmpty()) {
			*error = e.isEmpty() ? QStringLiteral("Not a Word document (no word/document.xml)") : e;
			return false;
		}
		readRelationships();
		readStyles();
		readNumbering();
		QDomDocument dom;
		const auto parsed = dom.setContent(body);
		if (!parsed) {
			*error = parsed.errorMessage;
			return false;
		}
		m_doc->clear();
		m_doc->setUndoRedoEnabled(false);
		QTextCursor c(m_doc);
		m_blockEmpty = true;
		const QDomElement bodyEl = dom.documentElement().firstChildElement(QStringLiteral("w:body"));
		container(c, bodyEl, 0);
		m_doc->setUndoRedoEnabled(true);
		if (m_skippedObjects) {
			*m_warnings << QStringLiteral("Text boxes, shapes and charts are not shown (%1)").arg(m_skippedObjects);
		}
		return true;
	}

private:
	void readRelationships()
	{
		QString e;
		QXmlStreamReader xml(m_zip.read(QStringLiteral("word/_rels/document.xml.rels"), &e));
		while (!xml.atEnd()) {
			if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship")) {
				const auto a = xml.attributes();
				QString target = a.value(QStringLiteral("Target")).toString();
				if (a.value(QStringLiteral("TargetMode")) != QLatin1String("External")) {
					target = target.startsWith(QLatin1Char('/')) ? target.mid(1) : QStringLiteral("word/") + target;
					target.replace(QStringLiteral("word/../"), QString());
				}
				m_rels.insert(a.value(QStringLiteral("Id")).toString(), target);
			}
		}
	}

	void readStyles()
	{
		QString e;
		QDomDocument dom;
		if (!dom.setContent(m_zip.read(QStringLiteral("word/styles.xml"), &e))) {
			return;
		}
		const QDomElement root = dom.documentElement();
		const QDomElement defaults = child(child(child(root, "w:docDefaults"), "w:rPrDefault"), "w:rPr");
		applyRunProps(defaults, m_defaultChar);
		if (!m_defaultChar.hasProperty(QTextFormat::FontPointSize)) {
			m_defaultChar.setFontPointSize(10);
		}
		static const QRegularExpression headingName(QStringLiteral("^(?:heading|제목)\\s*(\\d)$"), QRegularExpression::CaseInsensitiveOption);
		for (QDomElement s = root.firstChildElement(QStringLiteral("w:style")); !s.isNull(); s = s.nextSiblingElement(QStringLiteral("w:style"))) {
			Style st;
			st.basedOn = attr(child(s, "w:basedOn"), "w:val");
			st.pPr = child(s, "w:pPr");
			st.rPr = child(s, "w:rPr");
			const QString id = attr(s, "w:styleId");
			const QString name = attr(child(s, "w:name"), "w:val");
			auto m = headingName.match(name);
			if (!m.hasMatch()) {
				m = headingName.match(id);
			}
			if (m.hasMatch()) {
				st.heading = qBound(1, m.captured(1).toInt(), 6);
			} else {
				const QDomElement outline = child(st.pPr, "w:outlineLvl");
				if (!outline.isNull() && attr(outline, "w:val").toInt() < 6) {
					st.heading = attr(outline, "w:val").toInt() + 1;
				}
			}
			if (name.compare(QLatin1String("Title"), Qt::CaseInsensitive) == 0 || id == QLatin1String("Title")) {
				st.editorId = QStringLiteral("title");
				st.heading = 1;
			} else if (name.contains(QLatin1String("quote"), Qt::CaseInsensitive)) {
				st.editorId = QStringLiteral("quote");
			} else if (st.heading) {
				st.editorId = QStringLiteral("h%1").arg(st.heading);
			}
			if (attr(s, "w:type") == QLatin1String("paragraph") && attr(s, "w:default") == QLatin1String("1")) {
				m_defaultStyle = id;
			}
			m_styles.insert(id, st);
		}
	}

	void readNumbering()
	{
		QString e;
		QDomDocument dom;
		if (!dom.setContent(m_zip.read(QStringLiteral("word/numbering.xml"), &e))) {
			return;
		}
		QHash<QString, QHash<int, Level>> abstract;
		const QDomElement root = dom.documentElement();
		for (QDomElement a = root.firstChildElement(QStringLiteral("w:abstractNum")); !a.isNull(); a = a.nextSiblingElement(QStringLiteral("w:abstractNum"))) {
			QHash<int, Level> levels;
			for (QDomElement l = a.firstChildElement(QStringLiteral("w:lvl")); !l.isNull(); l = l.nextSiblingElement(QStringLiteral("w:lvl"))) {
				const int ilvl = attr(l, "w:ilvl").toInt();
				const QString fmt = attr(child(l, "w:numFmt"), "w:val");
				Level lv;
				if (fmt == QLatin1String("decimal") || fmt == QLatin1String("decimalZero") || fmt.startsWith(QLatin1String("ganada")) || fmt.startsWith(QLatin1String("korean"))) {
					lv.style = QTextListFormat::ListDecimal;
				} else if (fmt == QLatin1String("lowerLetter")) {
					lv.style = QTextListFormat::ListLowerAlpha;
				} else if (fmt == QLatin1String("upperLetter")) {
					lv.style = QTextListFormat::ListUpperAlpha;
				} else if (fmt == QLatin1String("lowerRoman")) {
					lv.style = QTextListFormat::ListLowerRoman;
				} else if (fmt == QLatin1String("upperRoman")) {
					lv.style = QTextListFormat::ListUpperRoman;
				} else {
					lv.style = ilvl % 3 == 0 ? QTextListFormat::ListDisc : ilvl % 3 == 1 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare;
				}
				levels.insert(ilvl, lv);
			}
			abstract.insert(attr(a, "w:abstractNumId"), levels);
		}
		for (QDomElement n = root.firstChildElement(QStringLiteral("w:num")); !n.isNull(); n = n.nextSiblingElement(QStringLiteral("w:num"))) {
			m_numbering.insert(attr(n, "w:numId"), abstract.value(attr(child(n, "w:abstractNumId"), "w:val")));
		}
	}

	// A style with everything it is based on, base first.
	QList<const Style *> chain(const QString &id) const
	{
		QList<const Style *> out;
		QString cur = id;
		for (int guard = 0; guard < 16; ++guard) {
			const auto it = m_styles.constFind(cur); // a pointer into the hash, not to a copy
			if (it == m_styles.cend()) {
				break;
			}
			out.prepend(&it.value());
			cur = it->basedOn;
		}
		return out;
	}

	void container(QTextCursor &c, const QDomElement &parent, int depth)
	{
		if (depth > 16) {
			return;
		}
		for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
			const QString t = e.tagName();
			if (t == QLatin1String("w:p")) {
				paragraph(c, e);
			} else if (t == QLatin1String("w:tbl")) {
				table(c, e, depth);
			} else if (t == QLatin1String("w:sdt")) {
				container(c, child(e, "w:sdtContent"), depth + 1); // content controls
			} else if (t == QLatin1String("w:customXml") || t == QLatin1String("w:ins") || t == QLatin1String("w:smartTag")) {
				container(c, e, depth + 1);
			}
		}
	}

	void startBlock(QTextCursor &c, const QTextBlockFormat &bf, const QTextCharFormat &cf)
	{
		if (m_blockEmpty) {
			c.setBlockFormat(bf);
			c.setBlockCharFormat(cf);
			c.setCharFormat(cf);
			m_blockEmpty = false;
		} else {
			c.insertBlock(bf, cf);
		}
	}

	void paragraph(QTextCursor &c, const QDomElement &p)
	{
		const QDomElement pPr = child(p, "w:pPr");
		QString styleId = attr(child(pPr, "w:pStyle"), "w:val");
		if (styleId.isEmpty()) {
			styleId = m_defaultStyle;
		}
		QTextBlockFormat bf;
		QTextCharFormat base = m_defaultChar;
		int heading = 0;
		QString editorId = QStringLiteral("normal");
		for (const Style *s : chain(styleId)) {
			applyParaProps(s->pPr, bf);
			applyRunProps(s->rPr, base);
			if (s->heading) {
				heading = s->heading;
			}
			if (!s->editorId.isEmpty()) {
				editorId = s->editorId;
			}
		}
		applyParaProps(pPr, bf);
		applyRunProps(child(pPr, "w:rPr"), base);
		if (heading) {
			bf.setHeadingLevel(heading);
		}
		bf.setProperty(kStyleProperty, editorId);
		if (m_pageBreak) {
			bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
			m_pageBreak = false;
		}
		startBlock(c, bf, base);
		const QDomElement numPr = child(pPr, "w:numPr");
		if (!numPr.isNull()) {
			const QString numId = attr(child(numPr, "w:numId"), "w:val");
			const int ilvl = qBound(0, attr(child(numPr, "w:ilvl"), "w:val").toInt(), 8);
			if (numId != QLatin1String("0") && !numId.isEmpty()) {
				const QString key = numId + QLatin1Char('/') + QString::number(ilvl);
				QTextList *list = m_lists.value(key);
				if (list) {
					list->add(c.block());
				} else {
					QTextListFormat lf;
					lf.setStyle(m_numbering.value(numId).value(ilvl).style);
					lf.setIndent(ilvl + 1);
					list = c.createList(lf);
					m_lists.insert(key, list);
				}
				// Lists set their own indent: drop Word's hanging indent from the paragraph.
				QTextBlockFormat fixed = c.blockFormat();
				fixed.setTextIndent(0);
				fixed.setLeftMargin(0);
				c.setBlockFormat(fixed);
			}
		}
		runs(c, p, base, QString(), 0);
	}

	void runs(QTextCursor &c, const QDomElement &parent, const QTextCharFormat &base, const QString &href, int depth)
	{
		if (depth > 8) {
			return;
		}
		for (QDomElement e = parent.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
			const QString t = e.tagName();
			if (t == QLatin1String("w:r")) {
				run(c, e, base, href);
			} else if (t == QLatin1String("w:hyperlink")) {
				QString target = m_rels.value(attr(e, "r:id"));
				if (target.isEmpty() && !attr(e, "w:anchor").isEmpty()) {
					target = QLatin1Char('#') + attr(e, "w:anchor");
				}
				runs(c, e, base, target, depth + 1);
			} else if (t == QLatin1String("w:fldSimple") || t == QLatin1String("w:smartTag") || t == QLatin1String("w:ins") || t == QLatin1String("w:customXml")
				|| t == QLatin1String("w:sdtContent")) {
				runs(c, e, base, href, depth + 1);
			} else if (t == QLatin1String("w:sdt")) {
				runs(c, child(e, "w:sdtContent"), base, href, depth + 1);
			}
		}
	}

	void run(QTextCursor &c, const QDomElement &r, const QTextCharFormat &base, const QString &href)
	{
		QTextCharFormat f = base;
		const QDomElement rPr = child(r, "w:rPr");
		const QString rStyle = attr(child(rPr, "w:rStyle"), "w:val");
		for (const Style *s : chain(rStyle)) {
			applyRunProps(s->rPr, f);
		}
		applyRunProps(rPr, f);
		if (!href.isEmpty()) {
			f.setAnchor(true);
			f.setAnchorHref(href);
			if (!f.hasProperty(QTextFormat::ForegroundBrush)) {
				f.setForeground(QColor(0x05, 0x63, 0xc1));
			}
			f.setFontUnderline(true);
		}
		for (QDomElement e = r.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
			const QString t = e.tagName();
			if (t == QLatin1String("w:t")) {
				c.insertText(e.text(), f);
			} else if (t == QLatin1String("w:tab") || t == QLatin1String("w:ptab")) {
				c.insertText(QStringLiteral("\t"), f);
			} else if (t == QLatin1String("w:br") || t == QLatin1String("w:cr")) {
				if (attr(e, "w:type") == QLatin1String("page")) {
					m_pageBreak = true;
					// The rest of the paragraph goes on the next page: start a new block.
					QTextBlockFormat bf = c.blockFormat();
					bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
					c.insertBlock(bf, f);
					m_pageBreak = false;
				} else {
					c.insertText(QString(QChar::LineSeparator), f);
				}
			} else if (t == QLatin1String("w:noBreakHyphen")) {
				c.insertText(QStringLiteral("-"), f);
			} else if (t == QLatin1String("w:drawing") || t == QLatin1String("w:pict") || t == QLatin1String("mc:AlternateContent") || t == QLatin1String("w:object")) {
				if (!picture(c, e, f)) {
					++m_skippedObjects;
				}
			} else if (t == QLatin1String("w:sym")) {
				const ushort code = ushort(attr(e, "w:char").toUShort(nullptr, 16));
				if (code) {
					c.insertText(QString(QChar(code >= 0xF000 ? code - 0xF000 : code)), f);
				}
			}
		}
	}

	static QDomElement find(const QDomElement &e, const QString &tag, int depth = 0)
	{
		if (depth > 24) {
			return QDomElement();
		}
		for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement()) {
			if (c.tagName() == tag) {
				return c;
			}
			const QDomElement f = find(c, tag, depth + 1);
			if (!f.isNull()) {
				return f;
			}
		}
		return QDomElement();
	}

	bool picture(QTextCursor &c, const QDomElement &e, const QTextCharFormat &f)
	{
		QDomElement blip = find(e, QStringLiteral("a:blip"));
		QString rid = attr(blip, "r:embed");
		if (rid.isEmpty()) {
			const QDomElement im = find(e, QStringLiteral("v:imagedata"));
			rid = attr(im, "r:id");
		}
		if (rid.isEmpty()) {
			return false;
		}
		const QString target = m_rels.value(rid);
		QString err;
		const QByteArray data = m_zip.read(target, &err, 64LL * 1024 * 1024);
		QImage image;
		if (data.isEmpty() || !image.loadFromData(data)) {
			*m_warnings << QStringLiteral("A picture could not be read (%1)").arg(QFileInfo(target).fileName());
			return true;
		}
		const QString name = QStringLiteral("docx-media/") + QFileInfo(target).fileName();
		m_doc->addResource(QTextDocument::ImageResource, QUrl(name), image);
		QTextImageFormat img;
		img.merge(f);
		img.setName(name);
		const QDomElement extent = find(e, QStringLiteral("wp:extent"));
		if (!extent.isNull()) {
			img.setWidth(attr(extent, "cx").toDouble() / 9525.0);
			img.setHeight(attr(extent, "cy").toDouble() / 9525.0);
		} else {
			img.setWidth(image.width());
			img.setHeight(image.height());
		}
		c.insertImage(img);
		return true;
	}

	void table(QTextCursor &c, const QDomElement &tbl, int depth)
	{
		// The grid: rows of cells, each with its first column and how many columns it spans.
		struct Cell {
			QDomElement el;
			int col = 0, span = 1;
			bool mergeContinue = false, mergeStart = false;
			QColor fill;
		};
		QList<QList<Cell>> rows;
		int columns = 0;
		for (QDomElement g = child(child(tbl, "w:tblGrid"), "w:gridCol"); !g.isNull(); g = g.nextSiblingElement(QStringLiteral("w:gridCol"))) {
			++columns;
		}
		for (QDomElement tr = tbl.firstChildElement(QStringLiteral("w:tr")); !tr.isNull(); tr = tr.nextSiblingElement(QStringLiteral("w:tr"))) {
			QList<Cell> row;
			int col = 0;
			for (QDomElement tc = tr.firstChildElement(); !tc.isNull(); tc = tc.nextSiblingElement()) {
				QDomElement cellEl = tc;
				if (tc.tagName() == QLatin1String("w:sdt")) {
					cellEl = child(child(tc, "w:sdtContent"), "w:tc");
				}
				if (cellEl.tagName() != QLatin1String("w:tc")) {
					continue;
				}
				const QDomElement tcPr = child(cellEl, "w:tcPr");
				Cell cell;
				cell.el = cellEl;
				cell.col = col;
				cell.span = qMax(1, attr(child(tcPr, "w:gridSpan"), "w:val").toInt());
				const QDomElement vm = child(tcPr, "w:vMerge");
				if (!vm.isNull()) {
					cell.mergeStart = attr(vm, "w:val") == QLatin1String("restart");
					cell.mergeContinue = !cell.mergeStart;
				}
				cell.fill = hexColor(attr(child(tcPr, "w:shd"), "w:fill"));
				row << cell;
				col += cell.span;
			}
			columns = qMax(columns, col);
			rows << row;
		}
		if (rows.isEmpty() || columns == 0) {
			return;
		}
		columns = qMin(columns, 63);
		QTextTableFormat tf;
		tf.setBorder(1);
		tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
		tf.setBorderBrush(QColor(0x99, 0x99, 0x99));
		tf.setCellPadding(4);
		tf.setCellSpacing(0);
		tf.setBorderCollapse(true);
		tf.setWidth(QTextLength(QTextLength::PercentageLength, 100));
		if (m_blockEmpty) {
			// A table first in a cell or the document still needs the block before it.
			m_blockEmpty = false;
		}
		QTextTable *table = c.insertTable(int(rows.size()), columns, tf);
		// Fill, then merge (column spans, and vertical merges counted downwards).
		struct Merge {
			int row, col, rows, cols;
		};
		QList<Merge> merges;
		QHash<int, int> openMerge; // column → index in merges of the vertical merge going on
		for (int r = 0; r < rows.size(); ++r) {
			for (const Cell &cell : rows[r]) {
				if (cell.col >= columns) {
					continue;
				}
				if (cell.mergeContinue && openMerge.contains(cell.col)) {
					merges[openMerge.value(cell.col)].rows++;
					continue;
				}
				openMerge.remove(cell.col);
				QTextTableCell tc = table->cellAt(r, cell.col);
				if (cell.fill.isValid()) {
					QTextCharFormat cf = tc.format();
					cf.setBackground(cell.fill);
					tc.setFormat(cf);
				}
				QTextCursor cc = tc.firstCursorPosition();
				const bool wasEmpty = m_blockEmpty;
				m_blockEmpty = true;
				container(cc, cell.el, depth + 1);
				m_blockEmpty = wasEmpty;
				if (cell.span > 1 || cell.mergeStart) {
					merges << Merge { r, cell.col, 1, qMin(cell.span, columns - cell.col) };
					if (cell.mergeStart) {
						openMerge.insert(cell.col, int(merges.size()) - 1);
					}
				}
			}
		}
		for (const Merge &m : merges) {
			if (m.rows > 1 || m.cols > 1) {
				table->mergeCells(m.row, m.col, m.rows, m.cols);
			}
		}
		c = table->lastCursorPosition();
		c.movePosition(QTextCursor::NextCharacter);
		m_blockEmpty = true;
	}

	const Zip::Archive &m_zip;
	QTextDocument *m_doc;
	QStringList *m_warnings;
	QHash<QString, QString> m_rels;
	QHash<QString, Style> m_styles;
	QString m_defaultStyle;
	QTextCharFormat m_defaultChar;
	QHash<QString, QHash<int, Level>> m_numbering;
	QHash<QString, QTextList *> m_lists;
	bool m_blockEmpty = true;
	bool m_pageBreak = false;
	int m_skippedObjects = 0;
};

} // namespace

bool load(const QString &path, QTextDocument *doc, QStringList *warnings, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	Importer importer(zip, doc, warnings);
	if (!importer.run(error)) {
		return false;
	}
	QString e;
	QXmlStreamReader xml(zip.read(QStringLiteral("docProps/core.xml"), &e));
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("title")) {
			doc->setMetaInformation(QTextDocument::DocumentTitle, xml.readElementText().trimmed());
			break;
		}
	}
	return true;
}

} // namespace DocxIO
