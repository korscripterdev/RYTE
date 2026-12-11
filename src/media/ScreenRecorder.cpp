#include "media/ScreenRecorder.h"

#include "media/MediaConverter.h"

#include <QFile>
#include <QImage>
#include <QPixmap>
#include <QProcess>
#include <QWidget>

ScreenRecorder::ScreenRecorder(QObject *parent)
	: QObject(parent)
{
	connect(&m_timer, &QTimer::timeout, this, &ScreenRecorder::grab);
}

bool ScreenRecorder::start(QWidget *target, int fps, QString *error)
{
	if (MediaConvert::ffmpeg().isEmpty()) {
		*error = tr("Recording needs ffmpeg to make the GIF or video. Install it (brew install ffmpeg, winget install ffmpeg, or your package manager).");
		return false;
	}
	m_dir = std::make_unique<QTemporaryDir>();
	if (!m_dir->isValid()) {
		*error = m_dir->errorString();
		return false;
	}
	m_target = target;
	m_fps = qBound(1, fps, 30);
	m_frames = 0;
	m_clock.start();
	m_timer.start(1000 / m_fps);
	grab();
	return true;
}

void ScreenRecorder::grab()
{
	if (!m_target || m_clock.elapsed() > MaxSeconds * 1000) {
		stop();
		return;
	}
	// Device pixels halved on high-DPI screens: sharp enough, and files stay small.
	QImage frame = m_target->grab().toImage();
	if (frame.devicePixelRatio() > 1.5) {
		frame = frame.scaled(frame.size() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	// Even sizes: H.264 needs them, and every frame must match the first.
	frame = frame.copy(0, 0, frame.width() & ~1, frame.height() & ~1);
	frame.save(m_dir->filePath(QStringLiteral("frame_%1.png").arg(m_frames++, 5, 10, QLatin1Char('0'))), "PNG", 80);
}

void ScreenRecorder::stop()
{
	if (m_timer.isActive()) {
		m_timer.stop();
		emit stopped();
	}
}

QStringList ScreenRecorder::ffmpegArguments(const QString &pattern, int fps, const QString &output)
{
	QStringList args { QStringLiteral("-y"), QStringLiteral("-framerate"), QString::number(fps), QStringLiteral("-i"), pattern };
	if (output.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive)) {
		// A palette made from the clip itself keeps text crisp.
		args << QStringLiteral("-vf") << QStringLiteral("split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle");
	} else {
		args << QStringLiteral("-c:v") << QStringLiteral("libx264") << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << QStringLiteral("-crf") << QStringLiteral("20")
			 << QStringLiteral("-movflags") << QStringLiteral("+faststart");
	}
	return args << output;
}

void ScreenRecorder::save(const QString &path, std::function<void(bool, const QString &)> done)
{
	if (!m_dir || m_frames == 0) {
		done(false, tr("Nothing was recorded."));
		return;
	}
	auto *p = new QProcess(this);
	p->setProcessChannelMode(QProcess::MergedChannels);
	connect(p, &QProcess::finished, this, [this, p, done](int code) {
		p->deleteLater();
		const QString log = QString::fromUtf8(p->readAll()).trimmed().section(QLatin1Char('\n'), -3);
		m_dir.reset(); // the frames are not needed any more
		m_frames = 0;
		done(code == 0, code == 0 ? QString() : log);
	});
	p->start(MediaConvert::ffmpeg(), ffmpegArguments(m_dir->filePath(QStringLiteral("frame_%05d.png")), m_fps, path));
}
