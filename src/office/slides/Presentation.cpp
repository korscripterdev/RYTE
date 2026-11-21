#include "office/slides/Presentation.h"
#include "office/slides/PresentationInternal.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>

#include <cmath>

using namespace Slides::Internal;

namespace Slides {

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

// ---- PPTX reading ----------------------------------------------------------------------------

// ---- PPTX writing ----------------------------------------------------------------------------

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
