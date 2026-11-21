#include "media/VideoEditor.h"

#include "core/Env.h"
#include "office/EditorKit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressDialog>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>

#ifdef RYTE_HAS_MULTIMEDIA
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QVideoWidget>
#endif

#include <cmath>

using namespace VideoProject;

// ---- Timeline --------------------------------------------------------------------------------

class VideoTimelineView : public QWidget
{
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
			p.drawText(QRect(6, lane.top(), kHeader - 8, kTrack), Qt::AlignVCenter | Qt::AlignLeft,
				t.name + (t.muted ? QStringLiteral(" 🔇") : QString()) + (t.hidden ? QStringLiteral(" ⊘") : QString()));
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
			p.drawText(QPointF(x + 3, 14), timecode(t, proj.fps).mid(3, 5));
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
			if (track >= 0) m_editor->edit(VideoEditor::tr("Close Gap"), [track, t](Project &p) { removeGap(p, track, t); });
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

// ---- Editor ----------------------------------------------------------------------------------

bool VideoEditor::handles(const QString &path)
{
	return QFileInfo(path).suffix().compare(QLatin1String("ryvideo"), Qt::CaseInsensitive) == 0;
}

bool VideoEditor::createEmpty(const QString &path, QString *error)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(toJson(makeNew(), QFileInfo(path).absolutePath())) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

bool VideoEditor::createFor(const QString &projectPath, const QString &media, QString *error)
{
	Project p = makeNew();
	const QString ff = Env::findTool(QStringLiteral("ffmpeg"));
	const MediaInfo info = ff.isEmpty() ? MediaInfo() : probe(ff, media);
	Clip c;
	c.id = newId();
	c.source = QFileInfo(media).absoluteFilePath();
	c.out = info.duration > 0 ? info.duration : 10;
	c.track = info.hasVideo ? 0 : 2;
	if (info.width > 0 && info.height > 0) {
		p.width = info.width / 2 * 2;
		p.height = info.height / 2 * 2;
	}
	if (info.fps > 0) p.fps = qRound(info.fps * 100) / 100.0;
	p.clips << c;
	QSaveFile f(projectPath);
	if (!f.open(QIODevice::WriteOnly) || f.write(toJson(p, QFileInfo(projectPath).absolutePath())) < 0 || !f.commit()) {
		*error = f.errorString();
		return false;
	}
	return true;
}

VideoEditor::VideoEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_frameTimer(new QTimer(this))
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	m_tempDir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("ryte-video-") + QUuid::createUuid().toString(QUuid::Id128).left(8));
	QDir().mkpath(m_tempDir);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	m_timeline = new VideoTimelineView(this);
	buildToolbar();
	m_notice = new QLabel(this);
	m_notice->setObjectName(QStringLiteral("Muted"));
	m_notice->setWordWrap(true);
	m_notice->setContentsMargins(10, 4, 10, 4);
	m_notice->hide();
	layout->addWidget(m_notice);

	auto *vsplit = new QSplitter(Qt::Vertical, this);
	auto *top = new QSplitter(vsplit);
	// Media bin.
	auto *binBox = new QWidget(top);
	auto *bl = new QVBoxLayout(binBox);
	bl->setContentsMargins(4, 4, 4, 4);
	auto *binTitle = new QLabel(tr("Media (double-click to add at the playhead)"), binBox);
	binTitle->setObjectName(QStringLiteral("Muted"));
	binTitle->setWordWrap(true);
	m_bin = new QListWidget(binBox);
	auto *importButton = new QToolButton(binBox);
	importButton->setText(tr("Import…"));
	importButton->setAutoRaise(true);
	bl->addWidget(binTitle);
	bl->addWidget(m_bin, 1);
	bl->addWidget(importButton);
	connect(importButton, &QToolButton::clicked, this, &VideoEditor::importMedia);
	connect(m_bin, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) { addToTimeline(item->data(Qt::UserRole).toString()); });
	// Monitor.
	auto *monitor = new QWidget(top);
	auto *ml = new QVBoxLayout(monitor);
	ml->setContentsMargins(4, 4, 4, 4);
	m_preview = new QLabel(monitor);
	m_preview->setAlignment(Qt::AlignCenter);
	m_preview->setMinimumSize(320, 180);
	m_preview->setStyleSheet(QStringLiteral("QLabel { background: black; color: #888; }"));
	m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	ml->addWidget(m_preview, 1);
	auto *transport = new QHBoxLayout;
	const auto tbtn = [monitor, transport](const QString &text, const QString &tip) {
		auto *b = new QToolButton(monitor);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		transport->addWidget(b);
		return b;
	};
	connect(tbtn(QStringLiteral("⏮"), tr("Start (Home)")), &QToolButton::clicked, this, [this] { setPlayhead(0); });
	connect(tbtn(QStringLiteral("◀"), tr("One frame back (←)")), &QToolButton::clicked, this, [this] { setPlayhead(m_playhead - 1 / m_project.fps); });
	connect(tbtn(tr("▶ Play"), tr("Render a quick preview from the playhead and play it")), &QToolButton::clicked, this, &VideoEditor::playPreview);
	connect(tbtn(QStringLiteral("▶"), tr("One frame forward (→)")), &QToolButton::clicked, this, [this] { setPlayhead(m_playhead + 1 / m_project.fps); });
	connect(tbtn(QStringLiteral("⏭"), tr("End (End)")), &QToolButton::clicked, this, [this] { setPlayhead(m_project.duration()); });
	m_timecode = new QLabel(monitor);
	transport->addWidget(m_timecode, 1, Qt::AlignRight);
	ml->addLayout(transport);
	// Inspector.
	auto *scroll = new QScrollArea(top);
	scroll->setWidgetResizable(true);
	m_inspector = new QWidget(scroll);
	auto *form = new QFormLayout(m_inspector);
	const auto spin = [this](double min, double max, int decimals, const QString &suffix = QString()) {
		auto *s = new QDoubleSpinBox(m_inspector);
		s->setRange(min, max);
		s->setDecimals(decimals);
		s->setSingleStep(decimals > 1 ? 0.05 : decimals == 1 ? 0.1 : 1);
		s->setSuffix(suffix);
		return s;
	};
	m_start = spin(0, 1e6, 3, tr(" s"));
	m_in = spin(0, 1e6, 3, tr(" s"));
	m_out = spin(0, 1e6, 3, tr(" s"));
	m_speed = spin(0.1, 16, 2, QStringLiteral("×"));
	m_volume = spin(0, 8, 2);
	m_opacity = spin(0, 1, 2);
	m_x = spin(-8192, 8192, 0, tr(" px"));
	m_y = spin(-8192, 8192, 0, tr(" px"));
	m_scale = spin(0.01, 20, 2, QStringLiteral("×"));
	m_rotation = spin(-360, 360, 1, QStringLiteral("°"));
	m_fadeIn = spin(0, 60, 2, tr(" s"));
	m_fadeOut = spin(0, 60, 2, tr(" s"));
	m_brightness = spin(-1, 1, 2);
	m_contrast = spin(0, 3, 2);
	m_saturation = spin(0, 3, 2);
	m_blur = spin(0, 50, 1);
	m_fontSize = spin(4, 1000, 0, tr(" px"));
	m_gray = new QCheckBox(tr("Black and white"), m_inspector);
	m_mute = new QCheckBox(tr("Mute its sound"), m_inspector);
	m_text = new QLineEdit(m_inspector);
	form->addRow(tr("Start"), m_start);
	form->addRow(tr("Source in"), m_in);
	form->addRow(tr("Source out"), m_out);
	form->addRow(tr("Speed"), m_speed);
	form->addRow(tr("Volume"), m_volume);
	form->addRow(m_mute);
	form->addRow(tr("Opacity"), m_opacity);
	form->addRow(tr("X"), m_x);
	form->addRow(tr("Y"), m_y);
	form->addRow(tr("Scale"), m_scale);
	form->addRow(tr("Rotation"), m_rotation);
	form->addRow(tr("Fade in"), m_fadeIn);
	form->addRow(tr("Fade out"), m_fadeOut);
	form->addRow(tr("Brightness"), m_brightness);
	form->addRow(tr("Contrast"), m_contrast);
	form->addRow(tr("Saturation"), m_saturation);
	form->addRow(tr("Blur"), m_blur);
	form->addRow(m_gray);
	form->addRow(tr("Title text"), m_text);
	form->addRow(tr("Title size"), m_fontSize);
	auto *colorButton = new QToolButton(m_inspector);
	colorButton->setText(tr("Colour…"));
	colorButton->setAutoRaise(true);
	form->addRow(tr("Title / card colour"), colorButton);
	scroll->setWidget(m_inspector);
	top->addWidget(binBox);
	top->addWidget(monitor);
	top->addWidget(scroll);
	top->setStretchFactor(1, 1);
	top->setSizes({ 200, 700, 280 });
	vsplit->addWidget(top);
	vsplit->addWidget(m_timeline);
	vsplit->setSizes({ 460, 230 });
	layout->addWidget(vsplit, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setContentsMargins(10, 3, 10, 3);
	layout->addWidget(m_status);

	const auto applyInspector = [this] {
		if (m_updating || m_selected.isEmpty()) return;
		const QString id = m_selected;
		Clip c = m_project.clips.value(m_project.clipIndex(id));
		c.start = m_start->value();
		c.in = m_in->value();
		c.out = qMax(c.in + 0.04, m_out->value());
		c.speed = m_speed->value();
		c.volume = m_volume->value();
		c.muted = m_mute->isChecked();
		c.opacity = m_opacity->value();
		c.x = m_x->value();
		c.y = m_y->value();
		c.scale = m_scale->value();
		c.rotation = m_rotation->value();
		c.fadeIn = m_fadeIn->value();
		c.fadeOut = m_fadeOut->value();
		c.brightness = m_brightness->value();
		c.contrast = m_contrast->value();
		c.saturation = m_saturation->value();
		c.blur = m_blur->value();
		c.grayscale = m_gray->isChecked();
		c.text = m_text->text();
		c.fontSize = m_fontSize->value();
		edit(tr("Clip Properties"), [c](Project &p) {
			const int i = p.clipIndex(c.id);
			if (i >= 0) p.clips[i] = c;
		}, true);
	};
	for (QDoubleSpinBox *b : { m_start, m_in, m_out, m_speed, m_volume, m_opacity, m_x, m_y, m_scale, m_rotation, m_fadeIn, m_fadeOut, m_brightness, m_contrast,
			 m_saturation, m_blur, m_fontSize }) {
		connect(b, &QDoubleSpinBox::editingFinished, this, applyInspector);
	}
	connect(m_gray, &QCheckBox::toggled, this, applyInspector);
	connect(m_mute, &QCheckBox::toggled, this, applyInspector);
	connect(m_text, &QLineEdit::editingFinished, this, applyInspector);
	connect(colorButton, &QToolButton::clicked, this, [this] {
		const int i = m_project.clipIndex(m_selected);
		if (i < 0) return;
		const QColor c = EditorKit::pickColor(this, m_project.clips[i].color, tr("Colour"), true);
		if (!c.isValid()) return;
		const QString id = m_selected;
		edit(tr("Colour"), [id, c](Project &p) {
			const int k = p.clipIndex(id);
			if (k >= 0) p.clips[k].color = c;
		});
	});

	m_frameTimer->setSingleShot(true);
	m_frameTimer->setInterval(160);
	connect(m_frameTimer, &QTimer::timeout, this, &VideoEditor::renderFrame);

	const auto shortcut = [this](const QKeySequence &k, std::function<void()> fn) {
		auto *a = new QAction(this);
		a->setShortcut(k);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
		addAction(a);
	};
	shortcut(QKeySequence::Undo, [this] {
		if (m_undo.isEmpty()) return;
		m_redo << m_project;
		m_project = m_undo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		m_timeline->update();
		refreshInspector();
		requestFrame();
	});
	shortcut(QKeySequence::Redo, [this] {
		if (m_redo.isEmpty()) return;
		m_undo << m_project;
		m_project = m_redo.takeLast();
		m_modified = true;
		emit modificationChanged(true);
		m_timeline->update();
		refreshInspector();
		requestFrame();
	});
	shortcut(QKeySequence(Qt::Key_S), [this] {
		if (m_selected.isEmpty()) return;
		const QString id = m_selected;
		const double at = m_playhead;
		edit(tr("Split"), [id, at](Project &p) { split(p, id, at); });
	});
	shortcut(QKeySequence(Qt::Key_Delete), [this] {
		if (m_selected.isEmpty() || !m_timeline->hasFocus()) return;
		const QString id = m_selected;
		m_selected.clear();
		edit(tr("Delete Clip"), [id](Project &p) {
			const int i = p.clipIndex(id);
			if (i >= 0) p.clips.removeAt(i);
		});
	});
	shortcut(QKeySequence(Qt::Key_Left), [this] { if (m_timeline->hasFocus()) setPlayhead(m_playhead - 1 / m_project.fps); });
	shortcut(QKeySequence(Qt::Key_Right), [this] { if (m_timeline->hasFocus()) setPlayhead(m_playhead + 1 / m_project.fps); });
	shortcut(QKeySequence(Qt::Key_Home), [this] { setPlayhead(0); });
	shortcut(QKeySequence(Qt::Key_End), [this] { setPlayhead(m_project.duration()); });
	reload();
}

VideoEditor::~VideoEditor()
{
	if (m_frameProcess) {
		m_frameProcess->kill();
		m_frameProcess->waitForFinished(2000);
	}
	QDir(m_tempDir).removeRecursively();
}

QString VideoEditor::ffmpeg() const
{
	return Env::findTool(QStringLiteral("ffmpeg"));
}

void VideoEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save the project (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export…"), tr("Render MP4, WebM, GIF, MP3 or WAV"), [this] { exportDialog(); });
	bar->addSeparator();
	EditorKit::button(bar, QStringLiteral("↶"), tr("Undo (Ctrl+Z)"), [this] {
		if (!m_undo.isEmpty()) {
			m_redo << m_project;
			m_project = m_undo.takeLast();
			m_timeline->update();
			refreshInspector();
			requestFrame();
		}
	});
	EditorKit::button(bar, QStringLiteral("↷"), tr("Redo (Ctrl+Y)"), [this] {
		if (!m_redo.isEmpty()) {
			m_undo << m_project;
			m_project = m_redo.takeLast();
			m_timeline->update();
			refreshInspector();
			requestFrame();
		}
	});
	bar->addSeparator();
	EditorKit::button(bar, tr("Import…"), tr("Add video, sound and pictures to the media list"), [this] { importMedia(); });
	EditorKit::button(bar, tr("Title"), tr("A text title at the playhead"), [this] { addTitle(); });
	EditorKit::button(bar, tr("Colour Card"), tr("A plain colour at the playhead"), [this] { addColor(); });
	EditorKit::button(bar, tr("Split (S)"), tr("Cut the selected clip at the playhead"), [this] {
		if (m_selected.isEmpty()) return;
		const QString id = m_selected;
		const double at = m_playhead;
		edit(tr("Split"), [id, at](Project &p) { split(p, id, at); });
	});
	EditorKit::button(bar, tr("Delete"), tr("Remove the selected clip (Delete)"), [this] {
		if (m_selected.isEmpty()) return;
		const QString id = m_selected;
		m_selected.clear();
		edit(tr("Delete Clip"), [id](Project &p) {
			const int i = p.clipIndex(id);
			if (i >= 0) p.clips.removeAt(i);
		});
	});
	QMenu *tracks = EditorKit::menuButton(bar, tr("Tracks"), tr("Add tracks"));
	EditorKit::add(tracks, tr("Add Video Track"), [this] {
		edit(tr("Add Track"), [](Project &p) {
			int n = 1;
			for (const Track &t : p.tracks) n += t.kind == Track::Video;
			p.tracks << Track { Track::Video, QStringLiteral("V%1").arg(n) };
		});
		m_timeline->updateGeometry();
	});
	EditorKit::add(tracks, tr("Add Audio Track"), [this] {
		edit(tr("Add Track"), [](Project &p) {
			int n = 1;
			for (const Track &t : p.tracks) n += t.kind == Track::Audio;
			p.tracks << Track { Track::Audio, QStringLiteral("A%1").arg(n) };
		});
		m_timeline->updateGeometry();
	});
	EditorKit::button(bar, tr("Project…"), tr("Frame size, frame rate, background"), [this] { projectSettings(); });
	EditorKit::button(bar, tr("Zoom to Fit"), tr("The whole timeline"), [this] {
		m_timeline->scroll = 0;
		m_timeline->pps = qMax(2.0, (m_timeline->width() - VideoTimelineView::kHeader - 20) / qMax(1.0, m_project.duration()));
		m_timeline->update();
	});
}

QString VideoEditor::title() const
{
	return QFileInfo(m_path).fileName();
}

bool VideoEditor::isModified() const
{
	return m_modified;
}

VideoProject::MediaInfo VideoEditor::info(const QString &file)
{
	auto it = m_infos.find(file);
	if (it == m_infos.end()) {
		const QString ff = ffmpeg();
		it = m_infos.insert(file, ff.isEmpty() ? MediaInfo() : probe(ff, file));
	}
	return it.value();
}

void VideoEditor::reload()
{
	QString error;
	Project p = makeNew();
	QFile f(m_path);
	if (f.exists() && (!f.open(QIODevice::ReadOnly) || !fromJson(f.readAll(), QFileInfo(m_path).absolutePath(), &p, &error))) {
		m_notice->setText(tr("Could not open %1: %2").arg(QFileInfo(m_path).fileName(), error.isEmpty() ? f.errorString() : error));
		m_notice->show();
		p = makeNew();
	} else if (ffmpeg().isEmpty()) {
		m_notice->setText(tr("The video editor renders with ffmpeg, which was not found. Install it (it must be on PATH) to see frames and export."));
		m_notice->show();
	} else {
		m_notice->hide();
	}
	m_project = p;
	m_undo.clear();
	m_redo.clear();
	m_bin->clear();
	QSet<QString> sources;
	for (const Clip &c : m_project.clips) {
		if (!c.source.isEmpty() && c.kind == Clip::Media) sources.insert(c.source);
	}
	for (const QString &s : sources) {
		auto *item = new QListWidgetItem(QFileInfo(s).fileName(), m_bin);
		item->setData(Qt::UserRole, s);
		item->setToolTip(s);
		if (!QFileInfo::exists(s)) item->setText(QFileInfo(s).fileName() + tr(" (missing)"));
	}
	m_selected.clear();
	m_modified = false;
	m_playhead = 0;
	m_timeline->update();
	refreshInspector();
	requestFrame();
	emit modificationChanged(false);
}

void VideoEditor::edit(const QString &label, const std::function<void(Project &)> &fn, bool merge)
{
	Q_UNUSED(label);
	if (!merge || m_undo.isEmpty()) {
		m_undo << m_project;
		if (m_undo.size() > 300) m_undo.removeFirst();
	}
	m_redo.clear();
	fn(m_project);
	m_modified = true;
	emit modificationChanged(true);
	m_timeline->update();
	refreshInspector();
	requestFrame();
	m_status->setText(tr("%n clip(s)", nullptr, int(m_project.clips.size())) + QStringLiteral(" · ") + tr("length %1").arg(timecode(m_project.duration(), m_project.fps)));
}

void VideoEditor::select(const QString &clipId)
{
	m_selected = clipId;
	m_timeline->update();
	refreshInspector();
}

void VideoEditor::setPlayhead(double seconds)
{
	m_playhead = qMax(0.0, seconds);
	m_timecode->setText(timecode(m_playhead, m_project.fps) + QStringLiteral(" / ") + timecode(m_project.duration(), m_project.fps));
	m_timeline->update();
	requestFrame();
}

void VideoEditor::refreshInspector()
{
	m_updating = true;
	const int i = m_project.clipIndex(m_selected);
	m_inspector->setEnabled(i >= 0);
	if (i >= 0) {
		const Clip &c = m_project.clips[i];
		m_start->setValue(c.start);
		m_in->setValue(c.in);
		m_out->setValue(c.out);
		m_speed->setValue(c.speed);
		m_volume->setValue(c.volume);
		m_mute->setChecked(c.muted);
		m_opacity->setValue(c.opacity);
		m_x->setValue(c.x);
		m_y->setValue(c.y);
		m_scale->setValue(c.scale);
		m_rotation->setValue(c.rotation);
		m_fadeIn->setValue(c.fadeIn);
		m_fadeOut->setValue(c.fadeOut);
		m_brightness->setValue(c.brightness);
		m_contrast->setValue(c.contrast);
		m_saturation->setValue(c.saturation);
		m_blur->setValue(c.blur);
		m_gray->setChecked(c.grayscale);
		m_text->setText(c.text);
		m_fontSize->setValue(c.fontSize);
		m_text->setEnabled(c.kind == Clip::Title);
		m_fontSize->setEnabled(c.kind == Clip::Title);
	}
	m_updating = false;
	m_timecode->setText(timecode(m_playhead, m_project.fps) + QStringLiteral(" / ") + timecode(m_project.duration(), m_project.fps));
}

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
	if (!mi.hasVideo && !mi.hasAudio && ffmpeg().isEmpty()) {
		m_status->setText(tr("ffmpeg is needed to read media files"));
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

QString VideoEditor::titleImage(const Clip &c)
{
	const QString key = QStringLiteral("%1|%2|%3|%4|%5x%6").arg(c.text).arg(c.fontSize).arg(c.color.name(QColor::HexArgb), c.background.name(QColor::HexArgb)).arg(m_project.width).arg(m_project.height);
	if (m_titleCache.contains(key) && QFileInfo::exists(m_titleCache.value(key))) {
		return m_titleCache.value(key);
	}
	// A full-frame transparent picture with the text centred; QPainter draws every script.
	QImage img(m_project.width, m_project.height, QImage::Format_ARGB32);
	img.fill(c.background);
	QPainter p(&img);
	p.setRenderHint(QPainter::TextAntialiasing);
	QFont f;
	f.setPixelSize(qMax(4, int(c.fontSize)));
	f.setBold(true);
	p.setFont(f);
	p.setPen(QColor(0, 0, 0, 120));
	p.drawText(img.rect().translated(2, 3), Qt::AlignCenter | Qt::TextWordWrap, c.text);
	p.setPen(c.color);
	p.drawText(img.rect(), Qt::AlignCenter | Qt::TextWordWrap, c.text);
	p.end();
	const QString path = QDir(m_tempDir).filePath(QStringLiteral("title-%1.png").arg(m_titleCache.size()));
	img.save(path);
	m_titleCache.insert(key, path);
	return path;
}

void VideoEditor::requestFrame()
{
	m_frameTimer->start();
}

void VideoEditor::renderFrame()
{
	const QString ff = ffmpeg();
	if (ff.isEmpty()) {
		m_preview->setText(tr("ffmpeg not found"));
		return;
	}
	if (m_frameProcess && m_frameProcess->state() != QProcess::NotRunning) {
		m_frameTimer->start(); // still busy with the last one
		return;
	}
	for (const Clip &c : m_project.clips) {
		if (c.kind == Clip::Media && !c.source.isEmpty()) info(c.source);
	}
	Output out;
	out.container = QStringLiteral("png");
	out.from = m_playhead;
	out.to = m_playhead + 1.0 / m_project.fps;
	const double aspect = double(m_project.width) / m_project.height;
	out.width = qMin(m_project.width, qMax(64, m_preview->width()));
	out.height = int(out.width / aspect);
	const QString file = QDir(m_tempDir).filePath(QStringLiteral("frame.png"));
	QString error;
	const QStringList args = ffmpegArguments(m_project, out, file, m_infos, [this](const Clip &c) { return titleImage(c); }, &error);
	if (args.isEmpty()) {
		m_preview->setText(error);
		return;
	}
	if (!m_frameProcess) {
		m_frameProcess = new QProcess(this);
		connect(m_frameProcess, &QProcess::finished, this, [this, file](int code) {
			if (code == 0) {
				const QPixmap pm(file);
				if (!pm.isNull()) m_preview->setPixmap(pm.scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
			} else {
				m_preview->setText(QString::fromLocal8Bit(m_frameProcess->readAllStandardError()).trimmed().right(240));
			}
		});
	}
	QFile::remove(file);
	m_frameProcess->start(ff, args);
}

void VideoEditor::playPreview()
{
	const QString ff = ffmpeg();
	if (ff.isEmpty()) {
		m_status->setText(tr("ffmpeg not found"));
		return;
	}
	// A quick, small render of up to a minute from the playhead.
	Output out;
	out.container = QStringLiteral("mp4");
	out.preset = QStringLiteral("ultrafast");
	out.crf = 30;
	out.width = qMin(960, m_project.width);
	out.height = int(out.width * double(m_project.height) / m_project.width) / 2 * 2;
	out.from = m_playhead;
	out.to = qMin(m_project.duration(), m_playhead + 60);
	if (out.to <= out.from) {
		out.from = 0;
		out.to = qMin(m_project.duration(), 60.0);
	}
	const QString file = QDir(m_tempDir).filePath(QStringLiteral("preview.mp4"));
	QString error;
	const QStringList args = ffmpegArguments(m_project, out, file, m_infos, [this](const Clip &c) { return titleImage(c); }, &error);
	if (args.isEmpty()) {
		m_status->setText(error);
		return;
	}
	QProgressDialog progress(tr("Preparing the preview…"), tr("Cancel"), 0, 100, this);
	progress.setWindowModality(Qt::WindowModal);
	QProcess p;
	p.start(ff, QStringList { QStringLiteral("-progress"), QStringLiteral("pipe:1"), QStringLiteral("-nostats") } + args);
	while (!p.waitForFinished(100)) {
		while (p.canReadLine()) {
			const double s = progressSeconds(QString::fromLatin1(p.readLine()));
			if (s >= 0) progress.setValue(int(100 * s / qMax(0.1, out.to - out.from)));
		}
		QCoreApplication::processEvents();
		if (progress.wasCanceled()) {
			p.kill();
			return;
		}
	}
	progress.close();
	if (p.exitCode() != 0) {
		EditorKit::showError(this, tr("Preview"), QString::fromLocal8Bit(p.readAllStandardError()).trimmed().right(600));
		return;
	}
#ifdef RYTE_HAS_MULTIMEDIA
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(tr("Preview"));
	auto *l = new QVBoxLayout(dialog);
	auto *video = new QVideoWidget(dialog);
	l->addWidget(video);
	auto *player = new QMediaPlayer(dialog);
	auto *audio = new QAudioOutput(dialog);
	player->setAudioOutput(audio);
	player->setVideoOutput(video);
	player->setSource(QUrl::fromLocalFile(file));
	dialog->resize(out.width, out.height + 40);
	dialog->show();
	player->play();
#else
	m_status->setText(tr("Preview rendered to %1 (this build cannot play video)").arg(QDir::toNativeSeparators(file)));
#endif
}

void VideoEditor::exportDialog()
{
	const QString ff = ffmpeg();
	if (ff.isEmpty()) {
		EditorKit::showError(this, tr("Export"), tr("Exporting needs ffmpeg on PATH."));
		return;
	}
	QDialog d(this);
	d.setWindowTitle(tr("Export Video"));
	auto *form = new QFormLayout(&d);
	auto *format = new QComboBox(&d);
	format->addItem(tr("MP4 (H.264 + AAC)"), QStringLiteral("mp4"));
	format->addItem(tr("WebM (VP9 + Opus)"), QStringLiteral("webm"));
	format->addItem(tr("Animated GIF"), QStringLiteral("gif"));
	format->addItem(tr("Sound only: MP3"), QStringLiteral("mp3"));
	format->addItem(tr("Sound only: WAV"), QStringLiteral("wav"));
	auto *size = new QComboBox(&d);
	size->addItem(tr("Project size (%1×%2)").arg(m_project.width).arg(m_project.height), 0);
	size->addItem(QStringLiteral("3840×2160"), 2160);
	size->addItem(QStringLiteral("1920×1080"), 1080);
	size->addItem(QStringLiteral("1280×720"), 720);
	size->addItem(QStringLiteral("854×480"), 480);
	auto *quality = new QSpinBox(&d);
	quality->setRange(0, 51);
	quality->setValue(20);
	quality->setToolTip(tr("CRF: lower is better quality and a larger file (18–28 is usual)"));
	auto *preset = new QComboBox(&d);
	preset->addItems({ QStringLiteral("ultrafast"), QStringLiteral("veryfast"), QStringLiteral("fast"), QStringLiteral("medium"), QStringLiteral("slow"), QStringLiteral("veryslow") });
	preset->setCurrentText(QStringLiteral("medium"));
	form->addRow(tr("Format"), format);
	form->addRow(tr("Size"), size);
	form->addRow(tr("Quality (CRF)"), quality);
	form->addRow(tr("Speed"), preset);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	const QString ext = format->currentData().toString();
	const QString path = EditorKit::saveFileName(this, tr("Export Video"), QFileInfo(m_path).completeBaseName() + QLatin1Char('.') + ext, QStringLiteral("*.%1").arg(ext));
	if (path.isEmpty()) return;
	for (const Clip &c : m_project.clips) {
		if (c.kind == Clip::Media && !c.source.isEmpty()) info(c.source);
	}
	Output out;
	out.container = ext;
	out.crf = quality->value();
	out.preset = preset->currentText();
	out.audioOnly = ext == QLatin1String("mp3") || ext == QLatin1String("wav");
	const int h = size->currentData().toInt();
	if (h > 0) {
		out.height = h;
		out.width = int(h * double(m_project.width) / m_project.height) / 2 * 2;
	}
	QString error;
	const QStringList args = ffmpegArguments(m_project, out, path, m_infos, [this](const Clip &c) { return titleImage(c); }, &error);
	if (args.isEmpty()) {
		EditorKit::showError(this, tr("Export"), error);
		return;
	}
	QProgressDialog progress(tr("Exporting %1…").arg(QFileInfo(path).fileName()), tr("Cancel"), 0, 1000, this);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(0);
	QProcess p;
	p.start(ff, QStringList { QStringLiteral("-progress"), QStringLiteral("pipe:1"), QStringLiteral("-nostats") } + args);
	const double total = qMax(0.1, m_project.duration());
	while (!p.waitForFinished(100)) {
		while (p.canReadLine()) {
			const double s = progressSeconds(QString::fromLatin1(p.readLine()));
			if (s >= 0) progress.setValue(int(1000 * s / total));
		}
		QCoreApplication::processEvents();
		if (progress.wasCanceled()) {
			p.kill();
			p.waitForFinished(3000);
			QFile::remove(path);
			return;
		}
	}
	progress.close();
	if (p.exitCode() != 0) {
		EditorKit::showError(this, tr("Export"), QString::fromLocal8Bit(p.readAllStandardError()).trimmed().right(800));
		return;
	}
	m_status->setText(tr("Exported %1").arg(QDir::toNativeSeparators(path)));
}

void VideoEditor::projectSettings()
{
	QList<EditorKit::Field> f { { tr("Width"), double(m_project.width), 16, 8192, 0, tr(" px") }, { tr("Height"), double(m_project.height), 16, 8192, 0, tr(" px") },
		{ tr("Frame rate"), m_project.fps, 1, 240, 3, tr(" fps") } };
	if (!EditorKit::askNumbers(this, tr("Project"), f)) return;
	const int w = int(f[0].value) / 2 * 2, h = int(f[1].value) / 2 * 2;
	const double fps = f[2].value;
	edit(tr("Project Settings"), [w, h, fps](Project &p) {
		p.width = w;
		p.height = h;
		p.fps = fps;
	});
	m_titleCache.clear();
}

bool VideoEditor::save()
{
	return saveAs(m_path);
}

bool VideoEditor::saveAs(const QString &path)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(toJson(m_project, QFileInfo(path).absolutePath())) < 0 || !f.commit()) {
		EditorKit::showError(this, tr("Save"), f.errorString());
		return false;
	}
	m_path = path;
	m_modified = false;
	emit titleChanged();
	emit modificationChanged(false);
	return true;
}

QJsonObject VideoEditor::scriptState(const QJsonObject &) const
{
	const QJsonObject doc = QJsonDocument::fromJson(toJson(m_project, QString())).object();
	QJsonObject out = doc;
	out.insert(QStringLiteral("kind"), scriptKind());
	out.insert(QStringLiteral("path"), m_path);
	out.insert(QStringLiteral("playhead"), m_playhead);
	out.insert(QStringLiteral("duration"), m_project.duration());
	out.insert(QStringLiteral("selected"), m_selected);
	return out;
}

// Operations: { "op": "addMedia", "file", "start"?, "track"? }, { "op": "addTitle", "text", "start", "duration" },
// { "op": "set", "clip", properties as in the project file }, { "op": "split", "clip", "at" }, { "op": "remove", "clip" },
// { "op": "playhead", "at" }
bool VideoEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	Project p = m_project;
	int changed = 0;
	QJsonArray created;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		if (op == QLatin1String("addMedia")) {
			const QString file = o.value(QStringLiteral("file")).toString();
			if (!QFileInfo::exists(file)) {
				*error = QStringLiteral("No such file: %1").arg(file);
				return false;
			}
			const MediaInfo mi = info(QFileInfo(file).absoluteFilePath());
			Clip c;
			c.id = newId();
			c.source = QFileInfo(file).absoluteFilePath();
			c.start = o.value(QStringLiteral("start")).toDouble(m_playhead);
			c.out = mi.duration > 0 && !mi.isImage ? mi.duration : 5;
			c.track = qBound(0, o.value(QStringLiteral("track")).toInt(mi.hasVideo ? 0 : 2), int(p.tracks.size()) - 1);
			p.clips << c;
			created.append(c.id);
		} else if (op == QLatin1String("addTitle")) {
			Clip c;
			c.id = newId();
			c.kind = Clip::Title;
			c.text = o.value(QStringLiteral("text")).toString();
			c.start = o.value(QStringLiteral("start")).toDouble(m_playhead);
			c.out = qMax(0.1, o.value(QStringLiteral("duration")).toDouble(4));
			c.track = 1;
			p.clips << c;
			created.append(c.id);
		} else if (op == QLatin1String("set") || op == QLatin1String("split") || op == QLatin1String("remove")) {
			const int i = p.clipIndex(o.value(QStringLiteral("clip")).toString());
			if (i < 0) {
				*error = QStringLiteral("No clip \"%1\"").arg(o.value(QStringLiteral("clip")).toString());
				return false;
			}
			if (op == QLatin1String("remove")) {
				p.clips.removeAt(i);
			} else if (op == QLatin1String("split")) {
				QString id;
				if (!split(p, p.clips[i].id, o.value(QStringLiteral("at")).toDouble(), &id)) {
					*error = QStringLiteral("The time is not inside the clip");
					return false;
				}
				created.append(id);
			} else {
				// Through JSON so every property is checked the same way as a file.
				QJsonObject whole = QJsonDocument::fromJson(toJson(p, QString())).object();
				QJsonArray clips = whole.value(QStringLiteral("clips")).toArray();
				QJsonObject c = clips[i].toObject();
				for (auto it = o.begin(); it != o.end(); ++it) {
					if (it.key() != QLatin1String("op") && it.key() != QLatin1String("clip") && it.key() != QLatin1String("id")) c.insert(it.key(), it.value());
				}
				clips[i] = c;
				whole.insert(QStringLiteral("clips"), clips);
				Project checked;
				if (!fromJson(QJsonDocument(whole).toJson(), QString(), &checked, error)) return false;
				p = checked;
			}
		} else if (op == QLatin1String("playhead")) {
			setPlayhead(o.value(QStringLiteral("at")).toDouble());
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	edit(tr("Extension Change"), [&p](Project &target) { target = p; });
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
		result->insert(QStringLiteral("created"), created);
	}
	return true;
}
