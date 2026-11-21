#pragma once

#include <QString>
#include <QStringList>

class QTextDocument;

// Word documents for the document editor: DOCX into a QTextDocument and back, keeping what both
// sides can express — paragraph styles (Title, Heading 1–6, Quote), alignment, indents, spacing,
// page breaks, bulleted and numbered lists (nine levels), bold / italic / underline / strike,
// font, size, colour, highlight, superscript / subscript, links, tables (column and row spans,
// cell colours) and pictures. Other formats come in through Office::TextDocument (HWP, HWPX,
// DOC) or Qt (HTML, Markdown, text).
namespace DocxIO {

bool load(const QString &path, QTextDocument *doc, QStringList *warnings, QString *error);
bool save(const QTextDocument &doc, const QString &path, QString *error);
QByteArray toDocx(const QTextDocument &doc);

// Any supported file into the editor: .docx, .doc, .hwp, .hwpx, .odt (text only), .html, .md,
// .txt, .rtf (text only). `editable` is false for nothing; `nativeSave` says whether saving can
// write the same file back (DOCX, HTML, Markdown, text) or needs Save As.
bool open(const QString &path, QTextDocument *doc, QStringList *warnings, bool *nativeSave, QString *error);
// By extension: .docx, .odt, .html/.htm, .md, .txt, .pdf.
bool saveAs(const QTextDocument &doc, const QString &path, QString *error);

// Paragraph styles the editor offers, by id: normal, title, h1…h6, quote, code.
QStringList styleIds();
void applyStyle(QTextDocument *doc, int position, const QString &styleId); // on the block at `position`
QString styleOf(const QTextDocument *doc, int position);

} // namespace DocxIO
