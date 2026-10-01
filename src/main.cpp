#include "core/Env.h"
#include "core/I18n.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindow.h"
#include "ui/WheelGuard.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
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

int main(int argc, char *argv[])
{
	applyZoomBeforeStartup();
	QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
	QApplication app(argc, argv);
	QApplication::setApplicationName(QStringLiteral("RYTE"));
	QApplication::setApplicationDisplayName(QStringLiteral("RYTE"));
	QApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	QApplication::setOrganizationDomain(QStringLiteral("github.com/korscripterdev"));
	QApplication::setApplicationVersion(QStringLiteral(RYTE_VERSION));
	QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app-256.png")));
	QApplication::setStyle(new RyteStyle);
	Settings::load();
	I18n::install(app);
	app.installEventFilter(new WheelGuard(&app));

	Env::initialize();
	RYTE_THEME.loadInitialTheme();

	QCommandLineParser parser;
	parser.setApplicationDescription(QCoreApplication::translate("main", "RYTE code editor by korscripterdev"));
	parser.addHelpOption();
	parser.addVersionOption();
	parser.addPositionalArgument(QStringLiteral("paths"), QCoreApplication::translate("main", "Files or folders to open"), QStringLiteral("[paths...]"));
	parser.process(app);

	MainWindow window;
	const QStringList paths = parser.positionalArguments();
	if (paths.isEmpty()) {
		window.restoreSession();
	} else {
		bool openedFolder = false;
		for (const QString &p : paths) {
			const QFileInfo fi(p);
			if (fi.isDir() && !openedFolder) {
				window.openFolder(fi.absoluteFilePath());
				openedFolder = true;
			} else if (fi.isFile()) {
				window.openFile(fi.absoluteFilePath());
			}
		}
	}
	window.ensureWelcome();
	window.show();
	return app.exec();
}
