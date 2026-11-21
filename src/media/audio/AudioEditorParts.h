#pragma once

// The audio editor's pieces shared by its files: playback, the waveform / spectral view and
// helpers.
#include "media/audio/AudioEditor.h"

#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QApplication>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QMediaDevices>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

#include <cmath>

using namespace AudioDsp;

class AudioBufferPlayer : public QIODevice
{
public:
	explicit AudioBufferPlayer(QObject *parent) : QIODevice(parent) { }
	~AudioBufferPlayer() override { stop(); }

	// Plays [from, to) of `b`; `loop` repeats it.
	bool start(const Buffer &b, qint64 from, qint64 to, bool loop, QString *error)
	{
#ifdef RYTE_HAS_MULTIMEDIA
		stop();
		const QAudioDevice device = QMediaDevices::defaultAudioOutput();
		if (device.isNull()) {
			*error = QCoreApplication::translate("AudioEditor", "No sound output device");
			return false;
		}
		QAudioFormat fmt;
		fmt.setSampleRate(b.rate);
		fmt.setChannelCount(qMin(2, b.channelCount()));
		fmt.setSampleFormat(QAudioFormat::Float);
		if (!device.isFormatSupported(fmt)) {
			fmt = device.preferredFormat();
		}
		m_format = fmt;
		// The part to play, converted to the device's rate and channels.
		Buffer part = convert(slice(b, { from, to }), fmt.channelCount(), fmt.sampleRate());
		m_data = toF32(part);
		m_pos = 0;
		m_loop = loop;
		m_from = from;
		m_rateRatio = double(b.rate) / fmt.sampleRate();
		m_channels = fmt.channelCount();
		if (fmt.sampleFormat() != QAudioFormat::Float) {
			// 16-bit devices.
			QByteArray pcm(m_data.size() / 2, Qt::Uninitialized);
			const float *src = reinterpret_cast<const float *>(m_data.constData());
			qint16 *dst = reinterpret_cast<qint16 *>(pcm.data());
			for (qsizetype i = 0; i < m_data.size() / 4; ++i) dst[i] = qint16(qBound(-32768.0f, src[i] * 32767.0f, 32767.0f));
			m_data = pcm;
			m_bytesPerFrame = 2 * m_channels;
		} else {
			m_bytesPerFrame = 4 * m_channels;
		}
		open(QIODevice::ReadOnly);
		m_sink = new QAudioSink(device, fmt, this);
		m_sink->start(this);
		return true;
#else
		Q_UNUSED(b);
		Q_UNUSED(from);
		Q_UNUSED(to);
		Q_UNUSED(loop);
		*error = QCoreApplication::translate("AudioEditor", "This build of RYTE has no sound playback (Qt Multimedia)");
		return false;
#endif
	}
	void stop()
	{
#ifdef RYTE_HAS_MULTIMEDIA
		if (m_sink) {
			m_sink->stop();
			delete m_sink;
			m_sink = nullptr;
		}
#endif
		if (isOpen()) close();
	}
	bool playing() const
	{
#ifdef RYTE_HAS_MULTIMEDIA
		return m_sink && m_sink->state() == QAudio::ActiveState;
#else
		return false;
#endif
	}
	// The frame of the source buffer being heard now.
	qint64 position() const
	{
#ifdef RYTE_HAS_MULTIMEDIA
		if (!m_sink) return -1;
		const qint64 played = qint64(m_sink->processedUSecs() * m_format.sampleRate() / 1000000);
		const qint64 total = m_data.size() / qMax(1, m_bytesPerFrame);
		const qint64 inPart = m_loop && total > 0 ? played % total : qMin(played, total);
		return m_from + qint64(inPart * m_rateRatio);
#else
		return -1;
#endif
	}
	bool finished() const { return !m_loop && m_pos >= m_data.size(); }

protected:
	qint64 readData(char *out, qint64 max) override
	{
		qint64 n = 0;
		while (n < max) {
			if (m_pos >= m_data.size()) {
				if (!m_loop || m_data.isEmpty()) break;
				m_pos = 0;
			}
			const qint64 take = qMin(max - n, qint64(m_data.size()) - m_pos);
			memcpy(out + n, m_data.constData() + m_pos, size_t(take));
			n += take;
			m_pos += take;
		}
		return n;
	}
	qint64 writeData(const char *, qint64) override { return -1; }
	qint64 bytesAvailable() const override { return (m_loop ? 1 << 20 : m_data.size() - m_pos) + QIODevice::bytesAvailable(); }

private:
	QByteArray m_data;
	qint64 m_pos = 0, m_from = 0;
	bool m_loop = false;
	int m_bytesPerFrame = 8, m_channels = 2;
	double m_rateRatio = 1;
#ifdef RYTE_HAS_MULTIMEDIA
	QAudioSink *m_sink = nullptr;
	QAudioFormat m_format;
#endif
};

class WaveView : public QWidget
{
public:
	explicit WaveView(AudioEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMinimumHeight(160);
		setMouseTracking(true);
	}
	bool spectral = false;
	void fitAll()
	{
		const qint64 frames = qMax<qint64>(1, m_editor->buffer().frames());
		m_perPixel = double(frames) / qMax(1, width());
		m_offset = 0;
		update();
	}
	void zoom(double factor, double atX)
	{
		const double frameAt = m_offset + atX * m_perPixel;
		m_perPixel = qBound(0.02, m_perPixel / factor, double(qMax<qint64>(1, m_editor->buffer().frames())) / qMax(1, width()) * 1.5);
		m_offset = qMax(0.0, frameAt - atX * m_perPixel);
		update();
	}
	void zoomToSelection()
	{
		const Range r = m_editor->selection();
		if (r.length() <= 0) return;
		m_perPixel = qMax(0.02, double(r.length()) / qMax(1, width()));
		m_offset = r.from;
		update();
	}
	void follow(qint64 frame)
	{
		const double x = (frame - m_offset) / m_perPixel;
		if (x < 0 || x > width() - 20) {
			m_offset = qMax(0.0, frame - width() * 0.1 * m_perPixel);
		}
		update();
	}

protected:
	qint64 frameAt(double x) const { return qBound<qint64>(0, qint64(m_offset + x * m_perPixel), m_editor->buffer().frames()); }
	double xOf(qint64 frame) const { return (frame - m_offset) / m_perPixel; }

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const bool dark = palette().color(QPalette::Base).lightness() < 128;
		const QColor bg = dark ? QColor(0x14, 0x16, 0x1a) : QColor(0xf7, 0xf8, 0xfa);
		const QColor wave = QColor(0x2e, 0xc4, 0x8a);
		p.fillRect(rect(), bg);
		const Buffer &b = m_editor->buffer();
		const int ruler = 20;
		const int ch = qMax(1, b.channelCount());
		const double laneH = double(height() - ruler) / ch;
		// Selection.
		const Range sel = m_editor->selection();
		if (sel.length() > 0) {
			p.fillRect(QRectF(QPointF(xOf(sel.from), ruler), QPointF(xOf(sel.to), height())), dark ? QColor(255, 255, 255, 40) : QColor(40, 100, 220, 40));
		}
		// Ruler.
		p.setPen(palette().color(QPalette::Text));
		p.fillRect(QRect(0, 0, width(), ruler), dark ? QColor(0x22, 0x25, 0x2b) : QColor(0xe6, 0xe8, 0xec));
		if (b.rate > 0) {
			const double secondsPerPixel = m_perPixel / b.rate;
			const double steps[] = { 0.001, 0.005, 0.01, 0.05, 0.1, 0.5, 1, 5, 10, 30, 60, 300, 600 };
			double step = 600;
			for (double s : steps) {
				if (s / secondsPerPixel >= 90) {
					step = s;
					break;
				}
			}
			const double startS = m_offset / b.rate;
			for (double t = std::floor(startS / step) * step; t < startS + width() * secondsPerPixel; t += step) {
				const double x = (t * b.rate - m_offset) / m_perPixel;
				p.drawLine(QPointF(x, ruler - 6), QPointF(x, ruler));
				p.drawText(QPointF(x + 3, 13), timeText(t));
			}
		}
		for (int c = 0; c < ch && !b.isEmpty(); ++c) {
			const QRectF lane(0, ruler + c * laneH, width(), laneH);
			p.setPen(dark ? QColor(255, 255, 255, 25) : QColor(0, 0, 0, 25));
			p.drawLine(QPointF(0, lane.center().y()), QPointF(width(), lane.center().y()));
			if (spectral) {
				p.drawImage(lane, spectrogram(c, QSize(width(), int(laneH))));
				continue;
			}
			const qint64 from = qint64(m_offset), to = qMin<qint64>(b.frames(), qint64(m_offset + width() * m_perPixel) + 1);
			if (m_perPixel < 1.5) {
				// Close up: a line through the samples.
				QPainterPath path;
				for (qint64 f = from; f < to; ++f) {
					const QPointF pt(xOf(f), lane.center().y() - b.channels[size_t(c)][size_t(f)] * lane.height() / 2 * 0.95);
					f == from ? path.moveTo(pt) : path.lineTo(pt);
				}
				p.setRenderHint(QPainter::Antialiasing);
				p.setPen(QPen(wave, 1.4));
				p.drawPath(path);
				p.setRenderHint(QPainter::Antialiasing, false);
			} else {
				const auto pk = peaks(b, c, from, to, qMax(1, int(xOf(to) - xOf(from))));
				p.setPen(wave);
				for (size_t i = 0; i < pk.size(); ++i) {
					const double x = xOf(from) + double(i);
					p.drawLine(QPointF(x, lane.center().y() - pk[i].second * lane.height() / 2 * 0.95), QPointF(x, lane.center().y() - pk[i].first * lane.height() / 2 * 0.95));
				}
			}
		}
		// Markers and the playhead.
		for (const auto &m : m_editor->markers()) {
			const double x = xOf(m.first);
			p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 1));
			p.drawLine(QPointF(x, ruler), QPointF(x, height()));
			p.drawText(QPointF(x + 3, ruler + 12), m.second);
		}
		const double ph = xOf(m_editor->playhead());
		p.setPen(QPen(QColor(0xff, 0x40, 0x40), 1.5));
		p.drawLine(QPointF(ph, 0), QPointF(ph, height()));
		if (b.isEmpty()) {
			p.setPen(palette().color(QPalette::PlaceholderText));
			p.drawText(rect(), Qt::AlignCenter, AudioEditor::tr("No sound yet: record, generate a tone or paste"));
		}
	}

	QImage spectrogram(int channel, QSize size)
	{
		const Buffer &b = m_editor->buffer();
		const QString key = QStringLiteral("%1/%2/%3/%4/%5/%6").arg(channel).arg(m_offset).arg(m_perPixel).arg(size.width()).arg(size.height()).arg(b.frames());
		if (m_specKeys.value(channel) == key) {
			return m_specImages.value(channel);
		}
		const int n = 1024;
		QImage img(qMax(1, size.width()), qMax(1, size.height()), QImage::Format_RGB32);
		img.fill(Qt::black);
		std::vector<std::complex<double>> buf(n);
		const auto &ch = b.channels[size_t(channel)];
		for (int x = 0; x < img.width(); ++x) {
			const qint64 center = qint64(m_offset + x * m_perPixel);
			for (int i = 0; i < n; ++i) {
				const qint64 at = center - n / 2 + i;
				buf[size_t(i)] = (at >= 0 && at < b.frames() ? ch[size_t(at)] : 0.f) * (0.5 - 0.5 * std::cos(2 * M_PI * i / n));
			}
			fft(buf, false);
			for (int y = 0; y < img.height(); ++y) {
				// Frequency rises upwards on a log scale from 20 Hz.
				const double t = 1.0 - double(y) / img.height();
				const double f = 20 * std::pow(b.rate / 2.0 / 20, t);
				const int bin = qBound(0, int(f / (b.rate / 2.0) * (n / 2)), n / 2);
				const double db = 20 * std::log10(qMax(1e-9, std::abs(buf[size_t(bin)]) / (n / 4.0)));
				const double v = qBound(0.0, (db + 100) / 100, 1.0);
				// Black → purple → orange → yellow.
				const QColor c = QColor::fromHsvF(qBound(0.0, 0.75 - v * 0.62, 1.0), 0.9, qBound(0.0, v * 1.4, 1.0));
				img.setPixel(x, y, c.rgb());
			}
		}
		m_specKeys.insert(channel, key);
		m_specImages.insert(channel, img);
		return img;
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		setFocus();
		if (e->button() != Qt::LeftButton) return;
		const qint64 f = frameAt(e->position().x());
		if (e->modifiers() & Qt::ShiftModifier) {
			const Range s = m_editor->selection();
			m_anchor = qAbs(f - s.from) < qAbs(f - s.to) ? s.to : s.from;
		} else {
			m_anchor = f;
			m_editor->setPlayhead(f);
		}
		m_editor->setSelection(qMin(m_anchor, f), qMax(m_anchor, f));
		m_dragging = true;
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (m_dragging) {
			const qint64 f = frameAt(e->position().x());
			m_editor->setSelection(qMin(m_anchor, f), qMax(m_anchor, f));
			if (e->position().x() > width() - 10) m_offset += 20 * m_perPixel;
			if (e->position().x() < 10) m_offset = qMax(0.0, m_offset - 20 * m_perPixel);
		}
	}
	void mouseReleaseEvent(QMouseEvent *) override { m_dragging = false; }
	void mouseDoubleClickEvent(QMouseEvent *) override { m_editor->setSelection(0, m_editor->buffer().frames()); }
	void wheelEvent(QWheelEvent *e) override
	{
		if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
			zoom(std::pow(1.002, e->angleDelta().y()), e->position().x());
		} else {
			const int d = e->angleDelta().x() != 0 ? e->angleDelta().x() : e->angleDelta().y();
			m_offset = qBound(0.0, m_offset - d * m_perPixel, double(m_editor->buffer().frames()));
			update();
		}
	}
	void resizeEvent(QResizeEvent *) override
	{
		if (!m_fitted && !m_editor->buffer().isEmpty()) {
			m_fitted = true;
			fitAll();
		}
	}

private:
	AudioEditor *m_editor;
	double m_offset = 0;   // frame at the left edge
	double m_perPixel = 100;
	qint64 m_anchor = 0;
	bool m_dragging = false, m_fitted = false;
	QHash<int, QString> m_specKeys;
	QHash<int, QImage> m_specImages;
};

namespace AudioParts {

constexpr qint64 kUndoBudget = 1536LL * 1024 * 1024; // bytes of sound kept for undo

inline qint64 bytesOf(const Buffer &b)
{
	return b.frames() * b.channelCount() * 4;
}

} // namespace AudioParts
