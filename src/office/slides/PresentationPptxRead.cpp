// Presentations › reading PPTX: slides, positions, text runs, shapes, pictures, groups and notes.
#include "office/slides/Presentation.h"

#include "core/Zip.h"
#include "office/slides/PresentationInternal.h"
#include "office/viewers/OfficeDoc.h"

#include <QDomDocument>
#include <QHash>
#include <QTransform>

#include <cmath>

using namespace Slides::Internal;

namespace Slides {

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

} // namespace Slides
