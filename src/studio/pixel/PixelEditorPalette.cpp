// Pixel Studio › the palette.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PhotoOps.h"
#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelEditorParts.h"
#include "studio/pixel/PixelOps.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QMessageBox>
#include <QToolButton>

#include <cmath>
#include <memory>

using namespace PixelParts;

QList<QColor> PixelEditor::defaultPalette()
{
	// Greys, then 12 hues in a dark and a light row.
	QList<QColor> colors;
	for (int i = 0; i < 8; ++i) {
		colors << QColor::fromHsv(0, 0, i * 255 / 7);
	}
	for (int h = 0; h < 12; ++h) {
		colors << QColor::fromHsv(h * 30, 200, 150) << QColor::fromHsv(h * 30, 150, 240);
	}
	return colors;
}

void PixelEditor::setPalette(const QList<QColor> &colors)
{
	while (QLayoutItem *item = m_palette->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	for (int i = 0; i < colors.size(); ++i) {
		auto *swatch = new QToolButton(this);
		swatch->setFixedSize(18, 18);
		swatch->setToolTip(colors.at(i).name());
		swatch->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(255,255,255,40); border-radius: 3px; }").arg(colors.at(i).name()));
		const QColor c = colors.at(i);
		connect(swatch, &QToolButton::clicked, this, [this, c] { setColor(c); });
		m_palette->addWidget(swatch, i / 32, i % 32);
	}
}

void PixelEditor::loadPalette()
{
	const QString path = QFileDialog::getOpenFileName(this, tr("Load Palette"), m_path.isEmpty() ? QDir::homePath() : QFileInfo(m_path).absolutePath(),
		tr("Palettes (*.gpl *.pal *.hex *.txt)"));
	if (path.isEmpty()) {
		return;
	}
	QFile f(path);
	QString error;
	const QList<QColor> colors = f.open(QIODevice::ReadOnly) ? PixelDoc::parsePalette(f.read(1024 * 1024), &error) : QList<QColor>();
	if (colors.isEmpty()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(path).fileName(), error.isEmpty() ? f.errorString() : error));
		return;
	}
	setPalette(colors);
}

void PixelEditor::setColor(const QColor &color)
{
	m_canvas->color = color;
	m_colorButton->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid rgba(255,255,255,60); border-radius: 4px; }").arg(color.name(QColor::HexArgb)));
}
