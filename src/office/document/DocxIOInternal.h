#pragma once

// DocxIO's helpers shared by the reader and the writer: units, XML access, run and paragraph
// properties.
#include "office/document/DocxIO.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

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

namespace DocxIO::Internal {

constexpr int kStyleProperty = QTextFormat::UserProperty + 41; // the editor's paragraph style id

inline double twipsToPx(double twips)
{
	return twips / 15.0; // 1440 twips per inch, 96 px per inch
}
inline int pxToTwips(double px)
{
	return int(px * 15.0 + 0.5);
}

inline QString attr(const QDomElement &e, const char *name)
{
	return e.attribute(QString::fromLatin1(name));
}

inline QDomElement child(const QDomElement &e, const char *name)
{
	return e.firstChildElement(QString::fromLatin1(name));
}

inline bool flagOn(const QDomElement &e)
{
	if (e.isNull()) {
		return false;
	}
	const QString v = attr(e, "w:val");
	return v.isEmpty() || (v != QLatin1String("0") && v != QLatin1String("false") && v != QLatin1String("none"));
}

inline QColor highlightColor(const QString &name)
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

inline QColor hexColor(const QString &v)
{
	if (v.size() == 6 && v != QLatin1String("auto")) {
		const QColor c(QLatin1Char('#') + v);
		return c.isValid() ? c : QColor();
	}
	return QColor();
}

// Run properties from a w:rPr onto a char format.
inline void applyRunProps(const QDomElement &rPr, QTextCharFormat &f)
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

inline void applyParaProps(const QDomElement &pPr, QTextBlockFormat &f)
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

} // namespace DocxIO::Internal
