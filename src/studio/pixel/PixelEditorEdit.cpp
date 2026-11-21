// Pixel Studio › the clipboard, colour adjustments, free transform and the canvas size.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PhotoOps.h"
#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelEditorParts.h"
#include "studio/pixel/PixelOps.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QMessageBox>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>

#include <cmath>
#include <memory>

using namespace PixelParts;

void PixelEditor::copySelection(bool cut)
{
	QGuiApplication::clipboard()->setImage(PixelOps::extract(m_doc.frames.at(m_frame).at(m_layer), workArea()));
	if (cut) {
		editLayer([](QImage &img, const QRegion &area) { PixelOps::clear(img, area); });
	}
}

void PixelEditor::paste()
{
	QImage image = QGuiApplication::clipboard()->image();
	if (image.isNull()) {
		return;
	}
	image = image.convertToFormat(QImage::Format_ARGB32);
	// Larger than the canvas: only the top-left part fits; say so instead of growing the canvas silently.
	if (image.width() > m_doc.width || image.height() > m_doc.height) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("The pasted picture (%1×%2) is larger than the canvas; only the part that fits is pasted. Use Edit › Canvas Size… first to keep all of it.")
			.arg(image.width()).arg(image.height()));
		image = image.copy(0, 0, qMin(image.width(), m_doc.width), qMin(image.height(), m_doc.height));
	}
	const QPoint at = m_canvas->selection.isEmpty() ? QPoint() : m_canvas->selection.boundingRect().topLeft();
	if (editDoc([&](PixelDoc::Document &d) { return PixelOps::stamp(d.frames[m_frame][m_layer], image, at), true; }, m_frame, m_layer)) {
		// Ready to drag into place.
		m_canvas->setSelection(QRect(at, image.size()));
		m_moveButton->click();
	}
}

void PixelEditor::previewDialog(QDialog &dialog, const std::function<void(QImage &, const QRegion &)> &apply, const std::function<void()> &wire)
{
	// Live preview on the canvas; Cancel puts the picture back, OK makes it one undo step.
	const PixelDoc::Document before = m_doc;
	const QRegion area = workArea();
	const auto preview = [this, before, area, apply] {
		m_doc = before;
		apply(m_doc.frames[m_frame][m_layer], area);
		m_canvas->update();
	};
	wire();
	for (QObject *child : dialog.children()) {
		if (auto *spin = qobject_cast<QAbstractSpinBox *>(child)) {
			connect(spin, &QAbstractSpinBox::editingFinished, &dialog, preview);
		}
		if (auto *sliderBox = qobject_cast<QSpinBox *>(child)) {
			connect(sliderBox, &QSpinBox::valueChanged, &dialog, preview);
		}
		if (auto *box = qobject_cast<QDoubleSpinBox *>(child)) {
			connect(box, &QDoubleSpinBox::valueChanged, &dialog, preview);
		}
		if (auto *slider = qobject_cast<QSlider *>(child)) {
			connect(slider, &QSlider::valueChanged, &dialog, preview);
		}
		if (auto *check = qobject_cast<QCheckBox *>(child)) {
			connect(check, &QCheckBox::toggled, &dialog, preview);
		}
	}
	const bool accepted = dialog.exec() == QDialog::Accepted;
	m_doc = before;
	m_canvas->update();
	if (accepted) {
		editLayer(apply);
	}
}

void PixelEditor::adjustDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Adjust Colours"));
	auto *form = new QFormLayout(&dialog);
	const auto slider = [&](const QString &label) {
		auto *s = new QSlider(Qt::Horizontal, &dialog);
		s->setRange(-100, 100);
		s->setMinimumWidth(220);
		form->addRow(label, s);
		return s;
	};
	QSlider *brightness = slider(tr("Brightness"));
	QSlider *contrast = slider(tr("Contrast"));
	QSlider *saturation = slider(tr("Saturation"));
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [=](QImage &img, const QRegion &area) { PixelOps::adjust(img, area, brightness->value(), contrast->value(), saturation->value()); }, [] {});
}

void PixelEditor::transformDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Transform"));
	auto *form = new QFormLayout(&dialog);
	auto *scale = new QDoubleSpinBox(&dialog);
	scale->setRange(1, 2000);
	scale->setValue(100);
	scale->setSuffix(QStringLiteral(" %"));
	auto *angle = new QDoubleSpinBox(&dialog);
	angle->setRange(-360, 360);
	angle->setSuffix(QStringLiteral("°"));
	auto *smooth = new QCheckBox(tr("Smooth (blends pixels; off keeps pixel art sharp)"), &dialog);
	form->addRow(tr("Scale"), scale);
	form->addRow(tr("Rotation"), angle);
	form->addRow(smooth);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QRect landed;
	previewDialog(dialog, [=, &landed](QImage &img, const QRegion &area) {
		landed = PixelOps::transform(img, area, scale->value() / 100.0, angle->value(), smooth->isChecked());
	}, [] {});
	// The selection follows the moved pixels.
	if (!m_canvas->selection.isEmpty() && landed.isValid()) {
		m_canvas->setSelection(landed);
	}
}

void PixelEditor::canvasSize()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Canvas Size"));
	auto *form = new QFormLayout(&dialog);
	auto *w = new QSpinBox(&dialog);
	auto *h = new QSpinBox(&dialog);
	w->setRange(1, PixelDoc::kMaxSide);
	h->setRange(1, PixelDoc::kMaxSide);
	w->setValue(m_doc.width);
	h->setValue(m_doc.height);
	auto *centre = new QCheckBox(tr("Keep the picture centred (else at the top-left)"), &dialog);
	form->addRow(tr("Width"), w);
	form->addRow(tr("Height"), h);
	form->addRow(centre);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted || (w->value() == m_doc.width && h->value() == m_doc.height)) {
		return;
	}
	if (!editDoc([&](PixelDoc::Document &d) { return PixelDoc::resizeCanvas(d, w->value(), h->value(), centre->isChecked()); }, m_frame, m_layer)) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("That size does not fit with this many layers and frames (up to %1 pixels in all).").arg(PixelDoc::kMaxPixels));
	}
}
