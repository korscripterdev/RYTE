#include "media/codec/MediaWriter.h"

#include "media/codec/MediaProbe.h"
#include "media/codec/FfmpegFallback.h"

#include <QAudioBuffer>
#include <QAudioBufferInput>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoFrameInput>

namespace MediaCodec {

bool canEncode(QMediaFormat::FileFormat container, QMediaFormat::AudioCodec audio, QMediaFormat::VideoCodec video)
{
	if (FfmpegFallback::needed()) return FfmpegFallback::canEncode(container, audio, video);
	QMediaFormat f(container);
	if (!f.supportedFileFormats(QMediaFormat::Encode).contains(container)) {
		return false;
	}
	if (audio != QMediaFormat::AudioCodec::Unspecified && !f.supportedAudioCodecs(QMediaFormat::Encode).contains(audio)) {
		return false;
	}
	if (video != QMediaFormat::VideoCodec::Unspecified && !f.supportedVideoCodecs(QMediaFormat::Encode).contains(video)) {
		return false;
	}
	return true;
}

QMediaFormat::VideoCodec bestMp4VideoCodec()
{
	if (canEncode(QMediaFormat::MPEG4, QMediaFormat::AudioCodec::Unspecified, QMediaFormat::VideoCodec::H264)) return QMediaFormat::VideoCodec::H264;
	if (canEncode(QMediaFormat::MPEG4, QMediaFormat::AudioCodec::Unspecified, QMediaFormat::VideoCodec::MPEG4)) return QMediaFormat::VideoCodec::MPEG4;
	return QMediaFormat::VideoCodec::Unspecified;
}

namespace {

// Interleaved float samples waiting to be sent, cut into the pieces the encoder wants.
struct SoundQueue {
	int channels = 2;
	std::vector<float> samples;
	size_t read = 0;
	qint64 framesAvailable() const { return qint64(samples.size() - read) / channels; }
	void append(const AudioDsp::Buffer &b)
	{
		const qint64 n = b.frames();
		const size_t at = samples.size();
		samples.resize(at + size_t(n * channels));
		for (qint64 i = 0; i < n; ++i) {
			for (int c = 0; c < channels; ++c) {
				const int src = b.channelCount() == 0 ? -1 : qMin(c, b.channelCount() - 1);
				samples[at + size_t(i * channels + c)] = src < 0 ? 0.0f : b.channels[size_t(src)][size_t(i)];
			}
		}
	}
	QByteArray take(qint64 frames)
	{
		frames = qMin(frames, framesAvailable());
		QByteArray out(reinterpret_cast<const char *>(samples.data() + read), qsizetype(frames * channels * sizeof(float)));
		read += size_t(frames * channels);
		if (read > 1 << 20) { // drop what was sent now and then
			samples.erase(samples.begin(), samples.begin() + qptrdiff(read));
			read = 0;
		}
		return out;
	}
};

} // namespace

bool writeMedia(const WriterSettings &s, const FrameSource &frames, const SoundSource &sound, const std::function<bool(double)> &progress, QString *error)
{
	if (FfmpegFallback::needed()) return FfmpegFallback::write(s, frames, sound, progress, error);
	const bool hasVideo = s.videoCodec != QMediaFormat::VideoCodec::Unspecified && frames;
	const bool hasAudio = s.audioCodec != QMediaFormat::AudioCodec::Unspecified && sound;
	if (!hasVideo && !hasAudio) {
		*error = QCoreApplication::translate("MediaCodec", "Nothing to write");
		return false;
	}
	if (!canEncode(s.container, hasAudio ? s.audioCodec : QMediaFormat::AudioCodec::Unspecified,
			hasVideo ? s.videoCodec : QMediaFormat::VideoCodec::Unspecified)) {
		*error = QCoreApplication::translate("MediaCodec", "This computer has no encoder for that format");
		return false;
	}
	QFile::remove(s.path);
	QMediaCaptureSession session;
	QVideoFrameInput videoIn;
	QAudioBufferInput audioIn;
	QMediaRecorder recorder;
	session.setRecorder(&recorder);
	if (hasVideo) session.setVideoFrameInput(&videoIn);
	if (hasAudio) session.setAudioBufferInput(&audioIn);
	QMediaFormat format(s.container);
	if (hasVideo) format.setVideoCodec(s.videoCodec);
	if (hasAudio) format.setAudioCodec(s.audioCodec);
	recorder.setMediaFormat(format);
	recorder.setOutputLocation(QUrl::fromLocalFile(QFileInfo(s.path).absoluteFilePath()));
	recorder.setQuality(QMediaRecorder::VeryHighQuality);
	if (hasVideo) {
		recorder.setVideoResolution(s.size);
		recorder.setVideoFrameRate(s.fps);
		if (s.videoBitRate > 0) {
			recorder.setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
			recorder.setVideoBitRate(s.videoBitRate);
		}
	}
	if (hasAudio) {
		recorder.setAudioSampleRate(s.sampleRate);
		recorder.setAudioChannelCount(s.channels);
		if (s.audioBitRate > 0) recorder.setAudioBitRate(s.audioBitRate);
	}
	QString recorderError;
	QObject::connect(&recorder, &QMediaRecorder::errorOccurred, &recorder, [&](QMediaRecorder::Error, const QString &message) { recorderError = message; });

	recorder.record();
	if (!waitUntil([&] { return !recorderError.isEmpty() || recorder.recorderState() == QMediaRecorder::RecordingState; }, 15000) || !recorderError.isEmpty()) {
		*error = recorderError.isEmpty() ? QCoreApplication::translate("MediaCodec", "The encoder did not start") : recorderError;
		recorder.stop();
		QFile::remove(s.path);
		return false;
	}

	QAudioFormat af;
	af.setSampleFormat(QAudioFormat::Float);
	af.setSampleRate(s.sampleRate);
	af.setChannelCount(s.channels);
	// MP3 encoders lose sound unless it comes in whole MP3 frames (1152 samples); the others take it too.
	const qint64 chunkFrames = 1152;
	SoundQueue queue;
	queue.channels = s.channels;
	bool videoEnded = !hasVideo, soundEnded = !hasAudio;
	bool soundSourceDone = !hasAudio;
	qint64 videoIndex = 0, soundFrames = 0;
	QVideoFrame pendingFrame;
	QAudioBuffer pendingSound;
	bool cancelled = false;
	QElapsedTimer stall;
	stall.start();
	while (recorderError.isEmpty()) {
		bool progressed = false;
		const double videoTime = s.fps > 0 ? videoIndex / s.fps : 0;
		const double soundTime = double(soundFrames) / qMax(1, s.sampleRate);
		if (!videoEnded) {
			if (!pendingFrame.isValid()) {
				QImage img;
				if (!frames(videoIndex, &img) || img.isNull()) {
					videoEnded = true;
				} else {
					if (img.size() != s.size) img = img.scaled(s.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
					pendingFrame = QVideoFrame(img.convertToFormat(QImage::Format_RGBA8888));
					pendingFrame.setStartTime(qint64(videoIndex * 1000000.0 / s.fps));
					pendingFrame.setEndTime(qint64((videoIndex + 1) * 1000000.0 / s.fps));
				}
			}
			if (pendingFrame.isValid() && videoIn.sendVideoFrame(pendingFrame)) {
				pendingFrame = QVideoFrame();
				++videoIndex;
				progressed = true;
			}
		}
		// Sound keeps pace with the pictures, so the file is interleaved.
		if (!soundEnded && (videoEnded || soundTime <= videoTime + 0.5)) {
			if (!pendingSound.isValid()) {
				while (!soundSourceDone && queue.framesAvailable() < chunkFrames) {
					AudioDsp::Buffer chunk;
					if (!sound(&chunk)) {
						soundSourceDone = true;
					} else {
						queue.append(chunk);
					}
				}
				const qint64 n = qMin(chunkFrames, queue.framesAvailable());
				if (n <= 0) {
					soundEnded = true;
				} else {
					pendingSound = QAudioBuffer(queue.take(n), af, qint64(soundFrames * 1000000.0 / s.sampleRate));
				}
			}
			if (pendingSound.isValid() && audioIn.sendAudioBuffer(pendingSound)) {
				soundFrames += pendingSound.frameCount();
				pendingSound = QAudioBuffer();
				progressed = true;
			}
		}
		if (videoEnded && soundEnded) {
			break;
		}
		if (progress && !progress(qMax(videoTime, soundTime))) {
			cancelled = true;
			break;
		}
		if (progressed) {
			stall.restart();
			QCoreApplication::processEvents(QEventLoop::AllEvents);
		} else {
			QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 10);
			if (stall.elapsed() > 60000) {
				recorderError = QCoreApplication::translate("MediaCodec", "The encoder stopped responding");
			}
		}
	}
	recorder.stop();
	waitUntil([&] { return recorder.recorderState() == QMediaRecorder::StoppedState; }, 120000);
	if (cancelled) {
		QFile::remove(s.path);
		*error = QCoreApplication::translate("MediaCodec", "Cancelled");
		return false;
	}
	if (!recorderError.isEmpty()) {
		QFile::remove(s.path);
		*error = recorderError;
		return false;
	}
	if (QFileInfo(s.path).size() <= 0) {
		*error = QCoreApplication::translate("MediaCodec", "The encoder wrote nothing");
		return false;
	}
	return true;
}

} // namespace MediaCodec
