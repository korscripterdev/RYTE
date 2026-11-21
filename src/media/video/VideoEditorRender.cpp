// Video editor › pictures and files: the preview frame, the quick preview and export. Everything
// goes through VideoRenderer, so nothing has to be installed.
#include "media/video/VideoEditor.h"

#include "media/video/VideoRenderer.h"
#include "office/common/EditorKit.h"

#include <QAudioOutput>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPixmap>
#include <QProgressDialog>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoWidget>

using namespace VideoProject;

void VideoEditor::requestFrame()
{
	m_frameTimer->start();
}

void VideoEditor::renderFrame()
{
	if (m_rendering) {
		m_frameTimer->start(); // still busy with the last one
		return;
	}
	m_rendering = true;
	const double aspect = double(m_project.width) / qMax(1, m_project.height);
	const int w = qMin(m_project.width, qMax(64, m_preview->width()));
	const QSize size(w, qMax(2, int(w / aspect)));
	const QImage frame = m_renderer->previewFrame(m_project, m_playhead, size);
	m_rendering = false;
	if (!frame.isNull()) {
		m_preview->setPixmap(QPixmap::fromImage(frame).scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
	}
}

void VideoEditor::playPreview()
{
	// A quick, small render of up to a minute from the playhead.
	VideoRenderer::Output out;
	out.suffix = QStringLiteral("mp4");
	const int w = qMin(960, m_project.width);
	out.size = QSize(w, int(w * double(m_project.height) / qMax(1, m_project.width)));
	out.quality = 30;
	out.from = m_playhead;
	out.to = qMin(m_project.duration(), m_playhead + 60);
	if (out.to <= out.from) {
		out.from = 0;
		out.to = qMin(m_project.duration(), 60.0);
	}
	bool mp4 = false;
	for (const VideoRenderer::Format &f : VideoRenderer::formats()) mp4 = mp4 || f.suffix == QLatin1String("mp4");
	if (!mp4) {
		m_status->setText(tr("This computer has no MP4 video encoder, so there is no moving preview; the picture above follows the playhead"));
		return;
	}
	const QString file = QDir(m_tempDir).filePath(QStringLiteral("preview.mp4"));
	QProgressDialog progress(tr("Preparing the preview…"), tr("Cancel"), 0, 1000, this);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(300);
	QString error;
	const bool ok = m_renderer->render(m_project, out, file,
		[&progress](double f) {
			progress.setValue(int(f * 1000));
			return !progress.wasCanceled();
		},
		&error);
	progress.close();
	if (!ok) {
		if (!progress.wasCanceled()) EditorKit::showError(this, tr("Preview"), error);
		return;
	}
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
	dialog->resize(out.size.width(), out.size.height() + 40);
	dialog->show();
	player->play();
}

void VideoEditor::exportDialog()
{
	const QList<VideoRenderer::Format> formats = VideoRenderer::formats();
	QDialog d(this);
	d.setWindowTitle(tr("Export Video"));
	auto *form = new QFormLayout(&d);
	auto *format = new QComboBox(&d);
	for (const VideoRenderer::Format &f : formats) format->addItem(f.label, f.suffix);
	auto *size = new QComboBox(&d);
	size->addItem(tr("Project size (%1×%2)").arg(m_project.width).arg(m_project.height), 0);
	size->addItem(QStringLiteral("3840×2160"), 2160);
	size->addItem(QStringLiteral("1920×1080"), 1080);
	size->addItem(QStringLiteral("1280×720"), 720);
	size->addItem(QStringLiteral("854×480"), 480);
	auto *quality = new QSlider(Qt::Horizontal, &d);
	quality->setRange(0, 100);
	quality->setValue(75);
	quality->setToolTip(tr("Higher is better quality and a larger file"));
	form->addRow(tr("Format"), format);
	form->addRow(tr("Size"), size);
	form->addRow(tr("Quality"), quality);
	const auto pictureChoices = [&] {
		const QString s = format->currentData().toString();
		bool picture = true;
		for (const VideoRenderer::Format &f : formats) {
			if (f.suffix == s) picture = f.picture;
		}
		size->setEnabled(picture);
		quality->setEnabled(picture && s == QLatin1String("mp4"));
	};
	connect(format, &QComboBox::currentIndexChanged, &d, pictureChoices);
	pictureChoices();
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
	VideoRenderer::Output out;
	out.suffix = ext;
	out.quality = quality->value();
	const int h = size->currentData().toInt();
	if (h > 0) out.size = QSize(int(h * double(m_project.width) / qMax(1, m_project.height)), h);
	QProgressDialog progress(tr("Exporting %1…").arg(QFileInfo(path).fileName()), tr("Cancel"), 0, 1000, this);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(0);
	QString error;
	const bool ok = m_renderer->render(m_project, out, path,
		[&progress](double f) {
			progress.setValue(int(f * 1000));
			return !progress.wasCanceled();
		},
		&error);
	progress.close();
	if (!ok) {
		if (!progress.wasCanceled()) EditorKit::showError(this, tr("Export"), error);
		return;
	}
	m_status->setText(tr("Exported %1").arg(QDir::toNativeSeparators(path)));
}
