#include "android/AndroidPanel.h"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int kMaxLines = 20000;

QColor levelColor(QChar level)
{
	switch (level.unicode()) {
	case 'E':
	case 'F':
	case 'A': return QColor(0xf1, 0x4c, 0x4c);
	case 'W': return QColor(0xe5, 0xb5, 0x4a);
	case 'I': return QColor(0x7a, 0xc0, 0x8f);
	case 'D': return QColor(0x8a, 0xb4, 0xf8);
	default: return QColor(0x9a, 0x9e, 0xaa);
	}
}

} // namespace

AndroidPanel::AndroidPanel(QWidget *parent)
	: EditorTab(parent)
	, m_adb(Adb::findAdb())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	auto *bar = new QHBoxLayout;
	m_devices = new QComboBox(this);
	m_devices->setMinimumWidth(240);
	bar->addWidget(m_devices);
	const auto button = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		bar->addWidget(b);
		return b;
	};
	connect(button(tr("Refresh"), tr("List the devices again")), &QToolButton::clicked, this, &AndroidPanel::refreshDevices);
	m_logButton = button(tr("Start Logcat"), tr("Show the device's log as it is written"));
	connect(m_logButton, &QToolButton::clicked, this, &AndroidPanel::toggleLogcat);
	connect(button(tr("Clear"), tr("Clear the log here (the device keeps its own)")), &QToolButton::clicked, this, [this] {
		m_lines.clear();
		m_log->clear();
	});
	connect(button(tr("Install APK…"), tr("Install an app on the device (adb install -r)")), &QToolButton::clicked, this, &AndroidPanel::installApk);
	connect(button(tr("Screenshot"), tr("Save the device's screen as a PNG and open it")), &QToolButton::clicked, this, &AndroidPanel::screenshot);
	bar->addSpacing(12);
	m_level = new QComboBox(this);
	for (const auto &[level, name] : { std::pair { 'V', QT_TR_NOOP("Verbose") }, std::pair { 'D', QT_TR_NOOP("Debug") }, std::pair { 'I', QT_TR_NOOP("Info") },
			 std::pair { 'W', QT_TR_NOOP("Warning") }, std::pair { 'E', QT_TR_NOOP("Error") } }) {
		m_level->addItem(tr(name), QChar(QLatin1Char(level)));
	}
	m_level->setToolTip(tr("The lowest level shown"));
	bar->addWidget(m_level);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter by tag or text"));
	m_filter->setClearButtonEnabled(true);
	bar->addWidget(m_filter, 1);
	layout->addLayout(bar);
	m_log = new QPlainTextEdit(this);
	m_log->setReadOnly(true);
	m_log->setFont(QFont(QStringLiteral("Menlo")));
	m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
	layout->addWidget(m_log, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	connect(m_level, &QComboBox::currentIndexChanged, this, &AndroidPanel::refilter);
	connect(m_filter, &QLineEdit::textChanged, this, &AndroidPanel::refilter);
	refreshDevices();
}

AndroidPanel::~AndroidPanel()
{
	if (m_logcat) {
		m_logcat->kill();
		m_logcat->waitForFinished(1000);
	}
}

QString AndroidPanel::serial() const
{
	return m_devices->currentData().toString();
}

QStringList AndroidPanel::adbArgs(const QStringList &args) const
{
	return serial().isEmpty() ? args : QStringList { QStringLiteral("-s"), serial() } + args;
}

void AndroidPanel::refreshDevices()
{
	m_devices->clear();
	if (m_adb.isEmpty()) {
		m_adb = Adb::findAdb();
	}
	if (m_adb.isEmpty()) {
		m_status->setText(tr("adb was not found. Install the Android SDK platform-tools (Android Studio, or brew install android-platform-tools, "
							 "winget install Google.PlatformTools, apt install adb), or set ANDROID_HOME."));
		return;
	}
	QProcess p;
	p.start(m_adb, { QStringLiteral("devices"), QStringLiteral("-l") });
	if (!p.waitForFinished(10000)) {
		p.kill();
		m_status->setText(tr("adb did not answer."));
		return;
	}
	const QList<Adb::Device> devices = Adb::parseDevices(QString::fromUtf8(p.readAllStandardOutput()));
	for (const Adb::Device &d : devices) {
		const QString name = d.model.isEmpty() ? d.serial : QStringLiteral("%1 (%2)").arg(d.model, d.serial);
		m_devices->addItem(d.state == QLatin1String("device") ? name : QStringLiteral("%1 — %2").arg(name, d.state), d.serial);
	}
	m_status->setText(devices.isEmpty() ? tr("No device: connect one with USB debugging on, or start an emulator, then Refresh.")
										: tr("%n device(s). An \"unauthorized\" device asks on its screen to allow this computer.", nullptr, int(devices.size())));
}

void AndroidPanel::toggleLogcat()
{
	if (m_logcat) {
		m_logcat->kill();
		return;
	}
	if (m_adb.isEmpty() || serial().isEmpty()) {
		m_status->setText(tr("Choose a device first."));
		return;
	}
	m_logcat = new QProcess(this);
	m_logcat->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_logcat, &QProcess::readyRead, this, [this] { appendLines(m_logcat->readAll()); });
	connect(m_logcat, &QProcess::finished, this, [this] {
		m_logcat->deleteLater();
		m_logcat = nullptr;
		m_logButton->setText(tr("Start Logcat"));
		m_status->setText(tr("Logcat stopped."));
	});
	m_logcat->start(m_adb, adbArgs({ QStringLiteral("logcat"), QStringLiteral("-v"), QStringLiteral("threadtime") }));
	m_logButton->setText(tr("Stop Logcat"));
	m_status->setText(tr("Reading the log of %1…").arg(m_devices->currentText()));
}

void AndroidPanel::appendLines(const QByteArray &data)
{
	m_partial += data;
	const qsizetype end = m_partial.lastIndexOf('\n');
	if (end < 0) {
		return;
	}
	const QList<QByteArray> lines = m_partial.left(end).split('\n');
	m_partial = m_partial.mid(end + 1);
	const bool atBottom = m_log->verticalScrollBar()->value() == m_log->verticalScrollBar()->maximum();
	const QChar level = m_level->currentData().toChar();
	const QString filter = m_filter->text();
	QTextCursor c(m_log->document());
	c.movePosition(QTextCursor::End);
	for (const QByteArray &raw : lines) {
		Adb::LogLine line;
		if (!Adb::parseLogLine(QString::fromUtf8(raw).trimmed(), &line)) {
			continue; // "--------- beginning of main" and the like
		}
		m_lines << line;
		if (Adb::matches(line, level, filter)) {
			QTextCharFormat f;
			f.setForeground(levelColor(line.level));
			c.insertText(QStringLiteral("%1 %2 %3/%4: %5\n").arg(line.time, QString(line.level)).arg(line.pid).arg(line.tag, line.message), f);
		}
	}
	// A long session keeps the newest lines only.
	if (m_lines.size() > kMaxLines) {
		m_lines.remove(0, m_lines.size() - kMaxLines);
	}
	if (m_log->document()->blockCount() > kMaxLines) {
		QTextCursor top(m_log->document());
		top.movePosition(QTextCursor::Start);
		top.movePosition(QTextCursor::Down, QTextCursor::KeepAnchor, m_log->document()->blockCount() - kMaxLines);
		top.removeSelectedText();
	}
	if (atBottom) {
		m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
	}
}

void AndroidPanel::refilter()
{
	m_log->clear();
	const QChar level = m_level->currentData().toChar();
	const QString filter = m_filter->text();
	QTextCursor c(m_log->document());
	for (const Adb::LogLine &line : std::as_const(m_lines)) {
		if (Adb::matches(line, level, filter)) {
			QTextCharFormat f;
			f.setForeground(levelColor(line.level));
			c.insertText(QStringLiteral("%1 %2 %3/%4: %5\n").arg(line.time, QString(line.level)).arg(line.pid).arg(line.tag, line.message), f);
		}
	}
}

void AndroidPanel::installApk()
{
	if (m_adb.isEmpty() || serial().isEmpty()) {
		m_status->setText(tr("Choose a device first."));
		return;
	}
	const QString apk = QFileDialog::getOpenFileName(this, tr("Install APK"), QDir::homePath(), tr("Android app (*.apk)"));
	if (apk.isEmpty()) {
		return;
	}
	m_status->setText(tr("Installing %1…").arg(QFileInfo(apk).fileName()));
	auto *p = new QProcess(this);
	p->setProcessChannelMode(QProcess::MergedChannels);
	QPointer<AndroidPanel> self(this);
	connect(p, &QProcess::finished, this, [self, p, apk](int code) {
		p->deleteLater();
		if (self) {
			const QString out = QString::fromUtf8(p->readAll()).trimmed();
			self->m_status->setText(code == 0 && out.contains(QLatin1String("Success")) ? tr("Installed %1.").arg(QFileInfo(apk).fileName())
																						: tr("Install failed: %1").arg(out.right(400)));
		}
	});
	p->start(m_adb, adbArgs({ QStringLiteral("install"), QStringLiteral("-r"), apk }));
}

void AndroidPanel::screenshot()
{
	if (m_adb.isEmpty() || serial().isEmpty()) {
		m_status->setText(tr("Choose a device first."));
		return;
	}
	QProcess p;
	p.start(m_adb, adbArgs({ QStringLiteral("exec-out"), QStringLiteral("screencap"), QStringLiteral("-p") }));
	if (!p.waitForFinished(20000) || p.exitCode() != 0) {
		p.kill();
		m_status->setText(tr("The screenshot failed: %1").arg(QString::fromUtf8(p.readAllStandardError()).trimmed()));
		return;
	}
	const QByteArray png = p.readAllStandardOutput();
	if (!png.startsWith("\x89PNG")) {
		m_status->setText(tr("The device did not send a picture."));
		return;
	}
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
	QDir().mkpath(folder); // a fresh account may not have its Pictures folder yet
	const QString path = QDir(folder.isEmpty() ? QDir::homePath() : folder).filePath(QStringLiteral("android-%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(png) != png.size() || !f.commit()) {
		m_status->setText(tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return;
	}
	m_status->setText(tr("Saved %1").arg(QDir::toNativeSeparators(path)));
	emit openFileRequested(path);
}
