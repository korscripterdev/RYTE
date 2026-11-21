// Studios: Code (the editor), Dev (UI Designer) and Designer (Pixel Studio) inside one window.
// Switching moves to that Studio's last tab; nothing is closed or reloaded, so every editor keeps
// its state. The Studio follows the active tab.
#include "ui/MainWindow.h"

#include "editor/EditorTab.h"
#include "editor/Languages.h"
#include "ai/AiChatPanel.h"
#include "android/AndroidPanel.h"
#include "office/Viewers.h"
#include "studio/FlowEditor.h"
#include "studio/PixelEditor.h"
#include "studio/StudioHome.h"
#include "studio/UiDesigner.h"
#include "ui/Toast.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QProcess>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QPointer>
#include <QSplitter>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>

QString MainWindow::studioOf(const EditorTab *tab)
{
	const QString studio = tab ? tab->property("ryteStudio").toString() : QString();
	return studio.isEmpty() ? QStringLiteral("code") : studio;
}

QString MainWindow::studioForFile(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("ryui") || suffix == QLatin1String("ryflow")) {
		return QStringLiteral("dev");
	}
	static const QStringList designer { QStringLiteral("rypix"), QStringLiteral("svg"), QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply"), QStringLiteral("dxf"),
		QStringLiteral("ttf"), QStringLiteral("otf"), QStringLiteral("woff"), QStringLiteral("woff2") };
	if (designer.contains(suffix) || Languages::isImageFile(path) || Languages::isFontFile(path) || Languages::isAudioFile(path) || Languages::isVideoFile(path)) {
		return QStringLiteral("designer");
	}
	return QString();
}

void MainWindow::buildStudioCommands(QMenu *view)
{
	QMenu *studios = view->addMenu(tr("Studio"));
	// Default keys; Keyboard Shortcuts changes them like any other command.
	addCommand(studios, QT_TR_NOOP("Studio: Code Studio"), QKeySequence(tr("Ctrl+Alt+1")), [this] { switchStudio(QStringLiteral("code")); }, QStringLiteral("file-code"));
	addCommand(studios, QT_TR_NOOP("Studio: Dev Studio"), QKeySequence(tr("Ctrl+Alt+2")), [this] { switchStudio(QStringLiteral("dev")); }, QStringLiteral("layout"));
	addCommand(studios, QT_TR_NOOP("Studio: Designer Studio"), QKeySequence(tr("Ctrl+Alt+3")), [this] { switchStudio(QStringLiteral("designer")); }, QStringLiteral("palette"));
	// Two Studios in this window: the other one's last tab (or its start page) in a group beside.
	addCommand(studios, QT_TR_NOOP("Studio: Show Two Studios Side by Side…"), QKeySequence(), [this] {
		const QString current = studioOf(currentTab());
		QStringList names;
		QStringList ids;
		for (const auto &[id, label] : { std::pair { "code", QT_TR_NOOP("Code Studio") }, std::pair { "dev", QT_TR_NOOP("Dev Studio") },
				 std::pair { "designer", QT_TR_NOOP("Designer Studio") } }) {
			if (QString::fromLatin1(id) != current) {
				names << tr(label);
				ids << QString::fromLatin1(id);
			}
		}
		bool ok = false;
		const QString picked = QInputDialog::getItem(this, tr("Two Studios"), tr("Show beside this one:"), names, 0, false, &ok);
		if (ok) {
			showStudioBeside(ids.at(names.indexOf(picked)));
		}
	}, QStringLiteral("split"));
	// A Studio in its own window, beside this one (each window is an independent RYTE process).
	for (const auto &[id, label] : { std::pair { "dev", QT_TR_NOOP("Studio: Open Dev Studio in New Window") },
			 std::pair { "designer", QT_TR_NOOP("Studio: Open Designer Studio in New Window") } }) {
		const QString studio = QString::fromLatin1(id);
		addCommand(studios, label, QKeySequence(), [this, studio] {
			QStringList args { QStringLiteral("--new-window"), QStringLiteral("--studio"), studio };
			if (!m_root.isEmpty()) {
				args << (m_projectFile.isEmpty() ? m_root : m_projectFile);
			}
			QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
		}, QStringLiteral("split"));
	}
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
	addCommand(studios, QT_TR_NOOP("Dev Studio: New Flow"), QKeySequence(), [this] { addTab(new FlowEditor(QString(), m_activeGroup)); }, QStringLiteral("play"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Export Flow as Python…"), QKeySequence(), [this] {
		if (auto *flow = qobject_cast<FlowEditor *>(currentTab())) {
			flow->exportPython();
		} else {
			notify(tr("Open a flow first"), Toast::Warning);
		}
	}, QStringLiteral("file-code"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Export React…"), QKeySequence(), [this] {
		if (auto *designer = qobject_cast<UiDesigner *>(currentTab())) {
			designer->exportReact();
		} else {
			notify(tr("Open a UI design first"), Toast::Warning);
		}
	}, QStringLiteral("file-code"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Show Waveform"), QKeySequence(), [this] {
		// The sound on screen, or one to choose.
		QString path = currentTab() && Languages::isAudioFile(currentTab()->filePath()) ? currentTab()->filePath() : QString();
		if (path.isEmpty()) {
			path = QFileDialog::getOpenFileName(this, tr("Show Waveform"), m_root, tr("Sounds (*.wav *.mp3 *.m4a *.aac *.flac *.ogg *.opus *.aiff)"));
		}
		if (!path.isEmpty()) {
			addTab(new WaveformView(QFileInfo(path).absoluteFilePath(), m_activeGroup));
		}
	}, QStringLiteral("music"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Trim Sound or Video…"), QKeySequence(), [this] {
		QString path = currentTab() ? currentTab()->filePath() : QString();
		if (path.isEmpty() || !(Languages::isAudioFile(path) || Languages::isVideoFile(path))) {
			path = QFileDialog::getOpenFileName(this, tr("Trim Sound or Video"), m_root);
		}
		if (!path.isEmpty()) {
			MediaTools::trimDialog(this, path);
		}
	}, QStringLiteral("music"));
	addCommand(studios, QT_TR_NOOP("Android: Devices and Logcat"), QKeySequence(), [this] {
		for (EditorTab *tab : allTabs()) {
			if (qobject_cast<AndroidPanel *>(tab)) {
				if (QTabWidget *g = groupOf(tab)) {
					g->setCurrentWidget(tab);
				}
				return;
			}
		}
		auto *panel = new AndroidPanel(m_activeGroup);
		connect(panel, &AndroidPanel::openFileRequested, this, [this](const QString &path) { openFile(path); });
		addTab(panel);
	}, QStringLiteral("terminal"));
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

void MainWindow::showStudioBeside(const QString &studio)
{
	QTabWidget *home = m_activeGroup;
	// The Studio's last tab, else any tab of it, else its start page.
	QPointer<EditorTab> last = m_studioTabs.value(studio);
	EditorTab *tab = last && allTabs().contains(last.data()) ? last.data() : nullptr;
	for (EditorTab *t : allTabs()) {
		if (!tab && studioOf(t) == studio) {
			tab = t;
		}
	}
	const int index = int(m_groups.indexOf(home));
	QTabWidget *beside = index + 1 < m_groups.size() ? m_groups.at(index + 1) : createGroup();
	if (beside == home) {
		beside = createGroup();
	}
	if (tab) {
		moveTabToGroup(tab, beside);
	} else if (studio == QLatin1String("code")) {
		setActiveGroup(beside);
		showWelcome();
	} else {
		auto *page = new StudioHome(studio == QLatin1String("dev") ? StudioHome::Dev : StudioHome::Designer, beside);
		connect(page, &StudioHome::runCommand, this, &MainWindow::runCommandById);
		addTab(page, true, beside);
	}
	QList<int> sizes;
	for (int i = 0; i < m_groups.size(); ++i) {
		sizes << 1000;
	}
	m_editorSplit->setSizes(sizes);
	updateStudioButtons();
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
