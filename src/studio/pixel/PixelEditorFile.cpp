// Pixel Studio › opening, saving (PNG, .rypix), GIF export and the AI's view of the picture.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PhotoOps.h"
#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelEditorParts.h"
#include "studio/pixel/PixelOps.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUndoStack>

#include <cmath>
#include <memory>

using namespace PixelParts;

void PixelEditor::exportGif()
{
	const QString base = m_path.isEmpty() ? QDir::homePath() + QStringLiteral("/animation") : QFileInfo(m_path).absolutePath() + QLatin1Char('/') + QFileInfo(m_path).completeBaseName();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export GIF"), base + QStringLiteral(".gif"), tr("GIF image (*.gif)"));
	if (path.isEmpty()) {
		return;
	}
	bool reduced = false;
	const QByteArray gif = PixelDoc::toGif(m_doc, &reduced);
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(gif) != gif.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return;
	}
	if (reduced) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("A GIF frame holds at most 255 colours, so some colours were merged. Half-transparent pixels became either solid or clear."));
	}
}

QString PixelEditor::aiContext() const
{
	// The most used colours, so the AI can talk about the palette.
	QHash<QRgb, int> counts;
	const QImage img = PixelDoc::composite(m_doc, m_frame);
	for (int y = 0; y < img.height(); ++y) {
		for (int x = 0; x < img.width(); ++x) {
			const QRgb p = img.pixel(x, y);
			if (qAlpha(p) > 0) {
				++counts[p];
			}
		}
	}
	QList<QPair<int, QRgb>> sorted;
	for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
		sorted << qMakePair(it.value(), it.key());
	}
	std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	QJsonArray colors;
	for (int i = 0; i < qMin(32, int(sorted.size())); ++i) {
		colors.append(QJsonObject { { QStringLiteral("color"), QColor::fromRgba(sorted.at(i).second).name(QColor::HexArgb) }, { QStringLiteral("pixels"), sorted.at(i).first } });
	}
	return QString::fromUtf8(QJsonDocument(QJsonObject { { QStringLiteral("editor"), QStringLiteral("Pixel Studio") }, { QStringLiteral("file"), m_path },
													  { QStringLiteral("width"), img.width() }, { QStringLiteral("height"), img.height() },
													  { QStringLiteral("currentColor"), m_canvas->color.name(QColor::HexArgb) }, { QStringLiteral("colorsInUse"), colors },
													  { QStringLiteral("layers"), int(m_doc.layers.size()) }, { QStringLiteral("frames"), int(m_doc.frames.size()) },
													  { QStringLiteral("currentFrame"), m_frame + 1 } })
							 .toJson(QJsonDocument::Compact));
}

void PixelEditor::reload()
{
	PixelDoc::Document doc;
	if (QFileInfo(m_path).suffix().compare(QLatin1String("rypix"), Qt::CaseInsensitive) == 0) {
		QFile f(m_path);
		QString error;
		// Each pixel is at most a few bytes of base64 PNG: a bigger file can't be within the pixel budget.
		if (f.size() > 512LL * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), f.isOpen() ? tr("the file is too large") : f.errorString()));
			return;
		}
		if (!PixelDoc::fromJson(f.readAll(), &doc, &error)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), error));
			return;
		}
	} else if (QImageReader(m_path).imageCount() > 1) {
		// An animation (GIF, animated WebP…): one frame each.
		QString error;
		if (!PixelDoc::fromAnimation(m_path, &doc, &error)) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), error));
			return;
		}
		doc.layers[0].name = tr("Layer %1").arg(1);
	} else {
		QImageReader reader(m_path);
		// Pixel art is small; a huge image would make every stroke copy megabytes.
		if (reader.size().width() * qint64(reader.size().height()) > 4096 * 4096) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("%1 is too large for Pixel Studio (up to 4096×4096).").arg(QFileInfo(m_path).fileName()));
			return;
		}
		const QImage image = reader.read();
		if (image.isNull()) {
			QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not read %1: %2").arg(QFileInfo(m_path).fileName(), reader.errorString()));
			return;
		}
		doc = PixelDoc::fromImage(image);
		doc.layers[0].name = tr("Layer %1").arg(1);
	}
	m_doc = doc;
	m_undo->clear();
	setCurrent(0, int(m_doc.layers.size()) - 1);
}

bool PixelEditor::save()
{
	if (m_path.isEmpty()) {
		// An absolute starting folder: an app started from the Finder works in "/", which can't be written.
		const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
		const bool layered = m_doc.layers.size() > 1 || m_doc.frames.size() > 1;
		QString path = QFileDialog::getSaveFileName(this, tr("Save Pixel Art"),
			QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(layered ? QStringLiteral("pixel-art.rypix") : QStringLiteral("pixel-art.png")),
			tr("PNG image (*.png)") + QStringLiteral(";;") + tr("Pixel Studio, layers and frames (*.rypix)") + QStringLiteral(";;") + tr("GIF image (*.gif)"));
		if (path.isEmpty()) {
			return false;
		}
		if (QFileInfo(path).suffix().isEmpty()) {
			path += layered ? QStringLiteral(".rypix") : QStringLiteral(".png");
		}
		return saveAs(path);
	}
	return saveAs(m_path);
}

bool PixelEditor::saveAs(const QString &target)
{
	QString path = target;
	const bool layered = m_doc.layers.size() > 1 || m_doc.frames.size() > 1;
	bool rypix = QFileInfo(path).suffix().compare(QLatin1String("rypix"), Qt::CaseInsensitive) == 0;
	const bool gif = QFileInfo(path).suffix().compare(QLatin1String("gif"), Qt::CaseInsensitive) == 0;
	// A GIF keeps every frame but flattens the layers; a PNG keeps one flattened frame. Never drop
	// layers or frames without asking.
	const bool loses = gif ? m_doc.layers.size() > 1 : layered;
	if (!rypix && loses) {
		QMessageBox box(QMessageBox::Warning, tr("Pixel Studio"),
			gif ? tr("A GIF keeps every frame but merges the visible layers into one. Save the layers as a .rypix file instead?")
				: tr("A PNG keeps only the visible layers of frame %1, flattened. Save the layers and frames as a .rypix file instead?").arg(m_frame + 1),
			QMessageBox::NoButton, this);
		QPushButton *keep = box.addButton(tr("Save as .rypix"), QMessageBox::AcceptRole);
		QPushButton *flatten = box.addButton(gif ? tr("Merge Layers into GIF") : tr("Flatten to PNG"), QMessageBox::DestructiveRole);
		box.addButton(QMessageBox::Cancel);
		box.exec();
		if (box.clickedButton() == keep) {
			path = QFileInfo(path).absolutePath() + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".rypix");
			rypix = true;
		} else if (box.clickedButton() != flatten) {
			return false;
		}
	}
	QString error;
	if (rypix) {
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(PixelDoc::toJson(m_doc)) < 0 || !f.commit()) {
			error = f.errorString();
		}
	} else if (gif) {
		const QByteArray data = PixelDoc::toGif(m_doc);
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
			error = f.errorString();
		}
	} else {
		QImageWriter writer(path, "png");
		if (!writer.write(PixelDoc::composite(m_doc, layered ? m_frame : 0))) {
			error = writer.errorString();
		}
	}
	if (!error.isEmpty()) {
		QMessageBox::warning(this, tr("Pixel Studio"), tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), error));
		return false;
	}
	m_path = path;
	m_undo->setClean();
	emit titleChanged();
	return true;
}
