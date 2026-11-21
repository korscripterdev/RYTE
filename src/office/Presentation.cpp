#include "office/Presentation.h"

#include "core/Zip.h"
#include "office/OfficeDoc.h"

#include <QBuffer>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTransform>
#include <QtMath>

#include <cmath>

namespace Slides {

constexpr double kEmuPerPx = 9525.0; // 914400 EMU per inch, 96 px per inch

QString Paragraph::plain() const
{
	QString s;
	for (const Run &r : runs) {
		s += r.text;
	}
	return s;
}

QString Element::plain() const
{
	QStringList lines;
	for (const Paragraph &p : paragraphs) {
		lines << p.plain();
	}
	return lines.join(QLatin1Char('\n'));
}

void Element::setPlain(const QString &text)
{
	const Run style = paragraphs.isEmpty() || paragraphs.first().runs.isEmpty() ? Run() : paragraphs.first().runs.first();
	const int align = paragraphs.isEmpty() ? 0 : paragraphs.first().align;
	const bool bullet = paragraphs.isEmpty() ? false : paragraphs.first().bullet;
	paragraphs.clear();
	for (const QString &line : text.split(QLatin1Char('\n'))) {
		Paragraph p;
		p.align = align;
		p.bullet = bullet;
		Run r = style;
		r.text = line;
		p.runs << r;
		paragraphs << p;
	}
}

QStringList layoutIds()
{
	return { QStringLiteral("title"), QStringLiteral("titleContent"), QStringLiteral("sectionHeader"), QStringLiteral("twoContent"), QStringLiteral("blank") };
}

namespace {

Element textBox(const QRectF &r, const QString &text, double size, bool bold, int align, const QString &role, bool bullets = false)
{
	Element e;
	e.kind = Element::Text;
	e.rect = r;
	e.role = role;
	e.defaultSize = size;
	e.setPlain(text);
	for (Paragraph &p : e.paragraphs) {
		p.align = align;
		p.bullet = bullets;
		for (Run &run : p.runs) {
			run.bold = bold;
		}
	}
	return e;
}

} // namespace

Slide makeSlide(const QString &layout, const QSize &size)
{
	Slide s;
	const double w = size.width(), h = size.height();
	if (layout == QLatin1String("title")) {
		s.elements << textBox(QRectF(w * 0.1, h * 0.3, w * 0.8, h * 0.2), QStringLiteral("Title"), 44, true, 1, QStringLiteral("title"));
		s.elements << textBox(QRectF(w * 0.15, h * 0.55, w * 0.7, h * 0.12), QStringLiteral("Subtitle"), 24, false, 1, QStringLiteral("body"));
		s.elements[0].valign = 2;
	} else if (layout == QLatin1String("titleContent")) {
		s.elements << textBox(QRectF(w * 0.06, h * 0.05, w * 0.88, h * 0.16), QStringLiteral("Title"), 36, true, 0, QStringLiteral("title"));
		s.elements << textBox(QRectF(w * 0.06, h * 0.25, w * 0.88, h * 0.65), QStringLiteral("First point\nSecond point"), 24, false, 0, QStringLiteral("body"), true);
		s.elements[0].valign = 1;
	} else if (layout == QLatin1String("sectionHeader")) {
		s.elements << textBox(QRectF(w * 0.08, h * 0.38, w * 0.84, h * 0.18), QStringLiteral("Section"), 40, true, 0, QStringLiteral("title"));
		Element bar;
		bar.kind = Element::Shape;
		bar.shape = QStringLiteral("rect");
		bar.rect = QRectF(w * 0.08, h * 0.58, w * 0.2, 8);
		bar.fill = QColor(0x43, 0x72, 0xc4);
		s.elements << bar;
	} else if (layout == QLatin1String("twoContent")) {
		s.elements << textBox(QRectF(w * 0.06, h * 0.05, w * 0.88, h * 0.16), QStringLiteral("Title"), 36, true, 0, QStringLiteral("title"));
		s.elements << textBox(QRectF(w * 0.06, h * 0.25, w * 0.42, h * 0.65), QStringLiteral("Left"), 22, false, 0, QStringLiteral("body"), true);
		s.elements << textBox(QRectF(w * 0.52, h * 0.25, w * 0.42, h * 0.65), QStringLiteral("Right"), 22, false, 0, QStringLiteral("body"), true);
	}
	return s;
}

Presentation makeNew()
{
	Presentation p;
	p.slides << makeSlide(QStringLiteral("title"), p.size);
	return p;
}

QList<Theme> themes()
{
	return {
		{ QStringLiteral("light"), Qt::white, QColor(0x1f, 0x1f, 0x1f), QColor(0x40, 0x40, 0x40), QColor(0x43, 0x72, 0xc4) },
		{ QStringLiteral("dark"), QColor(0x1e, 0x1e, 0x24), Qt::white, QColor(0xd0, 0xd0, 0xd6), QColor(0x5b, 0x9b, 0xd5) },
		{ QStringLiteral("ocean"), QColor(0x0b, 0x3d, 0x5c), QColor(0xff, 0xff, 0xff), QColor(0xcf, 0xe8, 0xf5), QColor(0x2e, 0xc4, 0xb6) },
		{ QStringLiteral("forest"), QColor(0xf3, 0xf6, 0xef), QColor(0x2d, 0x4a, 0x22), QColor(0x3e, 0x50, 0x34), QColor(0x70, 0xad, 0x47) },
		{ QStringLiteral("sunset"), QColor(0xff, 0xf4, 0xe6), QColor(0xb2, 0x3a, 0x00), QColor(0x5a, 0x3a, 0x2a), QColor(0xed, 0x7d, 0x31) },
		{ QStringLiteral("mono"), QColor(0xf2, 0xf2, 0xf2), Qt::black, QColor(0x33, 0x33, 0x33), QColor(0x7f, 0x7f, 0x7f) },
	};
}

void applyTheme(Presentation &p, const Theme &t)
{
	for (Slide &s : p.slides) {
		s.background = t.background;
		for (Element &e : s.elements) {
			if (e.kind == Element::Text) {
				e.defaultColor = e.role == QLatin1String("title") ? t.title : t.text;
				for (Paragraph &para : e.paragraphs) {
					for (Run &r : para.runs) {
						r.color = QColor(); // the theme colour
					}
				}
			} else if (e.kind == Element::Shape && e.fill.isValid()) {
				e.fill = t.accent;
			}
		}
	}
}

// ---- Drawing ---------------------------------------------------------------------------------

QPainterPath shapePath(const QString &shape, const QRectF &r)
{
	QPainterPath path;
	if (shape == QLatin1String("ellipse")) {
		path.addEllipse(r);
	} else if (shape == QLatin1String("roundRect")) {
		const double rad = qMin(r.width(), r.height()) * 0.16;
		path.addRoundedRect(r, rad, rad);
	} else if (shape == QLatin1String("triangle")) {
		path.moveTo(r.center().x(), r.top());
		path.lineTo(r.bottomRight());
		path.lineTo(r.bottomLeft());
		path.closeSubpath();
	} else if (shape == QLatin1String("diamond")) {
		path.moveTo(r.center().x(), r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.center().x(), r.bottom());
		path.lineTo(r.left(), r.center().y());
		path.closeSubpath();
	} else if (shape == QLatin1String("hexagon")) {
		const double d = r.width() * 0.25;
		path.moveTo(r.left() + d, r.top());
		path.lineTo(r.right() - d, r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.right() - d, r.bottom());
		path.lineTo(r.left() + d, r.bottom());
		path.lineTo(r.left(), r.center().y());
		path.closeSubpath();
	} else if (shape == QLatin1String("rightArrow")) {
		const double head = qMin(r.width() * 0.4, r.height());
		const double shaft = r.height() * 0.25;
		path.moveTo(r.left(), r.top() + shaft);
		path.lineTo(r.right() - head, r.top() + shaft);
		path.lineTo(r.right() - head, r.top());
		path.lineTo(r.right(), r.center().y());
		path.lineTo(r.right() - head, r.bottom());
		path.lineTo(r.right() - head, r.bottom() - shaft);
		path.lineTo(r.left(), r.bottom() - shaft);
		path.closeSubpath();
	} else if (shape == QLatin1String("star5")) {
		const QPointF c = r.center();
		for (int i = 0; i < 10; ++i) {
			const double a = -M_PI / 2 + i * M_PI / 5;
			const double rx = (i % 2 ? 0.38 : 1.0) * r.width() / 2, ry = (i % 2 ? 0.38 : 1.0) * r.height() / 2;
			const QPointF pt(c.x() + rx * std::cos(a), c.y() + ry * std::sin(a));
			i == 0 ? path.moveTo(pt) : path.lineTo(pt);
		}
		path.closeSubpath();
	} else if (shape == QLatin1String("line")) {
		path.moveTo(r.topLeft());
		path.lineTo(r.bottomRight());
	} else {
		path.addRect(r);
	}
	return path;
}

void toTextDocument(const Element &e, QTextDocument *doc)
{
	doc->clear();
	doc->setDocumentMargin(6);
	QFont base = doc->defaultFont();
	base.setPointSizeF(e.defaultSize);
	doc->setDefaultFont(base);
	QTextCursor c(doc);
	bool first = true;
	QTextList *list = nullptr;
	for (const Paragraph &p : e.paragraphs) {
		QTextBlockFormat bf;
		bf.setAlignment(p.align == 1 ? Qt::AlignHCenter : p.align == 2 ? Qt::AlignRight : p.align == 3 ? Qt::AlignJustify : Qt::AlignLeft);
		bf.setBottomMargin(e.defaultSize * 0.25);
		QTextCharFormat def;
		def.setFontPointSize(e.defaultSize);
		def.setForeground(e.defaultColor);
		if (first) {
			c.setBlockFormat(bf);
			c.setBlockCharFormat(def);
			first = false;
		} else {
			c.insertBlock(bf, def);
		}
		if (p.bullet) {
			if (!list) {
				QTextListFormat lf;
				lf.setStyle(QTextListFormat::ListDisc);
				lf.setIndent(1 + p.level);
				list = c.createList(lf);
			} else {
				list->add(c.block());
			}
		} else {
			list = nullptr;
		}
		for (const Run &r : p.runs) {
			QTextCharFormat f = def;
			if (r.bold) f.setFontWeight(QFont::Bold);
			if (r.italic) f.setFontItalic(true);
			if (r.underline) f.setFontUnderline(true);
			if (r.size > 0) f.setFontPointSize(r.size);
			if (r.color.isValid()) f.setForeground(r.color);
			if (!r.font.isEmpty()) f.setFontFamilies({ r.font });
			c.insertText(r.text, f);
		}
	}
}

QList<Paragraph> fromTextDocument(const QTextDocument &doc, const Element &e)
{
	QList<Paragraph> out;
	for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
		Paragraph p;
		const Qt::Alignment a = b.blockFormat().alignment();
		p.align = (a & Qt::AlignHCenter) ? 1 : (a & Qt::AlignRight) ? 2 : (a & Qt::AlignJustify) ? 3 : 0;
		p.bullet = b.textList() != nullptr;
		p.level = b.textList() ? qMax(0, b.textList()->format().indent() - 1) : 0;
		for (auto it = b.begin(); !it.atEnd(); ++it) {
			const QTextFragment f = it.fragment();
			const QTextCharFormat cf = f.charFormat();
			Run r;
			r.text = f.text();
			r.bold = cf.fontWeight() >= QFont::DemiBold;
			r.italic = cf.fontItalic();
			r.underline = cf.fontUnderline();
			if (cf.hasProperty(QTextFormat::FontPointSize) && std::fabs(cf.fontPointSize() - e.defaultSize) > 0.01) r.size = cf.fontPointSize();
			if (cf.hasProperty(QTextFormat::ForegroundBrush) && cf.foreground().color() != e.defaultColor) r.color = cf.foreground().color();
			const QStringList fam = cf.fontFamilies().toStringList();
			if (!fam.isEmpty()) r.font = fam.first();
			p.runs << r;
		}
		out << p;
	}
	return out;
}

void paint(QPainter &p, const Slide &slide, const QSize &size, int hide)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.fillRect(QRectF(QPointF(0, 0), QSizeF(size)), slide.background.isValid() ? slide.background : QColor(Qt::white));
	for (int i = 0; i < slide.elements.size(); ++i) {
		if (i == hide) {
			continue;
		}
		const Element &e = slide.elements[i];
		p.save();
		if (e.rotation != 0) {
			p.translate(e.rect.center());
			p.rotate(e.rotation);
			p.translate(-e.rect.center());
		}
		if (e.kind == Element::Image) {
			QImage img;
			img.loadFromData(e.image);
			if (!img.isNull()) {
				p.drawImage(e.rect, img);
			} else {
				p.setPen(QPen(Qt::gray, 1, Qt::DashLine));
				p.drawRect(e.rect);
			}
		} else {
			if (e.kind == Element::Shape || e.fill.isValid() || e.line.isValid()) {
				const QPainterPath path = shapePath(e.kind == Element::Shape ? e.shape : QStringLiteral("rect"), e.rect);
				if (e.fill.isValid() && e.shape != QLatin1String("line")) {
					p.fillPath(path, e.fill);
				}
				if (e.line.isValid()) {
					p.strokePath(path, QPen(e.line, e.lineWidth));
				}
			}
			if (!e.paragraphs.isEmpty() && !e.plain().isEmpty()) {
				QTextDocument doc;
				toTextDocument(e, &doc);
				doc.setTextWidth(e.rect.width());
				const double h = doc.size().height();
				double y = e.rect.top();
				if (e.valign == 1) y += (e.rect.height() - h) / 2;
				else if (e.valign == 2) y += e.rect.height() - h;
				p.translate(e.rect.left(), y);
				doc.drawContents(&p, QRectF(0, qMin(0.0, e.rect.top() - y), e.rect.width(), qMax(h, e.rect.height())));
			}
		}
		p.restore();
	}
	p.restore();
}

QImage render(const Slide &slide, const QSize &size, int width)
{
	const double scale = double(width) / size.width();
	QImage img(width, qRound(size.height() * scale), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::white);
	QPainter p(&img);
	p.scale(scale, scale);
	paint(p, slide, size);
	return img;
}

// ---- PPTX reading ----------------------------------------------------------------------------

namespace {

QString attr(const QDomElement &e, const char *n)
{
	return e.attribute(QString::fromLatin1(n));
}

QDomElement child(const QDomElement &e, const char *n)
{
	return e.firstChildElement(QString::fromLatin1(n));
}

QColor solid(const QDomElement &parent)
{
	const QDomElement fill = child(parent, "a:solidFill");
	if (fill.isNull()) {
		return QColor();
	}
	const QDomElement rgb = child(fill, "a:srgbClr");
	if (!rgb.isNull()) {
		QColor c(QLatin1Char('#') + attr(rgb, "val"));
		const QDomElement alpha = child(rgb, "a:alpha");
		if (!alpha.isNull()) {
			c.setAlphaF(attr(alpha, "val").toDouble() / 100000.0);
		}
		return c;
	}
	// Theme colours: an approximation of Office's default theme.
	const QDomElement scheme = child(fill, "a:schemeClr");
	static const QHash<QString, QColor> theme { { QStringLiteral("tx1"), QColor(0, 0, 0) }, { QStringLiteral("dk1"), QColor(0, 0, 0) },
		{ QStringLiteral("bg1"), QColor(255, 255, 255) }, { QStringLiteral("lt1"), QColor(255, 255, 255) }, { QStringLiteral("tx2"), QColor(0x44, 0x54, 0x6a) },
		{ QStringLiteral("dk2"), QColor(0x44, 0x54, 0x6a) }, { QStringLiteral("bg2"), QColor(0xe7, 0xe6, 0xe6) }, { QStringLiteral("lt2"), QColor(0xe7, 0xe6, 0xe6) },
		{ QStringLiteral("accent1"), QColor(0x44, 0x72, 0xc4) }, { QStringLiteral("accent2"), QColor(0xed, 0x7d, 0x31) },
		{ QStringLiteral("accent3"), QColor(0xa5, 0xa5, 0xa5) }, { QStringLiteral("accent4"), QColor(0xff, 0xc0, 0x00) },
		{ QStringLiteral("accent5"), QColor(0x5b, 0x9b, 0xd5) }, { QStringLiteral("accent6"), QColor(0x70, 0xad, 0x47) } };
	return theme.value(attr(scheme, "val"));
}

QHash<QString, QString> rels(const Zip::Archive &zip, const QString &part)
{
	// ppt/slides/slide1.xml → ppt/slides/_rels/slide1.xml.rels, targets relative to ppt/slides/
	const QString folder = part.left(part.lastIndexOf(QLatin1Char('/')) + 1);
	const QString relsPath = folder + QStringLiteral("_rels/") + part.mid(folder.size()) + QStringLiteral(".rels");
	QHash<QString, QString> out;
	QString e;
	QDomDocument dom;
	if (!dom.setContent(zip.read(relsPath, &e))) {
		return out;
	}
	for (QDomElement r = dom.documentElement().firstChildElement(); !r.isNull(); r = r.nextSiblingElement()) {
		QString t = attr(r, "Target");
		if (attr(r, "TargetMode") == QLatin1String("External")) {
			continue;
		}
		QStringList parts = (t.startsWith(QLatin1Char('/')) ? t.mid(1) : folder + t).split(QLatin1Char('/'));
		QStringList clean;
		for (const QString &p : parts) {
			if (p == QLatin1String("..")) {
				if (!clean.isEmpty()) clean.removeLast();
			} else if (!p.isEmpty() && p != QLatin1String(".")) {
				clean << p;
			}
		}
		out.insert(attr(r, "Id"), clean.join(QLatin1Char('/')));
	}
	return out;
}

struct Reader {
	const Zip::Archive &zip;
	QSize size;
	QStringList *warnings;
	int skipped = 0;

	QList<Paragraph> paragraphs(const QDomElement &txBody, double *defaultSize)
	{
		QList<Paragraph> out;
		for (QDomElement p = txBody.firstChildElement(QStringLiteral("a:p")); !p.isNull(); p = p.nextSiblingElement(QStringLiteral("a:p"))) {
			Paragraph para;
			const QDomElement pPr = child(p, "a:pPr");
			const QString algn = attr(pPr, "algn");
			para.align = algn == QLatin1String("ctr") ? 1 : algn == QLatin1String("r") ? 2 : algn == QLatin1String("just") ? 3 : 0;
			para.level = attr(pPr, "lvl").toInt();
			para.bullet = !child(pPr, "a:buChar").isNull() || !child(pPr, "a:buAutoNum").isNull();
			for (QDomElement r = p.firstChildElement(); !r.isNull(); r = r.nextSiblingElement()) {
				if (r.tagName() != QLatin1String("a:r") && r.tagName() != QLatin1String("a:fld") && r.tagName() != QLatin1String("a:br")) {
					continue;
				}
				Run run;
				if (r.tagName() == QLatin1String("a:br")) {
					run.text = QString(QChar::LineSeparator);
				} else {
					run.text = child(r, "a:t").text();
				}
				const QDomElement rPr = child(r, "a:rPr");
				run.bold = attr(rPr, "b") == QLatin1String("1");
				run.italic = attr(rPr, "i") == QLatin1String("1");
				run.underline = !attr(rPr, "u").isEmpty() && attr(rPr, "u") != QLatin1String("none");
				if (!attr(rPr, "sz").isEmpty()) {
					run.size = attr(rPr, "sz").toDouble() / 100.0;
					if (*defaultSize <= 0 || out.isEmpty()) {
						*defaultSize = run.size;
					}
				}
				run.color = solid(rPr);
				run.font = attr(child(rPr, "a:latin"), "typeface");
				if (run.font.startsWith(QLatin1Char('+'))) {
					run.font.clear(); // theme fonts
				}
				para.runs << run;
			}
			out << para;
		}
		return out;
	}

	QRectF xfrmRect(const QDomElement &spPr, const QTransform &group, double *rotation)
	{
		const QDomElement xfrm = spPr.tagName() == QLatin1String("a:xfrm") || spPr.tagName() == QLatin1String("p:xfrm") ? spPr : child(spPr, "a:xfrm");
		if (xfrm.isNull()) {
			return QRectF();
		}
		const QDomElement off = child(xfrm, "a:off"), ext = child(xfrm, "a:ext");
		*rotation = attr(xfrm, "rot").toDouble() / 60000.0;
		const QRectF r(attr(off, "x").toDouble() / kEmuPerPx, attr(off, "y").toDouble() / kEmuPerPx, attr(ext, "cx").toDouble() / kEmuPerPx, attr(ext, "cy").toDouble() / kEmuPerPx);
		return group.mapRect(r);
	}

	void tree(const QDomElement &spTree, const QHash<QString, QString> &relMap, const QTransform &group, Slide *slide, int depth)
	{
		if (depth > 16) {
			return;
		}
		for (QDomElement e = spTree.firstChildElement(); !e.isNull(); e = e.nextSiblingElement()) {
			const QString t = e.tagName();
			if (t == QLatin1String("p:sp") || t == QLatin1String("p:cxnSp")) {
				Element el;
				const QDomElement spPr = child(e, "p:spPr");
				const QDomElement ph = child(child(child(e, "p:nvSpPr"), "p:nvPr"), "p:ph");
				const QString phType = attr(ph, "type");
				el.rect = xfrmRect(spPr, group, &el.rotation);
				if (!ph.isNull()) {
					el.role = (phType == QLatin1String("title") || phType == QLatin1String("ctrTitle")) ? QStringLiteral("title") : QStringLiteral("body");
					if (el.rect.isEmpty()) {
						// Placeholders take their place from the layout; RYTE uses the usual spots.
						el.rect = el.role == QLatin1String("title") ? QRectF(size.width() * 0.06, size.height() * 0.05, size.width() * 0.88, size.height() * 0.16)
																	: QRectF(size.width() * 0.06, size.height() * 0.25, size.width() * 0.88, size.height() * 0.65);
					}
				}
				const QString prst = attr(child(spPr, "a:prstGeom"), "prst");
				el.fill = solid(spPr);
				const QDomElement ln = child(spPr, "a:ln");
				if (!ln.isNull() && child(ln, "a:noFill").isNull()) {
					el.line = solid(ln);
					if (!attr(ln, "w").isEmpty()) {
						el.lineWidth = attr(ln, "w").toDouble() / 12700.0 * 96 / 72;
					}
				}
				const QDomElement txBody = child(e, "p:txBody");
				double defSize = 0;
				el.paragraphs = paragraphs(txBody, &defSize);
				el.defaultSize = defSize > 0 ? defSize : (el.role == QLatin1String("title") ? 40 : 18);
				const QString anchor = attr(child(txBody, "a:bodyPr"), "anchor");
				el.valign = anchor == QLatin1String("ctr") ? 1 : anchor == QLatin1String("b") ? 2 : 0;
				const bool txBox = attr(child(child(e, "p:nvSpPr"), "p:cNvSpPr"), "txBox") == QLatin1String("1");
				if (t == QLatin1String("p:cxnSp")) {
					el.kind = Element::Shape;
					el.shape = QStringLiteral("line");
				} else if (!txBox && ph.isNull() && (el.fill.isValid() || el.line.isValid() || (!prst.isEmpty() && prst != QLatin1String("rect")))) {
					el.kind = Element::Shape;
					static const QStringList known { QStringLiteral("rect"), QStringLiteral("roundRect"), QStringLiteral("ellipse"), QStringLiteral("triangle"),
						QStringLiteral("rightArrow"), QStringLiteral("star5"), QStringLiteral("line"), QStringLiteral("diamond"), QStringLiteral("hexagon") };
					el.shape = known.contains(prst) ? prst : QStringLiteral("rect");
				}
				if (el.rect.isEmpty() && el.paragraphs.isEmpty()) {
					continue;
				}
				slide->elements << el;
			} else if (t == QLatin1String("p:pic")) {
				Element el;
				el.kind = Element::Image;
				el.rect = xfrmRect(child(e, "p:spPr"), group, &el.rotation);
				const QString rid = attr(child(child(e, "p:blipFill"), "a:blip"), "r:embed");
				QString err;
				el.image = zip.read(relMap.value(rid), &err, 64LL * 1024 * 1024);
				if (!el.image.isEmpty()) {
					slide->elements << el;
				}
			} else if (t == QLatin1String("p:grpSp")) {
				// A group maps its children's space (chOff/chExt) onto its own place (off/ext).
				const QDomElement xfrm = child(child(e, "p:grpSpPr"), "a:xfrm");
				QTransform g = group;
				if (!xfrm.isNull()) {
					const QDomElement off = child(xfrm, "a:off"), ext = child(xfrm, "a:ext"), chOff = child(xfrm, "a:chOff"), chExt = child(xfrm, "a:chExt");
					const double sx = attr(chExt, "cx").toDouble() > 0 ? attr(ext, "cx").toDouble() / attr(chExt, "cx").toDouble() : 1;
					const double sy = attr(chExt, "cy").toDouble() > 0 ? attr(ext, "cy").toDouble() / attr(chExt, "cy").toDouble() : 1;
					QTransform local;
					local.translate(attr(off, "x").toDouble() / kEmuPerPx, attr(off, "y").toDouble() / kEmuPerPx);
					local.scale(sx, sy);
					local.translate(-attr(chOff, "x").toDouble() / kEmuPerPx, -attr(chOff, "y").toDouble() / kEmuPerPx);
					g = local * group;
				}
				tree(e, relMap, g, slide, depth + 1);
			} else if (t == QLatin1String("p:graphicFrame") || t == QLatin1String("mc:AlternateContent")) {
				++skipped; // tables, charts, SmartArt
			}
		}
	}
};

} // namespace

bool readPptx(const QString &path, Presentation *out, QString *error)
{
	Zip::Archive zip;
	if (!zip.open(path, error)) {
		return false;
	}
	QDomDocument pres;
	if (!pres.setContent(zip.read(QStringLiteral("ppt/presentation.xml"), error))) {
		if (error->isEmpty()) {
			*error = QStringLiteral("Not a PowerPoint presentation (no ppt/presentation.xml)");
		}
		return false;
	}
	Presentation p;
	const QDomElement root = pres.documentElement();
	const QDomElement sz = child(root, "p:sldSz");
	if (!sz.isNull()) {
		p.size = QSize(qRound(attr(sz, "cx").toDouble() / kEmuPerPx), qRound(attr(sz, "cy").toDouble() / kEmuPerPx));
		if (p.size.width() < 100 || p.size.height() < 100) {
			p.size = QSize(1280, 720);
		}
	}
	const QHash<QString, QString> presRels = rels(zip, QStringLiteral("ppt/presentation.xml"));
	Reader reader { zip, p.size, &p.warnings };
	for (QDomElement id = child(child(root, "p:sldIdLst"), "p:sldId"); !id.isNull(); id = id.nextSiblingElement(QStringLiteral("p:sldId"))) {
		const QString part = presRels.value(attr(id, "r:id"));
		QDomDocument dom;
		QString e;
		if (part.isEmpty() || !dom.setContent(zip.read(part, &e))) {
			continue;
		}
		Slide slide;
		const QDomElement cSld = child(dom.documentElement(), "p:cSld");
		const QColor bg = solid(child(child(cSld, "p:bg"), "p:bgPr"));
		if (bg.isValid()) {
			slide.background = bg;
		}
		const QHash<QString, QString> relMap = rels(zip, part);
		reader.tree(child(cSld, "p:spTree"), relMap, QTransform(), &slide, 0);
		// Notes: the body placeholder of the notes slide.
		for (auto it = relMap.cbegin(); it != relMap.cend(); ++it) {
			if (it.value().contains(QLatin1String("notesSlide"))) {
				QDomDocument notes;
				if (notes.setContent(zip.read(it.value(), &e))) {
					QStringList lines;
					const QDomNodeList sps = notes.elementsByTagName(QStringLiteral("p:sp"));
					for (int i = 0; i < sps.size(); ++i) {
						const QDomElement sp = sps.at(i).toElement();
						const QString type = attr(child(child(child(sp, "p:nvSpPr"), "p:nvPr"), "p:ph"), "type");
						if (type == QLatin1String("body")) {
							double d = 0;
							for (const Paragraph &para : reader.paragraphs(child(sp, "p:txBody"), &d)) {
								lines << para.plain();
							}
						}
					}
					slide.notes = lines.join(QLatin1Char('\n')).trimmed();
				}
			}
		}
		p.slides << slide;
	}
	if (p.slides.isEmpty()) {
		*error = QStringLiteral("The presentation has no slides");
		return false;
	}
	if (reader.skipped) {
		p.warnings << QStringLiteral("Tables, charts and SmartArt are not shown (%1)").arg(reader.skipped);
	}
	*out = p;
	return true;
}

// ---- PPTX writing ----------------------------------------------------------------------------

namespace {

QString esc(const QString &s)
{
	QString out = s.toHtmlEscaped();
	out.remove(QChar(0));
	return out;
}

QString hexColor(const QColor &c)
{
	return c.name().mid(1).toUpper();
}

QString fillXml(const QColor &c)
{
	if (!c.isValid()) {
		return QStringLiteral("<a:noFill/>");
	}
	QString s = QStringLiteral("<a:solidFill><a:srgbClr val=\"%1\"").arg(hexColor(c));
	if (c.alpha() < 255) {
		s += QStringLiteral("><a:alpha val=\"%1\"/></a:srgbClr>").arg(qRound(c.alphaF() * 100000));
	} else {
		s += QStringLiteral("/>");
	}
	return s + QStringLiteral("</a:solidFill>");
}

QString xfrm(const Element &e)
{
	const qint64 x = qint64(e.rect.left() * kEmuPerPx), y = qint64(e.rect.top() * kEmuPerPx);
	const qint64 cx = qint64(qMax(1.0, e.rect.width()) * kEmuPerPx), cy = qint64(qMax(1.0, e.rect.height()) * kEmuPerPx);
	return QStringLiteral("<a:xfrm%1><a:off x=\"%2\" y=\"%3\"/><a:ext cx=\"%4\" cy=\"%5\"/></a:xfrm>")
		.arg(e.rotation != 0 ? QStringLiteral(" rot=\"%1\"").arg(qint64(e.rotation * 60000)) : QString())
		.arg(x)
		.arg(y)
		.arg(cx)
		.arg(cy);
}

QString textBody(const Element &e)
{
	QString s = QStringLiteral("<p:txBody><a:bodyPr wrap=\"square\" lIns=\"57150\" tIns=\"57150\" rIns=\"57150\" bIns=\"57150\" rtlCol=\"0\" anchor=\"%1\"><a:noAutofit/></a:bodyPr><a:lstStyle/>")
					.arg(e.valign == 1 ? QStringLiteral("ctr") : e.valign == 2 ? QStringLiteral("b") : QStringLiteral("t"));
	const QList<Paragraph> paras = e.paragraphs.isEmpty() ? QList<Paragraph> { Paragraph() } : e.paragraphs;
	for (const Paragraph &p : paras) {
		const QString algn = p.align == 1 ? QStringLiteral(" algn=\"ctr\"") : p.align == 2 ? QStringLiteral(" algn=\"r\"") : p.align == 3 ? QStringLiteral(" algn=\"just\"") : QString();
		s += QStringLiteral("<a:p><a:pPr%1%2>").arg(algn, p.level ? QStringLiteral(" lvl=\"%1\"").arg(p.level) : QString());
		s += p.bullet ? QStringLiteral("<a:buFont typeface=\"Arial\"/><a:buChar char=\"•\"/>") : QStringLiteral("<a:buNone/>");
		s += QStringLiteral("</a:pPr>");
		for (const Run &r : p.runs) {
			const QStringList lines = r.text.split(QChar::LineSeparator);
			for (int i = 0; i < lines.size(); ++i) {
				if (i > 0) {
					s += QStringLiteral("<a:br/>");
				}
				if (lines[i].isEmpty()) {
					continue;
				}
				s += QStringLiteral("<a:r><a:rPr lang=\"ko-KR\" altLang=\"en-US\" sz=\"%1\"%2%3%4 dirty=\"0\">")
						 .arg(qRound((r.size > 0 ? r.size : e.defaultSize) * 100))
						 .arg(r.bold ? QStringLiteral(" b=\"1\"") : QString(), r.italic ? QStringLiteral(" i=\"1\"") : QString(),
							 r.underline ? QStringLiteral(" u=\"sng\"") : QString());
				s += fillXml(r.color.isValid() ? r.color : e.defaultColor);
				if (!r.font.isEmpty()) {
					s += QStringLiteral("<a:latin typeface=\"%1\"/><a:ea typeface=\"%1\"/>").arg(esc(r.font));
				}
				s += QStringLiteral("</a:rPr><a:t>%1</a:t></a:r>").arg(esc(lines[i]));
			}
		}
		s += QStringLiteral("<a:endParaRPr lang=\"ko-KR\" sz=\"%1\" dirty=\"0\"/></a:p>").arg(qRound(e.defaultSize * 100));
	}
	return s + QStringLiteral("</p:txBody>");
}

const char *kTheme = R"(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<a:theme xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" name="RYTE"><a:themeElements>
<a:clrScheme name="RYTE"><a:dk1><a:srgbClr val="000000"/></a:dk1><a:lt1><a:srgbClr val="FFFFFF"/></a:lt1><a:dk2><a:srgbClr val="44546A"/></a:dk2><a:lt2><a:srgbClr val="E7E6E6"/></a:lt2>
<a:accent1><a:srgbClr val="4472C4"/></a:accent1><a:accent2><a:srgbClr val="ED7D31"/></a:accent2><a:accent3><a:srgbClr val="A5A5A5"/></a:accent3><a:accent4><a:srgbClr val="FFC000"/></a:accent4>
<a:accent5><a:srgbClr val="5B9BD5"/></a:accent5><a:accent6><a:srgbClr val="70AD47"/></a:accent6><a:hlink><a:srgbClr val="0563C1"/></a:hlink><a:folHlink><a:srgbClr val="954F72"/></a:folHlink></a:clrScheme>
<a:fontScheme name="RYTE"><a:majorFont><a:latin typeface="Calibri Light"/><a:ea typeface=""/><a:cs typeface=""/></a:majorFont><a:minorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:minorFont></a:fontScheme>
<a:fmtScheme name="RYTE"><a:fillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:fillStyleLst>
<a:lnStyleLst><a:ln w="6350"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="12700"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln><a:ln w="19050"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln></a:lnStyleLst>
<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>
<a:bgFillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:bgFillStyleLst></a:fmtScheme>
</a:themeElements></a:theme>)";

const char *kNs = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
				  "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\"";

QString emptyTree()
{
	return QStringLiteral("<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/>"
						  "<a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>");
}

} // namespace

QByteArray toPptx(const Presentation &p)
{
	Zip::Writer zip;
	const int n = int(p.slides.size());
	QString types = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
								   "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
								   "<Default Extension=\"xml\" ContentType=\"application/xml\"/><Default Extension=\"png\" ContentType=\"image/png\"/>"
								   "<Default Extension=\"jpeg\" ContentType=\"image/jpeg\"/><Default Extension=\"gif\" ContentType=\"image/gif\"/>"
								   "<Override PartName=\"/ppt/presentation.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml\"/>"
								   "<Override PartName=\"/ppt/slideMasters/slideMaster1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml\"/>"
								   "<Override PartName=\"/ppt/slideLayouts/slideLayout1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml\"/>"
								   "<Override PartName=\"/ppt/theme/theme1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/>"
								   "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>");
	for (int i = 1; i <= n; ++i) {
		types += QStringLiteral("<Override PartName=\"/ppt/slides/slide%1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slide+xml\"/>").arg(i);
	}
	types += QStringLiteral("</Types>");
	zip.add(QStringLiteral("[Content_Types].xml"), types.toUtf8());
	zip.add(QStringLiteral("_rels/.rels"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
						  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"ppt/presentation.xml\"/>"
						  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
						  "</Relationships>"));
	zip.add(QStringLiteral("docProps/core.xml"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
						  "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:creator>RYTE</dc:creator></cp:coreProperties>"));
	const qint64 cx = qint64(p.size.width() * kEmuPerPx), cy = qint64(p.size.height() * kEmuPerPx);
	QString pres = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<p:presentation %1 saveSubsetFonts=\"1\">"
								  "<p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId1\"/></p:sldMasterIdLst><p:sldIdLst>")
					   .arg(QString::fromLatin1(kNs));
	QString presRels = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
									  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster\" Target=\"slideMasters/slideMaster1.xml\"/>"
									  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme\" Target=\"theme/theme1.xml\"/>");
	for (int i = 0; i < n; ++i) {
		pres += QStringLiteral("<p:sldId id=\"%1\" r:id=\"rId%2\"/>").arg(256 + i).arg(i + 10);
		presRels += QStringLiteral("<Relationship Id=\"rId%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slide\" Target=\"slides/slide%2.xml\"/>").arg(i + 10).arg(i + 1);
	}
	pres += QStringLiteral("</p:sldIdLst><p:sldSz cx=\"%1\" cy=\"%2\"/><p:notesSz cx=\"6858000\" cy=\"9144000\"/><p:defaultTextStyle/></p:presentation>").arg(cx).arg(cy);
	presRels += QStringLiteral("</Relationships>");
	zip.add(QStringLiteral("ppt/presentation.xml"), pres.toUtf8());
	zip.add(QStringLiteral("ppt/_rels/presentation.xml.rels"), presRels.toUtf8());
	zip.add(QStringLiteral("ppt/theme/theme1.xml"), QByteArray(kTheme));
	zip.add(QStringLiteral("ppt/slideMasters/slideMaster1.xml"),
		QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<p:sldMaster %1><p:cSld><p:bg><p:bgRef idx=\"1001\"><a:schemeClr val=\"bg1\"/></p:bgRef></p:bg>"
					   "<p:spTree>%2</p:spTree></p:cSld><p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" accent2=\"accent2\" accent3=\"accent3\" "
					   "accent4=\"accent4\" accent5=\"accent5\" accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/><p:sldLayoutIdLst>"
					   "<p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/></p:sldLayoutIdLst><p:txStyles><p:titleStyle/><p:bodyStyle/><p:otherStyle/></p:txStyles></p:sldMaster>")
			.arg(QString::fromLatin1(kNs), emptyTree())
			.toUtf8());
	zip.add(QStringLiteral("ppt/slideMasters/_rels/slideMaster1.xml.rels"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
						  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/>"
						  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme\" Target=\"../theme/theme1.xml\"/></Relationships>"));
	zip.add(QStringLiteral("ppt/slideLayouts/slideLayout1.xml"),
		QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<p:sldLayout %1 type=\"blank\" preserve=\"1\"><p:cSld name=\"Blank\"><p:spTree>%2</p:spTree></p:cSld>"
					   "<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>")
			.arg(QString::fromLatin1(kNs), emptyTree())
			.toUtf8());
	zip.add(QStringLiteral("ppt/slideLayouts/_rels/slideLayout1.xml.rels"),
		QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
						  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster\" Target=\"../slideMasters/slideMaster1.xml\"/></Relationships>"));
	int media = 0;
	for (int i = 0; i < n; ++i) {
		const Slide &s = p.slides[i];
		QString xml = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<p:sld %1><p:cSld>").arg(QString::fromLatin1(kNs));
		if (s.background.isValid() && s.background != QColor(Qt::white)) {
			xml += QStringLiteral("<p:bg><p:bgPr>%1<a:effectLst/></p:bgPr></p:bg>").arg(fillXml(s.background));
		}
		xml += QStringLiteral("<p:spTree>") + emptyTree();
		QString rels = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
									  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/>");
		int id = 2;
		for (const Element &e : s.elements) {
			if (e.kind == Element::Image) {
				QImage img;
				if (!img.loadFromData(e.image)) {
					continue;
				}
				QByteArray data = e.image;
				QString ext = QStringLiteral("png");
				if (data.startsWith("\xFF\xD8")) {
					ext = QStringLiteral("jpeg");
				} else if (!data.startsWith("\x89PNG")) {
					QBuffer b(&data);
					data.clear();
					b.open(QIODevice::WriteOnly);
					img.save(&b, "PNG");
				}
				const QString file = QStringLiteral("image%1.%2").arg(++media).arg(ext);
				zip.add(QStringLiteral("ppt/media/") + file, data, false);
				const QString rid = QStringLiteral("rId%1").arg(100 + media);
				rels += QStringLiteral("<Relationship Id=\"%1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" Target=\"../media/%2\"/>").arg(rid, file);
				xml += QStringLiteral("<p:pic><p:nvPicPr><p:cNvPr id=\"%1\" name=\"Picture %1\"/><p:cNvPicPr><a:picLocks noChangeAspect=\"1\"/></p:cNvPicPr><p:nvPr/></p:nvPicPr>"
									  "<p:blipFill><a:blip r:embed=\"%2\"/><a:stretch><a:fillRect/></a:stretch></p:blipFill><p:spPr>%3<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></p:spPr></p:pic>")
						   .arg(id++)
						   .arg(rid, xfrm(e));
				continue;
			}
			const bool isText = e.kind == Element::Text;
			const QString geom = isText ? QStringLiteral("rect") : e.shape;
			xml += QStringLiteral("<p:sp><p:nvSpPr><p:cNvPr id=\"%1\" name=\"%2 %1\"/><p:cNvSpPr%3/><p:nvPr/></p:nvSpPr><p:spPr>%4<a:prstGeom prst=\"%5\"><a:avLst/></a:prstGeom>%6")
					   .arg(id++)
					   .arg(isText ? QStringLiteral("TextBox") : QStringLiteral("Shape"), isText ? QStringLiteral(" txBox=\"1\"") : QString(), xfrm(e), geom, fillXml(e.fill));
			if (e.line.isValid()) {
				xml += QStringLiteral("<a:ln w=\"%1\">%2</a:ln>").arg(qRound(e.lineWidth * 72 / 96 * 12700)).arg(fillXml(e.line));
			} else {
				xml += QStringLiteral("<a:ln><a:noFill/></a:ln>");
			}
			xml += QStringLiteral("</p:spPr>") + textBody(e) + QStringLiteral("</p:sp>");
		}
		xml += QStringLiteral("</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr>");
		if (s.transition == QLatin1String("fade")) {
			xml += QStringLiteral("<p:transition spd=\"med\"><p:fade/></p:transition>");
		} else if (s.transition == QLatin1String("push")) {
			xml += QStringLiteral("<p:transition spd=\"med\"><p:push dir=\"u\"/></p:transition>");
		} else if (s.transition == QLatin1String("wipe")) {
			xml += QStringLiteral("<p:transition spd=\"med\"><p:wipe dir=\"r\"/></p:transition>");
		}
		xml += QStringLiteral("</p:sld>");
		rels += QStringLiteral("</Relationships>");
		zip.add(QStringLiteral("ppt/slides/slide%1.xml").arg(i + 1), xml.toUtf8());
		zip.add(QStringLiteral("ppt/slides/_rels/slide%1.xml.rels").arg(i + 1), rels.toUtf8());
	}
	return zip.finish();
}

QString toMarkdown(const Presentation &p)
{
	QString out;
	for (int i = 0; i < p.slides.size(); ++i) {
		const Slide &s = p.slides[i];
		QString title;
		QStringList body;
		for (const Element &e : s.elements) {
			if (e.kind == Element::Image) {
				continue;
			}
			if (e.role == QLatin1String("title") && title.isEmpty()) {
				title = e.plain().simplified();
				continue;
			}
			for (const Paragraph &para : e.paragraphs) {
				const QString t = para.plain().trimmed();
				if (!t.isEmpty()) {
					body << QString(para.level * 2, QLatin1Char(' ')) + QStringLiteral("- ") + t;
				}
			}
		}
		out += QStringLiteral("## %1. %2\n\n").arg(i + 1).arg(title.isEmpty() ? QStringLiteral("Slide") : title);
		if (!body.isEmpty()) {
			out += body.join(QLatin1Char('\n')) + QStringLiteral("\n\n");
		}
		if (!s.notes.isEmpty()) {
			out += QStringLiteral("> ") + QString(s.notes).replace(QLatin1Char('\n'), QStringLiteral("\n> ")) + QStringLiteral("\n\n");
		}
	}
	return out;
}

bool open(const QString &path, Presentation *p, bool *nativeSave, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	*nativeSave = suffix == QLatin1String("pptx");
	if (suffix == QLatin1String("pptx") || suffix == QLatin1String("ppsx") || suffix == QLatin1String("potx")) {
		return readPptx(path, p, error);
	}
	if (suffix == QLatin1String("ppt")) {
		QList<Office::Slide> slides;
		if (!Office::readPpt(path, &slides, error)) {
			return false;
		}
		Presentation out;
		for (const Office::Slide &s : slides) {
			Slide slide = makeSlide(QStringLiteral("titleContent"), out.size);
			slide.elements[0].setPlain(s.paragraphs.value(0));
			slide.elements[1].setPlain(s.paragraphs.mid(1).join(QLatin1Char('\n')));
			out.slides << slide;
		}
		out.warnings << QStringLiteral("PowerPoint 97–2003 files are read as text: positions, pictures and formatting are not kept");
		*p = out;
		return true;
	}
	*error = QStringLiteral("RYTE cannot open .%1 presentations").arg(suffix);
	return false;
}

bool save(const QString &path, const Presentation &p, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("pdf")) {
		QPdfWriter pdf(path);
		pdf.setPageSize(QPageSize(QSizeF(p.size.width() * 0.75, p.size.height() * 0.75), QPageSize::Point));
		pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
		pdf.setResolution(96);
		pdf.setCreator(QStringLiteral("RYTE"));
		QPainter painter(&pdf);
		const double scale = pdf.width() / double(p.size.width());
		for (int i = 0; i < p.slides.size(); ++i) {
			if (i > 0) {
				pdf.newPage();
			}
			painter.save();
			painter.scale(scale, scale);
			paint(painter, p.slides[i], p.size);
			painter.restore();
		}
		painter.end();
		return true;
	}
	QByteArray data;
	if (suffix == QLatin1String("pptx")) {
		data = toPptx(p);
	} else if (suffix == QLatin1String("md")) {
		data = toMarkdown(p).toUtf8();
	} else {
		*error = QStringLiteral("RYTE cannot write .%1 files (save as PPTX, PDF or Markdown)").arg(suffix);
		return false;
	}
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

} // namespace Slides
