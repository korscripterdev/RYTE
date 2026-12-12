// Sound and video: the audio editor's engine measured on generated tones, the video compositor and
// mix, and real files written and read through the media backend that ships with RYTE.
#include "media/audio/AudioDsp.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaProbe.h"
#include "media/codec/FfmpegFallback.h"
#include "media/codec/VideoFrameReader.h"
#include "media/video/VideoAudioMix.h"
#include "media/video/VideoCompositor.h"
#include "media/video/VideoProject.h"
#include "media/video/VideoRenderer.h"

#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QTemporaryDir>

#include <QTest>

#include <cmath>
#include <cstdio>

using namespace AudioDsp;

namespace {

double peakOf(const Buffer &b, Range r = { 0, -1 })
{
	if (r.to < 0) r.to = b.frames();
	return analyze(b, r).peakDb;
}

// The frequency of the loudest FFT bin.
double dominant(const Buffer &b)
{
	const std::vector<double> s = spectrum(b, { 0, b.frames() }, 8192);
	size_t best = 1;
	for (size_t i = 1; i < s.size(); ++i) {
		if (s[i] > s[best]) best = i;
	}
	return double(best) * b.rate / 8192.0;
}

double rmsDb(const Buffer &b, Range r)
{
	return analyze(b, r).rmsDb;
}

} // namespace

class TestMedia : public QObject
{
	Q_OBJECT

private slots:
	void wav()
	{
		Buffer tone = generate(Wave::Sine, 440, 0.5, 0.5, 44100, 2);
		QCOMPARE(tone.frames(), qint64(22050));
		for (int bits : { 16, 24, 32 }) {
			Buffer back;
			QString error;
			QVERIFY2(fromWav(toWav(tone, bits), &back, &error), qPrintable(error));
			QCOMPARE(back.rate, 44100);
			QCOMPARE(back.channelCount(), 2);
			QCOMPARE(back.frames(), tone.frames());
			const double tol = bits == 16 ? 1.0 / 32000 : 1e-6;
			for (qint64 i = 0; i < tone.frames(); i += 997) {
				QVERIFY(std::fabs(back.channels[1][size_t(i)] - tone.channels[1][size_t(i)]) <= tol);
			}
		}
		Buffer bad;
		QString error;
		QVERIFY(!fromWav("RIFF....WAVEjunk", &bad, &error));
		const Buffer raw = fromF32(toF32(tone), 2, 44100);
		QCOMPARE(raw.channels[0][1234], tone.channels[0][1234]);
	}

	void edits()
	{
		Buffer b = generate(Wave::Sine, 100, 0.5, 1.0, 1000, 1);
		const Buffer piece = slice(b, { 100, 300 });
		QCOMPARE(piece.frames(), qint64(200));
		remove(b, { 100, 300 });
		QCOMPARE(b.frames(), qint64(800));
		insert(b, 100, piece);
		QCOMPARE(b.frames(), qint64(1000));
		const Buffer ref = generate(Wave::Sine, 100, 0.5, 1.0, 1000, 1);
		QCOMPARE(b.channels[0][250], ref.channels[0][250]);
		silence(b, { 0, 500 });
		QCOMPARE(peakOf(b, { 0, 500 }), -INFINITY);
		insertSilence(b, 0, 100);
		QCOMPARE(b.frames(), qint64(1100));
		// A mono piece mixed into stereo is converted.
		Buffer stereo = make(2, 1000, 1000);
		mixIn(stereo, 900, piece, 1.0);
		QCOMPARE(stereo.frames(), qint64(1100));
		QVERIFY(stereo.channels[1][950] != 0);
	}

	void levels()
	{
		Buffer b = generate(Wave::Sine, 1000, 0.25, 1.0, 48000, 2);
		QVERIFY(std::fabs(peakOf(b) - 20 * std::log10(0.25)) < 0.01);
		gain(b, { 0, b.frames() }, 6.0206);
		QVERIFY(std::fabs(peakOf(b) - 20 * std::log10(0.5)) < 0.01);
		normalize(b, { 0, b.frames() }, -1.0);
		QVERIFY(std::fabs(peakOf(b) + 1.0) < 0.01);
		normalize(b, { 0, b.frames() }, -20.0, true);
		QVERIFY(std::fabs(rmsDb(b, { 0, b.frames() }) + 20.0) < 0.05);
		fade(b, { 0, 24000 }, true, Curve::Linear);
		QCOMPARE(b.channels[0][0], 0.0f);
		fade(b, { 24000, 48000 }, false, Curve::SCurve);
		QVERIFY(std::fabs(b.channels[0][47999]) < 1e-6);
		Buffer r = generate(Wave::Sawtooth, 10, 1, 0.1, 1000, 1);
		const float first = r.channels[0][0];
		reverse(r, { 0, r.frames() });
		QCOMPARE(r.channels[0][size_t(r.frames() - 1)], first);
		invert(r, { 0, r.frames() });
		QCOMPARE(r.channels[0][size_t(r.frames() - 1)], -first);
		Buffer dc = make(1, 1000, 1000);
		for (auto &v : dc.channels[0]) v = 0.3f;
		removeDc(dc, { 0, 1000 });
		QVERIFY(std::fabs(analyze(dc, { 0, 1000 }).dcOffset) < 1e-6);
	}

	void timeAndPitch()
	{
		Buffer b = generate(Wave::Sine, 440, 0.5, 2.0, 44100, 1);
		Buffer fast = b;
		changeSpeed(fast, { 0, fast.frames() }, 2.0);
		QVERIFY(std::abs(fast.frames() - 44100) <= 1);
		QVERIFY(std::fabs(dominant(fast) - 880) < 12);
		Buffer stretched = b;
		timeStretch(stretched, { 0, stretched.frames() }, 1.5);
		QVERIFY(std::abs(stretched.frames() - 132300) <= 1);
		QVERIFY(std::fabs(dominant(stretched) - 440) < 12); // the pitch stays
		Buffer up = b;
		pitchShift(up, { 0, up.frames() }, 12);
		QVERIFY(std::abs(up.frames() - b.frames()) <= 2); // the length stays
		QVERIFY(std::fabs(dominant(up) - 880) < 20);
		Buffer rs = b;
		resample(rs, 22050);
		QCOMPARE(rs.rate, 22050);
		QVERIFY(std::abs(rs.frames() - 44100) <= 1);
		QVERIFY(std::fabs(dominant(rs) - 440) < 6);
	}

	void filters()
	{
		// A low-pass at 500 Hz keeps 100 Hz and removes most of 5 kHz.
		Buffer low = generate(Wave::Sine, 100, 0.5, 1.0, 48000, 1);
		Buffer high = generate(Wave::Sine, 5000, 0.5, 1.0, 48000, 1);
		const QList<EqBand> lp { { EqBand::LowPass, 500, 0, 0.707 } };
		equalize(low, { 0, low.frames() }, lp);
		equalize(high, { 0, high.frames() }, lp);
		QVERIFY(rmsDb(low, { 4800, 48000 }) > -10);
		QVERIFY(rmsDb(high, { 4800, 48000 }) < -40);
		QVERIFY(std::fabs(eqResponse({ { EqBand::Peak, 1000, 6, 1 } }, 1000, 48000) - 6) < 0.01);
		QVERIFY(std::fabs(eqResponse({ { EqBand::Peak, 1000, 6, 1 } }, 20, 48000)) < 0.1);
	}

	void dynamics()
	{
		Buffer loud = generate(Wave::Sine, 200, 1.0, 1.0, 48000, 1);
		Dynamics d;
		d.thresholdDb = -20;
		d.ratio = 4;
		d.kneeDb = 0;
		d.attackMs = 1;
		compress(loud, { 0, loud.frames() }, d);
		// 0 dB in, 20 dB over the threshold at 4:1 → 15 dB down → about -15 dBFS.
		QVERIFY(std::fabs(peakOf(loud, { 24000, 48000 }) + 15) < 1.5);
		Buffer peaky = generate(Wave::Sine, 200, 1.0, 0.5, 48000, 2);
		limit(peaky, { 0, peaky.frames() }, -6);
		QVERIFY(peakOf(peaky) <= -6 + 0.01);
		Buffer quiet = generate(Wave::Sine, 200, 0.001, 0.5, 48000, 1);
		gate(quiet, { 0, quiet.frames() }, -40, 1, 0, 5);
		QVERIFY(peakOf(quiet, { 12000, 24000 }) < -100);
	}

	void noiseReduction()
	{
		Buffer noise = generate(Wave::WhiteNoise, 0, 0.05, 1.0, 44100, 1);
		Buffer signal = generate(Wave::Sine, 1000, 0.5, 2.0, 44100, 1);
		Buffer mix = noise;
		insert(mix, mix.frames(), signal);
		mixIn(mix, 44100, generate(Wave::WhiteNoise, 0, 0.05, 2.0, 44100, 1), 1.0);
		const NoiseProfile profile = captureNoise(mix, { 0, 44100 });
		QVERIFY(profile.isValid());
		const double noiseBefore = rmsDb(mix, { 0, 44100 });
		reduceNoise(mix, { 0, mix.frames() }, profile, 30, 1.5);
		const double noiseAfter = rmsDb(mix, { 4410, 40000 });
		QVERIFY2(noiseAfter < noiseBefore - 15, qPrintable(QStringLiteral("%1 → %2").arg(noiseBefore).arg(noiseAfter)));
		// The tone survives.
		QVERIFY(std::fabs(rmsDb(mix, { 60000, 120000 }) - rmsDb(signal, { 0, 60000 })) < 2);
	}

	void effects()
	{
		Buffer click = make(2, 44100, 44100);
		click.channels[0][0] = click.channels[1][0] = 1.0f;
		ReverbSettings rv;
		reverb(click, { 0, 1000 }, rv);
		QVERIFY(peakOf(click, { 4000, 30000 }) > -80); // a tail long after the click
		Buffer e = make(1, 1000, 1000);
		e.channels[0][0] = 1.0f;
		echo(e, { 0, 1000 }, 100, 0.5, 1.0);
		QVERIFY(e.channels[0][100] > 0.4f);
		QVERIFY(e.channels[0][200] > 0.2f);
		Buffer st = generate(Wave::Sine, 100, 0.5, 0.1, 1000, 2);
		pan(st, { 0, st.frames() }, 1.0);
		QVERIFY(peakOf(slice(st, { 0, 100 })) > -10);
		QVERIFY(std::fabs(st.channels[0][25]) < 1e-6);
		swapChannels(st);
		QVERIFY(std::fabs(st.channels[1][25]) < 1e-6);
		toMono(st);
		QCOMPARE(st.channelCount(), 1);
	}

	void loudness()
	{
		// A 1 kHz sine at -20 dBFS (peak) per channel in stereo measures about -20.0 LUFS... minus 3 dB
		// for sine RMS plus 3 dB for two channels: BS.1770's reference gives -20 LUFS ± 0.3.
		const Buffer b = generate(Wave::Sine, 1000, std::pow(10.0, -20 / 20.0), 5.0, 48000, 2);
		const Stats s = analyze(b, { 0, b.frames() });
		QVERIFY2(std::fabs(s.lufs + 20.0) < 0.5, qPrintable(QString::number(s.lufs)));
		QCOMPARE(s.clipped, qint64(0));
	}

	void videoProject()
	{
		using namespace VideoProject;
		Project p = makeNew();
		Clip a;
		a.id = QStringLiteral("a");
		a.source = QStringLiteral("C:/media/clip.mp4");
		a.in = 2;
		a.out = 12;
		a.start = 1;
		a.speed = 2;
		a.fadeIn = 1;
		p.clips << a;
		Clip t;
		t.id = QStringLiteral("t");
		t.kind = Clip::Title;
		t.text = QStringLiteral("Hello, \"world\"");
		t.track = 1;
		t.start = 0;
		t.out = 3;
		p.clips << t;
		QCOMPARE(a.duration(), 5.0);
		QCOMPARE(p.duration(), 6.0);
		Project back;
		QString error;
		QVERIFY2(fromJson(toJson(p, QString()), QString(), &back, &error), qPrintable(error));
		QCOMPARE(back.clips.size(), 2);
		QCOMPARE(back.clips[0].speed, 2.0);
		QCOMPARE(back.clips[1].text, t.text);
		QString second;
		QVERIFY(split(back, QStringLiteral("a"), 3, &second));
		QCOMPARE(back.clips.size(), 3);
		QCOMPARE(back.clips[0].out, 6.0);
		QCOMPARE(back.clips[1].in, 6.0);
		QCOMPARE(back.clips[1].start, 3.0);
		QVERIFY(!split(back, QStringLiteral("a"), 100));
		Clip late = a;
		late.id = QStringLiteral("late");
		late.start = 10;
		back.clips << late;
		removeGap(back, 0, 8);
		QCOMPARE(back.clips.last().start, 6.0);
		QCOMPARE(clipsAt(back, 1.5).size(), 2);
		QCOMPARE(back.clips[clipsAt(back, 1.5).first()].track, 0);
		QCOMPARE(timecode(62.5, 30), QStringLiteral("00:01:02:15"));
	}

	// The compositor draws what the export and the preview show.
	void videoCompositor()
	{
		using namespace VideoProject;
		Project p = makeNew();
		p.width = 160;
		p.height = 90;
		p.background = Qt::black;
		Clip card;
		card.id = QStringLiteral("card");
		card.kind = Clip::Color;
		card.color = QColor(255, 0, 0);
		card.out = 2;
		card.fadeIn = 1;
		p.clips << card;
		Clip media;
		media.id = QStringLiteral("m");
		media.source = QStringLiteral("pic.png");
		media.track = 1;
		media.start = 2;
		media.out = 2;
		p.clips << media;
		QHash<QString, MediaInfo> infos;
		MediaInfo pic;
		pic.isImage = true;
		infos.insert(media.source, pic);
		QImage green(40, 20, QImage::Format_ARGB32);
		green.fill(QColor(0, 255, 0));
		const auto source = [&](const Clip &, double) { return green; };
		const QImage full = VideoCompositor::compose(p, 1.5, QSize(160, 90), source, infos);
		QCOMPARE(QColor(full.pixel(5, 5)), QColor(255, 0, 0));
		const QImage half = VideoCompositor::compose(p, 0.5, QSize(160, 90), source, infos);
		QVERIFY(qAbs(QColor(half.pixel(5, 5)).red() - 128) <= 3); // fading in from black
		// A 2:1 picture fits the 16:9 frame by width: 160×80, centred, black bars above and below.
		const QImage fitted = VideoCompositor::compose(p, 2.5, QSize(160, 90), source, infos);
		QCOMPARE(QColor(fitted.pixel(80, 45)), QColor(0, 255, 0));
		QCOMPARE(QColor(fitted.pixel(80, 1)), QColor(0, 0, 0));
		QCOMPARE(VideoCompositor::compose(p, 2.5, QSize(80, 45), source, infos).size(), QSize(80, 45));
		// Colour correction: saturation 0 makes grey.
		QImage c = green.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		Clip grey;
		grey.saturation = 0;
		VideoCompositor::correct(c, grey);
		const QColor g(c.pixel(3, 3));
		QVERIFY(qAbs(g.red() - g.green()) <= 1 && qAbs(g.green() - g.blue()) <= 1);
		QCOMPARE(VideoCompositor::sourceTime(media, 3), 1.0);
	}

	void videoAudioMix()
	{
		using namespace VideoProject;
		Project p = makeNew();
		const Buffer tone = generate(Wave::Sine, 440, 1.0, 1.0, 48000, 1);
		Clip c;
		c.id = QStringLiteral("a");
		c.source = QStringLiteral("tone.wav");
		c.start = 0.5;
		c.out = 1;
		c.volume = 0.5;
		c.track = 2; // an audio track
		p.clips << c;
		QHash<QString, MediaInfo> infos;
		MediaInfo mi;
		mi.hasAudio = true;
		mi.duration = 1;
		infos.insert(c.source, mi);
		const auto sound = [&](const QString &) { return &tone; };
		const Buffer mixed = VideoAudioMix::mix(p, 0, 2, 48000, sound, infos);
		QCOMPARE(mixed.frames(), qint64(96000));
		QCOMPARE(mixed.channelCount(), 2);
		QVERIFY(peakOf(mixed, { 0, 24000 - 10 }) < -90); // silence before the clip
		QVERIFY(qAbs(peakOf(mixed, { 24000, 72000 }) - (-6.02)) < 0.2); // half volume
		QVERIFY(peakOf(mixed, { 72100, 96000 }) < -90);
		// Twice as fast: half as long, same pitch.
		p.clips[0].speed = 2;
		const Buffer fast = VideoAudioMix::mix(p, 0.5, 1.0, 48000, sound, infos);
		QVERIFY(qAbs(dominant(fast) - 440) < 10);
		// A muted track is silent.
		p.tracks[2].muted = true;
		QVERIFY(peakOf(VideoAudioMix::mix(p, 0, 2, 48000, sound, infos)) < -90);
	}

	// Real files through the media backend that ships with RYTE: every format it offers is written
	// and read back with the same length and pitch.
	void codecRoundTrip()
	{
		QTemporaryDir dir;
		const Buffer tone = generate(Wave::Sine, 440, 0.5, 2.0, 44100, 2);
		const QList<MediaCodec::AudioTarget> targets = MediaCodec::audioTargets();
		QVERIFY(targets.size() >= 2); // WAV and at least one compressed format
		for (const MediaCodec::AudioTarget &t : targets) {
			const QString path = dir.filePath(QStringLiteral("tone.") + t.suffix);
			QString error;
			QVERIFY2(MediaCodec::encodeAudio(path, tone, &error), qPrintable(t.suffix + QStringLiteral(": ") + error));
			Buffer back;
			QVERIFY2(MediaCodec::decodeAudio(path, &back, &error), qPrintable(t.suffix + QStringLiteral(": ") + error));
			QVERIFY2(qAbs(back.seconds() - 2.0) < 0.1, qPrintable(t.suffix + QStringLiteral(" %1 s").arg(back.seconds())));
			QVERIFY2(qAbs(dominant(back) - 440) < 10, qPrintable(t.suffix + QStringLiteral(" %1 Hz, peak %2 dB, rate %3, %4 ch").arg(dominant(back)).arg(peakOf(back)).arg(back.rate).arg(back.channelCount())));
			const MediaCodec::MediaInfo info = MediaCodec::probe(path);
			QVERIFY2(info.hasAudio && !info.hasVideo, qPrintable(t.suffix));
		}
		Buffer none;
		QString error;
		QVERIFY(!MediaCodec::decodeAudio(dir.filePath(QStringLiteral("missing.mp3")), &none, &error));
		QFile junk(dir.filePath(QStringLiteral("junk.mp3")));
		QVERIFY(junk.open(QIODevice::WriteOnly));
		junk.write(QByteArray(4096, 'x'));
		junk.close();
		QVERIFY(!MediaCodec::decodeAudio(junk.fileName(), &none, &error));
	}

	void fallbackPreservesOutput()
	{
		using namespace MediaCodec;
		if (FfmpegFallback::executable(QStringLiteral("ffmpeg")).isEmpty()) QSKIP("FFmpeg CLI fallback is not installed");
		QTemporaryDir dir;
		WriterSettings settings;
		settings.path = dir.filePath(QStringLiteral("existing sound with spaces.wav"));
		settings.container = QMediaFormat::Wave;
		settings.audioCodec = QMediaFormat::AudioCodec::Wave;
		const auto original = toWav(generate(Wave::Sine, 220, 0.5, 0.2, 48000, 2), 16);
		QFile file(settings.path);
		QVERIFY(file.open(QIODevice::WriteOnly)); QCOMPARE(file.write(original), original.size()); file.close();
		bool sent = false;
		auto source = [&](Buffer *chunk) { if (sent) return false; sent = true; *chunk = generate(Wave::Sine, 440, 0.5, 0.2, 48000, 2); return true; };
		QString error;
		QVERIFY(!FfmpegFallback::write(settings, {}, source, [](double) { return false; }, &error));
		QVERIFY(!error.isEmpty());
		QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), original); file.close();
		// An empty source is an encoder failure, not permission to replace a good file.
		QVERIFY(!FfmpegFallback::write(settings, {}, [](Buffer *) { return false; }, {}, &error));
		QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), original); file.close();
		QCOMPARE(QDir(dir.path()).entryList(QStringList{QStringLiteral(".ryte-media-*")}, QDir::Files | QDir::Hidden).size(), 0);
	}

	// A project with a colour card, a title and a sound, exported to MP4, GIF, PNG and sound only,
	// then read back.
	void videoRender()
	{
		using namespace VideoProject;
		QTemporaryDir dir;
		const QString wav = dir.filePath(QStringLiteral("tone.wav"));
		{
			QFile f(wav);
			QVERIFY(f.open(QIODevice::WriteOnly));
			f.write(toWav(generate(Wave::Sine, 440, 0.5, 2.0, 48000, 2), 16));
		}
		Project p = makeNew();
		p.width = 320;
		p.height = 180;
		p.fps = 25;
		Clip card;
		card.id = QStringLiteral("card");
		card.kind = Clip::Color;
		card.color = QColor(0, 0, 255);
		card.out = 2;
		p.clips << card;
		Clip title;
		title.id = QStringLiteral("t");
		title.kind = Clip::Title;
		title.text = QStringLiteral("RYTE");
		title.track = 1;
		title.out = 2;
		p.clips << title;
		Clip sound;
		sound.id = QStringLiteral("s");
		sound.source = wav;
		sound.track = 2;
		sound.out = 2;
		p.clips << sound;
		VideoRenderer renderer;
		QString error;
		bool mp4 = false;
		for (const VideoRenderer::Format &f : VideoRenderer::formats()) mp4 = mp4 || f.suffix == QLatin1String("mp4");
		if (mp4) {
			const QString out = dir.filePath(QStringLiteral("out.mp4"));
			VideoRenderer::Output o;
			QVERIFY2(renderer.render(p, o, out, {}, &error), qPrintable(error));
			const MediaCodec::MediaInfo info = MediaCodec::probe(out);
			QVERIFY(info.hasVideo && info.hasAudio);
			QVERIFY2(qAbs(info.duration - 2.0) < 0.3, qPrintable(QString::number(info.duration)));
			VideoFrameReader reader;
			QVERIFY2(reader.open(out, &error), qPrintable(error));
			const QImage frame = reader.frameAt(1.0);
			QVERIFY(!frame.isNull());
			const QColor corner(frame.pixel(4, 4));
			QVERIFY2(corner.blue() > 200 && corner.red() < 60, qPrintable(corner.name())); // the blue card
			Buffer back;
			QVERIFY2(MediaCodec::decodeAudio(out, &back, &error), qPrintable(error));
			QVERIFY(qAbs(dominant(back) - 440) < 10);
			// Every frame comes back in order (export reads them this way).
			reader.start(0);
			int pictures = 0;
			for (int i = 0; i < 50; ++i) pictures += !reader.frameFor(i / 25.0).isNull();
			QCOMPARE(pictures, 50);
			QVERIFY(reader.frameFor(2.6).isNull()); // no stale picture beyond the end
		} else {
			qWarning("No MP4 encoder here: MP4 export not tested");
		}
		VideoRenderer::Output gif;
		gif.suffix = QStringLiteral("gif");
		QVERIFY2(renderer.render(p, gif, dir.filePath(QStringLiteral("out.gif")), {}, &error), qPrintable(error));
		QImageReader gifReader(dir.filePath(QStringLiteral("out.gif")));
		QVERIFY(gifReader.imageCount() >= 25);
		VideoRenderer::Output png;
		png.suffix = QStringLiteral("png");
		png.from = 1;
		QVERIFY2(renderer.render(p, png, dir.filePath(QStringLiteral("out.png")), {}, &error), qPrintable(error));
		QCOMPARE(QImage(dir.filePath(QStringLiteral("out.png"))).size(), QSize(320, 180));
		VideoRenderer::Output wavOut;
		wavOut.suffix = QStringLiteral("wav");
		QVERIFY2(renderer.render(p, wavOut, dir.filePath(QStringLiteral("out.wav")), {}, &error), qPrintable(error));
		Buffer mixed;
		QVERIFY(MediaCodec::decodeAudio(dir.filePath(QStringLiteral("out.wav")), &mixed, &error));
		QVERIFY(qAbs(mixed.seconds() - 2.0) < 0.01);
		// An empty project has nothing to export.
		QVERIFY(!renderer.render(makeNew(), wavOut, dir.filePath(QStringLiteral("empty.wav")), {}, &error));
	}

	// Real sound and video files from a folder (RYTE_MEDIA_SAMPLES), read like a user's: every
	// sound decodes to a sensible level; a video without sound says so instead of hanging.
	void realMediaSamples()
	{
		const QString folder = qEnvironmentVariable("RYTE_MEDIA_SAMPLES");
		if (folder.isEmpty()) {
			QSKIP("Set RYTE_MEDIA_SAMPLES to a folder of sound and video files");
		}
		const QFileInfoList files = QDir(folder).entryInfoList(QDir::Files);
		QVERIFY(!files.isEmpty());
		for (const QFileInfo &f : files) {
			const MediaCodec::MediaInfo info = MediaCodec::probe(f.filePath());
			Buffer b;
			QString error;
			const bool ok = MediaCodec::decodeAudio(f.filePath(), &b, &error);
			std::fprintf(stderr, "[media] %s: audio=%d video=%d %.2fs → %s %.2fs %d Hz peak %.1f dB\n", qPrintable(f.fileName()), info.hasAudio, info.hasVideo,
				info.duration, ok ? "decoded" : qPrintable(error), b.seconds(), b.rate, ok ? peakOf(b) : 0.0);
			QCOMPARE(ok, info.hasAudio);
			if (ok) {
				QVERIFY2(peakOf(b) <= 1.5 && peakOf(b) > -60, qPrintable(f.fileName()));
				QVERIFY2(info.duration <= 0 || qAbs(b.seconds() - info.duration) < 0.25, qPrintable(f.fileName()));
			}
			// A real video through the editor's export: seconds 1–4 at 1.5× speed make 2 s.
			if (info.hasVideo && info.duration > 4) {
				using namespace VideoProject;
				Project p = makeNew();
				p.width = 640;
				p.height = 360;
				p.fps = 24;
				Clip c;
				c.id = QStringLiteral("v");
				c.source = f.filePath();
				c.in = 1;
				c.out = 4;
				c.speed = 1.5;
				p.clips << c;
				QTemporaryDir dir;
				VideoRenderer renderer;
				VideoRenderer::Output o;
				const QString out = dir.filePath(QStringLiteral("part.mp4"));
				QVERIFY2(renderer.render(p, o, out, {}, &error), qPrintable(error));
				const MediaCodec::MediaInfo back = MediaCodec::probe(out);
				std::fprintf(stderr, "[media] %s exported: %.2fs %dx%d\n", qPrintable(f.fileName()), back.duration, back.width, back.height);
				QVERIFY(back.hasVideo);
				QVERIFY(qAbs(back.duration - 2.0) < 0.3);
				QCOMPARE(back.width, 640);
			}
		}
	}

	void peaksForDrawing()
	{
		const Buffer b = generate(Wave::Square, 1, 0.8, 1.0, 1000, 1);
		const auto p = peaks(b, 0, 0, b.frames(), 10);
		QCOMPARE(p.size(), size_t(10));
		QVERIFY(std::fabs(p[0].second - 0.8f) < 1e-6);
		QVERIFY(std::fabs(p[9].first + 0.8f) < 1e-6);
		QCOMPARE(timeText(62.345), QStringLiteral("1:02.345"));
	}
};

QTEST_MAIN(TestMedia)
#include "tst_media.moc"
