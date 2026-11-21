// Video editor › media: the media list, adding files, titles and colour cards.
#include "media/video/VideoEditor.h"

#include "core/Env.h"
#include "office/common/EditorKit.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>

#include <cmath>

using namespace VideoProject;

void VideoEditor::importMedia()
{
	const QStringList files = QFileDialog::getOpenFileNames(this, tr("Import Media"), QFileInfo(m_path).absolutePath(),
		tr("Media (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mp3 *.wav *.flac *.ogg *.m4a *.aac *.png *.jpg *.jpeg *.gif *.webp *.bmp);;All files (*)"));
	for (const QString &f : files) {
		auto *item = new QListWidgetItem(QFileInfo(f).fileName(), m_bin);
		item->setData(Qt::UserRole, QFileInfo(f).absoluteFilePath());
		item->setToolTip(f);
		const MediaInfo mi = info(QFileInfo(f).absoluteFilePath());
		if (mi.duration > 0) item->setText(QStringLiteral("%1  (%2)").arg(QFileInfo(f).fileName(), timecode(mi.duration, 30).mid(3, 5)));
	}
}

void VideoEditor::addToTimeline(const QString &file)
{
	const MediaInfo mi = info(file);
	if (!mi.isValid()) {
		m_status->setText(tr("%1 is not a sound, video or picture RYTE can read").arg(QFileInfo(file).fileName()));
		return;
	}
	Clip c;
	c.id = newId();
	c.kind = Clip::Media;
	c.source = file;
	c.start = m_playhead;
	c.out = mi.isImage ? 5 : (mi.duration > 0 ? mi.duration : 5);
	// The first video (or audio) track that is free at the playhead.
	const Track::Kind want = mi.hasVideo ? Track::Video : Track::Audio;
	int track = -1;
	for (int t = 0; t < m_project.tracks.size() && track < 0; ++t) {
		if (m_project.tracks[t].kind != want) continue;
		bool free = true;
		for (const Clip &o : m_project.clips) {
			if (o.track == t && o.start < c.start + c.duration() && o.end() > c.start) free = false;
		}
		if (free) track = t;
	}
	if (track < 0) {
		for (int t = 0; t < m_project.tracks.size(); ++t) {
			if (m_project.tracks[t].kind == want) { track = t; break; }
		}
	}
	c.track = qMax(0, track);
	edit(tr("Add Clip"), [c](Project &p) { p.clips << c; });
	select(c.id);
}

void VideoEditor::addTitle()
{
	Clip c;
	c.id = newId();
	c.kind = Clip::Title;
	c.text = tr("Title");
	c.start = m_playhead;
	c.in = 0;
	c.out = 4;
	c.fadeIn = c.fadeOut = 0.5;
	for (int t = int(m_project.tracks.size()) - 1; t >= 0; --t) {
		if (m_project.tracks[t].kind == Track::Video) {
			c.track = t; // the top video track
			break;
		}
	}
	edit(tr("Add Title"), [c](Project &p) { p.clips << c; });
	select(c.id);
}

void VideoEditor::addColor()
{
	const QColor col = EditorKit::pickColor(this, Qt::black, tr("Colour Card"));
	if (!col.isValid()) return;
	Clip c;
	c.id = newId();
	c.kind = Clip::Color;
	c.color = col;
	c.start = m_playhead;
	c.out = 3;
	c.track = 0;
	edit(tr("Add Colour Card"), [c](Project &p) { p.clips << c; });
	select(c.id);
}
