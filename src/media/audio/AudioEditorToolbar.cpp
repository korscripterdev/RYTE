// Audio editor › the toolbar and its menus.
#include "media/audio/AudioEditor.h"

#include "media/audio/AudioEditorParts.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

void AudioEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export"), tr("Save a copy as WAV, MP3, M4A, FLAC…"), [this] {
		const QString path = EditorKit::saveFileName(this, tr("Export Sound"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".wav"),
			MediaCodec::audioSaveFilter());
		QString error;
		if (!path.isEmpty() && !writeFile(path, &error)) EditorKit::showError(this, tr("Export"), error);
	});
	bar->addSeparator();
	EditorKit::setThemeIcon(EditorKit::button(bar, tr("Play"), tr("Play the selection, or from the playhead (Space)"), [this] { play(true); }), QStringLiteral("play"), tr("Play"));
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
