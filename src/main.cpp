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
#include "theme/ThemeManager.h"
#include "ui/MainWindow.h"
#include "ui/WheelGuard.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QMenu>
#include <QProxyStyle>
#include <QStyleFactory>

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
		if (hint == QStyle::SH_Menu_Scrollable || hint == QStyle::SH_ComboBox_Popup) {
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

// TEMP-DIAG: prints the main thread's stack when shutdown hangs (test runs only).
#ifdef Q_OS_WIN
#include <windows.h>
#include <thread>
static void diagWatchdog()
{
	HANDLE thread = OpenThread(THREAD_ALL_ACCESS, FALSE, GetCurrentThreadId());
	std::thread([thread] {
		HANDLE out = CreateFileW(L"C:\\Users\\kwond\\AppData\\Local\\Temp\\ryte_diag.txt", GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
		const auto put = [out](const char *text) {
			DWORD written = 0;
			WriteFile(out, text, DWORD(strlen(text)), &written, nullptr);
		};
		put("started\n");
		Sleep(6000);
		static unsigned long long words[6000];
		SuspendThread(thread);
		CONTEXT ctx {};
		ctx.ContextFlags = CONTEXT_FULL;
		GetThreadContext(thread, &ctx);
		MEMORY_BASIC_INFORMATION mbi {};
		VirtualQuery(reinterpret_cast<void *>(ctx.Rsp), &mbi, sizeof(mbi));
		const unsigned long long top = reinterpret_cast<unsigned long long>(mbi.BaseAddress) + mbi.RegionSize;
		const size_t n = size_t(qMin<unsigned long long>((top - ctx.Rsp) / 8, 6000));
		memcpy(words, reinterpret_cast<void *>(ctx.Rsp), n * 8);
		const unsigned long long rip = ctx.Rip;
		ResumeThread(thread);
		char line[64];
		snprintf(line, sizeof(line), "rip %llx\n", rip);
		put(line);
		for (size_t i = 0; i < n; ++i) {
			snprintf(line, sizeof(line), "  %llx\n", words[i]);
			put(line);
		}
		CloseHandle(out);
	}).detach();
}
#endif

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
	struct DiagGuard { const char *what; ~DiagGuard() { fprintf(stderr, "[diag] %s\n", what); fflush(stderr); } };
	DiagGuard appGuard { "app destroyed" };
	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("RYTE"));
	QApplication::setApplicationDisplayName(QStringLiteral("RYTE"));
	QApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	QApplication::setOrganizationDomain(QStringLiteral("github.com/korscripterdev"));
	QApplication::setApplicationVersion(QStringLiteral(RYTE_VERSION));
	QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));
	QApplication::setStyle(new RyteStyle);
	Fonts::registerBundled();
	Settings::load();
	I18n::install(app);
	app.installEventFilter(new WheelGuard(&app));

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
	parser.process(app);

	// Installers and scripts can set up "Open with RYTE" without showing the window.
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

	DiagGuard windowGuard { "window destroyed" };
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

	if (paths.isEmpty()) {
		window.restoreSession();
	} else {
		window.openPaths(paths);
	}
	window.ensureWelcome();
	window.show();
	// Extension code starts once the window is up.
	QTimer::singleShot(0, &window, [] { ExtensionManager::instance().startup(); });
	if (testRun) {
		TestDriver::start(&window);
	}
	const int code = app.exec();
	fprintf(stderr, "[diag] exec returned\n");
	ExtensionManager::instance().shutdown();
	fprintf(stderr, "[diag] shutdown done\n");
#ifdef Q_OS_WIN
	diagWatchdog();
#endif
	return code;
}
