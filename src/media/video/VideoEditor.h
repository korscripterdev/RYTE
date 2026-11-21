#pragma once

#include "editor/EditorTab.h"
#include "media/video/VideoProject.h"
#include "office/common/Scriptable.h"

#include <functional>

class QDoubleSpinBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTimer;
class VideoRenderer;
class VideoTimelineView;

// Designer Studio › video: a multi-track non-linear editor for .ryvideo projects. Media bin,
// timeline (move, trim, split, ripple, snapping), titles and colour cards, per-clip speed,
// volume, opacity, position, scale, rotation, fades, colour correction and blur, a frame-accurate
// preview, and export to MP4, GIF, PNG and sound files. Everything is decoded, drawn and encoded
// inside RYTE (VideoRenderer, with Qt's media backend that ships with RYTE): nothing to install.
class VideoEditor : public EditorTab, public Scriptable
{
	Q_OBJECT

public:
	explicit VideoEditor(const QString &path, QWidget *parent = nullptr);
	~VideoEditor() override;
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("video"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;
	static bool handles(const QString &path);
	static bool createEmpty(const QString &path, QString *error);
	// A new project with one video, for "Edit Video" on a media file.
	static bool createFor(const QString &projectPath, const QString &media, QString *error);

	QString scriptKind() const override { return QStringLiteral("video"); }
	QJsonObject scriptState(const QJsonObject &query) const override;
	bool scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error) override;

	// The timeline calls these.
	VideoProject::Project &project() { return m_project; }
	QString selected() const { return m_selected; }
	void select(const QString &clipId);
	double playhead() const { return m_playhead; }
	void setPlayhead(double seconds);
	void edit(const QString &label, const std::function<void(VideoProject::Project &)> &fn, bool merge = false);

private:
	void buildToolbar();
	void refreshInspector();
	void importMedia();
	void addToTimeline(const QString &file);
	void addTitle();
	void addColor();
	void requestFrame();
	void renderFrame();
	void playPreview();
	void exportDialog();
	void projectSettings();
	VideoProject::MediaInfo info(const QString &file);

	QString m_path;
	bool m_modified = false;
	VideoProject::Project m_project;
	VideoRenderer *m_renderer;
	bool m_rendering = false; // a preview frame is being made (it runs the event loop)
	QString m_selected;
	double m_playhead = 0;
	QList<VideoProject::Project> m_undo, m_redo;
	VideoTimelineView *m_timeline;
	QListWidget *m_bin;
	QLabel *m_preview;
	QLabel *m_timecode;
	QLabel *m_status;
	QLabel *m_notice;
	QTimer *m_frameTimer;
	QString m_tempDir;
	// Inspector.
	QWidget *m_inspector;
	QDoubleSpinBox *m_start, *m_in, *m_out, *m_speed, *m_volume, *m_opacity, *m_x, *m_y, *m_scale, *m_rotation, *m_fadeIn, *m_fadeOut,
		*m_brightness, *m_contrast, *m_saturation, *m_blur, *m_fontSize;
	QCheckBox *m_gray, *m_mute;
	QLineEdit *m_text;
	bool m_updating = false;
};
