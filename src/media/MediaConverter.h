#pragma once

// Converting sound and video files, many at once: drop files in, pick the format, convert.
// ffmpeg does every format when it is installed; without it, sound goes through RYTE's own codec
// (the formats this computer can write).
#include "editor/EditorTab.h"

#include <QSet>
#include <QStringList>

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QProcess;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace MediaConvert {

struct Target
{
	QString id;     // "mp3", "mp4"…
	QString label;  // "MP3", "MP4 (H.264 + AAC)"
	QString suffix; // file extension without the dot
	bool video = false;
};

const QList<Target> &targets();
const Target *target(const QString &id);
QString ffmpeg(); // empty when not installed

enum class Quality { High, Normal, Small };

// The encoders this ffmpeg has (asked once): builds differ, e.g. Homebrew's has no libvorbis.
QSet<QString> ffmpegEncoders();
// The ffmpeg command for one file. `copyStreams` re-packs without re-encoding when the target allows
// (MP4 ↔ MOV ↔ MKV ↔ M4V), which is fast and loses nothing. Each codec is the first of a preference
// list found in `encoders` (empty: the first choice).
QStringList ffmpegArgs(const QString &input, const QString &output, const Target &target, Quality quality, bool inputHasVideo, bool copyStreams,
	const QSet<QString> &encoders = {});
// "song.mp3" in `folder` as "song.ogg", or "song (2).ogg" when that exists already.
QString outputPath(const QString &input, const QString &folder, const Target &target);
bool isMedia(const QString &path);

} // namespace MediaConvert

class MediaConverterTab : public EditorTab
{
	Q_OBJECT
public:
	explicit MediaConverterTab(QWidget *parent = nullptr);
	~MediaConverterTab() override;
	QString title() const override;
	QString iconName() const override { return QStringLiteral("repeat"); }

	void addFiles(const QStringList &paths);

signals:
	void revealRequested(const QString &path);

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	void start();
	void next();
	void finishCurrent(bool ok, const QString &message);
	void updateButtons();

	QTreeWidget *m_list = nullptr;
	QComboBox *m_format = nullptr;
	QComboBox *m_quality = nullptr;
	QCheckBox *m_copy = nullptr;
	QLineEdit *m_folder = nullptr;
	QLabel *m_engine = nullptr;
	QPushButton *m_convert = nullptr;
	QPushButton *m_stop = nullptr;
	QProcess *m_process = nullptr;
	QTreeWidgetItem *m_current = nullptr;
	double m_currentSeconds = 0;
	bool m_stopping = false;
};
