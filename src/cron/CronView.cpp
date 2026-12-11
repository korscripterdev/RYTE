#include "cron/CronView.h"

#include "core/Env.h"
#include "remote/Remote.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

enum Column { ScheduleColumn, CommandColumn, MeaningColumn, NextColumn };
constexpr int LineRole = Qt::UserRole;

QString nextText(const Cron::Schedule &s)
{
	const QList<QDateTime> next = Cron::next(s, QDateTime::currentDateTime(), 1);
	return next.isEmpty() ? QString() : QLocale().toString(next.first(), QLocale::ShortFormat);
}

} // namespace

CronView::CronView(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);

	auto *exprRow = new QHBoxLayout;
	exprRow->addWidget(new QLabel(tr("Expression"), this));
	m_expression = new QLineEdit(QStringLiteral("*/15 9-18 * * mon-fri"), this);
	m_expression->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	exprRow->addWidget(m_expression, 1);
	layout->addLayout(exprRow);
	m_meaning = new QLabel(this);
	m_meaning->setWordWrap(true);
	m_meaning->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_meaning);

	auto *machineRow = new QHBoxLayout;
	m_machine = new QComboBox(this);
	m_machine->addItem(RYTE_THEME.icon(QStringLiteral("home")), tr("This computer"));
	for (const Remote::Host &h : Remote::loadHosts()) {
		if (h.isSsh()) {
			m_machine->addItem(RYTE_THEME.icon(QStringLiteral("globe")), h.name.isEmpty() ? Remote::target(h) : h.name, h.id);
		}
	}
	auto *reloadButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Reload"), this);
	machineRow->addWidget(m_machine, 1);
	machineRow->addWidget(reloadButton);
	layout->addLayout(machineRow);

	auto *tabs = new QTabWidget(this);
	tabs->setDocumentMode(true);
	auto *cronPage = new QWidget(tabs);
	auto *cl = new QVBoxLayout(cronPage);
	cl->setContentsMargins(0, 6, 0, 0);
	m_table = new QTableWidget(0, 4, cronPage);
	m_table->setHorizontalHeaderLabels({ tr("Schedule"), tr("Command"), tr("Meaning"), tr("Next run") });
	m_table->verticalHeader()->hide();
	m_table->horizontalHeader()->setSectionResizeMode(CommandColumn, QHeaderView::Stretch);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	cl->addWidget(m_table, 1);
	auto *buttons = new QHBoxLayout;
	auto *add = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("Add Job"), cronPage);
	auto *remove = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Remove Job"), cronPage);
	m_save = new QPushButton(RYTE_THEME.icon(QStringLiteral("save")), tr("Save Crontab"), cronPage);
	m_save->setEnabled(false);
	buttons->addWidget(add);
	buttons->addWidget(remove);
	buttons->addStretch(1);
	buttons->addWidget(m_save);
	cl->addLayout(buttons);
	tabs->addTab(cronPage, tr("crontab"));

	auto *timerPage = new QWidget(tabs);
	auto *tl = new QVBoxLayout(timerPage);
	tl->setContentsMargins(0, 6, 0, 0);
	m_timers = new QPlainTextEdit(timerPage);
	m_timers->setReadOnly(true);
	m_timers->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_timers->setLineWrapMode(QPlainTextEdit::NoWrap);
	tl->addWidget(m_timers, 1);
	auto *openUnit = new QPushButton(RYTE_THEME.icon(QStringLiteral("file")), tr("Open Unit File…"), timerPage);
	openUnit->setToolTip(tr("Opens a timer's unit file on this computer; run systemctl daemon-reload after editing it"));
	auto *tb = new QHBoxLayout;
	tb->addStretch(1);
	tb->addWidget(openUnit);
	tl->addLayout(tb);
	tabs->addTab(timerPage, tr("systemd timers"));
	layout->addWidget(tabs, 1);
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);

	connect(m_expression, &QLineEdit::textChanged, this, &CronView::explain);
	connect(m_machine, &QComboBox::currentIndexChanged, this, [this] {
		if (m_dirty && QMessageBox::question(this, title(), tr("Discard the unsaved crontab changes?")) != QMessageBox::Yes) {
			return;
		}
		load();
	});
	connect(reloadButton, &QPushButton::clicked, this, &CronView::load);
	connect(m_table, &QTableWidget::cellChanged, this, &CronView::tableEdited);
	connect(m_table, &QTableWidget::cellClicked, this, [this](int row) {
		if (QTableWidgetItem *item = m_table->item(row, ScheduleColumn)) {
			m_expression->setText(item->text());
		}
	});
	connect(add, &QPushButton::clicked, this, [this] {
		m_lines << Cron::entry(m_expression->text().trimmed().isEmpty() ? QStringLiteral("0 * * * *") : m_expression->text().trimmed(), QStringLiteral("echo hello"));
		m_dirty = true;
		fillTable();
		m_table->editItem(m_table->item(m_table->rowCount() - 1, CommandColumn));
	});
	connect(remove, &QPushButton::clicked, this, [this] {
		const int row = m_table->currentRow();
		if (row < 0) {
			return;
		}
		m_lines.removeAt(m_table->item(row, ScheduleColumn)->data(LineRole).toInt());
		m_dirty = true;
		fillTable();
	});
	connect(m_save, &QPushButton::clicked, this, &CronView::saveCrontab);
	connect(openUnit, &QPushButton::clicked, this, &CronView::openTimerUnit);
	explain();
	load();
}

bool CronView::local() const
{
	return m_machine->currentIndex() <= 0;
}

void CronView::explain()
{
	const Cron::Schedule s = Cron::parse(m_expression->text());
	if (!s.valid()) {
		m_meaning->setText(QStringLiteral("<span style=\"color:%1\">%2</span>").arg(RYTE_THEME.theme().color("error").name(), s.error.toHtmlEscaped()));
		return;
	}
	QStringList times;
	for (const QDateTime &t : Cron::next(s, QDateTime::currentDateTime(), 5)) {
		times << QLocale().toString(t, QStringLiteral("ddd ") + QLocale().dateTimeFormat(QLocale::ShortFormat));
	}
	m_meaning->setText(QStringLiteral("<b>%1</b>").arg(Cron::describe(s).toHtmlEscaped())
		+ (times.isEmpty() ? QString() : QStringLiteral("<br>") + tr("Next: %1").arg(times.join(QStringLiteral(" · ")).toHtmlEscaped())));
}

void CronView::run(const QString &command, const QByteArray &input, std::function<void(int, const QString &, const QString &)> done)
{
	auto *p = new QProcess(this);
	connect(p, &QProcess::finished, this, [p, done](int code) {
		p->deleteLater();
		done(code, QString::fromUtf8(p->readAllStandardOutput()), QString::fromUtf8(p->readAllStandardError()));
	});
	connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			p->deleteLater();
			done(-1, QString(), p->errorString());
		}
	});
	if (local()) {
		p->start(QStringLiteral("/bin/sh"), { QStringLiteral("-c"), command });
	} else {
		const QString id = m_machine->currentData().toString();
		for (const Remote::Host &h : Remote::loadHosts()) {
			if (h.id == id) {
				p->start(QStringLiteral("ssh"), Remote::sshOptions(h) << QStringLiteral("-o") << QStringLiteral("BatchMode=yes") << Remote::target(h) << command);
			}
		}
	}
	if (!input.isNull()) {
		p->write(input);
	}
	p->closeWriteChannel();
}

void CronView::load()
{
	m_dirty = false;
	if (Env::isWindows() && local()) {
		m_status->setText(tr("Windows has no cron; use Task Scheduler. SSH hosts listed above work."));
		m_lines.clear();
		fillTable();
		return;
	}
	m_status->setText(tr("Reading the crontab…"));
	run(QStringLiteral("crontab -l"), QByteArray(), [this](int code, const QString &out, const QString &err) {
		if (code != 0 && !err.contains(QLatin1String("no crontab"))) {
			m_status->setText(tr("Could not read the crontab: %1").arg(err.trimmed().isEmpty() ? tr("exit code %1").arg(code) : err.trimmed()));
			m_lines.clear();
		} else {
			m_lines = Cron::parseCrontab(code == 0 ? out : QString());
			m_status->setText(tr("%n job(s)", nullptr, int(std::count_if(m_lines.cbegin(), m_lines.cend(), [](const Cron::Line &l) { return l.entry; }))));
		}
		fillTable();
	});
	loadTimers();
}

void CronView::loadTimers()
{
	m_timers->setPlainText(tr("Reading…"));
	run(QStringLiteral("systemctl list-timers --all --no-pager 2>&1 || echo __none__"), QByteArray(), [this](int, const QString &out, const QString &) {
		m_timers->setPlainText(out.contains(QLatin1String("__none__")) || out.trimmed().isEmpty()
				? tr("systemd is not available here (macOS and most containers have none).")
				: out);
	});
}

void CronView::fillTable()
{
	m_filling = true;
	m_table->setRowCount(0);
	for (int i = 0; i < m_lines.size(); ++i) {
		const Cron::Line &l = m_lines.at(i);
		if (!l.entry) {
			continue;
		}
		const int row = m_table->rowCount();
		m_table->insertRow(row);
		const Cron::Schedule s = Cron::parse(l.schedule);
		auto *schedule = new QTableWidgetItem(l.schedule);
		schedule->setData(LineRole, i);
		schedule->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
		m_table->setItem(row, ScheduleColumn, schedule);
		auto *command = new QTableWidgetItem(l.command);
		command->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
		m_table->setItem(row, CommandColumn, command);
		auto *meaning = new QTableWidgetItem(Cron::describe(s));
		meaning->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		if (!s.valid()) {
			meaning->setForeground(RYTE_THEME.theme().color("error"));
		}
		m_table->setItem(row, MeaningColumn, meaning);
		auto *next = new QTableWidgetItem(nextText(s));
		next->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		m_table->setItem(row, NextColumn, next);
	}
	m_table->resizeColumnToContents(ScheduleColumn);
	m_table->resizeColumnToContents(MeaningColumn);
	m_save->setEnabled(m_dirty);
	m_filling = false;
}

void CronView::tableEdited(int row, int column)
{
	if (m_filling || (column != ScheduleColumn && column != CommandColumn)) {
		return;
	}
	const int index = m_table->item(row, ScheduleColumn)->data(LineRole).toInt();
	m_lines[index] = Cron::entry(m_table->item(row, ScheduleColumn)->text(), m_table->item(row, CommandColumn)->text());
	m_dirty = true;
	QMetaObject::invokeMethod(this, &CronView::fillTable, Qt::QueuedConnection); // not while the cell's editor closes
}

void CronView::saveCrontab()
{
	for (const Cron::Line &l : std::as_const(m_lines)) {
		if (l.entry && (!Cron::parse(l.schedule).valid() || l.command.isEmpty())) {
			m_status->setText(tr("Fix the schedule \"%1\" first.").arg(l.schedule));
			return;
		}
	}
	if (QMessageBox::question(this, title(), tr("Replace the crontab on %1 with these %n job(s)?", nullptr, int(std::count_if(m_lines.cbegin(), m_lines.cend(), [](const Cron::Line &l) { return l.entry; })))
												 .arg(m_machine->currentText()))
		!= QMessageBox::Yes) {
		return;
	}
	run(QStringLiteral("crontab -"), Cron::writeCrontab(m_lines).toUtf8(), [this](int code, const QString &, const QString &err) {
		if (code != 0) {
			m_status->setText(tr("crontab refused the change: %1").arg(err.trimmed()));
			return;
		}
		m_status->setText(tr("Saved."));
		load();
	});
}

void CronView::openTimerUnit()
{
	if (!local()) {
		m_status->setText(tr("Unit files open from this computer only; on a server, edit them in a remote terminal."));
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Open Unit File…"), tr("Timer or service name (e.g. backup.timer)"), QLineEdit::Normal, QString(), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	QProcess p;
	p.start(QStringLiteral("systemctl"), { QStringLiteral("show"), QStringLiteral("-p"), QStringLiteral("FragmentPath"), QStringLiteral("--value"), name });
	p.waitForFinished(5000);
	const QString path = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
	if (path.isEmpty()) {
		m_status->setText(tr("No unit file for %1.").arg(name));
		return;
	}
	emit openLocation(path, 1);
}
