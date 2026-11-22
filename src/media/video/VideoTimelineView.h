#pragma once

// The video editor's timeline: tracks, clips (move, trim, snap), the ruler and the playhead.
#include "theme/ThemeManager.h"
#include "media/video/VideoEditor.h"

#include "office/common/EditorKit.h"

#include <QFileInfo>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <cmath>

class VideoTimelineView : public QWidget
{
	using Clip = VideoProject::Clip;
	using Project = VideoProject::Project;
	using Track = VideoProject::Track;

public:
	explicit VideoTimelineView(VideoEditor *editor) : QWidget(editor), m_editor(editor)
	{
		setFocusPolicy(Qt::StrongFocus);
		setMouseTracking(true);
		setMinimumHeight(180);
	}
	double pps = 40; // pixels per second
	double scroll = 0; // seconds at the left of the clips area

	static constexpr int kHeader = 64;
	static constexpr int kRuler = 22;
	static constexpr int kTrack = 44;

	QSize sizeHint() const override { return QSize(800, kRuler + kTrack * qMax(1, int(m_editor->project().tracks.size())) + 6); }

	double timeAt(double x) const { return qMax(0.0, scroll + (x - kHeader) / pps); }
	double xOf(double t) const { return kHeader + (t - scroll) * pps; }
	// Video tracks are drawn top-down from the highest, then audio tracks.
	QList<int> rows() const
	{
		QList<int> video, audio;
		const auto &tracks = m_editor->project().tracks;
		for (int i = 0; i < tracks.size(); ++i) (tracks[i].kind == Track::Video ? video : audio) << i;
		std::reverse(video.begin(), video.end());
		return video + audio;
	}
	int rowOfTrack(int track) const { return int(rows().indexOf(track)); }
	int trackAtY(double y) const
	{
		const int row = int((y - kRuler) / kTrack);
		const QList<int> r = rows();
		return row >= 0 && row < r.size() ? r[row] : -1;
	}
	QRectF clipRect(const Clip &c) const
	{
		const int row = rowOfTrack(c.track);
		return QRectF(xOf(c.start), kRuler + row * kTrack + 3, qMax(2.0, c.duration() * pps), kTrack - 6);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		const bool dark = palette().color(QPalette::Base).lightness() < 128;
		p.fillRect(rect(), dark ? QColor(0x1a, 0x1c, 0x21) : QColor(0xf2, 0xf3, 0xf5));
		const Project &proj = m_editor->project();
		const QList<int> r = rows();
		for (int row = 0; row < r.size(); ++row) {
			const Track &t = proj.tracks[r[row]];
			const QRect lane(0, kRuler + row * kTrack, width(), kTrack);
			p.fillRect(lane.adjusted(kHeader, 0, 0, 0), row % 2 ? (dark ? QColor(255, 255, 255, 6) : QColor(0, 0, 0, 6)) : Qt::transparent);
			p.fillRect(QRect(0, lane.top(), kHeader, kTrack), dark ? QColor(0x24, 0x27, 0x2e) : QColor(0xe4, 0xe6, 0xea));
			p.setPen(palette().color(QPalette::Text));
			// Muted and hidden tracks show the volume-off and eye icons at the right of the header.
			int textRight = kHeader - 8;
			const int iconSize = 14;
			for (const auto &[on, icon] : { std::pair { t.muted, "volume-off" }, std::pair { t.hidden, "eye-off" } }) {
				if (on) {
					textRight -= iconSize + 4;
					RYTE_THEME.icon(QString::fromLatin1(icon), palette().color(QPalette::Text))
						.paint(&p, QRect(textRight + 4, lane.top() + (kTrack - iconSize) / 2, iconSize, iconSize));
				}
			}
			p.drawText(QRect(6, lane.top(), textRight - 6, kTrack), Qt::AlignVCenter | Qt::AlignLeft,
				p.fontMetrics().elidedText(t.name, Qt::ElideRight, textRight - 6));
		}
		// Ruler.
		p.fillRect(QRect(0, 0, width(), kRuler), dark ? QColor(0x26, 0x29, 0x30) : QColor(0xdd, 0xe0, 0xe5));
		const double steps[] = { 0.1, 0.5, 1, 2, 5, 10, 30, 60, 120, 300, 600 };
		double step = 600;
		for (double s : steps) {
			if (s * pps >= 70) {
				step = s;
				break;
			}
		}
		p.setPen(palette().color(QPalette::Text));
		for (double t = std::floor(scroll / step) * step; xOf(t) < width(); t += step) {
			if (t < 0) continue;
			const double x = xOf(t);
			if (x < kHeader) continue;
			p.drawLine(QPointF(x, kRuler - 6), QPointF(x, kRuler));
			p.drawText(QPointF(x + 3, 14), VideoProject::timecode(t, proj.fps).mid(3, 5));
		}
		p.setClipRect(QRect(kHeader, 0, width() - kHeader, height()));
		for (const Clip &c : proj.clips) {
			QRectF cr = clipRect(c);
			if (m_dragging && c.id == m_editor->selected()) cr = m_dragRect;
			if (cr.right() < kHeader || cr.left() > width()) continue;
			const bool sel = c.id == m_editor->selected();
			QColor fill = c.kind == Clip::Title ? QColor(0xa2, 0x6b, 0xd9) : c.kind == Clip::Color ? QColor(0x7a, 0x7a, 0x84)
				: proj.tracks.value(c.track).kind == Track::Audio ? QColor(0x2e, 0xa4, 0x6a) : QColor(0x3a, 0x7b, 0xd5);
			QPainterPath path;
			path.addRoundedRect(cr, 5, 5);
			p.fillPath(path, fill);
			if (sel) p.strokePath(path, QPen(QColor(0xff, 0xc0, 0x30), 2));
			p.setPen(Qt::white);
			const QString label = c.kind == Clip::Title ? c.text : c.kind == Clip::Color ? c.color.name() : QFileInfo(c.source).fileName();
			p.drawText(cr.adjusted(6, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(label, Qt::ElideRight, int(cr.width() - 10)));
			if (c.speed != 1) p.drawText(cr.adjusted(0, 0, -4, -2), Qt::AlignRight | Qt::AlignBottom, QStringLiteral("%1×").arg(c.speed));
		}
		for (double m : proj.markers) {
			p.setPen(QPen(QColor(0xff, 0xb0, 0x20), 1));
			p.drawLine(QPointF(xOf(m), 0), QPointF(xOf(m), height()));
		}
		const double ph = xOf(m_editor->playhead());
		p.setPen(QPen(QColor(0xff, 0x40, 0x40), 1.5));
		p.drawLine(QPointF(ph, 0), QPointF(ph, height()));
	}

	// Snaps a time to the playhead and clip edges within 8 px.
	double snap(double t, const QString &ignore) const
	{
		double best = t, bestD = 8 / pps;
		const auto consider = [&](double v) {
			if (std::fabs(v - t) < bestD) {
				bestD = std::fabs(v - t);
				best = v;
			}
		};
		consider(m_editor->playhead());
		consider(0);
		for (const Clip &c : m_editor->project().clips) {
			if (c.id == ignore) continue;
			consider(c.start);
			consider(c.end());
		}
		return best;
	}

	void mousePressEvent(QMouseEvent *e) override
	{
		setFocus();
		const QPointF pos = e->position();
		if (pos.y() < kRuler || e->button() == Qt::RightButton) {
			if (e->button() == Qt::RightButton) {
				contextMenu(e->globalPosition().toPoint(), pos);
				return;
			}
			m_scrubbing = true;
			m_editor->setPlayhead(timeAt(pos.x()));
			return;
		}
		if (pos.x() < kHeader) {
			// Header: mute (audio) or hide (video) the track.
			const int track = trackAtY(pos.y());
			if (track < 0) return;
			m_editor->edit(VideoEditor::tr("Track"), [track](Project &p) {
				Track &t = p.tracks[track];
				if (t.kind == Track::Audio) t.muted = !t.muted; else t.hidden = !t.hidden;
			});
			return;
		}
		const Project &proj = m_editor->project();
		for (int i = int(proj.clips.size()) - 1; i >= 0; --i) {
			const QRectF r = clipRect(proj.clips[i]);
			if (!r.contains(pos)) continue;
			m_editor->select(proj.clips[i].id);
			m_dragging = true;
			m_press = pos;
			m_startRect = m_dragRect = r;
			m_mode = pos.x() < r.left() + 6 ? 1 : pos.x() > r.right() - 6 ? 2 : 0;
			m_original = proj.clips[i];
			return;
		}
		m_editor->select(QString());
		m_editor->setPlayhead(timeAt(pos.x()));
		m_scrubbing = true;
	}

	void mouseMoveEvent(QMouseEvent *e) override
	{
		const QPointF pos = e->position();
		if (!m_dragging && !m_scrubbing) {
			// Edge cursor over clip ends.
			Qt::CursorShape shape = Qt::ArrowCursor;
			for (const Clip &c : m_editor->project().clips) {
				const QRectF r = clipRect(c);
				if (r.contains(pos) && (pos.x() < r.left() + 6 || pos.x() > r.right() - 6)) shape = Qt::SizeHorCursor;
			}
			setCursor(shape);
			return;
		}
		if (m_scrubbing) {
			m_editor->setPlayhead(timeAt(pos.x()));
			return;
		}
		const double dt = (pos.x() - m_press.x()) / pps;
		Clip c = m_original;
		if (m_mode == 0) {
			c.start = snap(qMax(0.0, m_original.start + dt), c.id);
			const double endSnapped = snap(c.start + c.duration(), c.id);
			if (std::fabs(endSnapped - (c.start + c.duration())) > 1e-9) c.start = endSnapped - c.duration();
			const int track = trackAtY(pos.y());
			const auto &tracks = m_editor->project().tracks;
			if (track >= 0 && (tracks[track].kind == tracks.value(m_original.track).kind || c.kind != Clip::Media)) c.track = track;
		} else if (m_mode == 1) {
			// Left edge: later in the source and later on the timeline.
			const double t = snap(qBound(m_original.start - m_original.in / c.speed, m_original.start + dt, m_original.end() - 0.05), c.id);
			c.in = m_original.in + (t - m_original.start) * c.speed;
			c.start = t;
		} else {
			const double t = snap(qMax(m_original.start + 0.05, m_original.end() + dt), c.id);
			c.out = m_original.in + (t - m_original.start) * c.speed;
		}
		m_preview = c;
		m_dragRect = clipRect(c);
		update();
	}

	void mouseReleaseEvent(QMouseEvent *) override
	{
		if (m_dragging && m_dragRect != m_startRect) {
			const Clip c = m_preview;
			m_editor->edit(m_mode == 0 ? VideoEditor::tr("Move Clip") : VideoEditor::tr("Trim Clip"), [c](Project &p) {
				const int i = p.clipIndex(c.id);
				if (i >= 0) p.clips[i] = c;
			});
		}
		m_dragging = false;
		m_scrubbing = false;
		update();
	}

	void wheelEvent(QWheelEvent *e) override
	{
		if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
			const double t = timeAt(e->position().x());
			pps = qBound(2.0, pps * std::pow(1.002, e->angleDelta().y()), 2000.0);
			scroll = qMax(0.0, t - (e->position().x() - kHeader) / pps);
		} else {
			const int d = e->angleDelta().x() != 0 ? e->angleDelta().x() : e->angleDelta().y();
			scroll = qMax(0.0, scroll - d / pps * 0.5);
		}
		update();
	}

	void contextMenu(const QPoint &global, const QPointF &pos)
	{
		QMenu menu(this);
		const int track = trackAtY(pos.y());
		const double t = timeAt(pos.x());
		menu.addAction(VideoEditor::tr("Close Gap Here"), this, [this, track, t] {
			if (track >= 0) m_editor->edit(VideoEditor::tr("Close Gap"), [track, t](Project &p) { VideoProject::removeGap(p, track, t); });
		});
		menu.addAction(VideoEditor::tr("Add Marker"), this, [this, t] { m_editor->edit(VideoEditor::tr("Marker"), [t](Project &p) { p.markers << t; }); });
		menu.exec(global);
	}

private:
	VideoEditor *m_editor;
	bool m_dragging = false, m_scrubbing = false;
	int m_mode = 0; // 0 move, 1 left edge, 2 right edge
	QPointF m_press;
	QRectF m_startRect, m_dragRect;
	Clip m_original, m_preview;
};
