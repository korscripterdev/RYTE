// Studios: Code (the editor), Dev (UI Designer) and Designer (Pixel Studio) inside one window.
// Switching moves to that Studio's last tab; nothing is closed or reloaded, so every editor keeps
// its state. The Studio follows the active tab.
#include "ui/MainWindow.h"
#include "media/MediaConverter.h"
#include "ui/FileActions.h"

#include "editor/EditorTab.h"
#include "editor/Languages.h"
#include "ai/AiChatPanel.h"
#include "android/Adb.h"
#include "android/AndroidPanel.h"
#include "ai/AiCli.h"
#include "core/Env.h"
#include "office/viewers/Viewers.h"
#include "media/audio/WaveformView.h"
#include "office/document/DocumentEditor.h"
#include "office/cad/DrawingEditor.h"
#include "office/sheet/SheetEditor.h"
#include "office/slides/SlideEditor.h"
#include "office/model3d/Scene3D.h"
#include "media/video/VideoEditor.h"
#include "studio/game/SceneEditor.h"
#include "studio/shader/ShaderEditor.h"
#include "studio/flow/FlowEditor.h"
#include "studio/pixel/PixelEditor.h"
#include "studio/home/StudioHome.h"
#include "studio/ui/UiDesigner.h"
#include "studio/vector/VectorEditor.h"
#include "ui/Toast.h"

#include <QCoreApplication>
#include <QDir>
#include <QDesktopServices>
#include <QProcess>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QPointer>
#include <QStandardPaths>
#include <QSplitter>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>

#include <functional>

QString MainWindow::studioOf(const EditorTab *tab)
{
	const QString studio = tab ? tab->property("ryteStudio").toString() : QString();
	return studio.isEmpty() ? QStringLiteral("code") : studio;
}

QString MainWindow::studioForFile(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("ryui") || suffix == QLatin1String("ryflow") || suffix == QLatin1String("ryscene") || suffix == QLatin1String("ryshader")) {
		return QStringLiteral("dev");
	}
	static const QStringList designer { QStringLiteral("rypix"), QStringLiteral("svg"), QStringLiteral("obj"), QStringLiteral("stl"), QStringLiteral("ply"), QStringLiteral("dxf"),
		QStringLiteral("dwg"), QStringLiteral("gltf"), QStringLiteral("glb"), QStringLiteral("fbx"), QStringLiteral("ryscene3d"), QStringLiteral("docx"), QStringLiteral("doc"),
		QStringLiteral("hwp"), QStringLiteral("hwpx"), QStringLiteral("odt"), QStringLiteral("rtf"), QStringLiteral("xlsx"), QStringLiteral("xls"), QStringLiteral("pptx"),
		QStringLiteral("ppt"), QStringLiteral("ryvideo"), QStringLiteral("ttf"), QStringLiteral("otf"), QStringLiteral("woff"), QStringLiteral("woff2") };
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
	addCommand(studios, QT_TR_NOOP("Studio: Hackable Studio"), QKeySequence(tr("Ctrl+Alt+4")), [this] { switchStudio(QStringLiteral("hack")); }, QStringLiteral("cpu"));
	// Two Studios in this window: the other one's last tab (or its start page) in a group beside.
	addCommand(studios, QT_TR_NOOP("Studio: Show Two Studios Side by Side…"), QKeySequence(), [this] {
		const QString current = studioOf(currentTab());
		QStringList names;
		QStringList ids;
		for (const auto &[id, label] : { std::pair { "code", QT_TR_NOOP("Code Studio") }, std::pair { "dev", QT_TR_NOOP("Dev Studio") },
				 std::pair { "designer", QT_TR_NOOP("Designer Studio") }, std::pair { "hack", QT_TR_NOOP("Hackable Studio") } }) {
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
			 std::pair { "designer", QT_TR_NOOP("Studio: Open Designer Studio in New Window") },
			 std::pair { "hack", QT_TR_NOOP("Studio: Open Hackable Studio in New Window") } }) {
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
	addCommand(studios, QT_TR_NOOP("Dev Studio: New Shader"), QKeySequence(), [this] { addTab(new ShaderEditor(QString(), m_activeGroup)); }, QStringLiteral("shader"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Open Shader…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Shader"), m_root, tr("RYTE shader (*.ryshader)"));
		if (!path.isEmpty()) openFile(path);
	}, QStringLiteral("folder-open"));
	const auto onDesigner = [this](void (UiDesigner::*fn)()) {
		if (auto *designer = qobject_cast<UiDesigner *>(currentTab())) {
			(designer->*fn)();
		} else {
			notify(tr("Open a UI design first"), Toast::Warning);
		}
	};
	// New files of every Studio editor: asks where, writes a starting file, opens it.
	const auto newFile = [this](const QString &title, const QString &name, const QString &filter, const std::function<bool(const QString &, QString *)> &create) {
		const QString path = QFileDialog::getSaveFileName(this, title, QDir(m_root.isEmpty() ? QDir::homePath() : m_root).filePath(name), filter);
		if (path.isEmpty()) return;
		QString error;
		if (!create(path, &error)) {
			notify(tr("Could not create %1: %2").arg(QFileInfo(path).fileName(), error), Toast::Error);
			return;
		}
		openFile(path);
	};
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Document…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Document"), tr("Document.docx"), tr("Word Document (*.docx)"), &DocumentEditor::createEmpty);
	}, QStringLiteral("file"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Spreadsheet…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Spreadsheet"), tr("Workbook.xlsx"), tr("Excel Workbook (*.xlsx)"), &SheetEditor::createEmpty);
	}, QStringLiteral("layout"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Presentation…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Presentation"), tr("Presentation.pptx"), tr("PowerPoint (*.pptx)"), &SlideEditor::createEmpty);
	}, QStringLiteral("thumbnails"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New CAD Drawing…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Drawing"), tr("Drawing.dxf"), tr("DXF drawing (*.dxf)"), &DrawingEditor::createEmpty);
	}, QStringLiteral("image"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New 3D Scene…"), QKeySequence(), [this, newFile] {
		newFile(tr("New 3D Scene"), tr("Scene.ryscene3d"), tr("RYTE 3D scene (*.ryscene3d)"), [](const QString &path, QString *error) {
			Scene3D::Scene s;
			s.objects << Scene3D::makePrimitive(Scene3D::Primitive::Cube);
			return Scene3D::save(path, s, error);
		});
	}, QStringLiteral("diamond"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Video Project…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Video Project"), tr("Video.ryvideo"), tr("RYTE video project (*.ryvideo)"), &VideoEditor::createEmpty);
	}, QStringLiteral("video"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Edit This Video in the Video Editor"), QKeySequence(), [this] {
		QString media = currentTab() ? currentTab()->filePath() : QString();
		if (media.isEmpty() || !(Languages::isVideoFile(media) || Languages::isAudioFile(media))) {
			media = QFileDialog::getOpenFileName(this, tr("Edit Video"), m_root, tr("Video and sound (*.mp4 *.mov *.mkv *.webm *.avi *.m4v *.mp3 *.wav *.m4a)"));
		}
		if (media.isEmpty()) return;
		const QString project = QFileInfo(media).absolutePath() + QLatin1Char('/') + QFileInfo(media).completeBaseName() + QStringLiteral(".ryvideo");
		QString error;
		if (!QFileInfo::exists(project) && !VideoEditor::createFor(project, media, &error)) {
			notify(error, Toast::Error);
			return;
		}
		openFile(project);
	}, QStringLiteral("video"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: New Game Scene…"), QKeySequence(), [this, newFile] {
		newFile(tr("New Game Scene"), tr("Level.ryscene"), tr("RYTE game scene (*.ryscene)"), &SceneEditor::createEmpty);
	}, QStringLiteral("play"));
	addCommand(studios, QT_TR_NOOP("Studio: Run Extension Tool…"), QKeySequence(), [this] { runStudioExtensionTool(); }, QStringLiteral("extensions"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Run App"), QKeySequence(), [onDesigner] { onDesigner(&UiDesigner::runApp); }, QStringLiteral("play"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: App Window Settings…"), QKeySequence(), [onDesigner] { onDesigner(&UiDesigner::windowSettings); }, QStringLiteral("layout"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Edit App Script…"), QKeySequence(), [onDesigner] { onDesigner(&UiDesigner::editAppScript); }, QStringLiteral("code-js"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Edit Click Script of the Selection…"), QKeySequence(), [onDesigner] { onDesigner(&UiDesigner::editClickScript); }, QStringLiteral("code-js"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: Export React…"), QKeySequence(), [this] {
		if (auto *designer = qobject_cast<UiDesigner *>(currentTab())) {
			designer->exportReact();
		} else {
			notify(tr("Open a UI design first"), Toast::Warning);
		}
	}, QStringLiteral("file-code"));
	// One click: a new file with a free name in the open folder (or Documents), opened at once.
	const auto quickFile = [this](const QString &base, const QString &suffix, const std::function<bool(const QString &, QString *)> &create) -> QString {
		const QString dir = m_root.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : m_root;
		QString path = QDir(dir).filePath(base + suffix);
		for (int n = 2; QFileInfo::exists(path); ++n) {
			path = QDir(dir).filePath(QStringLiteral("%1 %2%3").arg(base).arg(n).arg(suffix));
		}
		QString error;
		if (!create(path, &error)) {
			notify(tr("Could not create %1: %2").arg(QFileInfo(path).fileName(), error), Toast::Error);
			return QString();
		}
		return path;
	};
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Vector Drawing"), QKeySequence(), [this, quickFile] {
		const QString path = quickFile(tr("Drawing"), QStringLiteral(".svg"), [](const QString &file, QString *error) {
			QFile f(file);
			if (!f.open(QIODevice::WriteOnly) || f.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"800\" height=\"600\" viewBox=\"0 0 800 600\">\n</svg>\n") < 0) {
				*error = f.errorString();
				return false;
			}
			return true;
		});
		if (!path.isEmpty()) {
			openVectorEditor(path);
		}
	}, QStringLiteral("pen"));
	addCommand(studios, QT_TR_NOOP("Dev Studio: New Game Scene"), QKeySequence(), [this, quickFile] {
		const QString path = quickFile(tr("Level"), QStringLiteral(".ryscene"), &SceneEditor::createEmpty);
		if (!path.isEmpty()) {
			openFile(path);
		}
	}, QStringLiteral("play"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Edit SVG in Vector Editor…"), QKeySequence(), [this] {
		QString path = currentTab() ? currentTab()->filePath() : QString();
		if (!path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
			path = QFileDialog::getOpenFileName(this, tr("Edit SVG"), m_root, tr("SVG images (*.svg)"));
		}
		if (!path.isEmpty()) {
			openVectorEditor(path);
		}
	}, QStringLiteral("pen"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: New Vector Drawing…"), QKeySequence(), [this] {
		const QString path = QFileDialog::getSaveFileName(this, tr("New Vector Drawing"), QDir(m_root.isEmpty() ? QDir::homePath() : m_root).filePath(tr("Drawing.svg")),
			tr("SVG images (*.svg)"));
		if (path.isEmpty()) {
			return;
		}
		QFile f(path);
		if (!f.open(QIODevice::WriteOnly)
			|| f.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"800\" height=\"600\" viewBox=\"0 0 800 600\">\n</svg>\n") < 0) {
			notify(tr("Could not create %1: %2").arg(QFileInfo(path).fileName(), f.errorString()), Toast::Error);
			return;
		}
		f.close();
		openVectorEditor(path);
	}, QStringLiteral("pen"));
	addCommand(studios, QT_TR_NOOP("Designer Studio: Convert Audio or Video…"), QKeySequence(), [this] {
		const QString current = currentTab() ? currentTab()->filePath() : QString();
		openMediaConverter(MediaConvert::isMedia(current) ? QStringList { current } : QStringList());
	}, QStringLiteral("repeat"));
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
	addCommand(studios, QT_TR_NOOP("Android: Decode APK (apktool)…"), QKeySequence(), [this] {
		const QString apk = QFileDialog::getOpenFileName(this, tr("Decode APK"), m_root, tr("Android app (*.apk)"));
		if (!apk.isEmpty()) {
			runApktool(apk);
		}
	}, QStringLiteral("package"));
	addCommand(studios, QT_TR_NOOP("Android: Build APK from Decoded Folder (apktool)…"), QKeySequence(), [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, tr("Build APK"), m_root);
		if (!dir.isEmpty()) {
			runApktool(dir);
		}
	}, QStringLiteral("package"));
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
		addTab(newStudioHome(studio, beside), true, beside);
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
	// Already in this Studio: its start page, where its "New …" buttons are.
	if (studio != QLatin1String("code") && currentTab() && studioOf(currentTab()) == studio && !qobject_cast<StudioHome *>(currentTab())) {
		for (EditorTab *tab : allTabs()) {
			if (auto *home = qobject_cast<StudioHome *>(tab); home && studioOf(home) == studio) {
				if (QTabWidget *g = groupOf(home)) {
					setActiveGroup(g);
					g->setCurrentWidget(home);
				}
				updateStudioButtons();
				return;
			}
		}
		addTab(newStudioHome(studio, m_activeGroup));
		updateStudioButtons();
		return;
	}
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
		addTab(newStudioHome(studio, m_activeGroup));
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
	setStudioWorkspace(studio);
	noteLogContext();
}

void MainWindow::openMediaConverter(const QStringList &files)
{
	// One converter tab: more files join the list.
	for (EditorTab *tab : allTabs()) {
		if (auto *converter = qobject_cast<MediaConverterTab *>(tab)) {
			converter->addFiles(files);
			if (QTabWidget *g = groupOf(converter)) {
				setActiveGroup(g);
				g->setCurrentWidget(converter);
			}
			return;
		}
	}
	auto *converter = new MediaConverterTab(m_activeGroup);
	connect(converter, &MediaConverterTab::revealRequested, this, [](const QString &path) { FileActions::reveal(path); });
	converter->addFiles(files);
	addTab(converter);
}

// apktool: an .apk is decoded next to itself; a decoded folder (apktool.yml) is built into dist/, then
// aligned and signed with the debug key when the SDK build-tools and ~/.android/debug.keystore exist.
void MainWindow::runApktool(const QString &path)
{
	const QString apktool = Env::findTool(QStringLiteral("apktool"));
	if (apktool.isEmpty()) {
		notify(tr("apktool is not installed (brew install apktool, or apktool.org)"), Toast::Warning);
		return;
	}
	const bool windows = Env::isWindows();
	const QFileInfo fi(path);
	if (fi.isFile()) {
		const QString out = QDir(fi.absolutePath()).filePath(fi.completeBaseName());
		runInTerminal(AiCli::shellCommand(apktool, { QStringLiteral("d"), QStringLiteral("-f"), fi.absoluteFilePath(), QStringLiteral("-o"), out }, windows), fi.absolutePath());
		return;
	}
	if (!QFileInfo::exists(QDir(path).filePath(QStringLiteral("apktool.yml")))) {
		notify(tr("This folder was not made by apktool (no apktool.yml)"), Toast::Warning);
		return;
	}
	const QString name = QDir(path).dirName();
	const QString unsignedApk = QDir(path).filePath(QStringLiteral("dist/%1-unsigned.apk").arg(name));
	QString command = AiCli::shellCommand(apktool, { QStringLiteral("b"), path, QStringLiteral("-o"), unsignedApk }, windows);
	const QString zipalign = Adb::findBuildTool(QStringLiteral("zipalign"));
	const QString apksigner = Adb::findBuildTool(QStringLiteral("apksigner"));
	const QString keystore = QDir::homePath() + QStringLiteral("/.android/debug.keystore");
	if (!zipalign.isEmpty() && !apksigner.isEmpty() && QFileInfo::exists(keystore)) {
		const QString signedApk = QDir(path).filePath(QStringLiteral("dist/%1.apk").arg(name));
		command += QStringLiteral(" && ") + AiCli::shellCommand(zipalign, { QStringLiteral("-f"), QStringLiteral("-p"), QStringLiteral("4"), unsignedApk, signedApk }, windows)
			+ QStringLiteral(" && ") + AiCli::shellCommand(apksigner, { QStringLiteral("sign"), QStringLiteral("--ks"), keystore, QStringLiteral("--ks-pass"), QStringLiteral("pass:android"), signedApk }, windows);
	} else {
		notify(tr("The APK will not be signed: Android SDK build-tools (zipalign, apksigner) and a debug keystore are needed to install it"), Toast::Info);
	}
	runInTerminal(command, path);
}

void MainWindow::openVectorEditor(const QString &path)
{
	const QString abs = QFileInfo(path).absoluteFilePath();
	for (EditorTab *tab : allTabs()) {
		if (qobject_cast<VectorEditor *>(tab) && QFileInfo(tab->filePath()).absoluteFilePath() == abs) {
			if (QTabWidget *g = groupOf(tab)) {
				g->setCurrentWidget(tab);
			}
			return;
		}
	}
	auto *editor = new VectorEditor(abs, m_activeGroup);
	editor->setProperty("ryteStudio", QStringLiteral("designer"));
	addTab(editor);
}
