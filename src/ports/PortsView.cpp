#include "ports/PortsView.h"

#include "core/Env.h"
#include "log/Log.h"
#include "theme/ThemeManager.h"
#include "ui/EmptyState.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

PortsView::PortsView(QWidget *parent)
	: EditorTab(parent)
	, m_timer(new QTimer(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *row = new QHBoxLayout;
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter by port, process or PID"));
	m_filter->setClearButtonEnabled(true);
	auto *refreshButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Refresh"), this);
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop Process"), this);
	m_kill = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Force Quit"), this);
	row->addWidget(m_filter, 1);
	row->addWidget(refreshButton);
	row->addWidget(m_stop);
	row->addWidget(m_kill);
	auto *change=new QPushButton(tr("Change Project Port…"),this);row->addWidget(change);
	connect(change,&QPushButton::clicked,this,[this]{if(auto *item=m_list->currentItem())emit changePort(item->text(0).toInt());});
	layout->addLayout(row);

	m_list = new QTreeWidget(this);
	m_list->setRootIsDecorated(false);
	m_list->setUniformRowHeights(true);
	m_list->setSortingEnabled(true);
	m_list->sortByColumn(0, Qt::AscendingOrder);
	m_list->setHeaderLabels({ tr("Port"), tr("Process"), tr("PID"), tr("Address"), tr("User") });
	m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	layout->addWidget(m_list, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	new EmptyState(m_list, m_status, QStringLiteral("globe"));

	connect(refreshButton, &QPushButton::clicked, this, &PortsView::refresh);
	connect(m_filter, &QLineEdit::textChanged, this, &PortsView::fill);
	connect(m_stop, &QPushButton::clicked, this, [this] { stopSelected(false); });
	connect(m_kill, &QPushButton::clicked, this, [this] { stopSelected(true); });
	connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
		m_stop->setEnabled(!m_list->selectedItems().isEmpty());
		m_kill->setEnabled(!m_list->selectedItems().isEmpty());
	});
	m_stop->setEnabled(false);
	m_kill->setEnabled(false);
	m_timer->setInterval(3000);
	connect(m_timer, &QTimer::timeout, this, &PortsView::refresh);
	refresh();
}

void PortsView::showEvent(QShowEvent *event)
{
	EditorTab::showEvent(event);
	m_timer->start();
}

void PortsView::hideEvent(QHideEvent *event)
{
	EditorTab::hideEvent(event);
	m_timer->stop();
}

void PortsView::refresh()
{
	if (m_busy) return;
	m_busy = true;
	auto *p = new QProcess(this);
	connect(p, &QProcess::finished, this, [this, p](int code) {
		const QString out = QString::fromLocal8Bit(p->readAllStandardOutput());
		p->deleteLater();
		if (!Env::isWindows()) {
			m_busy = false;
			// lsof exits with 1 when nothing listens.
			m_listeners = code == 0 || code == 1 ? Ports::parseLsof(out) : QList<Ports::Listener>();
			fill();
			return;
		}
		auto *names = new QProcess(this);
		connect(names, &QProcess::finished, this, [this, names, out] {
			m_listeners = Ports::parseNetstat(out, Ports::parseTasklist(QString::fromLocal8Bit(names->readAllStandardOutput())));
			names->deleteLater();
			m_busy = false;
			fill();
		});
		names->start(QStringLiteral("tasklist"), { QStringLiteral("/fo"), QStringLiteral("csv"), QStringLiteral("/nh") });
	});
	connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
		if (e != QProcess::FailedToStart) return;
		p->deleteLater();
		m_busy = false;
		m_listeners.clear();
		fill();
		m_status->setText(tr("%1 was not found, so RYTE cannot list the ports.").arg(Ports::listProgram()));
	});
	p->start(Ports::listProgram(), Ports::listArguments());
}

void PortsView::fill()
{
	QList<qint64> selected;
	for (QTreeWidgetItem *item : m_list->selectedItems()) selected << item->data(2, Qt::UserRole).toLongLong() * 100000 + item->data(0, Qt::UserRole).toInt();
	const QString f = m_filter->text().trimmed();
	m_list->setSortingEnabled(false);
	m_list->clear();
	for (const Ports::Listener &l : m_listeners) {
		const QString port = QString::number(l.port), pid = QString::number(l.pid);
		if (!f.isEmpty() && !port.startsWith(f) && pid != f && !l.process.contains(f, Qt::CaseInsensitive)) continue;
		auto *item = new QTreeWidgetItem(m_list, { port, l.process, pid, l.addresses.join(QStringLiteral(", ")), l.user });
		item->setData(0, Qt::UserRole, l.port);
		item->setData(0, Qt::DisplayRole, l.port); // numeric sort
		item->setData(2, Qt::UserRole, l.pid);
		item->setData(2, Qt::DisplayRole, l.pid);
		item->setData(1, Qt::UserRole, l.process);
		if (selected.contains(l.pid * 100000 + l.port)) item->setSelected(true);
	}
	m_list->setSortingEnabled(true);
	m_status->setText(m_listeners.isEmpty() ? tr("No program listens on a TCP port.")
		: tr("%n listening port(s); the list refreshes every 3 seconds.", nullptr, int(m_listeners.size())));
}

void PortsView::stopSelected(bool force)
{
	QMap<qint64, QString> processes;
	for (QTreeWidgetItem *item : m_list->selectedItems()) processes.insert(item->data(2, Qt::UserRole).toLongLong(), item->data(1, Qt::UserRole).toString());
	if (processes.isEmpty()) return;
	QStringList names;
	for (auto it = processes.cbegin(); it != processes.cend(); ++it) names << QStringLiteral("%1 (PID %2)").arg(it.value()).arg(it.key());
	const QString question = force ? tr("Force quit %1? It cannot save anything first.").arg(names.join(QStringLiteral(", ")))
								   : tr("Stop %1? Unsaved work in it can be lost.").arg(names.join(QStringLiteral(", ")));
	if (QMessageBox::question(this, force ? tr("Force Quit") : tr("Stop Process"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
	for (auto it = processes.cbegin(); it != processes.cend(); ++it) {
		const qint64 pid = it.key();
		const QString name = it.value();
		auto *p = new QProcess(this);
		p->setProcessChannelMode(QProcess::MergedChannels);
		connect(p, &QProcess::finished, this, [this, p, pid, name](int code) {
			const QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
			p->deleteLater();
			Log::info(QStringLiteral("Ports"), QStringLiteral("Stopped a process"), { { QStringLiteral("pid"), pid }, { QStringLiteral("exit"), code } });
			if (code != 0) {
				QMessageBox::warning(this, tr("Stop Process"), tr("Could not stop %1 (PID %2): %3").arg(name).arg(pid).arg(out));
			}
			QTimer::singleShot(400, this, &PortsView::refresh);
		});
		p->start(Ports::killProgram(), Ports::killArguments(pid, force));
	}
}
