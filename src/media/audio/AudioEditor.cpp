#include "media/audio/AudioEditor.h"
#include "media/audio/AudioEditorParts.h"

#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"

#include "office/common/EditorKit.h"

#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QProgressDialog>
#include <QTimer>
#include <QVBoxLayout>

#ifdef RYTE_HAS_MULTIMEDIA
#endif

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

// ---- Playback ---------------------------------------------------------------------------------

// ---- Waveform view ----------------------------------------------------------------------------

// ---- Editor ----------------------------------------------------------------------------------

bool AudioEditor::handles(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return suffix == QLatin1String("wave") || MediaCodec::audioSuffixes().contains(suffix);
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
	// WAV by RYTE itself, every other format by Qt's media backend (ships with RYTE).
	QProgressDialog progress(tr("Opening %1…").arg(QFileInfo(path).fileName()), tr("Cancel"), 0, 1000, this);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(800);
	Buffer b;
	const bool ok = MediaCodec::decodeAudio(path, &b, error, [&progress](double f) {
		progress.setValue(int(f * 1000));
		return !progress.wasCanceled();
	});
	progress.close();
	if (ok) m_buffer = std::move(b);
	return ok;
}

bool AudioEditor::writeFile(const QString &path, QString *error)
{
	QProgressDialog progress(tr("Saving %1…").arg(QFileInfo(path).fileName()), tr("Cancel"), 0, 1000, this);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(800);
	const double seconds = qMax(0.01, m_buffer.seconds());
	const bool ok = MediaCodec::encodeAudio(path, m_buffer, error, 256, 16, [&](double s) {
		progress.setValue(int(1000 * s / seconds));
		return !progress.wasCanceled();
	});
	progress.close();
	return ok;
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

bool AudioEditor::save()
{
	// A format this computer cannot write (WMA, Opus…) is saved as a new file.
	if (m_path.isEmpty() || !QFileInfo(m_path).isWritable() || !MediaCodec::canWriteAudio(QFileInfo(m_path).suffix())) {
		const QString path = EditorKit::saveFileName(this, tr("Save Sound"), QFileInfo(m_path).completeBaseName() + QStringLiteral(".wav"),
			MediaCodec::audioSaveFilter());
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

