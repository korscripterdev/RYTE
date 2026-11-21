#pragma once

#include "editor/EditorTab.h"
#include "media/audio/AudioDsp.h"
#include "office/common/Scriptable.h"

#include <QPointer>

#include <functional>

class QLabel;
class QTimer;
class WaveView;
class AudioBufferPlayer;

// Designer Studio › sound: a waveform and spectral editor in the manner of Adobe Audition.
// WAV natively; MP3, M4A, FLAC, OGG, Opus, WMA and the sound of videos through Qt's media backend,
// which ships with RYTE (MediaCodec): nothing to install. Select, cut, copy, paste, mix-paste, trim,
// silence; amplify, normalize, fades, reverse, invert, DC offset, speed, time stretch, pitch,
// parametric EQ, compressor, limiter, gate, noise reduction (noise print), reverb, echo, pan,
// mono, channel swap, resample; tone and noise generators; statistics, loudness and frequency
// analysis; markers; playback, looping and recording.
class AudioEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit AudioEditor(const QString &path, QWidget *parent = nullptr);
	~AudioEditor() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("music"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);

	QString scriptKind() const override { return QStringLiteral("audio"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// The view calls these.
	const AudioDsp::Buffer &buffer() const { return m_buffer; }
	AudioDsp::Range selection() const;
	void setSelection(qint64 from, qint64 to);
	qint64 playhead() const { return m_playhead; }
	void setPlayhead(qint64 frame);
	const QList<QPair<qint64, QString>> &markers() const { return m_markers; }
	// One undo step; `fn` gets the buffer and the selection (it may change both).
	void edit(const QString &label, const std::function<void(AudioDsp::Buffer &, AudioDsp::Range &)> &fn);
	// Runs a processing function on the selection (all when there is none).
	void process(const QString &label, const std::function<void(AudioDsp::Buffer &, AudioDsp::Range)> &fn);

private:
	void buildToolbar();
	void updateStatus();
	void play(bool fromSelection);
	void stop();
	void record();
	void effectDialog(const QString &title, const QList<QPair<QString, QList<double>>> &params,
		const std::function<void(AudioDsp::Buffer &, AudioDsp::Range, const QList<double> &)> &apply);
	void eqDialog();
	void statistics();
	void frequencyAnalysis();
	void generateDialog();
	bool loadFile(const QString &path, QString *error);
	bool writeFile(const QString &path, QString *error);

	QString m_path;
	bool m_modified = false;
	AudioDsp::Buffer m_buffer;
	qint64 m_selFrom = 0, m_selTo = 0;
	qint64 m_playhead = 0;
	QList<QPair<qint64, QString>> m_markers;
	AudioDsp::Buffer m_clipboard;
	AudioDsp::NoiseProfile m_noise;
	QList<AudioDsp::Buffer> m_undo, m_redo;
	QStringList m_undoLabels, m_redoLabels;
	WaveView *m_view;
	QLabel *m_status;
	QLabel *m_notice;
	QTimer *m_playTimer;
	AudioBufferPlayer *m_player = nullptr;
	bool m_loop = false;
};
