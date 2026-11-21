// Studios: Code (the editor), Dev (UI Designer) and Designer (Pixel Studio) inside one window.
// Switching moves to that Studio's last tab; nothing is closed or reloaded, so every editor keeps
// its state. The Studio follows the active tab.
#include "ui/MainWindow.h"

#include "editor/EditorTab.h"
#include "editor/Languages.h"
#include "ai/AiChatPanel.h"
#include "studio/PixelEditor.h"
#include "studio/StudioHome.h"
#include "studio/UiDesigner.h"
#include "ui/Toast.h"

#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QPointer>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>

QString MainWindow::studioOf(const EditorTab *tab)
{
	const QString studio = tab ? tab->property("ryteStudio").toString() : QString();
	return studio.isEmpty() ? QStringLiteral("code") : studio;
}

void MainWindow::buildStudioCommands(QMenu *view)
{
	QMenu *studios = view->addMenu(tr("Studio"));
	addCommand(studios, QT_TR_NOOP("Studio: Code Studio"), QKeySequence(), [this] { switchStudio(QStringLiteral("code")); }, QStringLiteral("file-code"));
	addCommand(studios, QT_TR_NOOP("Studio: Dev Studio"), QKeySequence(), [this] { switchStudio(QStringLiteral("dev")); }, QStringLiteral("layout"));
	addCommand(studios, QT_TR_NOOP("Studio: Designer Studio"), QKeySequence(), [this] { switchStudio(QStringLiteral("designer")); }, QStringLiteral("palette"));
	studios->addSeparator();
	addCommand(studios, QT_TR_NOOP("Dev Studio: New UI Design"), QKeySequence(), [this] { addTab(wireUiDesigner(new UiDesigner(QString(), m_activeGroup))); },
		QStringLiteral("layout"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Open UI Design…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open UI Design"), m_root, tr("RYTE UI (*.ryui)"));
		if (!path.isEmpty()) {
			openFile(path);
		}
	}, QStringLiteral("folder-open"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Export QML…"), QKeySequence(), [this] {
		if (auto *designer = qobject_cast<UiDesigner *>(currentTab())) {
			designer->exportQml();
		} else {
			notify(tr("Open a UI design first"), Toast::Warning);
		}
	}, QStringLiteral("file-code"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Pixel Art…"), QKeySequence(), [this] {
		const QStringList sizes { QStringLiteral("16 × 16"), QStringLiteral("32 × 32"), QStringLiteral("64 × 64"), QStringLiteral("128 × 128"), QStringLiteral("256 × 256") };
		bool ok = false;
		const QString picked = QInputDialog::getItem(this, tr("New Pixel Art"), tr("Canvas size:"), sizes, 1, false, &ok);
		if (ok) {
			const int n = picked.section(QLatin1Char(' '), 0, 0).toInt();
			addTab(new PixelEditor(QString(), QSize(n, n), m_activeGroup));
		}
	}, QStringLiteral("image"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Open Image in Pixel Studio…"), QKeySequence(), [this] {
		// The image on screen, or one to choose.
		EditorTab *tab = currentTab();
		QString path = tab && Languages::isImageFile(tab->filePath()) ? tab->filePath() : QString();
		if (path.isEmpty()) {
			path = QFileDialog::getOpenFileName(this, tr("Open Image in Pixel Studio"), m_root, tr("Images (*.png *.gif *.bmp *.jpg *.jpeg *.webp *.tga)") + QStringLiteral(";;") + tr("Pixel Studio, layers and frames (*.rypix)"));
		}
		if (!path.isEmpty()) {
			addTab(new PixelEditor(QFileInfo(path).absoluteFilePath(), QSize(32, 32), m_activeGroup));
		}
	}, QStringLiteral("image"));
}

EditorTab *MainWindow::wireUiDesigner(UiDesigner *designer)
{
	connect(designer, &UiDesigner::previewRequested, this, [this](const QString &html) {
#ifdef RYTE_HAS_WEBENGINE
		openBrowser(QUrl::fromLocalFile(html));
#else
		QDesktopServices::openUrl(QUrl::fromLocalFile(html));
#endif
	});
	return designer;
}

void MainWindow::switchStudio(const QString &studio)
{
	// The Studio's last tab, else any tab of it, else its start tab.
	QPointer<EditorTab> last = m_studioTabs.value(studio);
	EditorTab *target = last && allTabs().contains(last.data()) ? last.data() : nullptr;
	if (!target) {
		for (EditorTab *tab : allTabs()) {
			if (studioOf(tab) == studio) {
				target = tab;
				break;
			}
		}
	}
	if (target) {
		if (QTabWidget *g = groupOf(target)) {
			setActiveGroup(g);
			g->setCurrentWidget(target);
			target->setFocus();
		}
		updateStudioButtons();
		return;
	}
	if (studio == QLatin1String("code")) {
		showWelcome();
	} else {
		auto *home = new StudioHome(studio == QLatin1String("dev") ? StudioHome::Dev : StudioHome::Designer, m_activeGroup);
		connect(home, &StudioHome::runCommand, this, &MainWindow::runCommandById);
		addTab(home);
	}
	updateStudioButtons();
}

void MainWindow::updateStudioButtons()
{
	EditorTab *tab = currentTab();
	const QString studio = studioOf(tab);
	if (tab) {
		m_studioTabs.insert(studio, tab);
	}
	for (auto it = m_studioButtons.cbegin(); it != m_studioButtons.cend(); ++it) {
		it.value()->setChecked(it.key() == studio);
	}
	if (m_aiPanel) {
		m_aiPanel->setStudio(studio);
	}
}
