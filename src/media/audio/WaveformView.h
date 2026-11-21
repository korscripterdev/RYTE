#pragma once

#include "editor/EditorTab.h"

class QLabel;

// A sound's waveform: drag to choose a part and cut it out. Every format is read and written inside
// RYTE (MediaCodec), so nothing has to be installed.
class WaveformView : public EditorTab
{
	Q_OBJECT
public:
	explicit WaveformView(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("music"); }
	void reload() override;

private:
	void setPeaks(const QList<float> &peaks, double seconds);
	QString m_path;
	QWidget *m_canvas;
	QLabel *m_info;
};

namespace MediaTools {
// Asks for the part and the output file, then cuts it: sound through MediaCodec, video through
// VideoRenderer (a one-clip project), both inside RYTE.
void trimDialog(QWidget *parent, const QString &path, double from = 0, double to = -1);
}
