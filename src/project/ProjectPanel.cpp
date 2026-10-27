#include "project/ProjectPanel.h"
#include "project/ProjectScripts.h"

#include "core/Env.h"
#include "lsp/LanguageServers.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QLineEdit>
#include <QTimer>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
	auto *l = new QLabel(text, parent);
	l->setObjectName(QStringLiteral("PanelTitle"));
	return l;
}

QTreeWidget *compactTree(QWidget *parent, int columns)
{
	auto *t = new QTreeWidget(parent);
	t->setHeaderHidden(true);
	t->setColumnCount(columns);
	t->setRootIsDecorated(false);
	t->setIndentation(8);
	t->header()->setStretchLastSection(true);
	t->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	t->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	t->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
	return t;
}

} // namespace

ProjectPanel::ProjectPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	auto *content = new QWidget(scroll);
	scroll->setWidget(content);
	outer->addWidget(scroll);

	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(10, 8, 10, 10);
	layout->setSpacing(8);

	layout->addWidget(sectionLabel(tr("PROJECT"), content));
	m_systems = new QLabel(content);
	m_systems->setWordWrap(true);
	m_systems->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_systems);

	auto *grid = new QGridLayout;
	grid->setSpacing(6);
	auto *run = new QPushButton(RYTE_THEME.icon(QStringLiteral("play"), RYTE_THEME.theme().color("accentText")), tr("Run"), content);
	run->setObjectName(QStringLiteral("Primary"));
	auto *build = new QPushButton(RYTE_THEME.icon(QStringLiteral("build")), tr("Build"), content);
	auto *test = new QPushButton(RYTE_THEME.icon(QStringLiteral("check")), tr("Test"), content);
	auto *clean = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Clean"), content);
	auto *runFile = new QPushButton(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Run Current File"), content);
	grid->addWidget(run, 0, 0);
	grid->addWidget(build, 0, 1);
	grid->addWidget(test, 1, 0);
	grid->addWidget(clean, 1, 1);
	grid->addWidget(runFile, 2, 0, 1, 2);
	layout->addLayout(grid);

	// Scripts from package.json, Makefile, justfile, Cargo, Go … (double-click runs one).
	layout->addWidget(sectionLabel(tr("SCRIPTS"), content));
	m_scriptFilter = new QLineEdit(content);
	m_scriptFilter->setPlaceholderText(tr("Filter scripts"));
	m_scriptFilter->setClearButtonEnabled(true);
	layout->addWidget(m_scriptFilter);
	m_scripts = compactTree(content, 2);
	m_scripts->setRootIsDecorated(true);
	m_scripts->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_scripts->setMaximumHeight(320);
	m_scripts->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_scripts);
	m_scriptWatcher = new QFileSystemWatcher(this);
	m_scriptTimer = new QTimer(this);
	m_scriptTimer->setSingleShot(true);
	m_scriptTimer->setInterval(500);
	connect(m_scriptTimer, &QTimer::timeout, this, &ProjectPanel::refreshScripts);
	connect(m_scriptWatcher, &QFileSystemWatcher::fileChanged, m_scriptTimer, qOverload<>(&QTimer::start));
	connect(m_scriptFilter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int g = 0; g < m_scripts->topLevelItemCount(); ++g) {
			QTreeWidgetItem *group = m_scripts->topLevelItem(g);
			int shown = 0;
			for (int i = 0; i < group->childCount(); ++i) {
				QTreeWidgetItem *item = group->child(i);
				const bool match = text.isEmpty() || item->text(0).contains(text, Qt::CaseInsensitive) || item->text(1).contains(text, Qt::CaseInsensitive);
				item->setHidden(!match);
				shown += match;
			}
			group->setHidden(shown == 0);
		}
	});
	connect(m_scripts, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString command = item->data(0, Qt::UserRole).toString();
		if (!command.isEmpty()) {
			emit runInTerminal(command, item->data(0, Qt::UserRole + 1).toString());
		}
	});
	connect(m_scripts, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_scripts->itemAt(pos);
		if (!item || item->data(0, Qt::UserRole).toString().isEmpty()) {
			return;
		}
		const QString command = item->data(0, Qt::UserRole).toString();
		const QString folder = item->data(0, Qt::UserRole + 1).toString();
		const QString manifest = item->data(0, Qt::UserRole + 2).toString();
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("play")), tr("Run"), this, [this, command, folder] { emit runInTerminal(command, folder); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Open %1").arg(QFileInfo(manifest).fileName()), this, [this, manifest] {
			emit openFileRequested(manifest);
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Command"), this, [command] { QApplication::clipboard()->setText(command); });
		menu.exec(m_scripts->viewport()->mapToGlobal(pos));
	});

	layout->addWidget(sectionLabel(tr("GRADLE TASKS"), content));
	m_loadTasks = new QPushButton(tr("Load Gradle tasks"), content);
	layout->addWidget(m_loadTasks);
	m_gradleTasks = compactTree(content, 1);
	m_gradleTasks->setRootIsDecorated(true);
	m_gradleTasks->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_gradleTasks->setMaximumHeight(260);
	m_gradleTasks->hide();
	layout->addWidget(m_gradleTasks);

	layout->addWidget(sectionLabel(tr("LANGUAGE SERVERS"), content));
	m_autoInstall = new QCheckBox(tr("Download servers automatically on first use"), content);
	m_autoInstall->setChecked(LanguageServers::instance().autoInstall());
	layout->addWidget(m_autoInstall);
	m_servers = compactTree(content, 2);
	m_servers->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_servers);

	auto *toolsHeader = new QHBoxLayout;
	toolsHeader->addWidget(sectionLabel(tr("TOOLCHAINS"), content), 1);
	auto *refreshTools = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), QString(), content);
	refreshTools->setToolTip(tr("Re-detect toolchains"));
	toolsHeader->addWidget(refreshTools);
	layout->addLayout(toolsHeader);
	m_tools = compactTree(content, 2);
	layout->addWidget(m_tools);
	layout->addStretch();

	connect(run, &QPushButton::clicked, this, [this] { runAction(ProjectTools::Action::Run); });
	connect(build, &QPushButton::clicked, this, [this] { runAction(ProjectTools::Action::Build); });
	connect(test, &QPushButton::clicked, this, [this] { runAction(ProjectTools::Action::Test); });
	connect(clean, &QPushButton::clicked, this, [this] { runAction(ProjectTools::Action::Clean); });
	connect(runFile, &QPushButton::clicked, this, &ProjectPanel::runCurrentFile);
	connect(m_loadTasks, &QPushButton::clicked, this, &ProjectPanel::loadGradleTasks);
	connect(m_gradleTasks, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString task = item->data(0, Qt::UserRole).toString();
		if (!task.isEmpty()) {
			emit runInTerminal(ProjectTools::gradleCommand(m_root) + QLatin1Char(' ') + task, m_root);
		}
	});
	connect(refreshTools, &QPushButton::clicked, this, &ProjectPanel::refreshToolchains);
	connect(m_autoInstall, &QCheckBox::toggled, this, [](bool on) { LanguageServers::instance().setAutoInstall(on); });
	connect(&LanguageServers::instance(), &LanguageServers::statusChanged, this, &ProjectPanel::refreshServers);
	connect(m_servers, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_servers->itemAt(pos);
		if (!item) {
			return;
		}
		const QString id = item->data(0, Qt::UserRole).toString();
		QMenu menu(this);
		menu.addAction(tr("Install / Update"), this, [id] { LanguageServers::instance().install(id); });
		menu.addAction(tr("Restart"), this, [id] { LanguageServers::instance().restart(id); });
		menu.exec(m_servers->viewport()->mapToGlobal(pos));
	});
	connect(m_servers, &QTreeWidget::itemDoubleClicked, this, [](QTreeWidgetItem *item) {
		LanguageServers::instance().restart(item->data(0, Qt::UserRole).toString());
	});

	setRoot(QString());
	refreshServers();
	refreshToolchains();
}

void ProjectPanel::setRoot(const QString &root)
{
	m_root = root;
	refreshScripts();
	const QStringList systems = ProjectTools::detectSystems(root);
	if (root.isEmpty()) {
		m_systems->setText(tr("Open a folder to build and run projects."));
	} else if (systems.isEmpty()) {
		m_systems->setText(tr("No build system detected. Use “Run Current File” for single files."));
	} else {
		m_systems->setText(tr("Detected: %1").arg(systems.join(QStringLiteral(" · "))));
	}
	const bool gradle = systems.join(QLatin1Char(' ')).contains(QLatin1String("Gradle"));
	m_loadTasks->setVisible(gradle);
	m_gradleTasks->clear();
	m_gradleTasks->setVisible(false);
}

void ProjectPanel::runAction(ProjectTools::Action action)
{
	QString cwd;
	const QString command = ProjectTools::commandFor(m_root, action, &cwd);
	if (command.isEmpty()) {
		if (action == ProjectTools::Action::Run) {
			emit runCurrentFile();
		}
		return;
	}
	emit runInTerminal(command, cwd);
}

void ProjectPanel::loadGradleTasks()
{
	m_loadTasks->setEnabled(false);
	m_loadTasks->setText(tr("Loading tasks…"));
	auto *proc = new QProcess(this);
	proc->setProcessEnvironment(Env::environment());
	proc->setWorkingDirectory(m_root);
	proc->setProcessChannelMode(QProcess::MergedChannels);
	connect(proc, &QProcess::finished, this, [this, proc](int) {
		const QStringList lines = QString::fromLocal8Bit(proc->readAll()).split(QLatin1Char('\n'));
		proc->deleteLater();
		m_loadTasks->setEnabled(true);
		m_loadTasks->setText(tr("Reload Gradle tasks"));
		m_gradleTasks->clear();
		QTreeWidgetItem *group = nullptr;
		for (int i = 0; i < lines.size(); ++i) {
			const QString line = lines.at(i).trimmed();
			if (i + 1 < lines.size() && lines.at(i + 1).trimmed().startsWith(QLatin1String("---")) && line.endsWith(QLatin1String("tasks"))) {
				group = new QTreeWidgetItem(m_gradleTasks, { line });
				group->setForeground(0, RYTE_THEME.theme().color("textMuted"));
				group->setExpanded(line.startsWith(QLatin1String("Build")) || line.startsWith(QLatin1String("Application")));
				++i;
				continue;
			}
			if (!group || line.isEmpty() || line.startsWith(QLatin1String("---"))) {
				continue;
			}
			const QString task = line.section(QLatin1Char(' '), 0, 0);
			if (task.isEmpty() || task.contains(QLatin1Char('\''))) {
				continue;
			}
			auto *item = new QTreeWidgetItem(group, { task });
			item->setToolTip(0, line.section(QStringLiteral(" - "), 1));
			item->setData(0, Qt::UserRole, task);
			item->setIcon(0, RYTE_THEME.icon(QStringLiteral("play")));
		}
		m_gradleTasks->setVisible(m_gradleTasks->topLevelItemCount() > 0);
	});
#ifdef Q_OS_WIN
	proc->setProgram(QStringLiteral("cmd.exe"));
	proc->setNativeArguments(QStringLiteral("/d /s /c \"%1 tasks --all --console=plain\"").arg(ProjectTools::gradleCommand(m_root)));
#else
	proc->setProgram(Env::defaultShell());
	proc->setArguments({ QStringLiteral("-lc"), ProjectTools::gradleCommand(m_root) + QStringLiteral(" tasks --all --console=plain") });
#endif
	proc->start();
}

void ProjectPanel::refreshServers()
{
	m_servers->clear();
	const Theme &t = RYTE_THEME.theme();
	for (const ServerSpec &spec : LanguageServers::specs()) {
		const QString status = LanguageServers::instance().statusFor(spec.id);
		QString program;
		QStringList args;
		const bool installed = LanguageServers::instance().resolve(spec.id, &program, &args);
		auto *item = new QTreeWidgetItem(m_servers);
		item->setText(0, spec.name.section(QLatin1Char(' '), 0, 0));
		item->setToolTip(0, spec.name + (spec.requirement.isEmpty() ? QString() : tr("\nRequires %1").arg(spec.requirement)));
		QString shown = LanguageServers::instance().statusText(spec.id);
		QColor color = t.color("textMuted");
		if (status == QLatin1String("ready")) {
			color = t.color("success");
		} else if (status == QLatin1String("install-failed") || status == QLatin1String("stopped")) {
			color = t.color("error");
		} else if (status == QLatin1String("idle")) {
			shown = installed ? tr("installed") : tr("downloads on first use");
		}
		item->setText(1, shown);
		item->setToolTip(1, shown);
		item->setForeground(1, color);
		item->setData(0, Qt::UserRole, spec.id);
	}
}

void ProjectPanel::refreshToolchains()
{
	m_tools->clear();
	const Theme &t = RYTE_THEME.theme();
	for (const ToolInfo &tool : ProjectTools::knownTools()) {
		auto *item = new QTreeWidgetItem(m_tools);
		item->setText(0, tool.name);
		const QString path = Env::findFirstTool(tool.candidates);
		if (path.isEmpty()) {
			item->setText(1, tr("not found"));
			item->setForeground(1, t.color("textMuted"));
			continue;
		}
		item->setToolTip(0, path);
		item->setText(1, tr("checking…"));
		item->setForeground(1, t.color("success"));
		if (tool.versionArgs.isEmpty()) {
			item->setText(1, tr("found"));
			continue;
		}
		auto *proc = new QProcess(this);
		proc->setProcessEnvironment(Env::environment());
		proc->setProcessChannelMode(QProcess::MergedChannels);
		QPointer<QTreeWidget> tree(m_tools);
		connect(proc, &QProcess::finished, this, [proc, item, tree](int) {
			QString out = QString::fromLocal8Bit(proc->readAll()).trimmed();
			proc->deleteLater();
			if (!tree || tree->indexOfTopLevelItem(item) < 0) {
				return;
			}
			QString first = out.section(QLatin1Char('\n'), 0, 0).trimmed();
			static const QRegularExpression version(QStringLiteral("(\\d+\\.\\d+(\\.\\d+)?)"));
			const QString v = version.match(first).captured(1);
			item->setText(1, v.isEmpty() ? QObject::tr("found") : v);
			item->setToolTip(1, first);
		});
		connect(proc, &QProcess::errorOccurred, this, [proc](QProcess::ProcessError) { proc->deleteLater(); });
		proc->start(path, tool.versionArgs);
	}
}

void ProjectPanel::refreshScripts()
{
	m_scripts->clear();
	if (!m_scriptWatcher->files().isEmpty()) {
		m_scriptWatcher->removePaths(m_scriptWatcher->files());
	}
	const QList<ProjectScripts::Script> scripts = ProjectScripts::find(m_root);
	QHash<QString, QTreeWidgetItem *> groups;
	QStringList manifests;
	for (const ProjectScripts::Script &s : scripts) {
		QTreeWidgetItem *group = groups.value(s.group);
		if (!group) {
			group = new QTreeWidgetItem(m_scripts);
			group->setText(0, s.group);
			group->setIcon(0, RYTE_THEME.icon(QStringLiteral("build")));
			group->setExpanded(true);
			groups.insert(s.group, group);
		}
		auto *item = new QTreeWidgetItem(group);
		item->setText(0, s.name);
		item->setText(1, s.detail);
		item->setToolTip(0, s.command + QStringLiteral("\n") + QDir::toNativeSeparators(s.folder));
		item->setToolTip(1, s.detail);
		item->setIcon(0, RYTE_THEME.icon(QStringLiteral("play")));
		item->setData(0, Qt::UserRole, s.command);
		item->setData(0, Qt::UserRole + 1, s.folder);
		item->setData(0, Qt::UserRole + 2, s.manifest);
		if (!manifests.contains(s.manifest)) {
			manifests << s.manifest;
		}
	}
	if (!manifests.isEmpty()) {
		m_scriptWatcher->addPaths(manifests);
	}
	if (scripts.isEmpty()) {
		auto *none = new QTreeWidgetItem(m_scripts);
		none->setText(0, tr("No scripts found (package.json, Makefile, justfile, Cargo.toml, go.mod …)"));
		none->setDisabled(true);
	}
	if (!m_scriptFilter->text().isEmpty()) {
		emit m_scriptFilter->textChanged(m_scriptFilter->text());
	}
}
