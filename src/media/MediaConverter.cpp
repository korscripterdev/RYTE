#include "media/MediaConverter.h"

#include "core/Env.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"
#ifdef RYTE_HAS_MULTIMEDIA
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#endif

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace MediaConvert {

const QList<Target> &targets()
{
	static const QList<Target> t {
		{ QStringLiteral("mp3"), QStringLiteral("MP3"), QStringLiteral("mp3"), false },
		{ QStringLiteral("m4a"), QStringLiteral("M4A (AAC)"), QStringLiteral("m4a"), false },
		{ QStringLiteral("ogg"), QStringLiteral("OGG (Vorbis)"), QStringLiteral("ogg"), false },
		{ QStringLiteral("opus"), QStringLiteral("Opus"), QStringLiteral("opus"), false },
		{ QStringLiteral("flac"), QStringLiteral("FLAC"), QStringLiteral("flac"), false },
		{ QStringLiteral("wav"), QStringLiteral("WAV"), QStringLiteral("wav"), false },
		{ QStringLiteral("aiff"), QStringLiteral("AIFF"), QStringLiteral("aiff"), false },
		{ QStringLiteral("wma"), QStringLiteral("WMA"), QStringLiteral("wma"), false },
		{ QStringLiteral("mp4"), QStringLiteral("MP4 (H.264 + AAC)"), QStringLiteral("mp4"), true },
		{ QStringLiteral("mov"), QStringLiteral("MOV (H.264 + AAC)"), QStringLiteral("mov"), true },
		{ QStringLiteral("mkv"), QStringLiteral("MKV (H.264 + AAC)"), QStringLiteral("mkv"), true },
		{ QStringLiteral("webm"), QStringLiteral("WebM (VP9 + Opus)"), QStringLiteral("webm"), true },
		{ QStringLiteral("avi"), QStringLiteral("AVI (MPEG-4 + MP3)"), QStringLiteral("avi"), true },
		{ QStringLiteral("m4v"), QStringLiteral("M4V (H.264 + AAC)"), QStringLiteral("m4v"), true },
		{ QStringLiteral("gif"), QStringLiteral("GIF (animation)"), QStringLiteral("gif"), true },
	};
	return t;
}

const Target *target(const QString &id)
{
	for (const Target &t : targets()) {
		if (t.id == id) {
			return &t;
		}
	}
	return nullptr;
}

QString ffmpeg()
{
	return Env::findTool(QStringLiteral("ffmpeg"));
}

QSet<QString> ffmpegEncoders()
{
	static QSet<QString> cached;
	static QString cachedFor;
	const QString tool = ffmpeg();
	if (tool.isEmpty() || tool == cachedFor) {
		return cached;
	}
	QProcess p;
	p.start(tool, { QStringLiteral("-hide_banner"), QStringLiteral("-encoders") });
	if (p.waitForFinished(15000)) {
		// " V....D libx264              libx264 H.264 …"
		static const QRegularExpression line(QStringLiteral("^\\s*[VAS][.A-Z]{5}\\s+(\\S+)"));
		for (const QString &l : QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n'))) {
			const QRegularExpressionMatch m = line.match(l);
			if (m.hasMatch()) {
				cached.insert(m.captured(1));
			}
		}
	}
	cachedFor = tool;
	return cached;
}

QStringList ffmpegArgs(const QString &input, const QString &output, const Target &target, Quality quality, bool inputHasVideo, bool copyStreams,
	const QSet<QString> &encoders)
{
	const int q = int(quality); // 0 high, 1 normal, 2 small
	QStringList a { QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-y"), QStringLiteral("-i"), input };
	bool experimental = false;
	// The first encoder of `choices` this ffmpeg has.
	const auto pick = [&](std::initializer_list<const char *> choices) {
		for (const char *c : choices) {
			if (encoders.isEmpty() || encoders.contains(QLatin1String(c))) {
				const QString name = QString::fromLatin1(c);
				experimental = experimental || name == QLatin1String("vorbis") || name == QLatin1String("opus");
				return name;
			}
		}
		return QString::fromLatin1(*(choices.end() - 1));
	};
	const QString id = target.id;
	if (!target.video) {
		a << QStringLiteral("-vn"); // only the sound, also from a video
		const QString bitrate = QStringList { QStringLiteral("320k"), QStringLiteral("192k"), QStringLiteral("128k") }.at(q);
		if (id == QLatin1String("mp3")) {
			a << QStringLiteral("-c:a") << pick({ "libmp3lame", "mp3_mf" }) << QStringLiteral("-b:a") << bitrate;
		} else if (id == QLatin1String("m4a")) {
			a << QStringLiteral("-c:a") << pick({ "aac", "aac_at" }) << QStringLiteral("-b:a") << bitrate;
		} else if (id == QLatin1String("ogg")) {
			const QString vorbis = pick({ "libvorbis", "vorbis" });
			a << QStringLiteral("-c:a") << vorbis << QStringLiteral("-q:a") << QStringList { QStringLiteral("8"), QStringLiteral("5"), QStringLiteral("3") }.at(q);
			if (vorbis == QLatin1String("vorbis")) {
				a << QStringLiteral("-ac") << QStringLiteral("2"); // ffmpeg's own Vorbis encoder takes stereo only
			}
		} else if (id == QLatin1String("opus")) {
			a << QStringLiteral("-c:a") << pick({ "libopus", "opus" }) << QStringLiteral("-b:a")
			  << QStringList { QStringLiteral("192k"), QStringLiteral("128k"), QStringLiteral("64k") }.at(q) << QStringLiteral("-ar") << QStringLiteral("48000");
		} else if (id == QLatin1String("flac")) {
			a << QStringLiteral("-c:a") << QStringLiteral("flac");
		} else if (id == QLatin1String("wav")) {
			a << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le");
		} else if (id == QLatin1String("aiff")) {
			a << QStringLiteral("-c:a") << QStringLiteral("pcm_s16be");
		} else if (id == QLatin1String("wma")) {
			a << QStringLiteral("-c:a") << QStringLiteral("wmav2") << QStringLiteral("-b:a") << bitrate;
		}
	} else if (id == QLatin1String("gif")) {
		const QString fps = QStringList { QStringLiteral("15"), QStringLiteral("12"), QStringLiteral("10") }.at(q);
		const QString width = QStringList { QStringLiteral("720"), QStringLiteral("480"), QStringLiteral("320") }.at(q);
		// One palette for the whole clip keeps colours true.
		a << QStringLiteral("-vf") << QStringLiteral("fps=%1,scale=%2:-2:flags=lanczos,split[s0][s1];[s0]palettegen[p];[s1][p]paletteuse").arg(fps, width)
		  << QStringLiteral("-loop") << QStringLiteral("0") << QStringLiteral("-an");
	} else if (copyStreams && QStringList { QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("mkv"), QStringLiteral("m4v") }.contains(id)) {
		a << QStringLiteral("-map") << QStringLiteral("0") << QStringLiteral("-c") << QStringLiteral("copy");
	} else if (id == QLatin1String("webm")) {
		a << QStringLiteral("-c:v") << pick({ "libvpx-vp9", "libvpx" }) << QStringLiteral("-crf") << QStringList { QStringLiteral("24"), QStringLiteral("32"), QStringLiteral("38") }.at(q)
		  << QStringLiteral("-b:v") << QStringLiteral("0") << QStringLiteral("-c:a") << pick({ "libopus", "opus" })
		  << QStringLiteral("-b:a") << QStringLiteral("128k");
	} else if (id == QLatin1String("avi")) {
		a << QStringLiteral("-c:v") << QStringLiteral("mpeg4") << QStringLiteral("-q:v") << QStringList { QStringLiteral("2"), QStringLiteral("4"), QStringLiteral("6") }.at(q)
		  << QStringLiteral("-c:a") << pick({ "libmp3lame", "mp3_mf", "aac" }) << QStringLiteral("-b:a") << QStringLiteral("192k");
	} else {
		const QString h264 = pick({ "libx264", "h264_videotoolbox", "h264_mf", "h264_nvenc", "mpeg4" });
		a << QStringLiteral("-c:v") << h264;
		if (h264 == QLatin1String("libx264")) {
			a << QStringLiteral("-preset") << QStringLiteral("medium") << QStringLiteral("-crf") << QStringList { QStringLiteral("18"), QStringLiteral("23"), QStringLiteral("28") }.at(q);
		} else if (h264 == QLatin1String("mpeg4")) {
			a << QStringLiteral("-q:v") << QStringList { QStringLiteral("2"), QStringLiteral("4"), QStringLiteral("6") }.at(q);
		} else { // hardware encoders take a bit rate
			a << QStringLiteral("-b:v") << QStringList { QStringLiteral("12M"), QStringLiteral("6M"), QStringLiteral("2500k") }.at(q);
		}
		a << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << QStringLiteral("-c:a") << pick({ "aac", "aac_at" }) << QStringLiteral("-b:a") << QStringLiteral("192k");
	}
	if (target.video && !inputHasVideo && id != QLatin1String("gif")) {
		// A sound file into a video container: a black picture so players show something.
		a.insert(a.indexOf(QStringLiteral("-i")) + 2, QStringLiteral("-f"));
		a.insert(a.indexOf(QStringLiteral("-f")) + 1, QStringLiteral("lavfi"));
		a.insert(a.indexOf(QStringLiteral("lavfi")) + 1, QStringLiteral("-i"));
		a.insert(a.indexOf(QStringLiteral("lavfi")) + 2, QStringLiteral("color=c=black:s=1280x720:r=30"));
		a << QStringLiteral("-shortest");
	}
	if (QStringList { QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("m4a") }.contains(id)) {
		a << QStringLiteral("-movflags") << QStringLiteral("+faststart");
	}
	if (experimental) {
		a << QStringLiteral("-strict") << QStringLiteral("experimental"); // ffmpeg's own Vorbis and Opus encoders
	}
	a << QStringLiteral("-progress") << QStringLiteral("pipe:1") << QStringLiteral("-nostats") << output;
	return a;
}

QString outputPath(const QString &input, const QString &folder, const Target &target)
{
	const QFileInfo fi(input);
	const QDir dir(folder.isEmpty() ? fi.absolutePath() : folder);
	QString path = dir.filePath(fi.completeBaseName() + QLatin1Char('.') + target.suffix);
	for (int n = 2; QFileInfo::exists(path) || QFileInfo(path).absoluteFilePath() == fi.absoluteFilePath(); ++n) {
		path = dir.filePath(QStringLiteral("%1 (%2).%3").arg(fi.completeBaseName()).arg(n).arg(target.suffix));
	}
	return path;
}

bool isMedia(const QString &path)
{
	return Languages::isAudioFile(path) || Languages::isVideoFile(path);
}

} // namespace MediaConvert

namespace {
enum Column { NameColumn, StatusColumn };
constexpr int PathRole = Qt::UserRole;
constexpr int OutputRole = Qt::UserRole + 1;
constexpr int WaitingRole = Qt::UserRole + 3; // queued for the current run
} // namespace

MediaConverterTab::MediaConverterTab(QWidget *parent)
	: EditorTab(parent)
{
	setAcceptDrops(true);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 12, 16, 12);
	auto *intro = new QLabel(tr("Drop sound and video files here, or add them, then pick the format to convert them all to."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *addRow = new QHBoxLayout;
	auto *add = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("Add Files…"), this);
	auto *addFolder = new QPushButton(RYTE_THEME.icon(QStringLiteral("folder")), tr("Add Folder…"), this);
	auto *remove = new QPushButton(RYTE_THEME.icon(QStringLiteral("minus")), tr("Remove"), this);
	auto *clear = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Clear"), this);
	addRow->addWidget(add);
	addRow->addWidget(addFolder);
	addRow->addWidget(remove);
	addRow->addWidget(clear);
	addRow->addStretch(1);
	layout->addLayout(addRow);
	m_list = new QTreeWidget(this);
	m_list->setHeaderLabels({ tr("File"), tr("Status") });
	m_list->setRootIsDecorated(false);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
	m_list->setColumnWidth(StatusColumn, 260);
	connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString out = item->data(StatusColumn, OutputRole).toString();
		if (!out.isEmpty()) {
			emit revealRequested(out);
		}
	});
	layout->addWidget(m_list, 1);

	auto *options = new QHBoxLayout;
	options->addWidget(new QLabel(tr("Convert to:"), this));
	m_format = new QComboBox(this);
	for (const MediaConvert::Target &t : MediaConvert::targets()) {
		m_format->addItem(RYTE_THEME.icon(t.video ? QStringLiteral("video") : QStringLiteral("music")), t.label, t.id);
	}
	options->addWidget(m_format);
	options->addSpacing(12);
	options->addWidget(new QLabel(tr("Quality:"), this));
	m_quality = new QComboBox(this);
	m_quality->addItem(tr("High"), int(MediaConvert::Quality::High));
	m_quality->addItem(tr("Normal"), int(MediaConvert::Quality::Normal));
	m_quality->addItem(tr("Small file"), int(MediaConvert::Quality::Small));
	m_quality->setCurrentIndex(1);
	options->addWidget(m_quality);
	options->addSpacing(12);
	m_copy = new QCheckBox(tr("Keep the streams (fast, no loss; MP4, MOV, MKV, M4V)"), this);
	m_copy->setToolTip(tr("Puts the same picture and sound in the new container without encoding them again. Some players or formats may not accept every stream."));
	options->addWidget(m_copy);
	options->addStretch(1);
	layout->addLayout(options);

	auto *folderRow = new QHBoxLayout;
	folderRow->addWidget(new QLabel(tr("Save to:"), this));
	m_folder = new QLineEdit(this);
	m_folder->setPlaceholderText(tr("Next to each file"));
	m_folder->setClearButtonEnabled(true);
	folderRow->addWidget(m_folder, 1);
	auto *browse = new QPushButton(tr("Choose…"), this);
	folderRow->addWidget(browse);
	layout->addLayout(folderRow);

	auto *bottom = new QHBoxLayout;
	m_engine = new QLabel(this);
	m_engine->setObjectName(QStringLiteral("Muted"));
	m_engine->setWordWrap(true);
	bottom->addWidget(m_engine, 1);
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop"), this);
	m_convert = new QPushButton(RYTE_THEME.icon(QStringLiteral("repeat")), tr("Convert"), this);
	m_convert->setDefault(true);
	bottom->addWidget(m_stop);
	bottom->addWidget(m_convert);
	layout->addLayout(bottom);

	m_engine->setText(MediaConvert::ffmpeg().isEmpty()
			? tr("Without ffmpeg RYTE converts sound only, to the formats this computer can write. For every format and for video, install ffmpeg "
				 "(brew install ffmpeg, winget install ffmpeg, apt install ffmpeg).")
			: tr("Using ffmpeg at %1. Files that exist are never overwritten: the new one gets a number.").arg(QDir::toNativeSeparators(MediaConvert::ffmpeg())));

	connect(add, &QPushButton::clicked, this, [this] {
		addFiles(QFileDialog::getOpenFileNames(this, tr("Add Files"), QDir::homePath(),
			tr("Sound and video (*.mp3 *.m4a *.aac *.ogg *.oga *.opus *.flac *.wav *.aiff *.aif *.wma *.mp4 *.mov *.mkv *.webm *.avi *.m4v *.wmv *.flv *.mpg *.mpeg *.3gp *.ts);;All files (*)")));
	});
	connect(addFolder, &QPushButton::clicked, this, [this] {
		const QString folder = QFileDialog::getExistingDirectory(this, tr("Add Folder"), QDir::homePath());
		if (!folder.isEmpty()) {
			addFiles({ folder });
		}
	});
	connect(remove, &QPushButton::clicked, this, [this] {
		qDeleteAll(m_list->selectedItems());
		updateButtons();
	});
	connect(clear, &QPushButton::clicked, this, [this] {
		if (!m_process) {
			m_list->clear();
			updateButtons();
		}
	});
	connect(browse, &QPushButton::clicked, this, [this] {
		const QString folder = QFileDialog::getExistingDirectory(this, tr("Save To"), m_folder->text().isEmpty() ? QDir::homePath() : m_folder->text());
		if (!folder.isEmpty()) {
			m_folder->setText(folder);
		}
	});
	connect(m_convert, &QPushButton::clicked, this, &MediaConverterTab::start);
	connect(m_stop, &QPushButton::clicked, this, [this] {
		m_stopping = true;
		if (m_process) {
			m_process->kill();
		}
	});
	updateButtons();
}

MediaConverterTab::~MediaConverterTab()
{
	if (m_process) {
		m_process->disconnect(this);
		m_process->kill();
		m_process->waitForFinished(2000);
	}
}

QString MediaConverterTab::title() const
{
	return tr("Convert Media");
}

void MediaConverterTab::addFiles(const QStringList &paths)
{
	QStringList files;
	for (const QString &p : paths) {
		if (QFileInfo(p).isDir()) {
			QDirIterator it(p, QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext()) {
				const QString f = it.next();
				if (MediaConvert::isMedia(f)) {
					files << f;
				}
			}
		} else if (QFileInfo(p).isFile()) {
			files << p;
		}
	}
	for (const QString &f : std::as_const(files)) {
		bool already = false;
		for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
			already = already || m_list->topLevelItem(i)->data(NameColumn, PathRole).toString() == QFileInfo(f).absoluteFilePath();
		}
		if (already) {
			continue;
		}
		auto *item = new QTreeWidgetItem(m_list);
		item->setText(NameColumn, QFileInfo(f).fileName());
		item->setToolTip(NameColumn, QDir::toNativeSeparators(QFileInfo(f).absoluteFilePath()));
		item->setIcon(NameColumn, RYTE_THEME.icon(Languages::isVideoFile(f) ? QStringLiteral("video") : QStringLiteral("music")));
		item->setData(NameColumn, PathRole, QFileInfo(f).absoluteFilePath());
		item->setText(StatusColumn, MediaConvert::isMedia(f) ? tr("Waiting") : tr("Waiting (not a known sound or video type)"));
		item->setData(NameColumn, WaitingRole, true);
	}
	updateButtons();
}

void MediaConverterTab::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls()) {
		event->acceptProposedAction();
	}
}

void MediaConverterTab::dropEvent(QDropEvent *event)
{
	QStringList paths;
	for (const QUrl &u : event->mimeData()->urls()) {
		if (u.isLocalFile()) {
			paths << u.toLocalFile();
		}
	}
	addFiles(paths);
	event->acceptProposedAction();
}

void MediaConverterTab::updateButtons()
{
	const bool busy = m_process != nullptr || m_current != nullptr;
	m_convert->setEnabled(!busy && m_list->topLevelItemCount() > 0);
	m_stop->setEnabled(busy);
	m_format->setEnabled(!busy);
	m_quality->setEnabled(!busy);
}

void MediaConverterTab::start()
{
	// Every press converts the whole list to the format chosen now (a second format, or after a failure).
	m_stopping = false;
	for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_list->topLevelItem(i);
		item->setData(StatusColumn, OutputRole, QVariant());
		item->setText(StatusColumn, tr("Waiting"));
		item->setData(NameColumn, WaitingRole, true);
	}
	next();
}

void MediaConverterTab::next()
{
	m_current = nullptr;
	if (!m_stopping) {
		for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
			QTreeWidgetItem *item = m_list->topLevelItem(i);
			if (item->data(NameColumn, WaitingRole).toBool()) {
				m_current = item;
				item->setData(NameColumn, WaitingRole, false);
				break;
			}
		}
	}
	updateButtons();
	if (!m_current) {
		return;
	}
	const MediaConvert::Target *target = MediaConvert::target(m_format->currentData().toString());
	const QString input = m_current->data(NameColumn, PathRole).toString();
	if (target->id == QLatin1String("gif") && !Languages::isVideoFile(input)) {
		finishCurrent(false, tr("a sound file has no picture to make a GIF from"));
		return;
	}
	const QString output = MediaConvert::outputPath(input, m_folder->text().trimmed(), *target);
	m_current->setData(StatusColumn, OutputRole + 1, output);
	const QString tool = MediaConvert::ffmpeg();
	if (tool.isEmpty()) {
#ifdef RYTE_HAS_MULTIMEDIA
		// RYTE's own codec: sound to the formats Qt's backend can write here.
		if (target->video || !MediaCodec::canWriteAudio(target->suffix)) {
			finishCurrent(false, tr("Needs ffmpeg"));
			return;
		}
		m_current->setText(StatusColumn, tr("Converting…"));
		auto *watcher = new QFutureWatcher<QString>(this);
		connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
			const QString error = watcher->result();
			watcher->deleteLater();
			finishCurrent(error.isEmpty(), error);
		});
		watcher->setFuture(QtConcurrent::run([input, output] {
			AudioDsp::Buffer buffer;
			QString error;
			if (!MediaCodec::decodeAudio(input, &buffer, &error) || !MediaCodec::encodeAudio(output, buffer, &error)) {
				return error.isEmpty() ? QStringLiteral("Failed") : error;
			}
			return QString();
		}));
		updateButtons();
		return;
#else
		finishCurrent(false, tr("Needs ffmpeg"));
		return;
#endif
	}
	m_currentSeconds = 0;
	m_process = new QProcess(this);
	m_process->setProgram(tool);
	m_process->setArguments(MediaConvert::ffmpegArgs(input, output, *target, MediaConvert::Quality(m_quality->currentData().toInt()), Languages::isVideoFile(input),
		m_copy->isChecked(), MediaConvert::ffmpegEncoders()));
	QByteArray *errors = new QByteArray;
	connect(m_process, &QProcess::readyReadStandardError, this, [this, errors] {
		errors->append(m_process->readAllStandardError());
		if (m_currentSeconds <= 0) {
			static const QRegularExpression duration(QStringLiteral("Duration: (\\d+):(\\d+):(\\d+(?:\\.\\d+)?)"));
			const QRegularExpressionMatch m = duration.match(QString::fromUtf8(*errors));
			if (m.hasMatch()) {
				m_currentSeconds = m.captured(1).toInt() * 3600 + m.captured(2).toInt() * 60 + m.captured(3).toDouble();
			}
		}
		if (errors->size() > 256 * 1024) {
			*errors = errors->right(64 * 1024);
		}
	});
	connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
		static const QRegularExpression time(QStringLiteral("out_time_us=(\\d+)"));
		QRegularExpressionMatchIterator it = time.globalMatch(QString::fromUtf8(m_process->readAllStandardOutput()));
		double seconds = -1;
		while (it.hasNext()) {
			seconds = it.next().captured(1).toLongLong() / 1e6;
		}
		if (seconds >= 0 && m_current) {
			m_current->setText(StatusColumn, m_currentSeconds > 0 ? tr("Converting… %1%").arg(qBound(0, int(seconds * 100 / m_currentSeconds), 99)) : tr("Converting…"));
		}
	});
	connect(m_process, &QProcess::finished, this, [this, errors, output](int code, QProcess::ExitStatus status) {
		const QString err = QString::fromUtf8(*errors).trimmed();
		delete errors;
		m_process->deleteLater();
		m_process = nullptr;
		if (status != QProcess::NormalExit || code != 0) {
			QFile::remove(output); // no half-written file left behind
			const QStringList lines = err.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
			finishCurrent(false, m_stopping ? tr("Stopped") : (lines.isEmpty() ? tr("Failed") : lines.last().trimmed()));
		} else {
			finishCurrent(true, QString());
		}
	});
	m_current->setText(StatusColumn, tr("Converting…"));
	m_process->start();
	updateButtons();
}

void MediaConverterTab::finishCurrent(bool ok, const QString &message)
{
	if (m_current) {
		const QString output = m_current->data(StatusColumn, OutputRole + 1).toString();
		if (ok) {
			m_current->setText(StatusColumn, tr("Done: %1").arg(QFileInfo(output).fileName()));
			m_current->setData(StatusColumn, OutputRole, output);
			m_current->setToolTip(StatusColumn, QDir::toNativeSeparators(output) + QLatin1Char('\n') + tr("Double-click to show it"));
		} else {
			m_current->setText(StatusColumn, tr("Failed: %1").arg(message));
			m_current->setToolTip(StatusColumn, message);
		}
	}
	next();
}
