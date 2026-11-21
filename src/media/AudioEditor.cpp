#include "media/AudioEditor.h"

#include "core/Env.h"
#include "office/EditorKit.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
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

#ifdef RYTE_HAS_MULTIMEDIA
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QMediaDevices>
#endif

#include <cmath>

using namespace AudioDsp;

// ---- Playback ---------------------------------------------------------------------------------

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

// ---- Waveform view ----------------------------------------------------------------------------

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

// ---- Editor ----------------------------------------------------------------------------------

namespace {

constexpr qint64 kUndoBudget = 1536LL * 1024 * 1024; // bytes of sound kept for undo

qint64 bytesOf(const Buffer &b)
{
	return b.frames() * b.channelCount() * 4;
}

} // namespace

bool AudioEditor::handles(const QString &path)
{
	static const QStringList exts { QStringLiteral("wav"), QStringLiteral("wave"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"),
		QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("aif"), QStringLiteral("aiff"),
		QStringLiteral("wma") };
	return exts.contains(QFileInfo(path).suffix().toLower());
}

AudioEditor::AudioEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_playTimer(new QTimer(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_view = new WaveView(this);
	m_player = new AudioBufferPlayer(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);
	layout->addWidget(m_view, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);
	m_playTimer->setInterval(30);
	connect(m_playTimer, &QTimer::timeout, this, [this] {
		const qint64 pos = m_player->position();
		if (pos >= 0) {
			m_playhead = pos;
			m_view->follow(pos);
			updateStatus();
		}
		if (!m_player->playing() && m_player->finished()) {
			stop();
		}
	});
	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence(Qt::Key_Space), [this] { m_player->playing() ? stop() : play(true); });
	shortcut(QKeySequence::Undo, [this] {
		if (m_undo.isEmpty()) return;
		m_redo << m_buffer;
		m_redoLabels << m_undoLabels.takeLast();
		m_buffer = m_undo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		setSelection(qMin(m_selFrom, m_buffer.frames()), qMin(m_selTo, m_buffer.frames()));
	});
	shortcut(QKeySequence::Redo, [this] {
		if (m_redo.isEmpty()) return;
		m_undo << m_buffer;
		m_undoLabels << m_redoLabels.takeLast();
		m_buffer = m_redo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		setSelection(qMin(m_selFrom, m_buffer.frames()), qMin(m_selTo, m_buffer.frames()));
	});
	shortcut(QKeySequence::Copy, [this] { m_clipboard = slice(m_buffer, selection()); });
	shortcut(QKeySequence::Cut, [this] {
		m_clipboard = slice(m_buffer, selection());
		edit(tr("Cut"), [](Buffer &b, Range &r) { remove(b, r); r.to = r.from; });
	});
	shortcut(QKeySequence::Paste, [this] {
		if (m_clipboard.isEmpty()) return;
		const Buffer clip = m_clipboard;
		edit(tr("Paste"), [this, clip](Buffer &b, Range &r) {
			const qint64 at = r.length() > 0 ? r.from : m_playhead;
			if (r.length() > 0) remove(b, r);
			insert(b, at, clip);
			r = { at, at + clip.frames() * b.rate / qMax(1, clip.rate) };
		});
	});
	shortcut(QKeySequence(Qt::Key_Delete), [this] { edit(tr("Delete"), [](Buffer &b, Range &r) { remove(b, r); r.to = r.from; }); });
	shortcut(QKeySequence::SelectAll, [this] { setSelection(0, m_buffer.frames()); });
	shortcut(QKeySequence(Qt::Key_M), [this] {
		m_markers << qMakePair(m_playhead, tr("Marker %1").arg(m_markers.size() + 1));
		m_view->update();
	});
	shortcut(QKeySequence(Qt::Key_Home), [this] { setPlayhead(0); });
	shortcut(QKeySequence(Qt::Key_End), [this] { setPlayhead(m_buffer.frames()); });
	reload();
}

AudioEditor::~AudioEditor()
{
	m_player->stop();
}

void AudioEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("WAV, MP3, FLAC, OGG, M4A…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Sound"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".wav"),
			tr("WAV 16-bit (*.wav);;MP3 (*.mp3);;FLAC (*.flac);;OGG Vorbis (*.ogg);;Opus (*.opus);;AAC (*.m4a)"));
		QString error;
		if (!path.isEmpty() && !writeFile(path, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	bar->addSeparator();
	EditorKit::button(bar, tr("▶ Play"), tr("Play the selection, or from the playhead (Space)"), [this] { play(true); });
	EditorKit::button(bar, tr("■ Stop"), tr("Stop"), [this] { stop(); });
	QToolButton *loop = EditorKit::button(bar, tr("Loop"), tr("Repeat the selection"), nullptr, true);
	connect(loop, &QToolButton::toggled, this, [this](bool on) { m_loop = on; });
	EditorKit::button(bar, tr("● Record"), tr("Record from the microphone at the playhead (click again to stop)"), [this] { record(); });
	bar->addSeparator();
	QMenu *editMenu = EditorKit::menuButton(bar, tr("Edit"), tr("Cut, paste, trim, silence"));
	EditorKit::add(editMenu, tr("Trim to Selection"), [this] {
		edit(tr("Trim"), [](Buffer &b, Range &r) {
			if (r.length() <= 0) return;
			b = slice(b, r);
			r = { 0, b.frames() };
		});
	});
	EditorKit::add(editMenu, tr("Mix Paste"), [this] {
		if (m_clipboard.isEmpty()) return;
		const Buffer clip = m_clipboard;
		const qint64 at = m_playhead;
		edit(tr("Mix Paste"), [clip, at](Buffer &b, Range &) { mixIn(b, at, clip, 1.0); });
	});
	EditorKit::add(editMenu, tr("Silence"), [this] { process(tr("Silence"), [](Buffer &b, Range r) { silence(b, r); }); });
	EditorKit::add(editMenu, tr("Insert Silence…"), [this] {
		bool ok = false;
		const double s = QInputDialog::getDouble(this, tr("Insert Silence"), tr("Seconds"), 1, 0.001, 3600, 3, &ok);
		if (!ok) return;
		const qint64 at = m_playhead;
		edit(tr("Insert Silence"), [s, at](Buffer &b, Range &r) {
			insertSilence(b, at, qint64(s * b.rate));
			r = { at, at + qint64(s * b.rate) };
		});
	});
	EditorKit::add(editMenu, tr("Add Marker (M)"), [this] {
		m_markers << qMakePair(m_playhead, tr("Marker %1").arg(m_markers.size() + 1));
		m_view->update();
	});
	EditorKit::add(editMenu, tr("Clear Markers"), [this] {
		m_markers.clear();
		m_view->update();
	});
	QMenu *fx = EditorKit::menuButton(bar, tr("Effects"), tr("Applied to the selection, or to everything"));
	EditorKit::add(fx, tr("Amplify…"), [this] {
		effectDialog(tr("Amplify"), { { tr("Gain (dB)"), { -48, 48, 3, 1 } } }, [](Buffer &b, Range r, const QList<double> &v) { gain(b, r, v[0]); });
	});
	EditorKit::add(fx, tr("Normalize…"), [this] {
		effectDialog(tr("Normalize"), { { tr("Peak level (dBFS)"), { -60, 0, -1, 1 } }, { tr("Use loudness (RMS) instead of peak: 1 = yes"), { 0, 1, 0, 0 } } },
			[](Buffer &b, Range r, const QList<double> &v) { normalize(b, r, v[0], v[1] > 0.5); });
	});
	EditorKit::add(fx, tr("Fade In"), [this] { process(tr("Fade In"), [](Buffer &b, Range r) { fade(b, r, true, Curve::SCurve); }); });
	EditorKit::add(fx, tr("Fade Out"), [this] { process(tr("Fade Out"), [](Buffer &b, Range r) { fade(b, r, false, Curve::SCurve); }); });
	EditorKit::add(fx, tr("Reverse"), [this] { process(tr("Reverse"), [](Buffer &b, Range r) { reverse(b, r); }); });
	EditorKit::add(fx, tr("Invert"), [this] { process(tr("Invert"), [](Buffer &b, Range r) { invert(b, r); }); });
	EditorKit::add(fx, tr("Remove DC Offset"), [this] { process(tr("Remove DC Offset"), [](Buffer &b, Range r) { removeDc(b, r); }); });
	fx->addSeparator();
	EditorKit::add(fx, tr("Parametric EQ…"), [this] { eqDialog(); });
	EditorKit::add(fx, tr("Compressor…"), [this] {
		effectDialog(tr("Compressor"), { { tr("Threshold (dB)"), { -60, 0, -18, 1 } }, { tr("Ratio"), { 1, 30, 4, 1 } }, { tr("Attack (ms)"), { 0.1, 500, 10, 1 } },
										   { tr("Release (ms)"), { 1, 3000, 120, 0 } }, { tr("Make-up gain (dB)"), { 0, 30, 3, 1 } }, { tr("Knee (dB)"), { 0, 24, 6, 1 } } },
			[](Buffer &b, Range r, const QList<double> &v) { compress(b, r, Dynamics { v[0], v[1], v[2], v[3], v[4], v[5] }); });
	});
	EditorKit::add(fx, tr("Hard Limiter…"), [this] {
		effectDialog(tr("Hard Limiter"), { { tr("Ceiling (dBFS)"), { -30, 0, -1, 1 } }, { tr("Release (ms)"), { 1, 1000, 50, 0 } } },
			[](Buffer &b, Range r, const QList<double> &v) { limit(b, r, v[0], v[1]); });
	});
	EditorKit::add(fx, tr("Noise Gate…"), [this] {
		effectDialog(tr("Noise Gate"), { { tr("Threshold (dB)"), { -90, 0, -45, 1 } }, { tr("Attack (ms)"), { 0.1, 200, 2, 1 } }, { tr("Hold (ms)"), { 0, 1000, 40, 0 } },
										   { tr("Release (ms)"), { 1, 2000, 120, 0 } } },
			[](Buffer &b, Range r, const QList<double> &v) { gate(b, r, v[0], v[1], v[2], v[3]); });
	});
	fx->addSeparator();
	EditorKit::add(fx, tr("Capture Noise Print"), [this] {
		const Range r = selection();
		if (r.length() <= 0) {
			m_status->setText(tr("Select a part that is only noise first"));
			return;
		}
		m_noise = captureNoise(m_buffer, r);
		m_status->setText(m_noise.isValid() ? tr("Noise print captured (%1)").arg(timeText(double(r.length()) / m_buffer.rate)) : tr("Select at least 0.1 seconds of noise"));
	});
	EditorKit::add(fx, tr("Noise Reduction…"), [this] {
		if (!m_noise.isValid()) {
			m_status->setText(tr("Capture a noise print first (select only noise, then Effects › Capture Noise Print)"));
			return;
		}
		const NoiseProfile noise = m_noise;
		effectDialog(tr("Noise Reduction"), { { tr("Reduction (dB)"), { 1, 60, 20, 0 } }, { tr("Sensitivity"), { 0.5, 6, 1.5, 2 } } },
			[noise](Buffer &b, Range r, const QList<double> &v) { reduceNoise(b, r, noise, v[0], v[1]); });
	});
	fx->addSeparator();
	EditorKit::add(fx, tr("Reverb…"), [this] {
		effectDialog(tr("Reverb"), { { tr("Room size"), { 0, 1, 0.6, 2 } }, { tr("Damping"), { 0, 1, 0.5, 2 } }, { tr("Wet"), { 0, 1, 0.3, 2 } }, { tr("Dry"), { 0, 1, 0.8, 2 } },
									   { tr("Stereo width"), { 0, 1, 1, 2 } } },
			[](Buffer &b, Range r, const QList<double> &v) { reverb(b, r, ReverbSettings { v[0], v[1], v[2], v[3], v[4] }); });
	});
	EditorKit::add(fx, tr("Echo…"), [this] {
		effectDialog(tr("Echo"), { { tr("Delay (ms)"), { 1, 3000, 350, 0 } }, { tr("Feedback"), { 0, 0.95, 0.4, 2 } }, { tr("Mix"), { 0, 1, 0.5, 2 } } },
			[](Buffer &b, Range r, const QList<double> &v) { echo(b, r, v[0], v[1], v[2]); });
	});
	fx->addSeparator();
	EditorKit::add(fx, tr("Change Speed…"), [this] {
		effectDialog(tr("Change Speed"), { { tr("Speed (×, pitch follows)"), { 0.1, 10, 1.25, 3 } } }, [](Buffer &b, Range r, const QList<double> &v) { changeSpeed(b, r, v[0]); });
	});
	EditorKit::add(fx, tr("Stretch Time…"), [this] {
		effectDialog(tr("Stretch Time"), { { tr("Length (×, pitch stays)"), { 0.25, 4, 1.25, 3 } } }, [](Buffer &b, Range r, const QList<double> &v) { timeStretch(b, r, v[0]); });
	});
	EditorKit::add(fx, tr("Shift Pitch…"), [this] {
		effectDialog(tr("Shift Pitch"), { { tr("Semitones (length stays)"), { -24, 24, 2, 1 } } }, [](Buffer &b, Range r, const QList<double> &v) { pitchShift(b, r, v[0]); });
	});
	EditorKit::add(fx, tr("Pan…"), [this] {
		effectDialog(tr("Pan"), { { tr("Position (-1 left … 1 right)"), { -1, 1, 0, 2 } } }, [](Buffer &b, Range r, const QList<double> &v) { pan(b, r, v[0]); });
	});
	fx->addSeparator();
	EditorKit::add(fx, tr("Convert to Mono"), [this] { edit(tr("Convert to Mono"), [](Buffer &b, Range &) { toMono(b); }); });
	EditorKit::add(fx, tr("Swap Channels"), [this] { edit(tr("Swap Channels"), [](Buffer &b, Range &) { swapChannels(b); }); });
	EditorKit::add(fx, tr("Convert Sample Rate…"), [this] {
		const QStringList rates { QStringLiteral("8000"), QStringLiteral("16000"), QStringLiteral("22050"), QStringLiteral("32000"), QStringLiteral("44100"),
			QStringLiteral("48000"), QStringLiteral("88200"), QStringLiteral("96000") };
		const int i = EditorKit::askChoice(this, tr("Convert Sample Rate"), tr("New rate (Hz)"), rates, int(rates.indexOf(QString::number(m_buffer.rate))));
		if (i < 0) return;
		const int rate = rates[i].toInt();
		edit(tr("Convert Sample Rate"), [rate](Buffer &b, Range &r) {
			const double k = double(rate) / b.rate;
			resample(b, rate);
			r = { qint64(r.from * k), qint64(r.to * k) };
		});
	});
	QMenu *gen = EditorKit::menuButton(bar, tr("Generate"), tr("Tones, noise, silence"));
	EditorKit::add(gen, tr("Tone or Noise…"), [this] { generateDialog(); });
	QMenu *analyzeMenu = EditorKit::menuButton(bar, tr("Analyze"), tr("Levels, loudness, frequencies"));
	EditorKit::add(analyzeMenu, tr("Statistics and Loudness"), [this] { statistics(); });
	EditorKit::add(analyzeMenu, tr("Frequency Analysis"), [this] { frequencyAnalysis(); });
	bar->addSeparator();
	QMenu *view = EditorKit::menuButton(bar, tr("View"), tr("Zoom, waveform or spectrum"));
	EditorKit::add(view, tr("Zoom In"), [this] { m_view->zoom(2, m_view->width() / 2.0); });
	EditorKit::add(view, tr("Zoom Out"), [this] { m_view->zoom(0.5, m_view->width() / 2.0); });
	EditorKit::add(view, tr("Zoom to Selection"), [this] { m_view->zoomToSelection(); });
	EditorKit::add(view, tr("Whole Sound"), [this] { m_view->fitAll(); });
	EditorKit::add(view, tr("Waveform / Spectral Frequency Display"), [this] {
		m_view->spectral = !m_view->spectral;
		m_view->update();
	});
}

QString AudioEditor::title() const
{
	return m_path.isEmpty() ? tr("New Sound") : QFileInfo(m_path).fileName();
}

bool AudioEditor::isModified() const
{
	return m_modified;
}

bool AudioEditor::loadFile(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		return false;
	}
	const QByteArray head = f.peek(12);
	if (head.startsWith("RIFF") && head.mid(8, 4) == "WAVE" && f.size() < 2LL * 1024 * 1024 * 1024) {
		Buffer b;
		if (fromWav(f.readAll(), &b, error)) {
			m_buffer = b;
			return true;
		}
		error->clear(); // try ffmpeg for the encodings RYTE does not read
	}
	f.close();
	const QString ffmpeg = Env::findTool(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) {
		*error = tr("Opening this format needs ffmpeg (install it and RYTE finds it on PATH); WAV files open without it.");
		return false;
	}
	// The source's channels and rate, from ffmpeg's description of the stream.
	QProcess probe;
	probe.start(ffmpeg, { QStringLiteral("-hide_banner"), QStringLiteral("-i"), path });
	probe.waitForFinished(20000);
	const QString info = QString::fromLocal8Bit(probe.readAllStandardError());
	int rate = 48000, channels = 2;
	static const QRegularExpression audio(QStringLiteral("Audio: [^,]+, (\\d+) Hz, ([^,]+)"));
	const auto m = audio.match(info);
	if (m.hasMatch()) {
		rate = m.captured(1).toInt();
		const QString layout = m.captured(2).trimmed();
		channels = layout == QLatin1String("mono") ? 1 : layout == QLatin1String("stereo") ? 2 : qBound(1, layout.section(QLatin1Char('.'), 0, 0).toInt() + 1, 8);
	}
	QProcess p;
	p.start(ffmpeg, { QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-i"), path, QStringLiteral("-vn"),
						QStringLiteral("-f"), QStringLiteral("f32le"), QStringLiteral("-ac"), QString::number(channels), QStringLiteral("-ar"), QString::number(rate),
						QStringLiteral("-") });
	if (!p.waitForStarted(10000)) {
		*error = p.errorString();
		return false;
	}
	QByteArray pcm;
	while (p.state() != QProcess::NotRunning || p.bytesAvailable() > 0) {
		p.waitForReadyRead(500);
		pcm += p.readAllStandardOutput();
		if (pcm.size() > 1600LL * 1024 * 1024) {
			p.kill();
			*error = tr("The sound is too long to edit in memory");
			return false;
		}
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
	}
	if (p.exitCode() != 0 || pcm.isEmpty()) {
		*error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed().right(300);
		if (error->isEmpty()) {
			*error = tr("ffmpeg could not decode the file");
		}
		return false;
	}
	m_buffer = fromF32(pcm, channels, rate);
	return true;
}

bool AudioEditor::writeFile(const QString &path, QString *error)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("wav") || suffix == QLatin1String("wave")) {
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(toWav(m_buffer, 16)) < 0 || !f.commit()) {
			*error = f.errorString();
			return false;
		}
		return true;
	}
	const QString ffmpeg = Env::findTool(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) {
		*error = tr("Saving .%1 needs ffmpeg; WAV saves without it.").arg(suffix);
		return false;
	}
	QTemporaryDir dir;
	const QString wav = dir.filePath(QStringLiteral("in.wav"));
	QFile f(wav);
	if (!f.open(QIODevice::WriteOnly) || f.write(toWav(m_buffer, 32)) < 0) {
		*error = f.errorString();
		return false;
	}
	f.close();
	QStringList args { QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-i"), wav };
	if (suffix == QLatin1String("mp3")) args << QStringLiteral("-b:a") << QStringLiteral("256k");
	else if (suffix == QLatin1String("ogg")) args << QStringLiteral("-c:a") << QStringLiteral("libvorbis") << QStringLiteral("-q:a") << QStringLiteral("6");
	else if (suffix == QLatin1String("opus")) args << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a") << QStringLiteral("160k");
	else if (suffix == QLatin1String("m4a") || suffix == QLatin1String("aac")) args << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("256k");
	const QString tmpOut = dir.filePath(QStringLiteral("out.") + suffix);
	args << tmpOut;
	QProcess p;
	p.start(ffmpeg, args);
	if (!p.waitForFinished(600000) || p.exitCode() != 0) {
		*error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed().right(300);
		return false;
	}
	QFile::remove(path);
	if (!QFile::copy(tmpOut, path)) {
		*error = tr("Could not write %1").arg(path);
		return false;
	}
	return true;
}

void AudioEditor::reload()
{
	stop();
	QString error;
	m_buffer = make(2, 48000, 0);
	if (!m_path.isEmpty() && QFileInfo::exists(m_path) && !loadFile(m_path, &error)) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error));
		m_notice->show();
	} else {
		m_notice->hide();
	}
	m_undo.clear();
	m_redo.clear();
	m_undoLabels.clear();
	m_redoLabels.clear();
	m_markers.clear();
	m_selFrom = m_selTo = m_playhead = 0;
	m_modified = false;
	m_view->fitAll();
	updateStatus();
	emit modificationChanged(false);
}

Range AudioEditor::selection() const
{
	return Range { qMin(m_selFrom, m_selTo), qMax(m_selFrom, m_selTo) };
}

void AudioEditor::setSelection(qint64 from, qint64 to)
{
	m_selFrom = qBound<qint64>(0, from, m_buffer.frames());
	m_selTo = qBound<qint64>(0, to, m_buffer.frames());
	m_view->update();
	updateStatus();
}

void AudioEditor::setPlayhead(qint64 frame)
{
	m_playhead = qBound<qint64>(0, frame, m_buffer.frames());
	m_view->update();
	updateStatus();
}

void AudioEditor::updateStatus()
{
	const Range r = selection();
	const double rate = qMax(1, m_buffer.rate);
	QString s = tr("%1 Hz · %n channel(s)", nullptr, m_buffer.channelCount()).arg(m_buffer.rate) + QStringLiteral(" · ") + tr("length %1").arg(timeText(m_buffer.seconds()))
		+ QStringLiteral(" · ") + tr("playhead %1").arg(timeText(m_playhead / rate));
	if (r.length() > 0) {
		s += QStringLiteral(" · ") + tr("selection %1 – %2 (%3)").arg(timeText(r.from / rate), timeText(r.to / rate), timeText(r.length() / rate));
	}
	m_status->setText(s);
}

void AudioEditor::edit(const QString &label, const std::function<void(Buffer &, Range &)> &fn)
{
	stop();
	Range r = selection();
	m_undo << m_buffer;
	m_undoLabels << label;
	m_redo.clear();
	m_redoLabels.clear();
	// Keep undo within the memory budget, oldest first out.
	qint64 total = 0;
	for (const Buffer &b : m_undo) total += bytesOf(b);
	while (total > kUndoBudget && m_undo.size() > 1) {
		total -= bytesOf(m_undo.first());
		m_undo.removeFirst();
		m_undoLabels.removeFirst();
	}
	fn(m_buffer, r);
	m_modified = true;
	emit modificationChanged(true);
	setSelection(r.from, r.to);
	m_playhead = qMin(m_playhead, m_buffer.frames());
	m_view->update();
}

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

void AudioEditor::play(bool fromSelection)
{
	stop();
	const Range r = selection();
	qint64 from = m_playhead, to = m_buffer.frames();
	if (fromSelection && r.length() > 0) {
		from = r.from;
		to = r.to;
	}
	if (from >= to) {
		from = 0;
	}
	QString error;
	if (!m_player->start(m_buffer, from, to, m_loop && r.length() > 0, &error)) {
		m_status->setText(error);
		return;
	}
	m_playTimer->start();
}

void AudioEditor::stop()
{
	if (m_player) {
		m_player->stop();
	}
	if (m_playTimer) {
		m_playTimer->stop();
	}
}

void AudioEditor::record()
{
#ifdef RYTE_HAS_MULTIMEDIA
	static QPointer<QAudioSource> source;
	static QPointer<QIODevice> io;
	static QByteArray captured;
	static QAudioFormat format;
	if (source) {
		source->stop();
		source->deleteLater();
		const Buffer take = fromF32(captured, format.channelCount(), format.sampleRate());
		captured.clear();
		const qint64 at = m_playhead;
		edit(tr("Record"), [take, at](Buffer &b, Range &r) {
			if (b.isEmpty()) b = make(take.channelCount(), take.rate, 0);
			insert(b, at, take);
			r = { at, at + take.frames() };
		});
		m_status->setText(tr("Recorded %1").arg(timeText(take.seconds())));
		return;
	}
	const QAudioDevice device = QMediaDevices::defaultAudioInput();
	if (device.isNull()) {
		m_status->setText(tr("No microphone found"));
		return;
	}
	format.setSampleRate(m_buffer.isEmpty() ? 48000 : m_buffer.rate);
	format.setChannelCount(qBound(1, m_buffer.channelCount(), 2));
	format.setSampleFormat(QAudioFormat::Float);
	if (!device.isFormatSupported(format)) {
		format = device.preferredFormat();
		format.setSampleFormat(QAudioFormat::Float);
	}
	source = new QAudioSource(device, format, this);
	io = source->start();
	if (!io) {
		m_status->setText(tr("The microphone could not be opened (check the system's privacy settings)"));
		source->deleteLater();
		return;
	}
	connect(io, &QIODevice::readyRead, this, [] {
		if (io) captured += io->readAll();
	});
	m_status->setText(tr("Recording… click Record again to stop"));
#else
	m_status->setText(tr("This build of RYTE has no sound recording (Qt Multimedia)"));
#endif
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

bool AudioEditor::save()
{
	if (m_path.isEmpty() || !QFileInfo(m_path).isWritable() || QFileInfo(m_path).suffix().toLower() == QLatin1String("wma")) {
		const QString path = EditorKit::saveFileName(this, tr("Save Sound"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".wav"),
			tr("WAV (*.wav);;MP3 (*.mp3);;FLAC (*.flac);;OGG Vorbis (*.ogg);;AAC (*.m4a)"));
		return !path.isEmpty() && saveAs(path);
	}
	return saveAs(m_path);
}

bool AudioEditor::saveAs(const QString &path)
{
	QString error;
	if (!writeFile(path, &error)) {
		EditorKit::showError(this, tr("Save"), error);
		return false;
	}
	m_path = path;
	m_modified = false;
	emit titleChanged();
	emit modificationChanged(false);
	return true;
}

QJsonObject AudioEditor::scriptState(const QJsonObject &) const
{
	const Range r = selection();
	const Stats s = analyze(m_buffer, r.length() > 0 ? r : Range { 0, m_buffer.frames() });
	QJsonArray markers;
	for (const auto &m : m_markers) markers.append(QJsonObject { { "frame", double(m.first) }, { "name", m.second } });
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "rate", m_buffer.rate }, { "channels", m_buffer.channelCount() },
		{ "frames", double(m_buffer.frames()) }, { "seconds", m_buffer.seconds() }, { "selection", QJsonArray { double(r.from), double(r.to) } },
		{ "playhead", double(m_playhead) }, { "peakDb", std::isfinite(s.peakDb) ? s.peakDb : -999 }, { "lufs", std::isfinite(s.lufs) ? s.lufs : -999 },
		{ "markers", markers } };
}

// Operations (frames, or seconds with "from"/"to" as numbers below 0 meaning everything):
// { "op": "select", "from", "to" }, { "op": "gain", "db" }, { "op": "normalize", "db" }, { "op": "fadeIn" }, { "op": "fadeOut" },
// { "op": "reverse" }, { "op": "silence" }, { "op": "delete" }, { "op": "speed", "factor" }, { "op": "stretch", "factor" },
// { "op": "pitch", "semitones" }, { "op": "eq", "bands": [{ "type", "frequency", "gain", "q" }] }, { "op": "compress", "threshold", "ratio" },
// { "op": "reverb", "room", "wet" }, { "op": "samples", "channel", "data": [floats] } (replaces the selection with the given samples)
bool AudioEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		if (op == QLatin1String("select")) {
			setSelection(qint64(o.value(QStringLiteral("from")).toDouble()), qint64(o.value(QStringLiteral("to")).toDouble(double(m_buffer.frames()))));
		} else if (op == QLatin1String("gain")) {
			const double db = o.value(QStringLiteral("db")).toDouble();
			process(tr("Amplify"), [db](Buffer &b, Range r) { gain(b, r, db); });
		} else if (op == QLatin1String("normalize")) {
			const double db = o.value(QStringLiteral("db")).toDouble(-1);
			process(tr("Normalize"), [db](Buffer &b, Range r) { normalize(b, r, db); });
		} else if (op == QLatin1String("fadeIn") || op == QLatin1String("fadeOut")) {
			const bool in = op == QLatin1String("fadeIn");
			process(in ? tr("Fade In") : tr("Fade Out"), [in](Buffer &b, Range r) { fade(b, r, in, Curve::SCurve); });
		} else if (op == QLatin1String("reverse")) {
			process(tr("Reverse"), [](Buffer &b, Range r) { reverse(b, r); });
		} else if (op == QLatin1String("silence")) {
			process(tr("Silence"), [](Buffer &b, Range r) { silence(b, r); });
		} else if (op == QLatin1String("delete")) {
			edit(tr("Delete"), [](Buffer &b, Range &r) { remove(b, r); r.to = r.from; });
		} else if (op == QLatin1String("speed") || op == QLatin1String("stretch")) {
			const double f = o.value(QStringLiteral("factor")).toDouble(1);
			if (f <= 0.05 || f > 20) {
				*error = QStringLiteral("The factor must be between 0.05 and 20");
				return false;
			}
			const bool speed = op == QLatin1String("speed");
			process(speed ? tr("Change Speed") : tr("Stretch Time"), [f, speed](Buffer &b, Range r) { speed ? changeSpeed(b, r, f) : timeStretch(b, r, f); });
		} else if (op == QLatin1String("pitch")) {
			const double s = o.value(QStringLiteral("semitones")).toDouble();
			process(tr("Shift Pitch"), [s](Buffer &b, Range r) { pitchShift(b, r, s); });
		} else if (op == QLatin1String("eq")) {
			QList<EqBand> bands;
			static const QStringList types { QStringLiteral("lowshelf"), QStringLiteral("peak"), QStringLiteral("highshelf"), QStringLiteral("lowpass"),
				QStringLiteral("highpass"), QStringLiteral("notch") };
			for (const QJsonValue &bv : o.value(QStringLiteral("bands")).toArray()) {
				const QJsonObject bo = bv.toObject();
				EqBand b;
				b.type = EqBand::Type(qMax(0, int(types.indexOf(bo.value(QStringLiteral("type")).toString(QStringLiteral("peak")).toLower()))));
				b.frequency = bo.value(QStringLiteral("frequency")).toDouble(1000);
				b.gainDb = bo.value(QStringLiteral("gain")).toDouble();
				b.q = bo.value(QStringLiteral("q")).toDouble(0.707);
				bands << b;
			}
			process(tr("Parametric EQ"), [bands](Buffer &b, Range r) { equalize(b, r, bands); });
		} else if (op == QLatin1String("compress")) {
			Dynamics d;
			d.thresholdDb = o.value(QStringLiteral("threshold")).toDouble(-18);
			d.ratio = o.value(QStringLiteral("ratio")).toDouble(4);
			process(tr("Compressor"), [d](Buffer &b, Range r) { compress(b, r, d); });
		} else if (op == QLatin1String("reverb")) {
			ReverbSettings rv;
			rv.roomSize = o.value(QStringLiteral("room")).toDouble(0.6);
			rv.wet = o.value(QStringLiteral("wet")).toDouble(0.3);
			process(tr("Reverb"), [rv](Buffer &b, Range r) { reverb(b, r, rv); });
		} else if (op == QLatin1String("samples")) {
			const int ch = o.value(QStringLiteral("channel")).toInt();
			const QJsonArray data = o.value(QStringLiteral("data")).toArray();
			if (ch < 0 || ch >= m_buffer.channelCount()) {
				*error = QStringLiteral("No channel %1").arg(ch);
				return false;
			}
			edit(tr("Extension Change"), [ch, data](Buffer &b, Range &r) {
				const Range t = r.length() > 0 ? r : Range { 0, b.frames() };
				for (qint64 i = 0; i < t.length() && i < data.size(); ++i) b.channels[size_t(ch)][size_t(t.from + i)] = float(data.at(i).toDouble());
			});
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
