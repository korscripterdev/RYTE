#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Reading office files for the Designer Studio's document viewer: Word (.docx), Hancom
// (.hwpx, and .hwp 5.x when not encrypted), Excel (.xlsx) and PowerPoint (.pptx). Text,
// headings, bold / italic / underline, lists and tables are kept; layout, images and
// fonts are not. Editing lives in DocumentEditor, SheetEditor and SlideEditor (office/), which
// read these models or the files directly and save DOCX, XLSX and PPTX.
namespace Office {

struct Run {
	QString text;
	bool bold = false;
	bool italic = false;
	bool underline = false;
};

struct Paragraph {
	int heading = 0; // 1–6, 0 = body text
	bool listItem = false;
	QList<Run> runs;
	QString plain() const;
};

struct Block {
	bool isTable = false;
	Paragraph paragraph;
	QList<QStringList> rows; // a table's cells as text
};

struct TextDocument {
	QString title;
	QList<Block> blocks;
	QStringList warnings; // what was left out
};

bool readDocx(const QString &path, TextDocument *doc, QString *error);
bool readHwpx(const QString &path, TextDocument *doc, QString *error);
bool readHwp(const QString &path, TextDocument *doc, QString *error);
// Word 97–2003 (.doc): text and tables (formatting is not read).
bool readDoc(const QString &path, TextDocument *doc, QString *error);
QString toHtml(const TextDocument &doc);
QString toMarkdown(const TextDocument &doc);

struct Sheet {
	QString name;
	QList<QStringList> rows;
	bool truncated = false;
};
bool readXlsx(const QString &path, QList<Sheet> *sheets, QString *error);
// Excel 97–2003 (.xls, BIFF8): values and the last results of formulas.
bool readXls(const QString &path, QList<Sheet> *sheets, QString *error);
QString toCsv(const Sheet &sheet);

struct Slide {
	QStringList paragraphs;
};
bool readPptx(const QString &path, QList<Slide> *slides, QString *error);
// PowerPoint 97–2003 (.ppt): the text of each slide.
bool readPpt(const QString &path, QList<Slide> *slides, QString *error);
QString slidesToMarkdown(const QList<Slide> &slides);

// The OLE compound file container of .hwp, .doc, .xls…: its streams by path ("BodyText/Section0").
class CompoundFile
{
public:
	bool open(const QByteArray &data, QString *error);
	QStringList streams() const;
	QByteArray stream(const QString &path) const;

private:
	struct Entry {
		QString name;
		int type = 0;
		quint32 left = 0xffffffff, right = 0xffffffff, child = 0xffffffff;
		quint32 start = 0;
		quint64 size = 0;
	};
	QByteArray chain(quint32 start, quint64 size, bool mini) const;
	void walk(quint32 index, const QString &prefix, int depth);
	QByteArray m_data;
	int m_sectorSize = 512;
	int m_miniSize = 64;
	quint32 m_cutoff = 4096;
	QList<quint32> m_fat;
	QList<quint32> m_miniFat;
	QByteArray m_ministream;
	QList<Entry> m_entries;
	QHash<QString, int> m_paths;
};

} // namespace Office
