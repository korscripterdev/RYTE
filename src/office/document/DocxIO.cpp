#include "office/document/DocxIO.h"
#include "office/document/DocxIOInternal.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QXmlStreamReader>

#include <functional>

using namespace DocxIO::Internal;

namespace DocxIO {

namespace {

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
