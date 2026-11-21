// Presentations › writing PPTX (master, layout, theme, slides, pictures).
#include "office/slides/Presentation.h"

#include "core/Zip.h"
#include "office/slides/PresentationInternal.h"
#include "office/viewers/OfficeDoc.h"

#include <QBuffer>

#include <cmath>

using namespace Slides::Internal;

namespace Slides {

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

} // namespace Slides
