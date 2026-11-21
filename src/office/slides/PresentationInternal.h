#pragma once

// Presentation's helpers shared by its files (units, text boxes of the layouts).
#include "office/slides/Presentation.h"

#include "core/Zip.h"
#include "office/viewers/OfficeDoc.h"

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

namespace Slides::Internal {

constexpr double kEmuPerPx = 9525.0; // 914400 EMU per inch, 96 px per inch

inline Element textBox(const QRectF &r, const QString &text, double size, bool bold, int align, const QString &role, bool bullets = false)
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

} // namespace Slides::Internal
