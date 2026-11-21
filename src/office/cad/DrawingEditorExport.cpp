// CAD editor › export to DXF, DWG, SVG, PNG and PDF.
#include "office/cad/DrawingEditor.h"

#include "core/Settings.h"
#include "office/cad/DrawingEditorParts.h"
#include "office/common/EditorKit.h"

#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPdfWriter>
#include <QSvgGenerator>

#include <algorithm>
#include <cmath>
#include <functional>

using Dxf::Entity;
using namespace CadParts;

void DrawingEditor::exportAs()
{
	QString filter;
	const QString path = EditorKit::saveFileName(this, tr("Export Drawing"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".svg"),
		tr("SVG (*.svg);;PNG (*.png);;PDF (*.pdf);;DXF R12 (*.dxf);;DWG (*.dwg)"), &filter);
	if (path.isEmpty()) {
		return;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	QString error;
	if (suffix == QLatin1String("dxf") || suffix == QLatin1String("dwg")) {
		if (!Dxf::save(path, m_drawing, &error, converterPath())) EditorKit::showError(this, tr("Export"), error);
		return;
	}
	Dxf::updateBounds(m_drawing);
	const QRectF b = m_drawing.bounds.isValid() ? m_drawing.bounds.adjusted(-1, -1, 1, 1) : QRectF(0, 0, 100, 100);
	const double scale = 2000.0 / qMax(b.width(), b.height());
	const QSize size(qMax(1, int(b.width() * scale)), qMax(1, int(b.height() * scale)));
	const auto draw = [&](QPainter &p, const QSize &out) {
		const double s = qMin(out.width() / b.width(), out.height() / b.height());
		p.translate(0, out.height());
		p.scale(s, -s);
		p.translate(-b.left(), -b.top());
		Dxf::paint(p, m_drawing, m_canvas->hidden, Qt::black, 1.0 / s);
	};
	if (suffix == QLatin1String("svg")) {
		QSvgGenerator gen;
		gen.setFileName(path);
		gen.setSize(size);
		gen.setViewBox(QRect(QPoint(0, 0), size));
		gen.setTitle(QFileInfo(m_path).fileName());
		QPainter p(&gen);
		draw(p, size);
	} else if (suffix == QLatin1String("pdf")) {
		QPdfWriter pdf(path);
		pdf.setPageSize(QPageSize(QPageSize::A3));
		pdf.setPageOrientation(b.width() > b.height() ? QPageLayout::Landscape : QPageLayout::Portrait);
		QPainter p(&pdf);
		draw(p, QSize(pdf.width(), pdf.height()));
	} else {
		QImage img(size, QImage::Format_ARGB32);
		img.fill(Qt::white);
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing);
		draw(p, size);
		p.end();
		img.save(path);
	}
}
