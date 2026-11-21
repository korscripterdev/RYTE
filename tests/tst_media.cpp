// The audio editor's engine: WAV in and out, edits and effects, measured on generated tones.
#include "media/AudioDsp.h"
#include "media/VideoProject.h"

#include <QTest>

#include <cmath>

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
		const MediaInfo mi = parseProbe(QStringLiteral("Input #0, mov,mp4\n  Duration: 00:01:02.50, start: 0.000000, bitrate: 1000 kb/s\n"
													  "    Stream #0:0(und): Video: h264 (High) (avc1 / 0x31637661), yuv420p, 1920x1080 [SAR 1:1 DAR 16:9], 4000 kb/s, 29.97 fps, 29.97 tbr\n"
													  "    Stream #0:1(und): Audio: aac (LC), 48000 Hz, stereo, fltp, 128 kb/s\n"));
		QCOMPARE(mi.duration, 62.5);
		QCOMPARE(mi.width, 1920);
		QVERIFY(mi.hasVideo && mi.hasAudio && !mi.isImage);
		QCOMPARE(mi.fps, 29.97);
		const MediaInfo png = parseProbe(QStringLiteral("Input #0, png_pipe\n  Duration: N/A, bitrate: N/A\n    Stream #0:0: Video: png, rgba(pc), 640x480, 25 tbr\n"));
		QVERIFY(png.isImage);
		QHash<QString, MediaInfo> infos;
		infos.insert(a.source, mi);
		Output out;
		const QStringList args = ffmpegArguments(p, out, QStringLiteral("out.mp4"), infos, [](const Clip &) { return QStringLiteral("title.png"); }, &error);
		QVERIFY2(!args.isEmpty(), qPrintable(error));
		const QString graph = args.at(args.indexOf(QStringLiteral("-filter_complex")) + 1);
		QVERIFY(graph.contains(QStringLiteral("setpts=(PTS-STARTPTS)/2")));
		QVERIFY(graph.contains(QStringLiteral("fade=t=in:st=0:d=1:alpha=1")));
		QVERIFY(graph.contains(QStringLiteral("atempo=2")));
		QVERIFY(graph.contains(QStringLiteral("adelay=1000:all=1")));
		QVERIFY(graph.contains(QStringLiteral("overlay=")));
		QVERIFY(args.contains(QStringLiteral("title.png")));
		QVERIFY(args.contains(QStringLiteral("libx264")));
		QCOMPARE(args.at(args.indexOf(QStringLiteral("-ss")) + 1), QStringLiteral("2"));
		QCOMPARE(args.last(), QStringLiteral("out.mp4"));
		Output partOut;
		partOut.from = 3;
		partOut.to = 4;
		partOut.container = QStringLiteral("png");
		const QStringList frame = ffmpegArguments(p, partOut, QStringLiteral("f.png"), infos, nullptr, &error);
		QCOMPARE(frame.at(frame.indexOf(QStringLiteral("-ss")) + 1), QStringLiteral("6"));
		QVERIFY(frame.contains(QStringLiteral("-frames:v")));
		QCOMPARE(timecode(62.5, 30), QStringLiteral("00:01:02:15"));
		QCOMPARE(progressSeconds(QStringLiteral("out_time_ms=1500000")), 1.5);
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
