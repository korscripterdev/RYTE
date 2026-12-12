// New project, the RYTE launcher, single-file mode ("undefined project") and the first-run setup wizard.
#include "ui/MainWindow.h"

#include "core/I18n.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/EditorTab.h"
#include "editor/RegexTester.h"
#include "data/SqlSandbox.h"
#include "reverse/CompilerView.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "log/Log.h"
#include "project/RecoveryCenter.h"
#include "project/RyPack.h"
#include "project/RyProject.h"
#include "project/Snapshots.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QMenu>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QUrl>
#include <QDateTime>
#include <QtConcurrent>
#include <QTimer>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace {

// Keyboard presets for the setup wizard: command id → keys ("" removes the key). VS Code is
// RYTE's own default, so choosing it resets these commands.
struct PresetKey {
	const char *command;
	const char *keys;
};
const PresetKey kJetBrains[] = {
	{ "Command Palette…", "Ctrl+Shift+A" }, { "Quick Open File…", "Ctrl+Shift+N" }, { "New Window", "" }, { "Go to Definition", "Ctrl+B" },
	{ "Rename Symbol", "Shift+F6" }, { "Format Document", "Ctrl+Alt+L" }, { "Copy Line Down", "Ctrl+D" }, { "Delete Line", "Ctrl+Y" },
	{ "Open Recent…", "Ctrl+E" }, { "Go to Symbol in Editor…", "Ctrl+F12" }, { "Run Without Debugging", "Shift+F10" },
	{ "Start Debugging / Continue", "Shift+F9" },
};
const PresetKey kSublime[] = {
	{ "Copy Line Down", "Ctrl+Shift+D" }, { "Delete Line", "Ctrl+Shift+K" }, { "Select Line", "Ctrl+L" }, { "Go to Symbol in Editor…", "Ctrl+R" },
	{ "Open Recent…", "" },
};

void applyKeyPreset(const QString &preset)
{
	QSet<QString> touched;
	for (const PresetKey &k : kJetBrains) {
		touched.insert(QString::fromUtf8(k.command));
	}
	for (const PresetKey &k : kSublime) {
		touched.insert(QString::fromUtf8(k.command));
	}
	for (const QString &id : std::as_const(touched)) {
		Keybindings::reset(id);
	}
	const auto apply = [](const PresetKey *begin, const PresetKey *end) {
		for (const PresetKey *k = begin; k != end; ++k) {
			const QString keys = QString::fromUtf8(k->keys);
			Keybindings::setKeys(QString::fromUtf8(k->command), keys.isEmpty() ? QList<QKeySequence>() : QList<QKeySequence> { QKeySequence(keys) });
		}
	};
	if (preset == QLatin1String("jetbrains")) {
		apply(std::begin(kJetBrains), std::end(kJetBrains));
	} else if (preset == QLatin1String("sublime")) {
		apply(std::begin(kSublime), std::end(kSublime));
	}
}

} // namespace

void MainWindow::buildStartCommands(QMenu *file, QMenu *view, QMenu *help)
{
	addCommand(file, QT_TR_NOOP("New Project…"), QKeySequence(), [this] { newProject(); }, QStringLiteral("folder"));
	addCommand(file, QT_TR_NOOP("Open Project…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Project"), m_root.isEmpty() ? QDir::homePath() : m_root, tr("RYTE Project (*.ryproj)"));
		if (!path.isEmpty()) {
			openProjectFile(path);
		}
	}, QStringLiteral("folder-open"));
	addCommand(file, QT_TR_NOOP("Workspace: Restore Last Session"), QKeySequence(), [this] {
		restoreSession(true); // even when Restore Session is off
	}, QStringLiteral("restart"));
	addCommand(file, QT_TR_NOOP("Workspace: Recovery Center"), QKeySequence(), [this] { openRecoveryCenter(); }, QStringLiteral("restart"));
	addCommand(file, QT_TR_NOOP("Workspace: Log Center"), QKeySequence(QStringLiteral("Ctrl+Alt+Shift+L")), [this] { openLogCenter(); }, QStringLiteral("list-tree"));
	addCommand(file, QT_TR_NOOP("Workspace: Export Project as .rypack…"), QKeySequence(), [this] { exportRyPack(); }, QStringLiteral("package"));
	addCommand(file, QT_TR_NOOP("Workspace: Import .rypack…"), QKeySequence(), [this] { importRyPack(); }, QStringLiteral("package"));
	addCommand(file, QT_TR_NOOP("Project: Create .ryproj for This Folder"), QKeySequence(), [this] { createProjectFileForFolder(); }, QStringLiteral("file-code"));
	addCommand(file, QT_TR_NOOP("Leave Single-File Mode"), QKeySequence(), [this] { leaveSingleFileMode(); });
	addCommand(view, QT_TR_NOOP("RYTE Launcher…"), QKeySequence(tr("Ctrl+Alt+Shift+T")), [this] { openLauncher(); }, QStringLiteral("search"));
	addCommand(view, QT_TR_NOOP("Assets: Check Sizes and Resolutions"), QKeySequence(), [this] {
		checkAssets();
		showBottomTab(ProblemsTab);
	}, QStringLiteral("image"));
	addCommand(view, QT_TR_NOOP("Shader: Open Live Preview"), QKeySequence(), [this] { openShaderPreview(); }, QStringLiteral("eye"));
	addCommand(view, QT_TR_NOOP("C/C++: Show Assembly"), QKeySequence(), [this] { openCompilerView(0); }, QStringLiteral("cpu"));
	addCommand(view, QT_TR_NOOP("C/C++: Show Memory Layout"), QKeySequence(), [this] { openCompilerView(1); }, QStringLiteral("cpu"));
	addCommand(view, QT_TR_NOOP("SQL Sandbox"), QKeySequence(), [this] {
		const auto *code = currentCodeTab();
		addTab(new SqlSandbox(code ? code->editor()->textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')) : QString(), m_activeGroup));
	}, QStringLiteral("database"));
	addCommand(view, QT_TR_NOOP("Regex Tester"), QKeySequence(), [this] {
		auto *code = currentCodeTab();
		const QString selected = code ? code->editor()->textCursor().selectedText() : QString();
		addTab(new RegexTester(selected.contains(QChar::ParagraphSeparator) ? QString() : selected, QString(), m_activeGroup));
	}, QStringLiteral("search"));
	addCommand(help, QT_TR_NOOP("Setup Wizard…"), QKeySequence(), [this] { runSetupWizard(); }, QStringLiteral("settings"));
}

void MainWindow::openCompilerView(int page)
{
	auto *code = currentCodeTab();
	static const QStringList suffixes { QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"), QStringLiteral("cpp"), QStringLiteral("cxx"),
		QStringLiteral("hpp"), QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("c++") };
	if (!code || !suffixes.contains(QFileInfo(code->filePath()).suffix().toLower())) {
		notify(tr("Open a C or C++ file first"), Toast::Warning);
		return;
	}
	for (EditorTab *tab : allTabs()) {
		if (auto *view = qobject_cast<CompilerView *>(tab); view && view->filePath() == code->filePath()) {
			view->showPage(page);
			if (QTabWidget *g = groupOf(view)) {
				g->setCurrentWidget(view);
			}
			return;
		}
	}
	// Beside the code, like the shader and HTML previews.
	const int index = int(m_groups.indexOf(m_activeGroup));
	QTabWidget *target = index + 1 < m_groups.size() ? m_groups.at(index + 1)
		: m_groups.size() >= qMax(1, Settings::intValue("workbench.editor.maxGroups")) ? m_groups.last() : createGroup();
	addTab(new CompilerView(code, page, target), true, target);
}

void MainWindow::newProject()
{
	if (singleFileBlocks({})) {
		return;
	}
	// Templates write a few starting files; every one gets a .ryproj.
	struct Template {
		QString label;
		QString type;
		QList<QPair<QString, QByteArray>> files;
		QString sources;
	};
	const QList<Template> templates {
		{ tr("Empty project"), QStringLiteral("other"), {}, QStringLiteral(".") },
		{ tr("C++ (CMake)"), QStringLiteral("app"),
			{ { QStringLiteral("CMakeLists.txt"), "cmake_minimum_required(VERSION 3.21)\nproject(app CXX)\nset(CMAKE_CXX_STANDARD 20)\nadd_executable(app src/main.cpp)\n" },
				{ QStringLiteral("src/main.cpp"), "#include <iostream>\n\nint main()\n{\n\tstd::cout << \"Hello from RYTE\\n\";\n}\n" } },
			QStringLiteral("src") },
		{ tr("Python"), QStringLiteral("app"), { { QStringLiteral("main.py"), "def main():\n    print(\"Hello from RYTE\")\n\n\nif __name__ == \"__main__\":\n    main()\n" } },
			QStringLiteral(".") },
		{ tr("Web page"), QStringLiteral("web"),
			{ { QStringLiteral("index.html"), "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<title>Hello</title>\n<link rel=\"stylesheet\" href=\"style.css\">\n</head>\n<body>\n<h1>Hello from RYTE</h1>\n</body>\n</html>\n" },
				{ QStringLiteral("style.css"), "body { font-family: system-ui, sans-serif; margin: 2rem; }\n" } },
			QStringLiteral(".") },
	};
	QStringList labels;
	for (const Template &t : templates) {
		labels << t.label;
	}
	bool ok = false;
	const QString picked = QInputDialog::getItem(this, tr("New Project"), tr("Template:"), labels, 0, false, &ok);
	if (!ok) {
		return;
	}
	const Template &t = templates.at(labels.indexOf(picked));
	const QString parent = QFileDialog::getExistingDirectory(this, tr("New Project: Choose Where to Create It"),
		m_root.isEmpty() ? QDir::homePath() : QFileInfo(m_root).absolutePath());
	if (parent.isEmpty()) {
		return;
	}
	const QString name = QInputDialog::getText(this, tr("New Project"), tr("Project folder name:"), QLineEdit::Normal, QStringLiteral("my-project"), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name == QLatin1String(".") || name == QLatin1String("..")) {
		notify(tr("A project name can't contain / or \\"), Toast::Warning);
		return;
	}
	const QString path = QDir(parent).filePath(name);
	if (QFileInfo::exists(path)) {
		notify(tr("%1 already exists").arg(QDir::toNativeSeparators(path)), Toast::Warning);
		return;
	}
	if (!QDir().mkpath(path)) {
		notify(tr("Could not create %1").arg(QDir::toNativeSeparators(path)), Toast::Error);
		return;
	}
	for (const auto &file : t.files) {
		const QString target = QDir(path).filePath(file.first);
		QDir().mkpath(QFileInfo(target).absolutePath());
		QFile f(target);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(file.second);
		}
	}
	RyProject::Manifest m = RyProject::create(name, t.type);
	m.paths[QStringLiteral("sources")] << t.sources;
	QString error;
	const QString manifest = QDir(path).filePath(name + QStringLiteral(".ryproj"));
	if (!RyProject::save(manifest, m, &error)) {
		notify(tr("Could not write %1: %2").arg(QFileInfo(manifest).fileName(), error), Toast::Error);
	}
	openProjectFile(manifest);
	if (!t.files.isEmpty()) {
		openFile(QDir(path).filePath(t.files.last().first == QLatin1String("style.css") ? t.files.first().first : t.files.last().first));
	}
}

void MainWindow::openProjectFile(const QString &path)
{
	if (singleFileBlocks({ path })) {
		return;
	}
	RyProject::Manifest m;
	const RyProject::LoadResult r = RyProject::load(path, &m);
	if (!r.ok) {
		notify(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), r.error), Toast::Error);
		return;
	}
	if (r.migrated) {
		// Keep the old file next to it before writing the new format.
		const QString backup = path + QStringLiteral(".v%1.bak").arg(r.fromVersion);
		QString error;
		if ((QFileInfo::exists(backup) || QFile::copy(path, backup)) && RyProject::save(path, m, &error)) {
			notify(tr("%1 was updated to the current project format; the old file is kept as %2.").arg(QFileInfo(path).fileName(), QFileInfo(backup).fileName()));
		}
	}
	openFolder(QFileInfo(path).absolutePath());
	m_projectFile = QFileInfo(path).absoluteFilePath();
	m_projectName = m.name;
	updateLayoutButtons();
	QTimer::singleShot(5000, this, &MainWindow::autoSnapshot);
	for (const QString &w : r.warnings) {
		appendOutput(QStringLiteral("[%1] %2").arg(QFileInfo(path).fileName(), w));
	}
	if (!r.warnings.isEmpty()) {
		notify(tr("%1 opened with %n warning(s); see Output.", nullptr, int(r.warnings.size())).arg(QFileInfo(path).fileName()), Toast::Warning);
	}
	// Opening runs nothing: plugins named by a project are only listed.
	if (!m.plugins.isEmpty()) {
		notify(tr("This project lists %n plugin(s). Nothing was installed or run; add them from Extensions if you trust the project.", nullptr,
				   int(m.plugins.size())),
			Toast::Info);
	}
}

void MainWindow::openRecoveryCenter()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a project or folder first"), Toast::Warning);
		return;
	}
	for (EditorTab *tab : allTabs()) {
		if (auto *center = qobject_cast<RecoveryCenter *>(tab)) {
			if (QTabWidget *g = groupOf(center)) {
				g->setCurrentWidget(center);
			}
			center->reload();
			return;
		}
	}
	auto *center = new RecoveryCenter(m_root, m_activeGroup);
	connect(center, &RecoveryCenter::diffRequested, this,
		[this](const QString &t, const QString &ll, const QString &lt, const QString &p, const QString &rl, const QString &rt) { openDiff(t, ll, lt, p, rl, rt, false); });
	connect(center, &RecoveryCenter::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Warning : Toast::Success); });
	addTab(center);
}

void MainWindow::autoSnapshot()
{
	// Projects (.ryproj) only, at most once an hour, off the UI thread.
	if (m_projectFile.isEmpty() || m_root.isEmpty() || !Settings::boolValue("snapshots.auto")) {
		return;
	}
	const QList<Snapshots::Snapshot> existing = Snapshots::list(m_root);
	for (const Snapshots::Snapshot &s : existing) {
		if (s.automatic) {
			if (s.time.secsTo(QDateTime::currentDateTime()) < 3600) {
				return;
			}
			break;
		}
	}
	const QString root = m_root;
	const Snapshots::Limits limits = snapshotLimits();
	const int keep = qMax(1, Settings::intValue("snapshots.keepAutomatic"));
	const QString backupFolder = Settings::stringValue("snapshots.backupFolder").trimmed();
	(void)QtConcurrent::run([root, limits, keep, backupFolder] {
		QString error;
		const Snapshots::Snapshot made = Snapshots::create(root, QStringLiteral("Opened"), true, limits, &error);
		if (made.id.isEmpty()) {
			RYTE_LOG_WARNING("Recovery").error(QStringLiteral("SnapshotFailed")) << "No automatic snapshot: " << error;
		} else {
			RYTE_LOG_INFO("Recovery").field(QStringLiteral("files"), int(made.files.size())) << "Automatic snapshot saved: " << made.id;
		}
		if (!made.id.isEmpty()) {
			Snapshots::prune(root, keep);
			// The backup copy, when one is set: only what it does not have yet.
			if (!backupFolder.isEmpty() && QFileInfo(backupFolder).isDir()) {
				Snapshots::backup(root, RecoveryCenter::backupFolderFor(root, backupFolder));
			}
		}
	});
}

void MainWindow::exportRyPack()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a project or folder first"), Toast::Warning);
		return;
	}
	const QString root = m_root;
	const RyPack::Plan plan = RyPack::plan(root);
	if (plan.files.isEmpty()) {
		notify(tr("There are no files to pack"), Toast::Warning);
		return;
	}
	// Show what goes in (and what stays out) before anything is written.
	QMessageBox box(QMessageBox::Question, tr("Export Project"),
		tr("Pack %n file(s) (%1) from %2?", nullptr, int(plan.files.size())).arg(QLocale().formattedDataSize(plan.totalBytes), QDir::toNativeSeparators(root)),
		QMessageBox::Ok | QMessageBox::Cancel, this);
	QString info = tr("Git data, build output, dependency folders, links and snapshots are not included.");
	if (!plan.excluded.isEmpty()) {
		info += QStringLiteral("\n\n") + tr("Left out because they look like secrets:") + QStringLiteral("\n") + plan.excluded.mid(0, 12).join(QLatin1Char('\n'));
	}
	box.setInformativeText(info);
	box.setDetailedText(plan.files.join(QLatin1Char('\n')));
	if (box.exec() != QMessageBox::Ok) {
		return;
	}
	const QString name = m_projectName.isEmpty() ? QFileInfo(root).fileName() : m_projectName;
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Project"), QDir(QFileInfo(root).absolutePath()).filePath(name + QStringLiteral(".rypack")),
		tr("RYTE Pack (*.rypack)"));
	if (path.isEmpty()) {
		return;
	}
	notify(tr("Packing %1…").arg(QFileInfo(path).fileName()));
	const QStringList files = plan.files;
	QtConcurrent::run([root, files, path, name] {
		QString error;
		return RyPack::write(root, files, path, name, &error) ? QString() : error;
	}).then(this, [this, path](const QString &error) {
		if (error.isEmpty()) {
			notify(tr("Saved %1").arg(QDir::toNativeSeparators(path)), Toast::Success);
		} else {
			notify(tr("Could not export the project: %1").arg(error), Toast::Error);
		}
	});
}

void MainWindow::importRyPack(const QString &given)
{
	const QString pack = given.isEmpty() ? QFileDialog::getOpenFileName(this, tr("Import Project"), QDir::homePath(), tr("RYTE Pack (*.rypack)")) : given;
	if (pack.isEmpty()) {
		return;
	}
	const Snapshots::Limits limits = snapshotLimits();
	RyPack::Manifest m;
	QString error;
	if (!RyPack::readManifest(pack, limits, &m, &error)) {
		notify(tr("Could not open %1: %2").arg(QFileInfo(pack).fileName(), error), Toast::Error);
		return;
	}
	const QString parent = QFileDialog::getExistingDirectory(this, tr("Choose Where to Put the Project"), QFileInfo(pack).absolutePath());
	if (parent.isEmpty()) {
		return;
	}
	// The project's name as a folder name: no separators, no leading dots.
	QString folder = m.name;
	folder.replace(QRegularExpression(QStringLiteral(R"([\\/:*?"<>|\x00-\x1f])")), QStringLiteral("_"));
	folder = folder.trimmed();
	while (folder.startsWith(QLatin1Char('.'))) {
		folder.remove(0, 1);
	}
	if (folder.isEmpty()) {
		folder = QFileInfo(pack).completeBaseName();
	}
	const QString target = QDir(parent).filePath(folder);
	const QStringList replaced = RyPack::conflicts(m, target);
	QString question = tr("Import %n file(s) (%1) into %2?", nullptr, int(m.files.size())).arg(QLocale().formattedDataSize(m.totalBytes), QDir::toNativeSeparators(target));
	if (!replaced.isEmpty()) {
		question += QStringLiteral("\n\n") + tr("%n file(s) already there will be replaced.", nullptr, int(replaced.size()));
	}
	QMessageBox box(replaced.isEmpty() ? QMessageBox::Question : QMessageBox::Warning, tr("Import Project"), question, QMessageBox::Ok | QMessageBox::Cancel, this);
	box.setInformativeText(tr("Every file is checked against its checksum before anything is written. Importing runs nothing."));
	if (!replaced.isEmpty()) {
		box.setDetailedText(replaced.join(QLatin1Char('\n')));
	}
	if (box.exec() != QMessageBox::Ok) {
		return;
	}
	notify(tr("Importing %1…").arg(QFileInfo(pack).fileName()));
	QtConcurrent::run([pack, target, limits] { return RyPack::extract(pack, target, limits); }).then(this, [this, target](const RyPack::ImportResult &r) {
		if (!r.ok) {
			notify(tr("Could not import the project: %1").arg(r.error), Toast::Error);
			return;
		}
		notify(tr("Imported %n file(s) into %1", nullptr, int(r.written.size())).arg(QDir::toNativeSeparators(target)), Toast::Success);
		const QStringList projects = QDir(target).entryList({ QStringLiteral("*.ryproj") }, QDir::Files);
		if (projects.size() == 1) {
			openProjectFile(QDir(target).filePath(projects.first()));
		} else {
			openFolder(target);
		}
	});
}

void MainWindow::readProjectManifest(const QString &path)
{
	m_projectFile.clear();
	m_projectName.clear();
	RyProject::Manifest m;
	if (!path.isEmpty() && RyProject::load(path, &m).ok) {
		m_projectFile = path;
		m_projectName = m.name;
		QTimer::singleShot(5000, this, &MainWindow::autoSnapshot);
	}
	updateLayoutButtons();
}

void MainWindow::createProjectFileForFolder()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder first"), Toast::Warning);
		return;
	}
	QString error;
	const QString path = RyProject::createForFolder(m_root, &error);
	if (path.isEmpty()) {
		notify(error, Toast::Warning);
		return;
	}
	readProjectManifest(path);
	openFile(path);
	notify(tr("Created %1; nothing else in the folder was changed.").arg(QFileInfo(path).fileName()), Toast::Success);
}

// ---------------------------------------------------------------------------
// Launcher: every place in RYTE (commands, settings, themes, open editors) in one search,
// plus a web search.
// ---------------------------------------------------------------------------

void MainWindow::openLauncher()
{
	QList<PaletteItem> items;
	for (EditorTab *tab : allTabs()) {
		QPointer<EditorTab> t(tab);
		items << PaletteItem { tab->title(), tr("Open editor"), tab->iconName(), [this, t] {
			if (t) {
				if (QTabWidget *g = groupOf(t)) {
					setActiveGroup(g);
					g->setCurrentWidget(t);
				}
			}
		} };
	}
	items << PaletteItem { tr("Theme Studio"), tr("Appearance"), QStringLiteral("palette"), [this] { openThemeStudio(); } };
	const QString current = RYTE_THEME.theme().id;
	for (const Theme &t : RYTE_THEME.availableThemes()) {
		items << PaletteItem { tr("Theme: %1").arg(t.name), t.id == current ? tr("current") : tr("Appearance"), QStringLiteral("palette"),
			[t] { RYTE_THEME.setTheme(t, true); } };
	}
	for (const Settings::Definition &def : Settings::definitions()) {
		const QString key = def.key;
		items << PaletteItem { Settings::displayTitle(def), tr("Setting · %1").arg(Settings::displayCategory(def.category)), QStringLiteral("settings"),
			[this, key] { openSettingsAt(key); }, def.title == Settings::displayTitle(def) ? key : def.title + QLatin1Char(' ') + key };
	}
	for (PaletteItem item : commandItems()) {
		item.detail = item.detail.isEmpty() ? tr("Command") : tr("Command · %1").arg(item.detail);
		items << item;
	}
	m_palette->openDynamic(tr("Search RYTE: settings, themes, commands, open editors, or the web"), [items](const QString &query, auto done) {
		QList<PaletteItem> list = items;
		const QString q = query.trimmed();
		if (!q.isEmpty()) {
			// Always matches its own query, so it is there when nothing in RYTE is.
			list << PaletteItem { tr("Search Google for “%1”").arg(q), tr("Web"), QStringLiteral("globe"), [q] {
				QUrl url(QStringLiteral("https://www.google.com/search"));
				QUrlQuery params;
				params.addQueryItem(QStringLiteral("q"), q);
				url.setQuery(params);
				QDesktopServices::openUrl(url);
			} };
		}
		done(list);
	});
}

// ---------------------------------------------------------------------------
// Single-file mode: a file opened on its own (no folder) is edited in isolation; opening or
// dropping anything else is refused until the mode is left.
// ---------------------------------------------------------------------------

bool MainWindow::shouldStartSingleFile(const QStringList &paths) const
{
	if (!m_singleFile.isEmpty() || paths.size() != 1 || !m_root.isEmpty() || !Workspace::paths().isEmpty()
		|| !Settings::boolValue("workbench.singleFileMode")) {
		return false;
	}
	const QFileInfo fi(paths.first());
	if (!fi.isFile() || Workspace::isWorkspaceFile(fi.absoluteFilePath()) || RyProject::isProjectFile(fi.absoluteFilePath())
		|| fi.suffix().compare(QLatin1String("rypack"), Qt::CaseInsensitive) == 0) {
		return false;
	}
	for (EditorTab *tab : allTabs()) {
		if (!tab->filePath().isEmpty()) {
			return false; // the window is already editing something
		}
	}
	return true;
}

void MainWindow::startSingleFileMode(const QString &path)
{
	m_singleFile = QFileInfo(path).absoluteFilePath();
	updateLayoutButtons();
	notify(tr("Undefined project: only %1 can be edited in this window.").arg(QFileInfo(path).fileName()), Toast::Info,
		{ { tr("Leave Single-File Mode"), [this] { leaveSingleFileMode(); } } });
}

void MainWindow::leaveSingleFileMode()
{
	if (m_singleFile.isEmpty()) {
		notify(tr("This window is not in single-file mode"));
		return;
	}
	m_singleFile.clear();
	updateLayoutButtons();
	notify(tr("Single-file mode is off: other files and folders can be opened again."));
}

bool MainWindow::singleFileBlocks(const QStringList &paths)
{
	if (m_singleFile.isEmpty()) {
		return false;
	}
	QStringList others;
	for (const QString &p : paths) {
		if (QFileInfo(p).absoluteFilePath() != m_singleFile) {
			others << p;
		}
	}
	if (!paths.isEmpty() && others.isEmpty()) {
		return false; // the file itself
	}
	QList<Toast::Action> actions { { tr("Leave Single-File Mode"), [this] { leaveSingleFileMode(); } } };
	if (!others.isEmpty()) {
		actions << Toast::Action { tr("Open in a New Window"), [others] {
			QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList { QStringLiteral("--new-window") } + others);
		} };
	}
	notify(tr("Single-file mode: this window only edits %1.").arg(QFileInfo(m_singleFile).fileName()), Toast::Warning, actions);
	return true;
}

// ---------------------------------------------------------------------------
// Setup wizard: shown once on the first launch, and from Help › Setup Wizard….
// ---------------------------------------------------------------------------

void MainWindow::maybeRunFirstLaunchSetup()
{
	QSettings state;
	if (state.value(QStringLiteral("onboarding/done")).toBool()) {
		return;
	}
	state.setValue(QStringLiteral("onboarding/done"), true);
	// Someone who already used RYTE (settings saved, or a language picked) is not new.
	if (QFileInfo(Settings::filePath()).size() > 4 || state.contains(QStringLiteral("ui/language"))) {
		return;
	}
	runSetupWizard();
}

void MainWindow::runSetupWizard()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Welcome to RYTE"));
	dialog.setMinimumWidth(520);
	auto *layout = new QVBoxLayout(&dialog);
	auto *step = new QLabel(&dialog);
	step->setObjectName(QStringLiteral("Muted"));
	auto *pages = new QStackedWidget(&dialog);
	layout->addWidget(step);
	layout->addWidget(pages, 1);

	const auto page = [&](const QString &title, const QString &text) {
		auto *w = new QWidget(pages);
		auto *v = new QVBoxLayout(w);
		v->setContentsMargins(0, 8, 0, 8);
		auto *heading = new QLabel(title, w);
		heading->setObjectName(QStringLiteral("Heading"));
		auto *body = new QLabel(text, w);
		body->setWordWrap(true);
		v->addWidget(heading);
		v->addWidget(body);
		auto *form = new QFormLayout;
		v->addLayout(form);
		v->addStretch(1);
		pages->addWidget(w);
		return form;
	};

	// 1. Display language
	QFormLayout *f1 = page(tr("Display Language"), tr("The language of menus and messages. It takes effect after RYTE restarts."));
	auto *language = new QComboBox(&dialog);
	language->addItem(tr("Same as the system"), QString());
	for (const QString &code : I18n::availableLanguages()) {
		language->addItem(I18n::displayName(code), code);
	}
	language->setCurrentIndex(qMax(0, language->findData(I18n::configuredLanguage())));
	f1->addRow(tr("Language:"), language);

	// 2. Theme (applied while choosing)
	QFormLayout *f2 = page(tr("Theme"), tr("Colors of the whole window. You can make your own later in the Theme Studio."));
	auto *theme = new QComboBox(&dialog);
	const QList<Theme> themes = RYTE_THEME.availableThemes();
	for (const Theme &t : themes) {
		theme->addItem(t.name, t.id);
	}
	theme->setCurrentIndex(qMax(0, theme->findData(RYTE_THEME.theme().id)));
	const Theme before = RYTE_THEME.theme();
	QObject::connect(theme, &QComboBox::currentIndexChanged, &dialog, [theme, themes] {
		for (const Theme &t : themes) {
			if (t.id == theme->currentData().toString()) {
				RYTE_THEME.setTheme(t, false, true);
			}
		}
	});
	f2->addRow(tr("Theme:"), theme);

	// 3. Font
	QFormLayout *f3 = page(tr("Editor Font"), tr("The font and size for code."));
	auto *font = new QFontComboBox(&dialog);
	font->setFontFilters(QFontComboBox::MonospacedFonts);
	const QString family = Settings::stringValue("editor.fontFamily");
	font->setCurrentFont(QFont(family.isEmpty() ? RYTE_THEME.editorFont().family() : family));
	auto *size = new QSpinBox(&dialog);
	size->setRange(8, 40);
	size->setValue(Settings::intValue("editor.fontSize") > 0 ? Settings::intValue("editor.fontSize") : RYTE_THEME.theme().editorFontSize);
	f3->addRow(tr("Font:"), font);
	f3->addRow(tr("Size:"), size);

	// 4. Keyboard shortcuts
	QFormLayout *f4 = page(tr("Keyboard Shortcuts"), tr("Start from the keys you already know. Every key can still be changed in Keyboard Shortcuts."));
	auto *keys = new QComboBox(&dialog);
	keys->addItem(tr("VS Code (RYTE's default)"), QStringLiteral("vscode"));
	keys->addItem(tr("JetBrains (IntelliJ, Android Studio, CLion)"), QStringLiteral("jetbrains"));
	keys->addItem(tr("Sublime Text"), QStringLiteral("sublime"));
	keys->setCurrentIndex(qMax(0, keys->findData(QSettings().value(QStringLiteral("onboarding/keys")).toString())));
	f4->addRow(tr("Keys:"), keys);

	auto *buttons = new QDialogButtonBox(&dialog);
	QPushButton *skip = buttons->addButton(tr("Skip"), QDialogButtonBox::RejectRole);
	QPushButton *back = buttons->addButton(tr("Back"), QDialogButtonBox::ActionRole);
	QPushButton *next = buttons->addButton(tr("Next"), QDialogButtonBox::AcceptRole);
	next->setDefault(true);
	layout->addWidget(buttons);
	const auto update = [&] {
		const int i = pages->currentIndex();
		step->setText(tr("Step %1 of %2").arg(i + 1).arg(pages->count()));
		back->setEnabled(i > 0);
		next->setText(i == pages->count() - 1 ? tr("Start Using RYTE") : tr("Next"));
	};
	QObject::connect(back, &QPushButton::clicked, &dialog, [&] {
		pages->setCurrentIndex(pages->currentIndex() - 1);
		update();
	});
	QObject::connect(next, &QPushButton::clicked, &dialog, [&] {
		if (pages->currentIndex() < pages->count() - 1) {
			pages->setCurrentIndex(pages->currentIndex() + 1);
			update();
		} else {
			dialog.accept();
		}
	});
	QObject::connect(skip, &QPushButton::clicked, &dialog, &QDialog::reject);
	update();

	if (dialog.exec() != QDialog::Accepted) {
		RYTE_THEME.setTheme(before, false); // the preview only
		return;
	}
	const QString lang = language->currentData().toString();
	const bool languageChanged = lang != I18n::configuredLanguage();
	I18n::setConfiguredLanguage(lang);
	for (const Theme &t : themes) {
		if (t.id == theme->currentData().toString()) {
			RYTE_THEME.setTheme(t, true);
		}
	}
	Settings::setValue(QStringLiteral("editor.fontFamily"), font->currentFont().family());
	Settings::setValue(QStringLiteral("editor.fontSize"), size->value());
	QSettings().setValue(QStringLiteral("onboarding/keys"), keys->currentData().toString());
	applyKeyPreset(keys->currentData().toString());
	if (languageChanged) {
		notify(tr("The new language is used after RYTE restarts."), Toast::Info);
	}
}
