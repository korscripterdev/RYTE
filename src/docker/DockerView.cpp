#include "docker/DockerView.h"

#include "docker/Docker.h"
#include "theme/ThemeManager.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include "ui/EmptyState.h"

#include <QPushButton>
#include <QSet>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int IdRole = Qt::UserRole;
constexpr int RunningRole = Qt::UserRole + 1;

QTreeWidget *makeList(const QStringList &headers, QWidget *parent)
{
	auto *list = new QTreeWidget(parent);
	list->setHeaderLabels(headers);
	list->setRootIsDecorated(false);
	list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	list->setUniformRowHeights(true);
	list->header()->setStretchLastSection(true);
	return list;
}

} // namespace

DockerView::DockerView(const QString &root, QWidget *parent)
	: EditorTab(parent)
	, m_docker(new Docker(this))
	, m_root(root)
	, m_timer(new QTimer(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);

	auto *bar = new QHBoxLayout;
	auto *refreshButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Refresh"), this);
	m_composeUp = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Compose Up"), this);
	m_composeDown = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Compose Down"), this);
	const QString compose = Docker::composeFile(m_root);
	m_composeUp->setEnabled(!compose.isEmpty());
	m_composeDown->setEnabled(!compose.isEmpty());
	const QString composeTip = compose.isEmpty() ? tr("No compose.yaml or docker-compose.yml in the workspace folder")
												 : tr("docker compose with %1").arg(QFileInfo(compose).fileName());
	m_composeUp->setToolTip(composeTip);
	m_composeDown->setToolTip(composeTip);
	bar->addWidget(refreshButton);
	bar->addWidget(m_composeUp);
	bar->addWidget(m_composeDown);
	bar->addStretch(1);
	layout->addLayout(bar);

	auto *tabs = new QTabWidget(this);
	tabs->setDocumentMode(true);

	auto *containers = new QWidget(tabs);
	auto *cLayout = new QVBoxLayout(containers);
	cLayout->setContentsMargins(0, 6, 0, 0);
	auto *cBar = new QHBoxLayout;
	m_start = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Start"), containers);
	m_stop = new QPushButton(RYTE_THEME.icon(QStringLiteral("stop")), tr("Stop"), containers);
	m_restart = new QPushButton(RYTE_THEME.icon(QStringLiteral("restart")), tr("Restart"), containers);
	m_logs = new QPushButton(RYTE_THEME.icon(QStringLiteral("file")), tr("Logs"), containers);
	m_logs->setToolTip(tr("Follow the container's log in a terminal"));
	m_shell = new QPushButton(RYTE_THEME.icon(QStringLiteral("terminal")), tr("Shell"), containers);
	m_shell->setToolTip(tr("Open a shell inside the container in a terminal"));
	m_remove = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Remove"), containers);
	for (QPushButton *b : { m_start, m_stop, m_restart, m_logs, m_shell, m_remove }) {
		cBar->addWidget(b);
	}
	cBar->addStretch(1);
	cLayout->addLayout(cBar);
	m_containers = makeList({ tr("Name"), tr("Image"), tr("Status"), tr("Ports") }, containers);
	m_containers->setRootIsDecorated(true);
	cLayout->addWidget(m_containers, 1);
	tabs->addTab(containers, RYTE_THEME.icon(QStringLiteral("package")), tr("Containers"));

	auto *images = new QWidget(tabs);
	auto *iLayout = new QVBoxLayout(images);
	iLayout->setContentsMargins(0, 6, 0, 0);
	auto *iBar = new QHBoxLayout;
	m_removeImage = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Remove"), images);
	iBar->addWidget(m_removeImage);
	iBar->addStretch(1);
	iLayout->addLayout(iBar);
	m_images = makeList({ tr("Image"), tr("ID"), tr("Size"), tr("Created") }, images);
	m_images->setSortingEnabled(true);
	iLayout->addWidget(m_images, 1);
	tabs->addTab(images, RYTE_THEME.icon(QStringLiteral("files")), tr("Images"));
	layout->addWidget(tabs, 1);

	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_status);
	new EmptyState(m_containers, m_status, QStringLiteral("package"));

	m_timer->setInterval(3000);
	connect(m_timer, &QTimer::timeout, this, &DockerView::refresh);
	connect(refreshButton, &QPushButton::clicked, this, &DockerView::refresh);
	connect(m_containers, &QTreeWidget::itemSelectionChanged, this, &DockerView::updateButtons);
	connect(m_images, &QTreeWidget::itemSelectionChanged, this, &DockerView::updateButtons);
	connect(m_start, &QPushButton::clicked, this, [this] { containerAction(QStringLiteral("start")); });
	connect(m_stop, &QPushButton::clicked, this, [this] { containerAction(QStringLiteral("stop")); });
	connect(m_restart, &QPushButton::clicked, this, [this] { containerAction(QStringLiteral("restart")); });
	connect(m_remove, &QPushButton::clicked, this, [this] { containerAction(QStringLiteral("rm")); });
	connect(m_removeImage, &QPushButton::clicked, this, &DockerView::removeImage);
	connect(m_logs, &QPushButton::clicked, this, [this] {
		for (const QString &name : selectedContainers()) {
			emit runInTerminal(m_docker->tool(), { QStringLiteral("logs"), QStringLiteral("-f"), QStringLiteral("--tail"), QStringLiteral("500"), name }, m_root,
				tr("Logs: %1").arg(name));
		}
	});
	const auto shell = [this] {
		for (const QString &name : selectedContainers()) {
			// bash when the image has it, else sh (alpine, distroless debug images).
			emit runInTerminal(m_docker->tool(),
				{ QStringLiteral("exec"), QStringLiteral("-it"), name, QStringLiteral("sh"), QStringLiteral("-c"),
					QStringLiteral("command -v bash >/dev/null 2>&1 && exec bash || exec sh") },
				m_root, tr("Shell: %1").arg(name));
		}
	};
	connect(m_shell, &QPushButton::clicked, this, shell);
	connect(m_containers, &QTreeWidget::itemDoubleClicked, this, [shell](QTreeWidgetItem *item) {
		if (item->data(0, RunningRole).toBool()) {
			shell();
		}
	});
	const auto composeRun = [this](const QStringList &args, const QString &title) {
		const QString file = Docker::composeFile(m_root);
		if (!file.isEmpty()) {
			emit runInTerminal(m_docker->tool(), QStringList { QStringLiteral("compose"), QStringLiteral("-f"), file } + args, m_root, title);
			QTimer::singleShot(1500, this, &DockerView::refresh);
		}
	};
	connect(m_composeUp, &QPushButton::clicked, this, [composeRun] { composeRun({ QStringLiteral("up"), QStringLiteral("-d"), QStringLiteral("--build") }, QStringLiteral("compose up")); });
	connect(m_composeDown, &QPushButton::clicked, this, [composeRun] { composeRun({ QStringLiteral("down") }, QStringLiteral("compose down")); });

	updateButtons();
	refresh();
}

void DockerView::showEvent(QShowEvent *event)
{
	EditorTab::showEvent(event);
	m_timer->start();
}

void DockerView::hideEvent(QHideEvent *event)
{
	EditorTab::hideEvent(event);
	m_timer->stop();
}

void DockerView::setStatus(const QString &text, bool error)
{
	m_status->setText(text);
	m_status->setStyleSheet(error ? QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()) : QString());
}

void DockerView::refresh()
{
	if (m_busy) {
		return;
	}
	m_busy = true;
	m_docker->containers([this](const QList<DockerContainer> &list, const QString &error) {
		m_busy = false;
		if (!error.isEmpty() || m_docker->tool().isEmpty()) {
			m_timer->stop(); // the daemon is down or docker is missing: Refresh tries again
			setStatus(error.isEmpty() ? tr("The docker command was not found. Install Docker Desktop, OrbStack, Colima or the Docker CLI.") : error, true);
			return;
		}
		if (isVisible() && !m_timer->isActive()) {
			m_timer->start();
		}
		// Rebuild, keeping the selection and the expanded projects.
		QSet<QString> selected;
		for (QTreeWidgetItem *item : m_containers->selectedItems()) {
			selected << item->data(0, IdRole).toString();
		}
		QSet<QString> collapsed;
		for (int i = 0; i < m_containers->topLevelItemCount(); ++i) {
			QTreeWidgetItem *top = m_containers->topLevelItem(i);
			if (top->childCount() > 0 && !top->isExpanded()) {
				collapsed << top->text(0);
			}
		}
		const QSignalBlocker block(m_containers);
		m_containers->clear();
		QHash<QString, QTreeWidgetItem *> projects;
		int running = 0;
		for (const DockerContainer &c : list) {
			QTreeWidgetItem *parent = nullptr;
			if (!c.project.isEmpty()) {
				QTreeWidgetItem *&p = projects[c.project];
				if (!p) {
					p = new QTreeWidgetItem(m_containers, { c.project });
					p->setIcon(0, RYTE_THEME.icon(QStringLiteral("folder")));
					p->setFlags(Qt::ItemIsEnabled);
					p->setExpanded(!collapsed.contains(c.project));
				}
				parent = p;
			}
			auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_containers);
			item->setText(0, c.name);
			item->setText(1, c.image);
			item->setText(2, c.status);
			item->setText(3, c.ports);
			item->setToolTip(3, c.ports);
			item->setData(0, IdRole, c.id);
			item->setData(0, RunningRole, c.running());
			item->setIcon(0, c.running() ? RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("success")) : RYTE_THEME.icon(QStringLiteral("square"), RYTE_THEME.theme().color("textMuted")));
			item->setSelected(selected.contains(c.id));
			running += c.running() ? 1 : 0;
		}
		for (QTreeWidgetItem *p : std::as_const(projects)) {
			p->setExpanded(!collapsed.contains(p->text(0)));
		}
		if (m_containers->header()->sectionSize(0) < 120) {
			m_containers->resizeColumnToContents(0);
		}
		setStatus(tr("%n container(s), %1 running", nullptr, int(list.size())).arg(running), false);
		updateButtons();
	});
	m_docker->images([this](const QList<DockerImage> &list, const QString &error) {
		if (!error.isEmpty()) {
			return; // reported with the containers
		}
		QSet<QString> selected;
		for (QTreeWidgetItem *item : m_images->selectedItems()) {
			selected << item->data(0, IdRole).toString();
		}
		const QSignalBlocker block(m_images);
		m_images->setSortingEnabled(false);
		m_images->clear();
		for (const DockerImage &i : list) {
			auto *item = new QTreeWidgetItem(m_images, { i.reference(), i.id.section(QLatin1Char(':'), -1).left(12), i.size, i.created });
			item->setData(0, IdRole, i.reference());
			item->setSelected(selected.contains(i.reference()));
		}
		m_images->setSortingEnabled(true);
		updateButtons();
	});
}

QStringList DockerView::selectedContainers(bool *anyRunning, bool *anyStopped) const
{
	QStringList names;
	for (QTreeWidgetItem *item : m_containers->selectedItems()) {
		if (item->data(0, IdRole).toString().isEmpty()) {
			continue; // a Compose project row
		}
		names << item->text(0);
		const bool running = item->data(0, RunningRole).toBool();
		if (anyRunning && running) {
			*anyRunning = true;
		}
		if (anyStopped && !running) {
			*anyStopped = true;
		}
	}
	return names;
}

void DockerView::updateButtons()
{
	bool running = false, stopped = false;
	const bool any = !selectedContainers(&running, &stopped).isEmpty();
	m_start->setEnabled(stopped);
	m_stop->setEnabled(running);
	m_restart->setEnabled(running);
	m_logs->setEnabled(any);
	m_shell->setEnabled(running);
	m_remove->setEnabled(any);
	m_removeImage->setEnabled(!m_images->selectedItems().isEmpty());
}

void DockerView::containerAction(const QString &action)
{
	bool running = false;
	const QStringList names = selectedContainers(&running);
	if (names.isEmpty()) {
		return;
	}
	QStringList args { action };
	if (action == QLatin1String("rm")) {
		const QString text = running ? tr("Remove %1? Running containers are stopped first; their data outside volumes is lost.")
									 : tr("Remove %1? Their data outside volumes is lost.");
		if (QMessageBox::question(this, tr("Remove Containers"), text.arg(names.join(QStringLiteral(", ")))) != QMessageBox::Yes) {
			return;
		}
		args << QStringLiteral("-f");
	}
	args << names;
	setStatus(tr("docker %1 %2…").arg(action, names.join(QLatin1Char(' '))), false);
	m_docker->run(args, [this](int code, const QString &, const QString &err) {
		if (code != 0) {
			setStatus(err, true);
		}
		m_busy = false;
		refresh();
	});
}

void DockerView::removeImage()
{
	QStringList refs;
	for (QTreeWidgetItem *item : m_images->selectedItems()) {
		refs << item->data(0, IdRole).toString();
	}
	if (refs.isEmpty() || QMessageBox::question(this, tr("Remove Images"), tr("Remove the images %1?").arg(refs.join(QStringLiteral(", ")))) != QMessageBox::Yes) {
		return;
	}
	m_docker->run(QStringList { QStringLiteral("rmi") } + refs, [this](int code, const QString &, const QString &err) {
		if (code != 0) {
			setStatus(err, true); // "image is being used by a running container"
		}
		refresh();
	});
}
