#include "core/Env.h"
#include "core/FileAssociations.h"
#include "core/SingleInstance.h"
#include "extensions/ExtensionManager.h"
#include "core/TestDriver.h"
#ifdef RYTE_HAS_WEBENGINE
#include "web/WebEngine.h"
#endif
#include "core/Fonts.h"
#include "core/I18n.h"
#include "core/Settings.h"
#include "log/LogSetup.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindow.h"
#include "ui/WheelGuard.h"
#include "ui/ImeText.h"
#include "ui/JoinedRowDelegate.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <QProcess>
#include <QFile>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QMenu>
#include <QProxyStyle>

#include <QStyleFactory>
#include <typeinfo>

namespace {

// Makes popups (menus, completion lists, combo drop-downs) frameless and
// translucent so the style sheet's rounded corners render cleanly.
class RyteStyle : public QProxyStyle
{
public:
	RyteStyle()
		: QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
	{
	}

	void polish(QWidget *widget) override
	{
		QProxyStyle::polish(widget);
		if (auto *header = qobject_cast<QHeaderView *>(widget); header && !header->property("ryteRoundedHeader").toBool()) {
			header->setProperty("ryteRoundedHeader", true);
			new RoundedHeaderCorners(header);
		}
		if (auto *view = qobject_cast<QAbstractItemView *>(widget); view && !qobject_cast<QHeaderView *>(view)) {
			auto *delegate = view->itemDelegate();
			if (delegate && typeid(*delegate) == typeid(QStyledItemDelegate)) {
				view->setItemDelegate(new JoinedRowDelegate(view));
				if (auto *tree = qobject_cast<QTreeView *>(view); tree && tree->header()->count() > 1) {
					tree->setProperty("ryteJoinedRows", true);
					// Re-evaluate the selector once; suppress Qt's separate decoration-area selection.
					QTimer::singleShot(0, tree, [tree] {
						tree->style()->unpolish(tree);
						tree->style()->polish(tree);
						tree->viewport()->update();
					});
				}
			}
		}
		const bool popup = qobject_cast<QMenu *>(widget)
			|| (widget->isWindow() && widget->windowFlags().testFlag(Qt::Popup) && widget->inherits("QComboBoxPrivateContainer"));
		if (popup) {
			widget->setAttribute(Qt::WA_TranslucentBackground);
			widget->setWindowFlag(Qt::FramelessWindowHint);
			widget->setWindowFlag(Qt::NoDropShadowWindowHint);
		}
	}

	int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const override
	{
		if (hint == QStyle::SH_Menu_Scrollable) {
			return 1; // a menu taller than the screen scrolls instead of splitting into columns
		}
		if (hint == QStyle::SH_ComboBox_Popup) {
			return 0;
		}
		return QProxyStyle::styleHint(hint, option, widget, returnData);
	}
};

} // namespace

// window.zoomLevel must be applied before QApplication exists, so read it straight from settings.json.
static void applyZoomBeforeStartup()
{
	QCoreApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	QCoreApplication::setApplicationName(QStringLiteral("RYTE"));
	QFile f(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/settings.json"));
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const double zoom = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("window.zoomLevel")).toDouble(1.0);
	if (zoom > 0.4 && zoom < 3.1 && qAbs(zoom - 1.0) > 0.001 && qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR")) {
		qputenv("QT_SCALE_FACTOR", QByteArray::number(zoom));
	}
}


int main(int argc, char *argv[])
{
	const bool testRun = TestDriver::enabledEarly();
	applyZoomBeforeStartup();
#ifdef RYTE_HAS_WEBENGINE
	RyteWeb::registerSchemes();
	// The browser tab hosts a native web view; keep the widgets around it non-native.
	QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
	QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#endif
	QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("RYTE"));
	QApplication::setApplicationDisplayName(QStringLiteral("RYTE"));
	QApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	QApplication::setOrganizationDomain(QStringLiteral("github.com/korscripterdev"));
	QApplication::setApplicationVersion(QStringLiteral(RYTE_VERSION));
#ifndef Q_OS_MACOS
	// The bare logo (title bars, Windows taskbar, Linux docks). On macOS this would
	// also replace the Dock icon, which keeps the bundle's rounded icon (ryte.icns).
	QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));
#endif
	QApplication::setStyle(new RyteStyle);
	Fonts::registerBundled();
	Settings::load();
	I18n::install(app);
	app.installEventFilter(new WheelGuard(&app));
	app.installEventFilter(new ImeText(&app));

	Env::initialize();
	RYTE_THEME.loadInitialTheme();
	// Extensions' themes, languages, snippets and settings, before any window exists.
	ExtensionManager::instance().initialize();

	QCommandLineParser parser;
	parser.setApplicationDescription(QCoreApplication::translate("main", "RYTE code editor by korscripterdev"));
	parser.addHelpOption();
	parser.addVersionOption();
	parser.addPositionalArgument(QStringLiteral("paths"), QCoreApplication::translate("main", "Files or folders to open"), QStringLiteral("[paths...]"));
	const QCommandLineOption registerTypes(QStringLiteral("register-file-types"),
		QCoreApplication::translate("main", "Let RYTE open these file types (comma separated, or \"common\"), then exit"), QStringLiteral("extensions"));
	const QCommandLineOption unregisterTypes(QStringLiteral("unregister-file-types"),
		QCoreApplication::translate("main", "Remove every file type RYTE registered, then exit"));
	const QCommandLineOption newWindow(QStringLiteral("new-window"), QCoreApplication::translate("main", "Open a new window instead of using the running one"));
	parser.addOption(registerTypes);
	parser.addOption(unregisterTypes);
	parser.addOption(newWindow);
	const QCommandLineOption studioOption(QStringLiteral("studio"), QCoreApplication::translate("main", "Start in a Studio: code, dev, designer or hack"), QStringLiteral("studio"));
	parser.addOption(studioOption);
	const QCommandLineOption installExtension(QStringLiteral("install-extension"),
		QCoreApplication::translate("main", "Install an extension (.rytex / .vsix file or folder), then exit"), QStringLiteral("file"));
	const QCommandLineOption uninstallExtension(QStringLiteral("uninstall-extension"),
		QCoreApplication::translate("main", "Uninstall an extension by its id (publisher.name), then exit"), QStringLiteral("id"));
	const QCommandLineOption listExtensions(QStringLiteral("list-extensions"), QCoreApplication::translate("main", "List the installed extensions, then exit"));
	parser.addOption(installExtension);
	parser.addOption(uninstallExtension);
	parser.addOption(listExtensions);
	parser.process(app);

	// Installers and scripts can set up "Open with RYTE" without showing the window.
	// Extension management from scripts, like VS Code's code --install-extension.
	if (parser.isSet(installExtension) || parser.isSet(uninstallExtension) || parser.isSet(listExtensions)) {
		auto &extensions = ExtensionManager::instance();
		int result = 0;
		for (const QString &file : parser.values(installExtension)) {
			QString id;
			QString error;
			if (extensions.install(QFileInfo(file).absoluteFilePath(), &id, &error)) {
				fprintf(stdout, "%s\n", qPrintable(QCoreApplication::translate("main", "Installed %1").arg(id)));
			} else {
				fprintf(stderr, "%s\n", qPrintable(error));
				result = 1;
			}
		}
		for (const QString &id : parser.values(uninstallExtension)) {
			QString error;
			if (extensions.uninstall(id.toLower(), &error)) {
				fprintf(stdout, "%s\n", qPrintable(QCoreApplication::translate("main", "Uninstalled %1").arg(id)));
			} else {
				fprintf(stderr, "%s\n", qPrintable(error.isEmpty() ? QCoreApplication::translate("main", "%1 is not installed").arg(id) : error));
				result = 1;
			}
		}
		if (parser.isSet(listExtensions)) {
			for (const ExtensionInfo &e : extensions.extensions()) {
				fprintf(stdout, "%s@%s%s\n", qPrintable(e.manifest.id), qPrintable(e.manifest.version), e.enabled ? "" : " (disabled)");
			}
		}
		fflush(stdout);
		return result;
	}
	if (parser.isSet(unregisterTypes)) {
		FileAssociations::unregisterAll();
		return 0;
	}
	if (parser.isSet(registerTypes)) {
		const QString value = parser.value(registerTypes);
		const QStringList exts = value == QLatin1String("common") ? FileAssociations::commonExtensions() : value.split(QLatin1Char(','), Qt::SkipEmptyParts);
		return FileAssociations::apply(exts, true) ? 0 : 1;
	}

	QStringList paths;
	for (const QString &p : parser.positionalArguments()) {
		// Web addresses open in the built-in browser; everything else is a path.
		const bool web = p.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) || p.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
		paths << (web ? p : QFileInfo(p).absoluteFilePath());
	}
	// A second launch (e.g. a file double-clicked in File Explorer) goes to the running window.
	const bool single = Settings::boolValue("window.singleInstance") && !parser.isSet(newWindow) && !testRun;
	if (single && SingleInstance::forward(paths)) {
		return 0;
	}
	// The Log Center: log files, crash reports and Qt's own messages (docs/LOGGING.md).
	Log::Setup::start();

	MainWindow window;
	SingleInstance::Server server;
	if (single) {
		server.listen();
		QObject::connect(&server, &SingleInstance::Server::pathsReceived, &window, &MainWindow::openPaths);
	}
	// macOS delivers files opened from Finder as events.
	struct FileOpenFilter : QObject {
		MainWindow *window;
		bool eventFilter(QObject *o, QEvent *e) override
		{
			if (e->type() == QEvent::FileOpen) {
				window->openPaths({ static_cast<QFileOpenEvent *>(e)->file() });
				return true;
			}
			return QObject::eventFilter(o, e);
		}
	} fileOpenFilter;
	fileOpenFilter.window = &window;
	app.installEventFilter(&fileOpenFilter);

	if (const QString studio = parser.value(studioOption); studio == QLatin1String("dev") || studio == QLatin1String("designer") || studio == QLatin1String("hack") || studio == QLatin1String("code")) {
		window.switchStudio(studio);
	}
#ifdef Q_OS_MACOS
	// Right-click on the Dock icon: a new, independent window.
	QMenu dockMenu;
	dockMenu.addAction(QCoreApplication::translate("main", "New Window"), [] {
		QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--new-window") });
	});
	dockMenu.setAsDockMenu();
#endif
	if (testRun) {
		if (paths.isEmpty()) {
			window.restoreSession();
		} else {
			window.openPaths(paths);
		}
		window.ensureWelcome();
		window.show();
	} else {
		// Show the window immediately, then restore the session/files on the first event loop tick.
		window.show();
		QTimer::singleShot(0, &window, [&window, paths] {
			if (paths.isEmpty()) {
				window.restoreSession();
			} else {
				window.openPaths(paths);
			}
			window.ensureWelcome();
		});
	}
	// Extension code starts once the window is up.
	QTimer::singleShot(0, &window, [] { ExtensionManager::instance().startup(); });
	if (testRun) {
		TestDriver::start(&window);
	} else {
		QTimer::singleShot(0, &window, &MainWindow::maybeRunFirstLaunchSetup);
	}
	const int code = app.exec();
	ExtensionManager::instance().shutdown();
	Log::Setup::shutdown(true);
	return code;
}
