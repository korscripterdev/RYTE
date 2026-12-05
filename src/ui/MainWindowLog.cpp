// Workspace › Log Center: opening it, where its links lead, and the context (studio, project)
// every log event carries.
#include "ui/MainWindow.h"

#include "core/Workspace.h"
#include "log/Log.h"
#include "log/LogSetup.h"
#include "log/center/LogCenter.h"
#include "ui/FileActions.h"
#include "ui/Toast.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QTabWidget>

void MainWindow::initLogging()
{
	// The private log needs consent; the setting's switch asks through this window.
	QPointer<MainWindow> self(this);
	Log::Setup::setConsentPrompt([self] { return LogCenter::askPrivateConsent(self.data()); });
	noteLogContext();
}

void MainWindow::noteLogContext()
{
	const QString studio = studioOf(currentTab());
	if (studio != m_logStudio) {
		m_logStudio = studio;
		Log::setStudio(studio);
		RYTE_LOG_DEBUG("Workspace").field(QStringLiteral("studio"), studio) << "Studio: " << studio;
	}
	if (m_root != m_logRoot) {
		m_logRoot = m_root;
		const QString name = m_root.isEmpty() ? QString() : (m_projectName.isEmpty() ? QFileInfo(m_root).fileName() : m_projectName);
		// The private log keeps the name and folder; the general log has a short hash of each.
		Log::setProject(name, name, m_root.isEmpty() ? QString() : QDir::toNativeSeparators(m_root));
		if (!m_root.isEmpty()) {
			RYTE_LOG_INFO("Workspace").field(QStringLiteral("folders"), int(Workspace::paths().size()))
				.field(QStringLiteral("projectFile"), !m_projectFile.isEmpty())
				<< "Opened " << QDir::toNativeSeparators(m_root);
		} else {
			RYTE_LOG_INFO("Workspace") << "Closed the workspace";
		}
	}
}

LogCenter *MainWindow::logCenter() const
{
	for (EditorTab *tab : allTabs()) {
		if (auto *center = qobject_cast<LogCenter *>(tab)) {
			return center;
		}
	}
	return nullptr;
}

LogCenter *MainWindow::openLogCenter(bool focus)
{
	if (LogCenter *center = logCenter()) {
		if (focus) {
			if (QTabWidget *g = groupOf(center)) {
				setActiveGroup(g);
				g->setCurrentWidget(center);
			}
		}
		return center;
	}
	auto *center = new LogCenter(m_activeGroup);
	connect(center, &LogCenter::openSource, this, [this](const QString &file, int line) { openLogSource(file, line); });
	connect(center, &LogCenter::openPath, this, [this](const QString &path) {
		if (path.startsWith(QLatin1String("settings:"))) {
			openSettingsAt(path.mid(9));
		} else if (QFileInfo(path).isDir()) {
			FileActions::reveal(path);
		} else {
			openFile(path);
		}
	});
	connect(center, &LogCenter::message, this, [this](const QString &text, bool error) { notify(text, error ? Toast::Warning : Toast::Success); });
	addTab(center, focus);
	RYTE_LOG_DEBUG("Logging") << "Log Center opened";
	return center;
}

void MainWindow::openLogSource(const QString &file, int line)
{
	// Extensions log absolute paths; RYTE's own events name files under its source folder,
	// which open when RYTE's source is the workspace.
	QStringList candidates;
	if (QFileInfo(file).isAbsolute()) {
		candidates << file;
	} else {
		for (const QString &root : Workspace::paths()) {
			candidates << QDir(root).filePath(file) << QDir(root).filePath(QStringLiteral("src/") + file);
		}
	}
	for (const QString &path : std::as_const(candidates)) {
		if (QFileInfo(path).isFile()) {
			openFile(path, qMax(0, line - 1));
			return;
		}
	}
	notify(tr("%1 isn't in the open workspace.").arg(file), Toast::Warning);
}
