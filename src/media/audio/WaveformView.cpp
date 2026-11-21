#include "media/audio/WaveformView.h"

#include "office/viewers/ViewerKit.h"
#include "media/audio/Audio.h"
#include "media/audio/AudioDsp.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaProbe.h"
#include "media/video/VideoRenderer.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressDialog>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

using namespace ViewerKit;

namespace {

class WaveCanvas : public QWidget
{
public:
	explicit WaveCanvas(QWidget *parent)
		: QWidget(parent)
	{
		setMinimumHeight(160);
		setCursor(Qt::IBeamCursor);
	}
	QList<float> peaks;
	double seconds = 0;
	double from = 0, to = 0; // the chosen part
	std::function<void()> selectionChanged;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), palette().color(QPalette::Base));
		if (seconds > 0 && to > from) {
			p.fillRect(QRectF(from / seconds * width(), 0, (to - from) / seconds * width(), height()), QColor(61, 109, 242, 70));
		}
		const double mid = height() / 2.0;
		p.setPen(QColor(0x5c, 0xc8, 0x8f));
		for (int x = 0; x < width() && !peaks.isEmpty(); ++x) {
			const float v = peaks.at(qMin(int(peaks.size()) - 1, int(qint64(x) * peaks.size() / qMax(1, width()))));
			p.drawLine(QPointF(x + 0.5, mid - v * mid * 0.95), QPointF(x + 0.5, mid + v * mid * 0.95));
		}
		p.setPen(QColor(255, 255, 255, 40));
		p.drawLine(QPointF(0, mid), QPointF(width(), mid));
	}
	void mousePressEvent(QMouseEvent *e) override
	{
		m_anchor = time(e->position().x());
		from = to = m_anchor;
		update();
	}
	void mouseMoveEvent(QMouseEvent *e) override
	{
		if (e->buttons() & Qt::LeftButton) {
			const double t = time(e->position().x());
			from = qMin(m_anchor, t);
			to = qMax(m_anchor, t);
			update();
			if (selectionChanged) {
				selectionChanged();
			}
		}
	}

private:
	double time(double x) const { return qBound(0.0, x / qMax(1, width()) * seconds, seconds); }
	double m_anchor = 0;
};

} // namespace

WaveformView::WaveformView(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("designer"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	auto *canvas = new WaveCanvas(this);
	m_canvas = canvas;
	connect(toolButton(this, bar, tr("Cut Out Selection…"), tr("Save the chosen part as a new file")), &QToolButton::clicked, this, [this, canvas] {
		MediaTools::trimDialog(this, m_path, canvas->from, canvas->to > canvas->from ? canvas->to : canvas->seconds);
	});
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	bar->addWidget(m_info, 1);
	layout->addLayout(bar);
	layout->addWidget(m_canvas, 1);
	canvas->selectionChanged = [this, canvas] {
		m_info->setText(tr("Selected %1 – %2 (%3)").arg(Audio::timeText(canvas->from), Audio::timeText(canvas->to), Audio::timeText(canvas->to - canvas->from)));
	};
	reload();
}

QString WaveformView::title() const
{
	return tr("%1 (waveform)").arg(QFileInfo(m_path).fileName());
}

void WaveformView::setPeaks(const QList<float> &peaks, double seconds)
{
	auto *canvas = static_cast<WaveCanvas *>(m_canvas);
	canvas->peaks = peaks;
	canvas->seconds = seconds;
	canvas->from = canvas->to = 0;
	canvas->update();
	m_info->setText(tr("%1 long · drag across the waveform to choose a part").arg(Audio::timeText(seconds)));
}

void WaveformView::reload()
{
	m_info->setText(tr("Reading the sound…"));
	AudioDsp::Buffer b;
	QString error;
	if (!MediaCodec::decodeAudio(m_path, &b, &error)) {
		m_info->setText(tr("Could not read the sound: %1").arg(error));
		return;
	}
	// The loudest channel's peak in each of 4000 slices.
	QList<float> peaks(4000, 0.0f);
	for (int c = 0; c < b.channelCount(); ++c) {
		const auto bars = AudioDsp::peaks(b, c, 0, b.frames(), 4000);
		for (int i = 0; i < int(bars.size()) && i < peaks.size(); ++i) {
			peaks[i] = qMax(peaks[i], qMax(std::fabs(bars[size_t(i)].first), std::fabs(bars[size_t(i)].second)));
		}
	}
	setPeaks(peaks, b.seconds());
}

void MediaTools::trimDialog(QWidget *parent, const QString &path, double from, double to)
{
	const QString suffix = suffixOf(path);
	const bool video = MediaCodec::videoSuffixes().contains(suffix);
	QDialog dialog(parent);
	dialog.setWindowTitle(QCoreApplication::translate("Viewers", "Trim %1").arg(QFileInfo(path).fileName()));
	auto *form = new QFormLayout(&dialog);
	auto *start = new QLineEdit(Audio::timeText(from), &dialog);
	auto *end = new QLineEdit(to >= 0 ? Audio::timeText(to) : QString(), &dialog);
	end->setPlaceholderText(QCoreApplication::translate("Viewers", "to the end, like 1:30.5"));
	form->addRow(QCoreApplication::translate("Viewers", "From"), start);
	form->addRow(QCoreApplication::translate("Viewers", "To"), end);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	double a = 0, b = 1e12;
	if (!Audio::parseTime(start->text(), &a) || (!end->text().trimmed().isEmpty() && !Audio::parseTime(end->text(), &b)) || b <= a) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), QCoreApplication::translate("Viewers", "The times are not valid (use 62.5, 1:02.5 or 0:01:02.5; the end after the start)."));
		return;
	}
	// The part keeps the format when RYTE can write it here; otherwise MP4 for video, WAV for sound.
	const QFileInfo fi(path);
	const QString outSuffix = video ? QStringLiteral("mp4") : MediaCodec::canWriteAudio(suffix) ? suffix : QStringLiteral("wav");
	const QString out = QFileDialog::getSaveFileName(parent, QCoreApplication::translate("Viewers", "Save the Part As"),
		fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(" (part).") + outSuffix,
		video ? QStringLiteral("MP4 (*.mp4)") : MediaCodec::audioSaveFilter());
	if (out.isEmpty()) {
		return;
	}
	if (QFileInfo(out).absoluteFilePath() == fi.absoluteFilePath()) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), QCoreApplication::translate("Viewers", "Choose a different file: the original is kept."));
		return;
	}
	QProgressDialog progress(QCoreApplication::translate("Viewers", "Cutting…"), QCoreApplication::translate("Viewers", "Cancel"), 0, 1000, parent);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(300);
	const auto step = [&progress](double f) {
		progress.setValue(int(qBound(0.0, f, 1.0) * 1000));
		return !progress.wasCanceled();
	};
	QString error;
	bool ok = false;
	if (video) {
		// A one-clip project from the part, drawn and encoded inside RYTE.
		const VideoProject::MediaInfo info = MediaCodec::probe(path, &error);
		if (!info.hasVideo) {
			QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), error.isEmpty() ? QCoreApplication::translate("Viewers", "The file has no picture") : error);
			return;
		}
		VideoProject::Project p = VideoProject::makeNew();
		if (info.width > 0 && info.height > 0) {
			p.width = info.width / 2 * 2;
			p.height = info.height / 2 * 2;
		}
		if (info.fps > 0) p.fps = info.fps;
		VideoProject::Clip c;
		c.id = VideoProject::newId();
		c.source = fi.absoluteFilePath();
		c.in = a;
		c.out = qMin(b, info.duration > 0 ? info.duration : b);
		c.track = 0;
		p.clips << c;
		VideoRenderer renderer;
		VideoRenderer::Output o;
		o.suffix = QStringLiteral("mp4");
		o.quality = 90;
		ok = renderer.render(p, o, out, step, &error);
	} else {
		AudioDsp::Buffer sound;
		ok = MediaCodec::decodeAudio(path, &sound, &error, [&step](double f) { return step(f * 0.5); });
		if (ok) {
			const AudioDsp::Buffer part = AudioDsp::slice(sound, { qint64(a * sound.rate), qint64(qMin(b, sound.seconds()) * sound.rate) });
			const double seconds = qMax(0.01, part.seconds());
			ok = MediaCodec::encodeAudio(out, part, &error, 256, 16, [&step, seconds](double s) { return step(0.5 + 0.5 * s / seconds); });
		}
	}
	progress.close();
	if (!ok && !progress.wasCanceled()) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Trim"), error);
	}
}
