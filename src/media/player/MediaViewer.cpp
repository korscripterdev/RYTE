#include "media/player/MediaViewer.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/FileActions.h"

#include <QApplication>
#include <QAudioOutput>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QMenu>
#include <QMouseEvent>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVideoWidget>

namespace {

QToolButton *controlButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(18, 18));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	return b;
}

// Seek slider that jumps to the clicked position instead of paging.
class SeekSlider : public QSlider
{
public:
	using QSlider::QSlider;

protected:
	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::LeftButton && maximum() > minimum()) {
			const qreal ratio = qBound(0.0, event->position().x() / qMax(1, width()), 1.0);
			setValue(minimum() + int(ratio * (maximum() - minimum())));
			emit sliderMoved(value());
		}
		QSlider::mousePressEvent(event);
	}
};

} // namespace

MediaViewer::MediaViewer(const QString &filePath, bool video, QWidget *parent)
	: EditorTab(parent)
	, m_path(filePath)
	, m_video(video)
{
	setFocusPolicy(Qt::StrongFocus);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 12, 16, 12);
	layout->setSpacing(10);

	m_player = new QMediaPlayer(this);
	m_audio = new QAudioOutput(this);
	m_player->setAudioOutput(m_audio);

	if (m_video) {
		m_videoWidget = new QVideoWidget(this);
		m_videoWidget->setAspectRatioMode(Qt::KeepAspectRatio);
		m_videoWidget->setStyleSheet(QStringLiteral("background: black; border-radius: %1px;").arg(RYTE_THEME.theme().radiusMedium));
		m_videoWidget->installEventFilter(this);
		m_player->setVideoOutput(m_videoWidget);
		layout->addWidget(m_videoWidget, 1);
	} else {
		// Audio: cover art (or a large note icon), name and technical details.
		auto *center = new QWidget(this);
		auto *centerLayout = new QVBoxLayout(center);
		centerLayout->addStretch();
		m_cover = new QLabel(center);
		m_cover->setAlignment(Qt::AlignCenter);
		m_cover->setPixmap(RYTE_THEME.pixmap(QStringLiteral("music"), 120, RYTE_THEME.theme().color("textMuted")));
		m_name = new QLabel(QFileInfo(m_path).fileName(), center);
		m_name->setObjectName(QStringLiteral("Heading"));
		m_name->setAlignment(Qt::AlignCenter);
		m_details = new QLabel(center);
		m_details->setObjectName(QStringLiteral("Muted"));
		m_details->setAlignment(Qt::AlignCenter);
		m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
		centerLayout->addWidget(m_cover);
		centerLayout->addSpacing(12);
		centerLayout->addWidget(m_name);
		centerLayout->addWidget(m_details);
		centerLayout->addStretch();
		layout->addWidget(center, 1);
	}

	m_error = new QLabel(this);
	m_error->setWordWrap(true);
	m_error->setAlignment(Qt::AlignCenter);
	m_error->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()));
	m_error->hide();
	layout->addWidget(m_error);

	// Transport controls.
	auto *bar = new QHBoxLayout;
	bar->setSpacing(8);
	m_play = controlButton(QStringLiteral("play"), tr("Play (Space)"), this);
	m_play->setIconSize(QSize(22, 22));
	m_seek = new SeekSlider(Qt::Horizontal, this);
	m_seek->setRange(0, 0);
	m_time = new QLabel(QStringLiteral("0:00 / 0:00"), this);
	m_time->setObjectName(QStringLiteral("Muted"));
	m_time->setMinimumWidth(m_time->fontMetrics().horizontalAdvance(QStringLiteral("00:00:00 / 00:00:00")));
	m_loop = controlButton(QStringLiteral("repeat"), tr("Loop (L)"), this);
	m_loop->setCheckable(true);
	m_speed = new QComboBox(this);
	for (const double s : { 0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0 }) {
		m_speed->addItem(QStringLiteral("%1×").arg(QLocale().toString(s)), s);
	}
	m_speed->setCurrentIndex(3);
	m_speed->setToolTip(tr("Playback speed"));
	m_mute = controlButton(QStringLiteral("volume"), tr("Mute (M)"), this);
	m_volume = new QSlider(Qt::Horizontal, this);
	m_volume->setRange(0, 100);
	m_volume->setFixedWidth(110);
	m_volume->setToolTip(tr("Volume"));
	bar->addWidget(m_play);
	bar->addWidget(m_seek, 1);
	bar->addWidget(m_time);
	bar->addWidget(m_loop);
	bar->addWidget(m_speed);
	bar->addWidget(m_mute);
	bar->addWidget(m_volume);
	if (m_video) {
		m_fullScreen = controlButton(QStringLiteral("fullscreen"), tr("Full Screen (F)"), this);
		bar->addWidget(m_fullScreen);
		connect(m_fullScreen, &QToolButton::clicked, this, [this] { m_videoWidget->setFullScreen(!m_videoWidget->isFullScreen()); });
	}
	layout->addLayout(bar);

	connect(m_play, &QToolButton::clicked, this, &MediaViewer::togglePlay);
	connect(m_loop, &QToolButton::toggled, this, [this](bool on) {
		m_player->setLoops(on ? QMediaPlayer::Infinite : 1);
		updateButtons();
	});
	connect(m_speed, &QComboBox::currentIndexChanged, this, [this] { m_player->setPlaybackRate(m_speed->currentData().toDouble()); });
	connect(m_mute, &QToolButton::clicked, this, [this] {
		m_audio->setMuted(!m_audio->isMuted());
		updateButtons();
	});
	connect(m_volume, &QSlider::valueChanged, this, [this](int v) { m_audio->setVolume(v / 100.0f); });
	connect(m_seek, &QSlider::sliderPressed, this, [this] { m_seeking = true; });
	connect(m_seek, &QSlider::sliderReleased, this, [this] {
		m_seeking = false;
		m_player->setPosition(m_seek->value());
	});
	connect(m_seek, &QSlider::sliderMoved, this, [this](int v) {
		m_player->setPosition(v);
		m_time->setText(formatTime(v) + QStringLiteral(" / ") + formatTime(m_player->duration()));
	});
	connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 d) {
		m_seek->setRange(0, int(d));
		m_time->setText(formatTime(m_player->position()) + QStringLiteral(" / ") + formatTime(d));
		updateInfo();
	});
	connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 pos) {
		if (!m_seeking) {
			m_seek->setValue(int(pos));
		}
		m_time->setText(formatTime(pos) + QStringLiteral(" / ") + formatTime(m_player->duration()));
	});
	connect(m_player, &QMediaPlayer::playbackStateChanged, this, &MediaViewer::updateButtons);
	connect(m_player, &QMediaPlayer::metaDataChanged, this, &MediaViewer::updateInfo);
	connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error error, const QString &message) {
		if (error != QMediaPlayer::NoError) {
			m_error->setText(tr("Cannot play this file: %1").arg(message));
			m_error->show();
		}
	});
	connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
		if (status == QMediaPlayer::LoadedMedia && Settings::boolValue("media.autoplay") && isVisible()) {
			m_player->play();
		}
	});

	m_loop->setChecked(Settings::boolValue("media.loop"));
	setVolume(Settings::intValue("media.volume"));
	reload();
}

MediaViewer::~MediaViewer()
{
	m_player->stop();
}

QString MediaViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void MediaViewer::reload()
{
	m_error->hide();
	m_player->setSource(QUrl::fromLocalFile(m_path));
	updateButtons();
}

void MediaViewer::setVolume(int percent)
{
	m_volume->setValue(qBound(0, percent, 100));
	m_audio->setVolume(m_volume->value() / 100.0f);
}

void MediaViewer::togglePlay()
{
	if (m_player->playbackState() == QMediaPlayer::PlayingState) {
		m_player->pause();
	} else {
		if (m_player->mediaStatus() == QMediaPlayer::EndOfMedia) {
			m_player->setPosition(0);
		}
		m_player->play();
	}
}

void MediaViewer::seekBy(qint64 ms)
{
	m_player->setPosition(qBound<qint64>(0, m_player->position() + ms, m_player->duration()));
}

void MediaViewer::updateButtons()
{
	const bool playing = m_player->playbackState() == QMediaPlayer::PlayingState;
	m_play->setIcon(RYTE_THEME.icon(playing ? QStringLiteral("pause") : QStringLiteral("play")));
	m_play->setToolTip(playing ? tr("Pause (Space)") : tr("Play (Space)"));
	m_mute->setIcon(RYTE_THEME.icon(m_audio->isMuted() ? QStringLiteral("volume-off") : QStringLiteral("volume")));
	m_loop->setIcon(RYTE_THEME.icon(QStringLiteral("repeat"), m_loop->isChecked() ? RYTE_THEME.theme().color("iconActive") : RYTE_THEME.theme().color("textMuted")));
}

void MediaViewer::updateInfo()
{
	if (m_video || !m_details) {
		return;
	}
	const QMediaMetaData meta = m_player->metaData();
	const QImage cover = meta.value(QMediaMetaData::CoverArtImage).value<QImage>();
	const QImage thumb = cover.isNull() ? meta.value(QMediaMetaData::ThumbnailImage).value<QImage>() : cover;
	if (!thumb.isNull()) {
		m_cover->setPixmap(QPixmap::fromImage(thumb.scaled(220, 220, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
	}
	const QString artist = meta.stringValue(QMediaMetaData::ContributingArtist);
	const QString titleText = meta.stringValue(QMediaMetaData::Title);
	if (!titleText.isEmpty()) {
		m_name->setText(artist.isEmpty() ? titleText : artist + QStringLiteral(" — ") + titleText);
	}
	QStringList parts;
	parts << QFileInfo(m_path).suffix().toUpper();
	if (m_player->duration() > 0) {
		parts << formatTime(m_player->duration());
	}
	const int bitrate = meta.value(QMediaMetaData::AudioBitRate).toInt();
	if (bitrate > 0) {
		parts << QStringLiteral("%1 kbps").arg(bitrate / 1000);
	}
	const QString album = meta.stringValue(QMediaMetaData::AlbumTitle);
	if (!album.isEmpty()) {
		parts << album;
	}
	parts << QLocale().formattedDataSize(QFileInfo(m_path).size());
	m_details->setText(parts.join(QStringLiteral("  ·  ")));
}

QString MediaViewer::formatTime(qint64 ms)
{
	const qint64 s = qMax<qint64>(0, ms) / 1000;
	if (s >= 3600) {
		return QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
	}
	return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QImage MediaViewer::currentFrame() const
{
	if (!m_videoWidget || !m_videoWidget->videoSink()) {
		return {};
	}
	return m_videoWidget->videoSink()->videoFrame().toImage();
}

void MediaViewer::keyPressEvent(QKeyEvent *event)
{
	const qint64 step = qint64(Settings::intValue("media.seekStep")) * 1000;
	switch (event->key()) {
	case Qt::Key_Space:
	case Qt::Key_K:
		togglePlay();
		return;
	case Qt::Key_Left:
		seekBy(-step);
		return;
	case Qt::Key_Right:
		seekBy(step);
		return;
	case Qt::Key_Up:
		setVolume(m_volume->value() + 5);
		return;
	case Qt::Key_Down:
		setVolume(m_volume->value() - 5);
		return;
	case Qt::Key_M:
		m_mute->click();
		return;
	case Qt::Key_L:
		m_loop->toggle();
		return;
	case Qt::Key_F:
		if (m_fullScreen) {
			m_fullScreen->click();
		}
		return;
	case Qt::Key_Home:
		m_player->setPosition(0);
		return;
	default:
		break;
	}
	EditorTab::keyPressEvent(event);
}

bool MediaViewer::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_videoWidget) {
		if (event->type() == QEvent::MouseButtonDblClick) {
			m_videoWidget->setFullScreen(!m_videoWidget->isFullScreen());
			return true;
		}
		if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
			togglePlay();
			return true;
		}
		if (event->type() == QEvent::KeyPress) {
			auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_Escape && m_videoWidget->isFullScreen()) {
				m_videoWidget->setFullScreen(false);
				return true;
			}
			keyPressEvent(key);
			return true;
		}
		if (event->type() == QEvent::ContextMenu) {
			auto *menuEvent = static_cast<QContextMenuEvent *>(event);
			contextMenuEvent(menuEvent);
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}

void MediaViewer::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	const bool playing = m_player->playbackState() == QMediaPlayer::PlayingState;
	menu.addAction(RYTE_THEME.icon(playing ? QStringLiteral("pause") : QStringLiteral("play")), playing ? tr("Pause") : tr("Play"),
		this, &MediaViewer::togglePlay);
	QAction *loop = menu.addAction(RYTE_THEME.icon(QStringLiteral("repeat")), tr("Loop"), m_loop, &QToolButton::toggle);
	loop->setCheckable(true);
	loop->setChecked(m_loop->isChecked());
	if (m_video) {
		menu.addSeparator();
		const QImage frame = currentFrame();
		QAction *copyFrame = menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Current Frame"), this, [frame] {
			QApplication::clipboard()->setImage(frame);
		});
		copyFrame->setEnabled(!frame.isNull());
		QAction *saveFrame = menu.addAction(RYTE_THEME.icon(QStringLiteral("image")), tr("Save Current Frame As…"), this, [this, frame] {
			const QString base = QFileInfo(m_path).completeBaseName() + QStringLiteral("-") + formatTime(m_player->position()).replace(QLatin1Char(':'), QLatin1Char('-'));
			const QString target = QFileDialog::getSaveFileName(this, tr("Save Current Frame As"),
				QFileInfo(m_path).absolutePath() + QLatin1Char('/') + base + QStringLiteral(".png"), tr("Images (*.png *.jpg *.bmp)"));
			if (!target.isEmpty()) {
				frame.save(target);
			}
		});
		saveFrame->setEnabled(!frame.isNull());
		menu.addAction(RYTE_THEME.icon(QStringLiteral("fullscreen")), tr("Full Screen"), this, [this] {
			m_videoWidget->setFullScreen(!m_videoWidget->isFullScreen());
		});
	}
	menu.addSeparator();
	FileActions::addTo(&menu, this, m_path);
	menu.exec(event->globalPos());
}

void MediaViewer::hideEvent(QHideEvent *event)
{
	// Audio keeps playing in the background; video pauses when its tab is hidden because it can't be seen.
	if (m_video && m_player->playbackState() == QMediaPlayer::PlayingState && !m_videoWidget->isFullScreen()) {
		m_player->pause();
	}
	EditorTab::hideEvent(event);
}
