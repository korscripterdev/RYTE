#include "agent/AgentScreenView.h"

#include "agent/AgentScreen.h"
#include "agent/AgentDisplay.h"
#include "theme/ThemeManager.h"

#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QListWidget>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#ifdef Q_OS_UNIX
#include <csignal>
#endif

// The latest picture, fitted, with a ring where the last click or drag landed.
class FrameView : public QWidget
{
public:
	using QWidget::QWidget;
	QImage image;
	QPoint mark { -1, -1 };
	QString empty;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.setRenderHint(QPainter::Antialiasing);
		if (image.isNull()) {
			p.setPen(RYTE_THEME.theme().color("textMuted"));
			p.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, empty);
			return;
		}
		const QSize fitted = image.size().scaled(size() - QSize(16, 16), Qt::KeepAspectRatio);
		const QRect target(QPoint((width() - fitted.width()) / 2, (height() - fitted.height()) / 2), fitted);
		p.drawImage(target, image);
		p.setPen(QPen(RYTE_THEME.theme().color("border"), 1));
		p.drawRect(target.adjusted(0, 0, -1, -1));
		if (mark.x() >= 0) {
			const double scale = double(target.width()) / image.width();
			const QPointF at = target.topLeft() + QPointF(mark) * scale;
			const QColor accent = RYTE_THEME.theme().color("accent");
			p.setPen(QPen(accent, 3));
			p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 60));
			p.drawEllipse(at, 14, 14);
		}
	}
};

AgentScreenView::AgentScreenView(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	auto *top = new QHBoxLayout;
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	top->addWidget(m_status, 1);
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop"), RYTE_THEME.theme().color("icon")), tr("Stop the AI's RYTE"), this);
	m_stop->setToolTip(tr("Close the hidden RYTE the AI is testing with"));
	connect(m_stop, &QPushButton::clicked, this, &AgentScreenView::stopSession);
	top->addWidget(m_stop);
	m_show = new QPushButton(tr("Show the Window"), this);
	m_show->setToolTip(tr("Bring the program's window from the invisible screen to yours"));
	connect(m_show, &QPushButton::clicked, this, [] { AgentDisplay::showWindow(); });
	top->addWidget(m_show);
	layout->addLayout(top);
	auto *split = new QSplitter(Qt::Horizontal, this);
	m_frame = new FrameView(split);
	m_frame->empty = tr("When an AI tests RYTE with its own hidden copy, or plays a program it built on an invisible screen (in the AI chat, or "
						"through ryte-mcp in Claude Code, Gemini CLI or Codex), you watch it here.");
	m_log = new QListWidget(split);
	m_log->setFrameShape(QFrame::NoFrame);
	m_log->setWordWrap(true);
	split->addWidget(m_frame);
	split->addWidget(m_log);
	split->setStretchFactor(0, 4);
	split->setStretchFactor(1, 1);
	split->setSizes({ 800, 240 });
	layout->addWidget(split, 1);
	connect(&m_timer, &QTimer::timeout, this, &AgentScreenView::poll);
	m_timer.start(250); // shortcut: polls the folder (cheap stat calls); a watcher misses files replaced in place on some systems
	poll();
}

QString AgentScreenView::title() const
{
	return tr("AI Screen");
}

void AgentScreenView::poll()
{
	const QString dir = AgentScreen::folder();
	const QFileInfo frame(dir + QStringLiteral("/frame.jpg"));
	if (frame.exists() && frame.lastModified() != m_frameTime) {
		QImage image(frame.absoluteFilePath());
		if (!image.isNull()) { // skip a picture caught mid-replace; the next tick gets it
			m_frameTime = frame.lastModified();
			m_frame->image = image;
			m_frame->update();
		}
	} else if (!frame.exists() && !m_frame->image.isNull()) {
		m_frame->image = QImage();
		m_frameTime = {};
		m_frame->update();
	}
	const QFileInfo log(dir + QStringLiteral("/actions.jsonl"));
	const qint64 size = log.exists() ? log.size() : 0;
	if (size != m_logSize) {
		m_logSize = size;
		const QList<AgentScreen::Action> actions = AgentScreen::readActions(log.absoluteFilePath());
		m_log->clear();
		for (const AgentScreen::Action &a : actions) {
			auto *item = new QListWidgetItem(QStringLiteral("%1  %2").arg(QDateTime::fromMSecsSinceEpoch(a.time).toString(QStringLiteral("HH:mm:ss")), a.text), m_log);
			if (a.error) item->setForeground(RYTE_THEME.theme().color("error"));
		}
		m_log->scrollToBottom();
		m_frame->mark = actions.isEmpty() ? QPoint(-1, -1) : QPoint(actions.last().x, actions.last().y);
		m_frame->update();
	}
	QFile session(dir + QStringLiteral("/session.json"));
	const bool live = session.open(QIODevice::ReadOnly);
	const QJsonObject s = live ? QJsonDocument::fromJson(session.readAll()).object() : QJsonObject();
	const QString folder = s.value(QStringLiteral("folder")).toString();
	const bool window = s.value(QStringLiteral("kind")).toString() == QLatin1String("window");
	m_show->setVisible(window && AgentDisplay::running());
	m_stop->setText(window ? tr("Stop the app") : tr("Stop the AI's RYTE"));
	if (window) m_status->setText(tr("The AI is testing %1 · %n step(s)", nullptr, m_log->count()).arg(s.value(QStringLiteral("app")).toString()));
	else m_status->setText(!live ? tr("The AI's RYTE is not running.")
							: folder.isEmpty() ? tr("The AI is using its own RYTE · %n step(s)", nullptr, m_log->count())
											   : tr("The AI is using its own RYTE in %1 · %n step(s)", nullptr, m_log->count()).arg(QFileInfo(folder).fileName()));
	m_stop->setEnabled(live);
}

void AgentScreenView::stopSession()
{
	QFile current(AgentScreen::folder() + QStringLiteral("/session.json"));
	if (current.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(current.readAll()).object().value(QStringLiteral("kind")).toString() == QLatin1String("window")) {
		AgentDisplay::stop();
		return;
	}
	if (AgentScreen::running()) { // started by this RYTE's chat
		AgentScreen::stop();
		return;
	}
	// started by another program (ryte-mcp): end that RYTE by its process id
	QFile session(AgentScreen::folder() + QStringLiteral("/session.json"));
	if (!session.open(QIODevice::ReadOnly)) return;
	const qint64 pid = qint64(QJsonDocument::fromJson(session.readAll()).object().value(QStringLiteral("pid")).toDouble());
	session.close();
	if (pid > 0) {
#ifdef Q_OS_UNIX
		::kill(pid_t(pid), SIGTERM);
#else
		QProcess::execute(QStringLiteral("taskkill"), { QStringLiteral("/PID"), QString::number(pid), QStringLiteral("/F") });
#endif
	}
	QFile::remove(AgentScreen::folder() + QStringLiteral("/session.json"));
}
