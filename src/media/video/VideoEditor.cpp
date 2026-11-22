#include "media/video/VideoEditor.h"
#include "media/video/VideoTimelineView.h"

#include "media/codec/MediaProbe.h"
#include "media/video/VideoRenderer.h"
#include "office/common/EditorKit.h"

#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>

using namespace VideoProject;

// ---- Timeline --------------------------------------------------------------------------------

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
	const MediaInfo info = MediaCodec::probe(media);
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
	, m_renderer(new VideoRenderer(this))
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
	m_preview->setMinimumSize(320, 90); // low, so a short editor keeps the buttons below it visible
	m_preview->setStyleSheet(QStringLiteral("QLabel { background: black; color: #888; }"));
	m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	ml->addWidget(m_preview, 1);
	auto *transport = new QHBoxLayout;
	const auto tbtn = [monitor, transport](const QString &text, const QString &tip) {
		auto *b = new QToolButton(monitor);
		EditorKit::setThemeIcon(b, text);
		b->setToolTip(tip);
		b->setAccessibleName(tip);
		b->setAutoRaise(true);
		transport->addWidget(b);
		return b;
	};
	connect(tbtn(QStringLiteral("skip-back"), tr("Start (Home)")), &QToolButton::clicked, this, [this] { setPlayhead(0); });
	connect(tbtn(QStringLiteral("chevron-left"), tr("One frame back (←)")), &QToolButton::clicked, this, [this] { setPlayhead(m_playhead - 1 / m_project.fps); });
	QToolButton *play = tbtn(QStringLiteral("play"), tr("Render a quick preview from the playhead and play it"));
	play->setText(tr("Play"));
	play->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(play, &QToolButton::clicked, this, &VideoEditor::playPreview);
	connect(tbtn(QStringLiteral("chevron-right"), tr("One frame forward (→)")), &QToolButton::clicked, this, [this] { setPlayhead(m_playhead + 1 / m_project.fps); });
	connect(tbtn(QStringLiteral("skip-forward"), tr("End (End)")), &QToolButton::clicked, this, [this] { setPlayhead(m_project.duration()); });
	m_timecode = new QLabel(monitor);
	transport->addStretch();
	ml->addLayout(transport);
	ml->addWidget(m_timecode, 0, Qt::AlignHCenter); // its own line: never cut off beside the buttons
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
	// The splitter may not squeeze the fields under their own width (they were cut off at the right).
	scroll->setMinimumWidth(m_inspector->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width() + 2);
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
	QDir(m_tempDir).removeRecursively();
}

void VideoEditor::buildToolbar()
{
	QToolBar *bar = EditorKit::toolBar(this);
	static_cast<QVBoxLayout *>(layout())->addWidget(bar);
	EditorKit::button(bar, tr("Save"), tr("Save the project (Ctrl+S)"), [this] { save(); });
	EditorKit::button(bar, tr("Export…"), tr("Render MP4, WebM, GIF, MP3 or WAV"), [this] { exportDialog(); });
	bar->addSeparator();
	EditorKit::iconButton(bar, QStringLiteral("undo"), tr("Undo (Ctrl+Z)"), [this] {
		if (!m_undo.isEmpty()) {
			m_redo << m_project;
			m_project = m_undo.takeLast();
			m_timeline->update();
			refreshInspector();
			requestFrame();
		}
	});
	EditorKit::iconButton(bar, QStringLiteral("redo"), tr("Redo (Ctrl+Y)"), [this] {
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
	return m_renderer->info(file);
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
