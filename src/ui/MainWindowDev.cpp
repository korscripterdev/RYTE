// Dev and Hackable Studio's own workspaces: a side bar in place of the code tools, a project hub as its start page,
// and one Run button for whichever screen, flow or scene is open.
#include "ui/MainWindow.h"

#include "studio/flow/FlowEditor.h"
#include "studio/game/SceneEditor.h"
#include "studio/home/DevProjectPanel.h"
#include "studio/home/HackPanel.h"
#include "studio/home/StudioHome.h"
#include "studio/ui/UiDesigner.h"
#include "ui/ActivityBar.h"

#include <QDir>
#include <QFileInfo>
#include <QStackedWidget>
#include <QStandardPaths>

StudioHome *MainWindow::newStudioHome(const QString &studio, QTabWidget *group)
{
	auto *home = new StudioHome(studio == QLatin1String("dev") ? StudioHome::Dev : studio == QLatin1String("hack") ? StudioHome::Hack : StudioHome::Designer, group);
	connect(home, &StudioHome::runCommand, this, &MainWindow::runCommandById);
	connect(home, &StudioHome::openFileRequested, this, [this](const QString &path) { openFile(path); });
	return home;
}

void MainWindow::setStudioWorkspace(const QString &studio)
{
	QWidget *panel = studio == QLatin1String("dev") ? static_cast<QWidget *>(m_devPanel) : studio == QLatin1String("hack") ? static_cast<QWidget *>(m_hackPanel) : nullptr;
	if (!m_devPanel || !m_hackPanel || (panel && m_sideStack->currentWidget() == panel && m_devMode)) {
		return;
	}
	if (panel) {
		if (!m_devMode) { // coming from the code tools: remember them
			m_sideBeforeDev = m_sideStack->currentIndex();
			m_sideShownBeforeDev = m_sideCard->isVisible();
		}
		m_devMode = true;
		m_activityBar->hide();
		m_sideStack->setCurrentWidget(panel);
		m_sideCard->show();
	} else if (m_devMode) {
		m_devMode = false;
		m_activityBar->show();
		if (m_sideStack->currentWidget() == m_devPanel || m_sideStack->currentWidget() == m_hackPanel) {
			m_sideStack->setCurrentIndex(m_sideBeforeDev);
		}
		m_sideCard->setVisible(m_sideShownBeforeDev);
	}
}

void MainWindow::newDevFile(int kind)
{
	const QString dir = m_root.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : m_root;
	const QString base = kind == DevProjectPanel::Screen ? tr("Screen") : kind == DevProjectPanel::Flow ? tr("Flow") : tr("Level");
	const QString suffix = kind == DevProjectPanel::Screen ? QStringLiteral(".ryui") : kind == DevProjectPanel::Flow ? QStringLiteral(".ryflow") : QStringLiteral(".ryscene");
	QString path = QDir(dir).filePath(base + suffix);
	for (int n = 2; QFileInfo::exists(path); ++n) {
		path = QDir(dir).filePath(QStringLiteral("%1 %2%3").arg(base).arg(n).arg(suffix));
	}
	if (kind == DevProjectPanel::Scene) {
		QString error;
		if (!SceneEditor::createEmpty(path, &error)) {
			notify(tr("Could not create %1: %2").arg(QFileInfo(path).fileName(), error), Toast::Error);
			return;
		}
		openFile(path);
	} else if (kind == DevProjectPanel::Screen) {
		auto *designer = new UiDesigner(QString(), m_activeGroup);
		if (!designer->saveAs(path)) { // says why itself
			delete designer;
			return;
		}
		addTab(wireUiDesigner(designer));
	} else {
		auto *flow = new FlowEditor(QString(), m_activeGroup);
		if (!flow->saveAs(path)) {
			delete flow;
			return;
		}
		addTab(flow);
	}
	m_devPanel->refresh();
}

void MainWindow::runDevTab()
{
	EditorTab *tab = currentTab();
	if (auto *designer = qobject_cast<UiDesigner *>(tab)) {
		designer->runApp();
	} else if (auto *flow = qobject_cast<FlowEditor *>(tab)) {
		flow->run(false);
	} else if (auto *scene = qobject_cast<SceneEditor *>(tab)) {
		scene->play();
	} else {
		notify(tr("Open a screen, flow or scene first"), Toast::Warning);
	}
}
