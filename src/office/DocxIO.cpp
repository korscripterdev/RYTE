#include "office/DocxIO.h"

#include "core/Zip.h"
#include "office/OfficeDoc.h"

#include <QBuffer>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QImage>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QXmlStreamReader>

#include <functional>

namespace DocxIO {

namespace {

constexpr int kStyleProperty = QTextFormat::UserProperty + 41; // the editor's paragraph style id

double twipsToPx(double twips)
{
	return twips / 15.0; // 1440 twips per inch, 96 px per inch
}
int pxToTwips(double px)
{
	return int(px * 15.0 + 0.5);
}

QString attr(const QDomElement &e, const char *name)
{
	return e.attribute(QString::fromLatin1(name));
}

QDomElement child(const QDomElement &e, const char *name)
{
	return e.firstChildElement(QString::fromLatin1(name));
}

bool flagOn(const QDomElement &e)
{
	if (e.isNull()) {
		return false;
	}
	const QString v = attr(e, "w:val");
	return v.isEmpty() || (v != QLatin1String("0") && v != QLatin1String("false") && v != QLatin1String("none"));
}

QColor highlightColor(const QString &name)
{
	static const QHash<QString, QColor> colors {
		{ QStringLiteral("yellow"), QColor(255, 255, 0) }, { QStringLiteral("green"), QColor(0, 255, 0) }, { QStringLiteral("cyan"), QColor(0, 255, 255) },
		{ QStringLiteral("magenta"), QColor(255, 0, 255) }, { QStringLiteral("blue"), QColor(0, 0, 255) }, { QStringLiteral("red"), QColor(255, 0, 0) },
		{ QStringLiteral("darkBlue"), QColor(0, 0, 139) }, { QStringLiteral("darkCyan"), QColor(0, 139, 139) }, { QStringLiteral("darkGreen"), QColor(0, 100, 0) },
		{ QStringLiteral("darkMagenta"), QColor(128, 0, 128) }, { QStringLiteral("darkRed"), QColor(139, 0, 0) }, { QStringLiteral("darkYellow"), QColor(128, 128, 0) },
		{ QStringLiteral("darkGray"), QColor(169, 169, 169) }, { QStringLiteral("lightGray"), QColor(211, 211, 211) }, { QStringLiteral("black"), QColor(0, 0, 0) },
		{ QStringLiteral("white"), QColor(255, 255, 255) },
	};
	return colors.value(name);
}

QColor hexColor(const QString &v)
{
	if (v.size() == 6 && v != QLatin1String("auto")) {
		const QColor c(QLatin1Char('#') + v);
		return c.isValid() ? c : QColor();
	}
	return QColor();
}

// Run properties from a w:rPr onto a char format.
void applyRunProps(const QDomElement &rPr, QTextCharFormat &f)
{
	if (rPr.isNull()) {
		return;
	}
	for (QDomElement e = rPr.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
		const QString t = e.tagName();
		if (t == QLatin1String("w:b")) {
			f.setFontWeight(flagOn(e) ? QFont::Bold : QFont::Normal);
		} else if (t == QLatin1String("w:i")) {
			f.setFontItalic(flagOn(e));
		} else if (t == QLatin1String("w:u")) {
			f.setFontUnderline(attr(e, "w:val") != QLatin1String("none"));
		} else if (t == QLatin1String("w:strike") || t == QLatin1String("w:dstrike")) {
			f.setFontStrikeOut(flagOn(e));
		} else if (t == QLatin1String("w:sz")) {
			const double half = attr(e, "w:val").toDouble();
			if (half > 0) {
				f.setFontPointSize(half / 2);
			}
		} else if (t == QLatin1String("w:color")) {
			const QColor c = hexColor(attr(e, "w:val"));
			if (c.isValid()) {
				f.setForeground(c);
			}
		} else if (t == QLatin1String("w:highlight")) {
			const QColor c = highlightColor(attr(e, "w:val"));
			if (c.isValid()) {
				f.setBackground(c);
			}
		} else if (t == QLatin1String("w:shd")) {
			const QColor c = hexColor(attr(e, "w:fill"));
			if (c.isValid()) {
				f.setBackground(c);
			}
		} else if (t == QLatin1String("w:rFonts")) {
			QString family = attr(e, "w:ascii");
			if (family.isEmpty()) {
				family = attr(e, "w:hAnsi");
			}
			if (family.isEmpty()) {
				family = attr(e, "w:eastAsia");
			}
			if (!family.isEmpty()) {
				f.setFontFamilies({ family });
			}
		} else if (t == QLatin1String("w:vertAlign")) {
			const QString v = attr(e, "w:val");
			f.setVerticalAlignment(v == QLatin1String("superscript") ? QTextCharFormat::AlignSuperScript
					: v == QLatin1String("subscript")				 ? QTextCharFormat::AlignSubScript
																	 : QTextCharFormat::AlignNormal);
		} else if (t == QLatin1String("w:caps")) {
			f.setFontCapitalization(flagOn(e) ? QFont::AllUppercase : QFont::MixedCase);
		} else if (t == QLatin1String("w:smallCaps")) {
			f.setFontCapitalization(flagOn(e) ? QFont::SmallCaps : QFont::MixedCase);
		}
	}
}

void applyParaProps(const QDomElement &pPr, QTextBlockFormat &f)
{
	if (pPr.isNull()) {
		return;
	}
	const QDomElement jc = child(pPr, "w:jc");
	if (!jc.isNull()) {
		const QString v = attr(jc, "w:val");
		f.setAlignment(v == QLatin1String("center")						  ? Qt::AlignHCenter
				: (v == QLatin1String("right") || v == QLatin1String("end")) ? Qt::AlignRight
				: (v == QLatin1String("both") || v == QLatin1String("distribute")) ? Qt::AlignJustify
																					: Qt::AlignLeft);
	}
	const QDomElement ind = child(pPr, "w:ind");
	if (!ind.isNull()) {
		QString left = attr(ind, "w:left");
		if (left.isEmpty()) {
			left = attr(ind, "w:start");
		}
		if (!left.isEmpty()) {
			f.setLeftMargin(twipsToPx(left.toDouble()));
		}
		QString right = attr(ind, "w:right");
		if (right.isEmpty()) {
			right = attr(ind, "w:end");
		}
		if (!right.isEmpty()) {
			f.setRightMargin(twipsToPx(right.toDouble()));
		}
		if (!attr(ind, "w:firstLine").isEmpty()) {
			f.setTextIndent(twipsToPx(attr(ind, "w:firstLine").toDouble()));
		} else if (!attr(ind, "w:hanging").isEmpty()) {
			f.setTextIndent(-twipsToPx(attr(ind, "w:hanging").toDouble()));
		}
	}
	const QDomElement sp = child(pPr, "w:spacing");
	if (!sp.isNull()) {
		if (!attr(sp, "w:before").isEmpty()) {
			f.setTopMargin(twipsToPx(attr(sp, "w:before").toDouble()));
		}
		if (!attr(sp, "w:after").isEmpty()) {
			f.setBottomMargin(twipsToPx(attr(sp, "w:after").toDouble()));
		}
		const double line = attr(sp, "w:line").toDouble();
		const QString rule = attr(sp, "w:lineRule");
		if (line > 0) {
			if (rule.isEmpty() || rule == QLatin1String("auto")) {
				f.setLineHeight(line / 240.0 * 100.0, QTextBlockFormat::ProportionalHeight);
			} else if (rule == QLatin1String("exact")) {
				f.setLineHeight(twipsToPx(line), QTextBlockFormat::FixedHeight);
			} else {
				f.setLineHeight(twipsToPx(line), QTextBlockFormat::MinimumHeight);
			}
		}
	}
	const QDomElement shd = child(pPr, "w:shd");
	if (!shd.isNull()) {
		const QColor c = hexColor(attr(shd, "w:fill"));
		if (c.isValid()) {
			f.setBackground(c);
		}
	}
	if (flagOn(child(pPr, "w:pageBreakBefore"))) {
		f.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
	}
}

struct Style {
	QString basedOn;
	QDomElement pPr, rPr;
	int heading = 0;
	QString editorId; // normal, title, h1…, quote
};

struct Level {
	QTextListFormat::Style style = QTextListFormat::ListDisc;
};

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

// RTF to text: drop control words and groups such as fonts and colour tables.
QString rtfText(const QByteArray &rtf)
{
	QString out;
	int depth = 0;
	QList<int> skipDepth;
	for (qsizetype i = 0; i < rtf.size(); ++i) {
		const char c = rtf.at(i);
		if (c == '{') {
			++depth;
			continue;
		}
		if (c == '}') {
			if (!skipDepth.isEmpty() && skipDepth.last() == depth) {
				skipDepth.removeLast();
			}
			--depth;
			continue;
		}
		if (c == '\\') {
			if (i + 1 < rtf.size() && (rtf.at(i + 1) == '\\' || rtf.at(i + 1) == '{' || rtf.at(i + 1) == '}')) {
				if (skipDepth.isEmpty()) {
					out += QLatin1Char(rtf.at(i + 1));
				}
				++i;
				continue;
			}
			if (i + 1 < rtf.size() && rtf.at(i + 1) == '\'') {
				if (skipDepth.isEmpty() && i + 3 < rtf.size()) {
					out += QChar(QByteArray(rtf.mid(i + 2, 2)).toInt(nullptr, 16));
				}
				i += 3;
				continue;
			}
			qsizetype j = i + 1;
			while (j < rtf.size() && std::isalpha(uchar(rtf.at(j)))) {
				++j;
			}
			const QByteArray word = rtf.mid(i + 1, j - i - 1);
			qsizetype k = j;
			if (k < rtf.size() && (rtf.at(k) == '-' || std::isdigit(uchar(rtf.at(k))))) {
				++k;
				while (k < rtf.size() && std::isdigit(uchar(rtf.at(k)))) {
					++k;
				}
			}
			const int number = rtf.mid(j, k - j).toInt();
			if (k < rtf.size() && rtf.at(k) == ' ') {
				++k;
			}
			if (word == "fonttbl" || word == "colortbl" || word == "stylesheet" || word == "info" || word == "pict" || word == "*") {
				skipDepth << depth;
			} else if (skipDepth.isEmpty()) {
				if (word == "par" || word == "line") {
					out += QLatin1Char('\n');
				} else if (word == "tab") {
					out += QLatin1Char('\t');
				} else if (word == "u") {
					out += QChar(char16_t(number < 0 ? number + 65536 : number));
					if (k < rtf.size() && rtf.at(k) == '?') {
						++k;
					}
				}
			}
			i = k - 1;
			continue;
		}
		if (c == '\r' || c == '\n') {
			continue;
		}
		if (skipDepth.isEmpty() && depth > 0) {
			out += QLatin1Char(c);
		}
	}
	return out;
}

QString odtText(const QString &path, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return QString();
	}
	QXmlStreamReader xml(zip.read(QStringLiteral("content.xml"), error));
	QString html = QStringLiteral("<html><body>");
	QString para;
	int heading = 0;
	int depth = 0;
	while (!xml.atEnd()) {
		const auto t = xml.readNext();
		if (t == QXmlStreamReader::StartElement) {
			if (xml.name() == QLatin1String("p") || xml.name() == QLatin1String("h")) {
				++depth;
				if (depth == 1) {
					para.clear();
					heading = xml.name() == QLatin1String("h") ? qBound(1, xml.attributes().value(QStringLiteral("text:outline-level")).toInt(), 6) : 0;
				}
			} else if (xml.name() == QLatin1String("tab")) {
				para += QLatin1Char('\t');
			} else if (xml.name() == QLatin1String("line-break")) {
				para += QStringLiteral("<br>");
			} else if (xml.name() == QLatin1String("s")) {
				para += QString(qMax(1, xml.attributes().value(QStringLiteral("text:c")).toInt()), QLatin1Char(' '));
			}
		} else if (t == QXmlStreamReader::Characters && depth > 0) {
			para += xml.text().toString().toHtmlEscaped();
		} else if (t == QXmlStreamReader::EndElement && (xml.name() == QLatin1String("p") || xml.name() == QLatin1String("h"))) {
			if (--depth == 0) {
				html += heading ? QStringLiteral("<h%1>%2</h%1>").arg(heading).arg(para) : QStringLiteral("<p>%1</p>").arg(para);
			}
		}
	}
	return html + QStringLiteral("</body></html>");
}

} // namespace

QStringList styleIds()
{
	return { QStringLiteral("normal"), QStringLiteral("title"), QStringLiteral("h1"), QStringLiteral("h2"), QStringLiteral("h3"), QStringLiteral("h4"),
		QStringLiteral("h5"), QStringLiteral("h6"), QStringLiteral("quote"), QStringLiteral("code") };
}

void applyStyle(QTextDocument *doc, int position, const QString &id)
{
	QTextCursor c(doc);
	c.setPosition(position);
	c.beginEditBlock();
	QTextBlockFormat bf = c.blockFormat();
	QTextCharFormat cf;
	const double base = doc->defaultFont().pointSizeF() > 0 ? doc->defaultFont().pointSizeF() : 11;
	bf.setHeadingLevel(0);
	bf.setProperty(kStyleProperty, id);
	bf.clearBackground();
	if (id == QLatin1String("quote") || id == QLatin1String("code") || bf.leftMargin() == 24) {
		bf.setLeftMargin(0);
	}
	cf.setFontWeight(QFont::Normal);
	cf.setFontItalic(false);
	cf.setFontPointSize(base);
	cf.setForeground(QBrush());
	cf.setFontFamilies(QStringList());
	cf.clearBackground();
	static const QHash<QString, QPair<int, double>> headings {
		{ QStringLiteral("title"), { 1, 2.4 } }, { QStringLiteral("h1"), { 1, 1.8 } }, { QStringLiteral("h2"), { 2, 1.45 } }, { QStringLiteral("h3"), { 3, 1.27 } },
		{ QStringLiteral("h4"), { 4, 1.1 } }, { QStringLiteral("h5"), { 5, 1.0 } }, { QStringLiteral("h6"), { 6, 1.0 } },
	};
	if (headings.contains(id)) {
		bf.setHeadingLevel(headings.value(id).first);
		cf.setFontPointSize(base * headings.value(id).second);
		cf.setFontWeight(QFont::Bold);
		bf.setTopMargin(base * 1.1);
		bf.setBottomMargin(base * 0.5);
		if (id == QLatin1String("h6")) {
			cf.setForeground(QColor(0x59, 0x59, 0x59));
		}
	} else if (id == QLatin1String("quote")) {
		bf.setLeftMargin(48);
		cf.setFontItalic(true);
		cf.setForeground(QColor(0x59, 0x59, 0x59));
	} else if (id == QLatin1String("code")) {
		cf.setFontFamilies({ QFontDatabase::systemFont(QFontDatabase::FixedFont).family() });
		cf.setFontPointSize(base * 0.9);
		bf.setBackground(QColor(0xf2, 0xf2, 0xf2));
	}
	c.setBlockFormat(bf);
	c.select(QTextCursor::BlockUnderCursor);
	if (c.block().length() > 1) {
		c.setPosition(c.block().position());
		c.setPosition(c.block().position() + c.block().length() - 1, QTextCursor::KeepAnchor);
		c.mergeCharFormat(cf);
	}
	QTextCursor blockCursor(doc);
	blockCursor.setPosition(position);
	blockCursor.setBlockCharFormat(cf);
	c.endEditBlock();
}

QString styleOf(const QTextDocument *doc, int position)
{
	const QTextBlock b = doc->findBlock(position);
	const QString id = b.blockFormat().property(kStyleProperty).toString();
	if (!id.isEmpty()) {
		return id;
	}
	const int h = b.blockFormat().headingLevel();
	return h > 0 ? QStringLiteral("h%1").arg(h) : QStringLiteral("normal");
}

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

QByteArray toDocx(const QTextDocument &doc)
{
	return Exporter(doc).run();
}

bool save(const QTextDocument &doc, const QString &path, QString *error)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(toDocx(doc)) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

bool open(const QString &path, QTextDocument *doc, QStringList *warnings, bool *nativeSave, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	*nativeSave = false;
	if (suffix == QLatin1String("docx") || suffix == QLatin1String("docm") || suffix == QLatin1String("dotx")) {
		*nativeSave = suffix == QLatin1String("docx");
		return load(path, doc, warnings, error);
	}
	if (suffix == QLatin1String("doc") || suffix == QLatin1String("hwp") || suffix == QLatin1String("hwpx")) {
		Office::TextDocument td;
		const bool ok = suffix == QLatin1String("doc") ? Office::readDoc(path, &td, error)
			: suffix == QLatin1String("hwp")		   ? Office::readHwp(path, &td, error)
													   : Office::readHwpx(path, &td, error);
		if (!ok) {
			return false;
		}
		doc->setHtml(Office::toHtml(td));
		*warnings << td.warnings;
		return true;
	}
	if (suffix == QLatin1String("odt")) {
		const QString html = odtText(path, error);
		if (html.isEmpty()) {
			return false;
		}
		doc->setHtml(html);
		*warnings << QStringLiteral("Only the text and headings of OpenDocument files are read");
		return true;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	if (f.size() > 64LL * 1024 * 1024) {
		*error = QStringLiteral("The file is larger than 64 MB");
		return false;
	}
	const QByteArray data = f.readAll();
	if (suffix == QLatin1String("html") || suffix == QLatin1String("htm")) {
		doc->setHtml(QString::fromUtf8(data));
		*nativeSave = true;
	} else if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
		doc->setMarkdown(QString::fromUtf8(data));
		*nativeSave = true;
	} else if (suffix == QLatin1String("rtf")) {
		doc->setPlainText(rtfText(data));
		*warnings << QStringLiteral("Only the text of RTF files is read");
	} else {
		doc->setPlainText(QString::fromUtf8(data));
		*nativeSave = true;
	}
	return true;
}

bool saveAs(const QTextDocument &doc, const QString &path, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("docx")) {
		return save(doc, path, error);
	}
	if (suffix == QLatin1String("odt")) {
		QTextDocumentWriter w(path, "odf");
		if (!w.write(&doc)) {
			*error = w.device() ? w.device()->errorString() : QStringLiteral("Cannot write %1").arg(path);
			return false;
		}
		return true;
	}
	if (suffix == QLatin1String("pdf")) {
		QPdfWriter pdf(path);
		pdf.setPageSize(QPageSize(QPageSize::A4));
		pdf.setPageMargins(QMarginsF(20, 20, 20, 20), QPageLayout::Millimeter);
		pdf.setResolution(300);
		pdf.setTitle(doc.metaInformation(QTextDocument::DocumentTitle));
		pdf.setCreator(QStringLiteral("RYTE"));
		std::unique_ptr<QTextDocument> copy(doc.clone());
		copy->print(&pdf);
		if (!QFileInfo::exists(path)) {
			*error = QStringLiteral("Cannot write %1").arg(path);
			return false;
		}
		return true;
	}
	QByteArray data;
	if (suffix == QLatin1String("html") || suffix == QLatin1String("htm")) {
		data = doc.toHtml().toUtf8();
	} else if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
		data = doc.toMarkdown().toUtf8();
	} else {
		data = doc.toPlainText().toUtf8();
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

} // namespace DocxIO
