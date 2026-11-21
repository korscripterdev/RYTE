// Pixel Studio › the Photo menu: filters, tone and colour, curves, gradients, text, image size, crop.
#include "studio/pixel/PixelEditor.h"

#include "studio/pixel/PhotoOps.h"
#include "studio/pixel/PixelDoc.h"
#include "studio/pixel/PixelEditorParts.h"
#include "studio/pixel/PixelOps.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>

#include <cmath>
#include <memory>

using namespace PixelParts;

void PixelEditor::buildPhotoMenu(QToolButton *button)
{
	auto *menu = new QMenu(button);
	button->setMenu(menu);
	const auto item = [this](QMenu *m, const QString &text, std::function<void()> fn) { m->addAction(text, this, std::move(fn)); };
	QMenu *adjust = menu->addMenu(tr("Adjustments"));
	item(adjust, tr("Levels…"), [this] {
		filterDialog(tr("Levels"), { { tr("Input black"), { 0, 254, 0, 0 } }, { tr("Input white"), { 1, 255, 255, 0 } }, { tr("Gamma"), { 0.1, 9.99, 1, 2 } },
									   { tr("Output black"), { 0, 255, 0, 0 } }, { tr("Output white"), { 0, 255, 255, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::levels(img, a, int(v[0]), int(v[1]), v[2], int(v[3]), int(v[4])); });
	});
	item(adjust, tr("Curves…"), [this] { curvesDialog(); });
	item(adjust, tr("Auto Levels"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::autoLevels(img, a); }); });
	item(adjust, tr("Exposure…"), [this] {
		filterDialog(tr("Exposure"), { { tr("Stops"), { -5, 5, 0.5, 2 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::exposure(img, a, v[0]); });
	});
	item(adjust, tr("Hue / Saturation…"), [this] {
		filterDialog(tr("Hue / Saturation"), { { tr("Hue"), { -180, 180, 0, 0 } }, { tr("Saturation"), { -100, 100, 0, 0 } }, { tr("Lightness"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::hueSaturation(img, a, int(v[0]), int(v[1]), int(v[2])); });
	});
	item(adjust, tr("Vibrance…"), [this] {
		filterDialog(tr("Vibrance"), { { tr("Amount"), { -100, 100, 30, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::vibrance(img, a, int(v[0])); });
	});
	item(adjust, tr("Colour Balance…"), [this] {
		filterDialog(tr("Colour Balance"), { { tr("Cyan ↔ Red"), { -100, 100, 0, 0 } }, { tr("Magenta ↔ Green"), { -100, 100, 0, 0 } }, { tr("Yellow ↔ Blue"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::colorBalance(img, a, int(v[0]), int(v[1]), int(v[2])); });
	});
	item(adjust, tr("Temperature / Tint…"), [this] {
		filterDialog(tr("Temperature / Tint"), { { tr("Warmth"), { -100, 100, 20, 0 } }, { tr("Tint"), { -100, 100, 0, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::temperature(img, a, int(v[0]), int(v[1])); });
	});
	item(adjust, tr("Threshold…"), [this] {
		filterDialog(tr("Threshold"), { { tr("Level"), { 0, 255, 128, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::threshold(img, a, int(v[0])); });
	});
	item(adjust, tr("Posterize…"), [this] {
		filterDialog(tr("Posterize"), { { tr("Levels"), { 2, 64, 6, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::posterize(img, a, int(v[0])); });
	});
	item(adjust, tr("Sepia"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::sepia(img, a); }); });
	QMenu *filters = menu->addMenu(tr("Filters"));
	item(filters, tr("Gaussian Blur…"), [this] {
		filterDialog(tr("Gaussian Blur"), { { tr("Radius"), { 0.1, 100, 2, 1 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::gaussianBlur(img, a, v[0]); });
	});
	item(filters, tr("Motion Blur…"), [this] {
		filterDialog(tr("Motion Blur"), { { tr("Angle"), { -180, 180, 0, 0 } }, { tr("Distance"), { 1, 200, 15, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::motionBlur(img, a, v[0], int(v[1])); });
	});
	item(filters, tr("Unsharp Mask…"), [this] {
		filterDialog(tr("Unsharp Mask"), { { tr("Amount"), { 0, 5, 1, 2 } }, { tr("Radius"), { 0.1, 50, 1.5, 1 } }, { tr("Threshold"), { 0, 255, 2, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::unsharpMask(img, a, v[0], v[1], int(v[2])); });
	});
	item(filters, tr("Reduce Noise (Median)…"), [this] {
		filterDialog(tr("Reduce Noise"), { { tr("Radius"), { 1, 8, 1, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::median(img, a, int(v[0])); });
	});
	item(filters, tr("Add Noise…"), [this] {
		filterDialog(tr("Add Noise"), { { tr("Amount"), { 1, 128, 20, 0 } }, { tr("Monochrome (1 = yes)"), { 0, 1, 1, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::addNoise(img, a, int(v[0]), v[1] > 0.5); });
	});
	item(filters, tr("Vignette…"), [this] {
		filterDialog(tr("Vignette"), { { tr("Amount (negative lightens)"), { -1, 1, 0.5, 2 } }, { tr("Clear centre size"), { 0, 1, 0.4, 2 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::vignette(img, a, v[0], v[1]); });
	});
	item(filters, tr("Pixelate…"), [this] {
		filterDialog(tr("Pixelate"), { { tr("Cell size"), { 2, 256, 8, 0 } } }, [](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::pixelate(img, a, int(v[0])); });
	});
	item(filters, tr("Oil Paint…"), [this] {
		filterDialog(tr("Oil Paint"), { { tr("Brush radius"), { 1, 10, 3, 0 } }, { tr("Levels"), { 2, 64, 20, 0 } } },
			[](QImage &img, const QRegion &a, const QList<double> &v) { PhotoOps::oilPaint(img, a, int(v[0]), int(v[1])); });
	});
	item(filters, tr("Emboss"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::emboss(img, a); }); });
	item(filters, tr("Find Edges"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::edges(img, a); }); });
	menu->addSeparator();
	item(menu, tr("Heal Selection (remove a blemish)"), [this] { editLayer([](QImage &img, const QRegion &a) { PhotoOps::heal(img, a); }); });
	item(menu, tr("Gradient…"), [this] { gradientDialog(); });
	item(menu, tr("Text…"), [this] { addText(); });
	menu->addSeparator();
	item(menu, tr("Image Size…"), [this] { imageSize(); });
	item(menu, tr("Crop to Selection"), [this] { cropToSelection(); });
}

void PixelEditor::filterDialog(const QString &title, const QList<QPair<QString, QList<double>>> &params,
	const std::function<void(QImage &, const QRegion &, const QList<double> &)> &apply)
{
	QDialog dialog(this);
	dialog.setWindowTitle(title);
	auto *form = new QFormLayout(&dialog);
	QList<QDoubleSpinBox *> boxes;
	for (const auto &p : params) {
		auto *box = new QDoubleSpinBox(&dialog);
		box->setRange(p.second.value(0), p.second.value(1));
		box->setDecimals(int(p.second.value(3)));
		box->setSingleStep(p.second.value(3) >= 2 ? 0.05 : p.second.value(3) >= 1 ? 0.5 : 1);
		box->setValue(p.second.value(2));
		box->setMinimumWidth(120);
		form->addRow(p.first, box);
		boxes << box;
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [boxes, apply](QImage &img, const QRegion &area) {
		QList<double> v;
		for (QDoubleSpinBox *b : boxes) v << b->value();
		apply(img, area, v);
	}, [] {});
}

void PixelEditor::curvesDialog()
{
	// Three movable points (shadows, midtones, highlights) on the curve.
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Curves"));
	auto *form = new QFormLayout(&dialog);
	const auto box = [&](const QString &label, int value) {
		auto *b = new QSpinBox(&dialog);
		b->setRange(0, 255);
		b->setValue(value);
		form->addRow(label, b);
		return b;
	};
	QSpinBox *shadows = box(tr("Shadows (64 →)"), 64);
	QSpinBox *mid = box(tr("Midtones (128 →)"), 128);
	QSpinBox *highlights = box(tr("Highlights (192 →)"), 192);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	previewDialog(dialog, [=](QImage &img, const QRegion &area) {
		PhotoOps::curves(img, area, { QPointF(0, 0), QPointF(64, shadows->value()), QPointF(128, mid->value()), QPointF(192, highlights->value()), QPointF(255, 255) });
	}, [] {});
}

void PixelEditor::gradientDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Gradient"));
	auto *form = new QFormLayout(&dialog);
	auto colors = std::make_shared<QPair<QColor, QColor>>(m_canvas->color, QColor(255, 255, 255, 0));
	auto *fromButton = new QPushButton(tr("Start colour…"), &dialog);
	auto *toButton = new QPushButton(tr("End colour…"), &dialog);
	auto *angle = new QDoubleSpinBox(&dialog);
	angle->setRange(-360, 360);
	angle->setValue(90);
	angle->setSuffix(QStringLiteral("°"));
	auto *radial = new QCheckBox(tr("Radial (from the centre)"), &dialog);
	form->addRow(fromButton);
	form->addRow(toButton);
	form->addRow(tr("Angle"), angle);
	form->addRow(radial);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(fromButton, &QPushButton::clicked, &dialog, [this, colors, angle] {
		const QColor c = QColorDialog::getColor(colors->first, this, tr("Start colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			colors->first = c;
			emit angle->valueChanged(angle->value()); // refreshes the preview
		}
	});
	connect(toButton, &QPushButton::clicked, &dialog, [this, colors, angle] {
		const QColor c = QColorDialog::getColor(colors->second, this, tr("End colour"), QColorDialog::ShowAlphaChannel);
		if (c.isValid()) {
			colors->second = c;
			emit angle->valueChanged(angle->value());
		}
	});
	previewDialog(dialog, [=](QImage &img, const QRegion &area) { PhotoOps::gradient(img, area, colors->first, colors->second, angle->value(), radial->isChecked()); }, [] {});
}

void PixelEditor::addText()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Text"));
	auto *form = new QFormLayout(&dialog);
	auto *text = new QLineEdit(&dialog);
	text->setPlaceholderText(tr("Text"));
	auto *size = new QSpinBox(&dialog);
	size->setRange(4, 2000);
	size->setValue(qMax(12, m_doc.height / 10));
	size->setSuffix(tr(" px"));
	auto *bold = new QCheckBox(tr("Bold"), &dialog);
	auto *shadow = new QCheckBox(tr("Shadow"), &dialog);
	auto *family = new QComboBox(&dialog);
	family->setEditable(true);
	family->addItems({ font().family(), QStringLiteral("Arial"), QStringLiteral("Georgia"), QStringLiteral("Courier New"), QStringLiteral("Malgun Gothic"),
		QStringLiteral("Apple SD Gothic Neo"), QStringLiteral("Noto Sans CJK KR") });
	form->addRow(tr("Text"), text);
	form->addRow(tr("Font"), family);
	form->addRow(tr("Size"), size);
	form->addRow(bold);
	form->addRow(shadow);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted || text->text().isEmpty()) {
		return;
	}
	QFont f(family->currentText());
	f.setPixelSize(size->value());
	f.setBold(bold->isChecked());
	const QImage rendered = PhotoOps::renderText(text->text(), f, m_canvas->color, shadow->isChecked());
	// On a new layer of its own, at the selection's corner or the middle of the canvas.
	const QRect sel = m_canvas->selection.boundingRect();
	const QPoint at = sel.isEmpty() ? QPoint((m_doc.width - rendered.width()) / 2, (m_doc.height - rendered.height()) / 2) : sel.topLeft();
	const int frame = m_frame, layer = m_layer;
	const QString name = tr("Text: %1").arg(text->text().left(20));
	editDoc([&](PixelDoc::Document &d) {
		if (!PixelDoc::addLayer(d, layer, name)) {
			return false;
		}
		PixelOps::stamp(d.frames[frame][layer + 1], rendered, at);
		return true;
	}, frame, layer + 1);
}

void PixelEditor::imageSize()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Image Size"));
	auto *form = new QFormLayout(&dialog);
	auto *w = new QSpinBox(&dialog);
	auto *h = new QSpinBox(&dialog);
	w->setRange(1, PixelDoc::kMaxSide);
	h->setRange(1, PixelDoc::kMaxSide);
	w->setValue(m_doc.width);
	h->setValue(m_doc.height);
	w->setSuffix(tr(" px"));
	h->setSuffix(tr(" px"));
	auto *keep = new QCheckBox(tr("Keep proportions"), &dialog);
	keep->setChecked(true);
	auto *smooth = new QCheckBox(tr("Smooth (photos); off keeps pixel art sharp"), &dialog);
	smooth->setChecked(m_doc.width > 256 || m_doc.height > 256);
	form->addRow(tr("Width"), w);
	form->addRow(tr("Height"), h);
	form->addRow(keep);
	form->addRow(smooth);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	const double ratio = double(m_doc.height) / qMax(1, m_doc.width);
	connect(w, &QSpinBox::valueChanged, &dialog, [=](int v) {
		if (keep->isChecked()) {
			const QSignalBlocker b(h);
			h->setValue(qMax(1, int(std::lround(v * ratio))));
		}
	});
	connect(h, &QSpinBox::valueChanged, &dialog, [=](int v) {
		if (keep->isChecked()) {
			const QSignalBlocker b(w);
			w->setValue(qMax(1, int(std::lround(v / ratio))));
		}
	});
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const int nw = w->value(), nh = h->value();
	const bool sm = smooth->isChecked();
	if (!PixelDoc::fitsBudget(nw, nh, int(m_doc.layers.size()), int(m_doc.frames.size()))) {
		QMessageBox::information(this, tr("Pixel Studio"), tr("That size does not fit the memory limit for this many layers and frames."));
		return;
	}
	editDoc([=](PixelDoc::Document &d) {
		for (auto &frame : d.frames) {
			for (QImage &img : frame) {
				img = PhotoOps::resized(img, nw, nh, sm);
			}
		}
		d.width = nw;
		d.height = nh;
		return true;
	}, m_frame, m_layer);
	m_canvas->setSelection(QRegion());
}

void PixelEditor::cropToSelection()
{
	const QRect r = m_canvas->selection.boundingRect().intersected(QRect(0, 0, m_doc.width, m_doc.height));
	if (r.isEmpty()) {
		m_status->setText(tr("Select the part to keep first"));
		return;
	}
	editDoc([r](PixelDoc::Document &d) {
		for (auto &frame : d.frames) {
			for (QImage &img : frame) {
				img = img.copy(r);
			}
		}
		d.width = r.width();
		d.height = r.height();
		return true;
	}, m_frame, m_layer);
	m_canvas->setSelection(QRegion());
}
