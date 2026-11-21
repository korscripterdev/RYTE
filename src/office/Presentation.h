#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

class QPainter;
class QTextDocument;

// Presentations for the slide editor: slides of text boxes, shapes and pictures on a 1280 × 720
// canvas (16:9; 4:3 files keep their own size), with backgrounds, speaker notes and transitions.
// PPTX is read (positions, text formatting, shapes, pictures, notes) and written; PPT (97–2003)
// is read as text.
namespace Slides {

struct Run {
	QString text;
	bool bold = false, italic = false, underline = false;
	double size = 0; // points; 0 = the element's default
	QColor color;	 // invalid = default
	QString font;
};

struct Paragraph {
	QList<Run> runs;
	int align = 0; // 0 left, 1 centre, 2 right, 3 justify
	bool bullet = false;
	int level = 0;
	QString plain() const;
};

struct Element {
	enum Kind { Text, Shape, Image } kind = Text;
	QString shape = QStringLiteral("rect"); // rect, roundRect, ellipse, triangle, rightArrow, star5, line, diamond, hexagon
	QRectF rect { 80, 80, 400, 100 };		// slide pixels
	double rotation = 0;
	QColor fill;  // invalid = none
	QColor line;  // invalid = none
	double lineWidth = 1.5;
	QList<Paragraph> paragraphs;
	int valign = 0;			 // 0 top, 1 middle, 2 bottom
	double defaultSize = 24; // points
	QColor defaultColor = QColor(0x1f, 0x1f, 0x1f);
	QByteArray image; // encoded (PNG, JPEG…)
	QString role;	  // "title", "body" or empty
	QString plain() const;
	void setPlain(const QString &text); // keeps the formatting of the first run
};

struct Slide {
	QList<Element> elements; // back to front
	QColor background = Qt::white;
	QString notes;
	QString transition = QStringLiteral("none"); // none, fade, push, wipe
};

struct Presentation {
	QSize size { 1280, 720 };
	QList<Slide> slides;
	QStringList warnings;
};

// Layouts for new slides: title, titleContent, sectionHeader, twoContent, blank.
QStringList layoutIds();
Slide makeSlide(const QString &layout, const QSize &size);
Presentation makeNew();

// Colour themes applied to every slide: background, title and text colours.
struct Theme {
	QString id;
	QColor background, title, text, accent;
};
QList<Theme> themes();
void applyTheme(Presentation &p, const Theme &theme);

// Drawing: the slide in slide pixels (the caller scales the painter).
void paint(QPainter &p, const Slide &slide, const QSize &size, int hideElement = -1);
QImage render(const Slide &slide, const QSize &size, int width);
// The text of an element as a QTextDocument (for drawing and the editor), and back.
void toTextDocument(const Element &e, QTextDocument *doc);
QList<Paragraph> fromTextDocument(const QTextDocument &doc, const Element &e);
QPainterPath shapePath(const QString &shape, const QRectF &r);

bool readPptx(const QString &path, Presentation *p, QString *error);
QByteArray toPptx(const Presentation &p);
bool open(const QString &path, Presentation *p, bool *nativeSave, QString *error);
// .pptx, .pdf (one page per slide), .md (outline with notes).
bool save(const QString &path, const Presentation &p, QString *error);
QString toMarkdown(const Presentation &p);

} // namespace Slides
