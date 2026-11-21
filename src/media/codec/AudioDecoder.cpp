#include "media/codec/AudioDecoder.h"

#include "media/codec/MediaProbe.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

namespace MediaCodec {

namespace {

bool readWavFile(const QString &path, AudioDsp::Buffer *out, QString *error, bool *handled)
{
	*handled = false;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		*error = f.errorString();
		*handled = true;
		return false;
	}
	const QByteArray head = f.peek(12);
	if (!head.startsWith("RIFF") || head.mid(8, 4) != "WAVE" || f.size() > 2LL * 1024 * 1024 * 1024) {
		return false;
	}
	QString wavError;
	if (AudioDsp::fromWav(f.readAll(), out, &wavError)) {
		*handled = true;
		return true;
	}
	return false; // compressed WAV (ADPCM, µ-law…): the media backend reads those
}

} // namespace

bool decodeAudio(const QString &path, AudioDsp::Buffer *out, QString *error, const std::function<bool(double)> &progress, double maxSeconds)
{
	bool handled = false;
	if (readWavFile(path, out, error, &handled)) {
		return true;
	}
	if (handled) {
		return false; // the file could not be opened
	}
	if (!QFileInfo(path).isFile()) {
		*error = QCoreApplication::translate("MediaCodec", "The file does not exist");
		return false;
	}
	QAudioDecoder decoder;
	QAudioFormat want;
	want.setSampleFormat(QAudioFormat::Float); // the source's rate and channels, as float
	decoder.setAudioFormat(want);
	decoder.setSource(QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()));
	AudioDsp::Buffer b;
	bool finished = false, failed = false, cancelled = false, tooLong = false;
	QString decodeError;
	QElapsedTimer sinceData;
	QObject::connect(&decoder, &QAudioDecoder::bufferReady, &decoder, [&] {
		const QAudioBuffer buffer = decoder.read();
		if (!buffer.isValid() || cancelled || tooLong) return;
		const QAudioFormat f = buffer.format();
		const int channels = f.channelCount();
		if (channels <= 0) return;
		if (b.channels.empty()) {
			b.rate = f.sampleRate();
			b.channels.assign(size_t(channels), {});
		}
		if (int(b.channels.size()) != channels) return; // a stream that changes layout: keep the first
		const qsizetype frames = buffer.frameCount();
		// The backend may keep the stream's own sample format (FLAC comes as 32-bit integers) even
		// though float was asked for: convert whatever arrives.
		const QAudioFormat::SampleFormat sf = f.sampleFormat();
		const auto sample = [&](qsizetype i) -> float {
			switch (sf) {
			case QAudioFormat::UInt8: return (buffer.constData<quint8>()[i] - 128) / 128.0f;
			case QAudioFormat::Int16: return buffer.constData<qint16>()[i] / 32768.0f;
			case QAudioFormat::Int32: return float(buffer.constData<qint32>()[i] / 2147483648.0);
			default: return buffer.constData<float>()[i];
			}
		};
		for (int c = 0; c < channels; ++c) {
			std::vector<float> &ch = b.channels[size_t(c)];
			const size_t at = ch.size();
			ch.resize(at + size_t(frames));
			for (qsizetype i = 0; i < frames; ++i) ch[at + size_t(i)] = sample(i * channels + c);
		}
		if (b.rate > 0 && double(b.frames()) / b.rate > maxSeconds) {
			tooLong = true;
			decoder.stop();
		}
		sinceData.restart();
		if (progress && decoder.duration() > 0 && !progress(qBound(0.0, double(decoder.position()) / decoder.duration(), 1.0))) {
			cancelled = true;
			decoder.stop();
		}
	});
	QObject::connect(&decoder, &QAudioDecoder::finished, &decoder, [&] { finished = true; });
	QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &decoder, [&](QAudioDecoder::Error) {
		decodeError = decoder.errorString();
		failed = true;
	});
	sinceData.start();
	decoder.start();
	// A file without a sound track never finishes: after a while without any sound, ask what the
	// file holds; and give up when the decoder stalls.
	bool checkedTracks = false;
	while (!finished && !failed && !cancelled && !tooLong) {
		QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 20);
		if (b.channels.empty() && !checkedTracks && sinceData.elapsed() > 3000) {
			checkedTracks = true;
			const MediaInfo info = probe(path);
			if (!info.hasAudio) {
				decoder.stop();
				*error = info.isValid() ? QCoreApplication::translate("MediaCodec", "The file has no sound") : QCoreApplication::translate("MediaCodec", "This is not a sound or video file RYTE can read");
				return false;
			}
		}
		if (sinceData.elapsed() > 30000) {
			decoder.stop();
			*error = QCoreApplication::translate("MediaCodec", "Reading the sound stopped responding");
			return false;
		}
	}
	if (cancelled) {
		*error = QCoreApplication::translate("MediaCodec", "Cancelled");
		return false;
	}
	if (tooLong) {
		*error = QCoreApplication::translate("MediaCodec", "The sound is too long to edit in memory");
		return false;
	}
	if (failed && b.isEmpty()) {
		*error = decodeError.isEmpty() ? QCoreApplication::translate("MediaCodec", "The sound could not be read") : decodeError;
		return false;
	}
	if (b.isEmpty()) {
		*error = QCoreApplication::translate("MediaCodec", "The file has no sound");
		return false;
	}
	*out = std::move(b);
	return true;
}

} // namespace MediaCodec
