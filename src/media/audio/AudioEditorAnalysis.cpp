// Audio editor › statistics, loudness and the frequency analysis.
#include "media/audio/AudioEditor.h"

#include "media/audio/AudioEditorParts.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

void AudioEditor::statistics()
{
	Range r = selection();
	if (r.length() <= 0) r = { 0, m_buffer.frames() };
	const Stats s = analyze(m_buffer, r);
	const auto db = [](double v) { return std::isfinite(v) ? QString::number(v, 'f', 2) : QStringLiteral("-∞"); };
	QMessageBox::information(this, tr("Statistics"),
		tr("Peak: %1 dBFS\nRMS: %2 dBFS\nIntegrated loudness: %3 LUFS\nDC offset: %4 %\nClipped samples: %5\nLength: %6")
			.arg(db(s.peakDb), db(s.rmsDb), db(s.lufs))
			.arg(s.dcOffset * 100, 0, 'f', 3)
			.arg(s.clipped)
			.arg(timeText(double(r.length()) / qMax(1, m_buffer.rate))));
}

void AudioEditor::frequencyAnalysis()
{
	Range r = selection();
	if (r.length() <= 0) r = { 0, m_buffer.frames() };
	const std::vector<double> s = spectrum(m_buffer, r, 8192);
	QDialog d(this);
	d.setWindowTitle(tr("Frequency Analysis"));
	auto *layout = new QVBoxLayout(&d);
	auto *label = new QLabel(&d);
	QPixmap pm(760, 300);
	pm.fill(palette().color(QPalette::Base));
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(palette().color(QPalette::Text));
	const int rate = qMax(1, m_buffer.rate);
	for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 }) {
		if (f > rate / 2.0) break;
		const double x = std::log(f / 20) / std::log(rate / 2.0 / 20) * pm.width();
		p.setPen(QColor(128, 128, 128, 70));
		p.drawLine(QPointF(x, 0), QPointF(x, pm.height()));
		p.setPen(palette().color(QPalette::Text));
		p.drawText(QPointF(x + 2, pm.height() - 4), f >= 1000 ? QStringLiteral("%1k").arg(f / 1000) : QString::number(f));
	}
	QPainterPath path;
	for (int x = 0; x < pm.width(); ++x) {
		const double f = 20 * std::pow(rate / 2.0 / 20, double(x) / pm.width());
		const int bin = qBound(0, int(f / (rate / 2.0) * (s.size() - 1)), int(s.size()) - 1);
		const double y = qBound(0.0, -s[size_t(bin)] / 120.0 * pm.height(), double(pm.height()));
		x == 0 ? path.moveTo(x, y) : path.lineTo(x, y);
	}
	p.setPen(QPen(QColor(0x2e, 0xc4, 0x8a), 1.6));
	p.drawPath(path);
	p.end();
	label->setPixmap(pm);
	layout->addWidget(label);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &d);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	layout->addWidget(buttons);
	d.exec();
}
