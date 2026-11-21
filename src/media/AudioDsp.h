#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <cmath>
#include <complex>
#include <vector>

// The audio editor's engine: sounds as 32-bit float channels, edits, effects and analysis. Pure
// code (Qt Core only), so every effect is unit-tested.
namespace AudioDsp {

struct Buffer {
	int rate = 48000;
	std::vector<std::vector<float>> channels; // all the same length
	qint64 frames() const { return channels.empty() ? 0 : qint64(channels.front().size()); }
	int channelCount() const { return int(channels.size()); }
	double seconds() const { return rate > 0 ? double(frames()) / rate : 0; }
	bool isEmpty() const { return frames() == 0; }
};

Buffer make(int channels, int rate, qint64 frames);

// WAV: PCM 8/16/24/32-bit and 32-bit float in; 16-bit, 24-bit or 32-bit float out.
bool fromWav(const QByteArray &data, Buffer *out, QString *error);
QByteArray toWav(const Buffer &b, int bits); // 16, 24 or 32 (float)
// Raw interleaved float32 little-endian (what ffmpeg -f f32le writes).
Buffer fromF32(const QByteArray &pcm, int channels, int rate);
QByteArray toF32(const Buffer &b, qint64 from = 0, qint64 to = -1);

// A range of frames [from, to).
struct Range {
	qint64 from = 0, to = 0;
	qint64 length() const { return to - from; }
};
Range clamp(const Buffer &b, Range r);

// Edits.
Buffer slice(const Buffer &b, Range r);
void remove(Buffer &b, Range r);
void insert(Buffer &b, qint64 at, const Buffer &other); // converted to b's channels and rate
void mixIn(Buffer &b, qint64 at, const Buffer &other, double gain);
void silence(Buffer &b, Range r);
void insertSilence(Buffer &b, qint64 at, qint64 frames);
Buffer convert(const Buffer &b, int channels, int rate);

// Effects on a range (all channels).
void gain(Buffer &b, Range r, double dB);
// Peak (dBFS, ≤ 0) or, when `rms` is set, average loudness. Returns the gain applied in dB.
double normalize(Buffer &b, Range r, double targetDb, bool rms = false);
enum class Curve { Linear, Logarithmic, Exponential, SCurve };
void fade(Buffer &b, Range r, bool in, Curve curve);
void reverse(Buffer &b, Range r);
void invert(Buffer &b, Range r);
void removeDc(Buffer &b, Range r);
// Speed changes pitch with it (resampling); stretch keeps the pitch (overlap-add); pitch keeps
// the length. The range changes length for speed and stretch.
void changeSpeed(Buffer &b, Range r, double factor);
void timeStretch(Buffer &b, Range r, double factor);
void pitchShift(Buffer &b, Range r, double semitones);

struct EqBand {
	enum Type { LowShelf, Peak, HighShelf, LowPass, HighPass, Notch } type = Peak;
	double frequency = 1000;
	double gainDb = 0;
	double q = 0.707;
};
void equalize(Buffer &b, Range r, const QList<EqBand> &bands);
double eqResponse(const QList<EqBand> &bands, double frequency, int rate); // dB, for the curve

struct Dynamics {
	double thresholdDb = -18;
	double ratio = 4;
	double attackMs = 10;
	double releaseMs = 120;
	double makeupDb = 0;
	double kneeDb = 6;
};
void compress(Buffer &b, Range r, const Dynamics &d);
void limit(Buffer &b, Range r, double ceilingDb, double releaseMs = 50);
void gate(Buffer &b, Range r, double thresholdDb, double attackMs, double holdMs, double releaseMs);

// Spectral noise reduction: a noise print from a quiet part, then subtraction over the range.
struct NoiseProfile {
	int fftSize = 2048;
	std::vector<double> magnitude; // average per bin
	bool isValid() const { return !magnitude.empty(); }
};
NoiseProfile captureNoise(const Buffer &b, Range r, int fftSize = 2048);
void reduceNoise(Buffer &b, Range r, const NoiseProfile &profile, double reductionDb, double sensitivity);

struct ReverbSettings {
	double roomSize = 0.6;
	double damping = 0.5;
	double wet = 0.3;
	double dry = 0.8;
	double width = 1.0;
};
void reverb(Buffer &b, Range r, const ReverbSettings &s);
void echo(Buffer &b, Range r, double delayMs, double feedback, double mix);

void toMono(Buffer &b);
void swapChannels(Buffer &b);
void pan(Buffer &b, Range r, double position); // -1 left … 1 right
void resample(Buffer &b, int newRate);

enum class Wave { Sine, Square, Triangle, Sawtooth, WhiteNoise, PinkNoise };
Buffer generate(Wave wave, double frequency, double amplitude, double seconds, int rate, int channels);

// Analysis.
struct Stats {
	double peakDb = -INFINITY;
	double rmsDb = -INFINITY;
	double dcOffset = 0;
	double lufs = -INFINITY; // integrated loudness (ITU-R BS.1770, gated)
	qint64 clipped = 0;		 // samples at full scale
};
Stats analyze(const Buffer &b, Range r);
// Magnitudes (dB) of `bins` frequencies 0…rate/2, averaged over the range.
std::vector<double> spectrum(const Buffer &b, Range r, int fftSize = 4096);
// Peak bars for drawing: `columns` (min, max) pairs of one channel.
std::vector<std::pair<float, float>> peaks(const Buffer &b, int channel, qint64 from, qint64 to, int columns);

void fft(std::vector<std::complex<double>> &a, bool inverse); // size a power of two

QString timeText(double seconds); // 1:02.345

} // namespace AudioDsp
