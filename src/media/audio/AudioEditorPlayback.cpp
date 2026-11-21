// Audio editor › playing and recording.
#include "media/audio/AudioEditor.h"

#include "media/audio/AudioEditorParts.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QLabel>
#include <QMediaDevices>
#include <QTimer>

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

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
