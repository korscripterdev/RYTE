// Audio editor › effects with a preview, the parametric EQ and the tone generator.
#include "media/audio/AudioEditor.h"

#include "media/audio/AudioEditorParts.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

void AudioEditor::process(const QString &label, const std::function<void(Buffer &, Range)> &fn)
{
	edit(label, [fn](Buffer &b, Range &r) {
		const Range target = r.length() > 0 ? r : Range { 0, b.frames() };
		const qint64 before = b.frames();
		fn(b, target);
		// Effects that change the length (speed, stretch) keep the selection on the new part.
		if (r.length() > 0) r.to = qMax(r.from, r.to + (b.frames() - before));
	});
}

void AudioEditor::effectDialog(const QString &title, const QList<QPair<QString, QList<double>>> &params,
	const std::function<void(Buffer &, Range, const QList<double> &)> &apply)
{
	QDialog d(this);
	d.setWindowTitle(title);
	auto *form = new QFormLayout(&d);
	QList<QDoubleSpinBox *> boxes;
	for (const auto &p : params) {
		// { min, max, default, decimals }
		auto *box = new QDoubleSpinBox(&d);
		box->setRange(p.second.value(0), p.second.value(1));
		box->setDecimals(int(p.second.value(3)));
		const int dec = int(p.second.value(3));
		box->setSingleStep(dec == 0 ? 1.0 : dec == 1 ? 0.5 : 0.05);
		box->setValue(p.second.value(2));
		form->addRow(p.first, box);
		boxes << box;
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	QPushButton *preview = buttons->addButton(tr("Preview"), QDialogButtonBox::ActionRole);
	form->addRow(buttons);
	const auto values = [&boxes] {
		QList<double> v;
		for (QDoubleSpinBox *b : boxes) v << b->value();
		return v;
	};
	connect(preview, &QPushButton::clicked, &d, [&] {
		// Up to 10 seconds of the selection, processed on a copy.
		Range r = selection();
		if (r.length() <= 0) r = { m_playhead, m_buffer.frames() };
		r.to = qMin(r.to, r.from + qint64(m_buffer.rate) * 10);
		Buffer part = slice(m_buffer, r);
		apply(part, { 0, part.frames() }, values());
		QString error;
		stop();
		if (!m_player->start(part, 0, part.frames(), false, &error)) m_status->setText(error);
	});
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	const int result = d.exec();
	stop();
	if (result != QDialog::Accepted) {
		return;
	}
	const QList<double> v = values();
	process(title, [apply, v](Buffer &b, Range r) { apply(b, r, v); });
}

void AudioEditor::eqDialog()
{
	QDialog d(this);
	d.setWindowTitle(tr("Parametric EQ"));
	auto *layout = new QVBoxLayout(&d);
	struct Row {
		QComboBox *type;
		QDoubleSpinBox *freq, *gain, *q;
		QCheckBox *on;
	};
	QList<Row> rows;
	const QStringList types { tr("Low shelf"), tr("Peak"), tr("High shelf"), tr("Low pass"), tr("High pass"), tr("Notch") };
	const double defaults[5][4] = { { 0, 80, 0, 0.707 }, { 1, 300, 0, 1 }, { 1, 1500, 0, 1 }, { 1, 5000, 0, 1 }, { 2, 10000, 0, 0.707 } };
	auto *grid = new QFormLayout;
	auto *curve = new QLabel(&d);
	curve->setMinimumSize(520, 160);
	const auto bands = [&rows] {
		QList<EqBand> out;
		for (const Row &r : rows) {
			if (!r.on->isChecked()) continue;
			EqBand b;
			b.type = EqBand::Type(r.type->currentIndex());
			b.frequency = r.freq->value();
			b.gainDb = r.gain->value();
			b.q = r.q->value();
			out << b;
		}
		return out;
	};
	const auto redraw = [&] {
		QPixmap pm(curve->size());
		pm.fill(palette().color(QPalette::Base));
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(QColor(128, 128, 128, 80));
		for (int db = -18; db <= 18; db += 6) {
			const double y = pm.height() / 2.0 - db * pm.height() / 40.0;
			p.drawLine(QPointF(0, y), QPointF(pm.width(), y));
		}
		QPainterPath path;
		const QList<EqBand> b = bands();
		const int rate = qMax(8000, m_buffer.rate);
		for (int x = 0; x < pm.width(); ++x) {
			const double f = 20 * std::pow(rate / 2.0 / 20, double(x) / pm.width());
			const double y = pm.height() / 2.0 - qBound(-20.0, eqResponse(b, f, rate), 20.0) * pm.height() / 40.0;
			x == 0 ? path.moveTo(x, y) : path.lineTo(x, y);
		}
		p.setPen(QPen(QColor(0x2e, 0xc4, 0x8a), 2));
		p.drawPath(path);
		p.end();
		curve->setPixmap(pm);
	};
	for (const auto &def : defaults) {
		Row r;
		auto *w = new QWidget(&d);
		auto *h = new QHBoxLayout(w);
		h->setContentsMargins(0, 0, 0, 0);
		r.on = new QCheckBox(w);
		r.on->setChecked(true);
		r.type = new QComboBox(w);
		r.type->addItems(types);
		r.type->setCurrentIndex(int(def[0]));
		r.freq = new QDoubleSpinBox(w);
		r.freq->setRange(10, 24000);
		r.freq->setSuffix(QStringLiteral(" Hz"));
		r.freq->setValue(def[1]);
		r.gain = new QDoubleSpinBox(w);
		r.gain->setRange(-30, 30);
		r.gain->setSuffix(QStringLiteral(" dB"));
		r.gain->setValue(def[2]);
		r.q = new QDoubleSpinBox(w);
		r.q->setRange(0.1, 20);
		r.q->setPrefix(QStringLiteral("Q "));
		r.q->setValue(def[3]);
		for (QWidget *x : std::initializer_list<QWidget *> { r.on, r.type, r.freq, r.gain, r.q }) h->addWidget(x);
		grid->addRow(w);
		rows << r;
	}
	layout->addWidget(curve);
	layout->addLayout(grid);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	layout->addWidget(buttons);
	for (const Row &r : rows) {
		connect(r.on, &QCheckBox::toggled, &d, redraw);
		connect(r.type, &QComboBox::currentIndexChanged, &d, redraw);
		connect(r.freq, &QDoubleSpinBox::valueChanged, &d, redraw);
		connect(r.gain, &QDoubleSpinBox::valueChanged, &d, redraw);
		connect(r.q, &QDoubleSpinBox::valueChanged, &d, redraw);
	}
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	QTimer::singleShot(0, &d, redraw);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	const QList<EqBand> b = bands();
	process(tr("Parametric EQ"), [b](Buffer &buf, Range r) { equalize(buf, r, b); });
}

void AudioEditor::generateDialog()
{
	QDialog d(this);
	d.setWindowTitle(tr("Generate"));
	auto *form = new QFormLayout(&d);
	auto *wave = new QComboBox(&d);
	wave->addItems({ tr("Sine"), tr("Square"), tr("Triangle"), tr("Sawtooth"), tr("White noise"), tr("Pink noise") });
	auto *freq = new QDoubleSpinBox(&d);
	freq->setRange(1, 24000);
	freq->setValue(440);
	freq->setSuffix(QStringLiteral(" Hz"));
	auto *amp = new QDoubleSpinBox(&d);
	amp->setRange(-60, 0);
	amp->setValue(-6);
	amp->setSuffix(QStringLiteral(" dBFS"));
	auto *len = new QDoubleSpinBox(&d);
	len->setRange(0.01, 3600);
	len->setValue(2);
	len->setSuffix(tr(" s"));
	form->addRow(tr("Waveform"), wave);
	form->addRow(tr("Frequency"), freq);
	form->addRow(tr("Level"), amp);
	form->addRow(tr("Length"), len);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	const Wave w = Wave(wave->currentIndex());
	const double f = freq->value(), a = std::pow(10.0, amp->value() / 20), seconds = len->value();
	const qint64 at = m_playhead;
	edit(tr("Generate"), [w, f, a, seconds, at](Buffer &b, Range &r) {
		const int rate = b.rate > 0 ? b.rate : 48000;
		const Buffer g = generate(w, f, a, seconds, rate, qMax(1, b.channelCount()));
		insert(b, at, g);
		r = { at, at + g.frames() };
	});
}
