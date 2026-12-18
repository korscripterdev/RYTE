// RYTE Setup: the installer UI (also the uninstaller, as "Uninstall RYTE.exe").
//
//   RYTE-Installer.exe --setup <RYTE-Setup.exe> --offset N --size N [--silent]
//   Uninstall RYTE.exe --uninstall [--silent]

#include "Setup.h"
#include "SetupWindow.h"
#include "Strings.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProxyStyle>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleOption>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

// Fusion with RYTE's rounded check boxes and no focus rectangles.
class SetupStyle : public QProxyStyle
{
public:
	SetupStyle()
		: QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
	{
	}

	int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
	{
		if (metric == PM_IndicatorWidth || metric == PM_IndicatorHeight) {
			return 18;
		}
		return QProxyStyle::pixelMetric(metric, option, widget);
	}

	void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
	{
		if (element == PE_FrameFocusRect) {
			return;
		}
		if (element == PE_IndicatorCheckBox) {
			const bool on = option->state & State_On;
			const bool hover = option->state & State_MouseOver;
			const QRectF r = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(QPen(on ? QColor("#d6d6d6") : QColor(hover ? "#4a4a4a" : "#333333"), 1));
			painter->setBrush(on ? QColor("#d6d6d6") : QColor("#121212"));
			painter->drawRoundedRect(r, 5, 5);
			if (on) {
				QPainterPath check;
				check.moveTo(r.left() + r.width() * 0.26, r.top() + r.height() * 0.52);
				check.lineTo(r.left() + r.width() * 0.44, r.top() + r.height() * 0.70);
				check.lineTo(r.left() + r.width() * 0.76, r.top() + r.height() * 0.32);
				painter->setPen(QPen(QColor("#0a0a0a"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				painter->setBrush(Qt::NoBrush);
				painter->drawPath(check);
			}
			painter->restore();
			return;
		}
		QProxyStyle::drawPrimitive(element, option, painter, widget);
	}
};

const char *kStyleSheet = R"(
* { font-family: "SUITE Variable", "Segoe UI"; font-size: 14px; color: #e4e4e4; }
QLabel#Title { font-size: 26px; font-weight: 600; }
QLabel#Heading { font-size: 19px; font-weight: 600; }
QLabel#Muted { color: #7c7c7c; }
QPushButton { background: #161616; border: 1px solid #262626; border-radius: 9px; padding: 9px 20px; min-width: 64px; }
QPushButton:hover { background: #1e1e1e; border-color: #333333; }
QPushButton:pressed { background: #121212; }
QPushButton#Primary { background: #d6d6d6; color: #0a0a0a; border: none; font-weight: 600; padding: 10px 26px; }
QPushButton#Primary:hover { background: #ffffff; }
QPushButton#Danger { background: #c96a6a; color: #0a0a0a; border: none; font-weight: 600; padding: 10px 26px; }
QPushButton#Danger:hover { background: #d98080; }
QPushButton#Close { background: transparent; border: none; border-radius: 7px; padding: 0; min-width: 0; color: #7c7c7c; font-size: 13px; }
QPushButton#Close:hover { background: #2a1414; color: #e4e4e4; }
QLineEdit, QComboBox { background: #121212; border: 1px solid #262626; border-radius: 9px; padding: 8px 12px; selection-background-color: #3a3a3a; }
QLineEdit:focus, QComboBox:focus { border-color: #4a4a4a; }
QComboBox { min-width: 150px; }
QComboBox QAbstractItemView { background: #121212; border: 1px solid #262626; border-radius: 8px; padding: 4px; outline: 0; selection-background-color: #262626; }
QCheckBox { spacing: 12px; }
QWidget#Overlay { background: rgba(0, 0, 0, 170); border-radius: 14px; }
QWidget#Card { background: #121212; border: 1px solid #262626; border-radius: 14px; }
)";

// The uninstaller can't delete itself and the Qt libraries it runs from, so it
// copies what it needs to a temporary folder and continues from there.
bool relaunchFromTemp(const QStringList &args)
{
	const QDir from(QApplication::applicationDirPath());
	const QString temp = QDir::tempPath() + QStringLiteral("/RYTE-Uninstall-%1").arg(QApplication::applicationPid());
	QDir().mkpath(temp + QStringLiteral("/platforms"));
	QDir().mkpath(temp + QStringLiteral("/styles"));
	const QStringList files = { QStringLiteral("Qt6Core.dll"), QStringLiteral("Qt6Gui.dll"), QStringLiteral("Qt6Widgets.dll"),
		QStringLiteral("vcruntime140.dll"), QStringLiteral("vcruntime140_1.dll"), QStringLiteral("msvcp140.dll"),
		QStringLiteral("msvcp140_1.dll"), QStringLiteral("msvcp140_2.dll"), QStringLiteral("platforms/qwindows.dll"),
		QStringLiteral("styles/qmodernwindowsstyle.dll") };
	for (const QString &f : files) {
		if (QFileInfo::exists(from.filePath(f))) {
			QFile::copy(from.filePath(f), temp + QLatin1Char('/') + f);
		}
	}
	const QString exe = temp + QStringLiteral("/RYTE-Uninstall.exe");
	if (!QFile::copy(QApplication::applicationFilePath(), exe)) {
		return false;
	}
	QStringList forwarded = args.mid(1);
	forwarded << QStringLiteral("--from-temp") << QStringLiteral("--target") << QDir::toNativeSeparators(from.absolutePath());
	return QProcess::startDetached(exe, forwarded, temp);
}

// After uninstalling from %TEMP%, remove that folder once this process is gone.
void removeTempCopyLater()
{
	const QString dir = QDir::toNativeSeparators(QApplication::applicationDirPath());
	// cmd.exe has its own quoting rules, so pass the command line as is; run it from
	// the parent folder because a process can't remove its own working directory.
	QProcess cleanup;
	cleanup.setProgram(QStringLiteral("cmd.exe"));
	cleanup.setNativeArguments(QStringLiteral("/c ping 127.0.0.1 -n 3 > nul & rmdir /s /q \"%1\"").arg(dir));
	cleanup.setWorkingDirectory(QDir::tempPath());
	cleanup.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= CREATE_NO_WINDOW; });
	cleanup.startDetached();
}

} // namespace

int main(int argc, char *argv[])
{
	QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
	QApplication app(argc, argv);
	QApplication::setOrganizationName(QStringLiteral("korscripterdev"));
	QApplication::setApplicationName(QStringLiteral("RYTE"));
	QApplication::setStyle(new SetupStyle);
	QFontDatabase::addApplicationFont(QStringLiteral(":/suite-variable.ttf"));
	app.setStyleSheet(QString::fromUtf8(kStyleSheet));

	QCommandLineParser parser;
	const QCommandLineOption setupFile(QStringLiteral("setup"), QString(), QStringLiteral("file"));
	const QCommandLineOption offset(QStringLiteral("offset"), QString(), QStringLiteral("bytes"));
	const QCommandLineOption size(QStringLiteral("size"), QString(), QStringLiteral("bytes"));
	const QCommandLineOption uninstall(QStringLiteral("uninstall"));
	const QCommandLineOption silent(QStringLiteral("silent"));
	const QCommandLineOption fromTemp(QStringLiteral("from-temp"));
	const QCommandLineOption elevated(QStringLiteral("elevated"));
	const QCommandLineOption target(QStringLiteral("target"), QString(), QStringLiteral("dir"));
	const QCommandLineOption lang(QStringLiteral("lang"), QString(), QStringLiteral("code"));
	const QCommandLineOption options(QStringLiteral("options"), QString(), QStringLiteral("flags"));
	parser.addOptions({ setupFile, offset, size, uninstall, silent, fromTemp, elevated, target, lang, options });
	parser.process(app);

	// Language: what the user picked for RYTE, else Windows' language.
	const QString chosen = parser.value(lang);
	const QString saved = QSettings().value(QStringLiteral("ui/language")).toString();
	Strings::setLanguage(!chosen.isEmpty() ? chosen : !saved.isEmpty() ? saved : Strings::systemLanguage());

	Setup setup;
	SetupWindow::Launch launch;
	launch.silent = parser.isSet(silent);
	launch.fromTemp = parser.isSet(fromTemp);
	if (parser.isSet(uninstall)) {
		if (!launch.fromTemp) {
			return relaunchFromTemp(QApplication::arguments()) ? 0 : 1;
		}
		launch.mode = SetupWindow::Mode::Uninstall;
		launch.options.target = parser.value(target);
	} else {
		if (!parser.isSet(setupFile)) {
			return 2; // started directly instead of through RYTE-Setup.exe
		}
		setup.setupFile = parser.value(setupFile);
		setup.appOffset = parser.value(offset).toLongLong();
		setup.appSize = parser.value(size).toLongLong();
		launch.options = Setup::rememberedOptions();
		launch.forwardArgs = { QStringLiteral("--setup"), setup.setupFile, QStringLiteral("--offset"), parser.value(offset),
			QStringLiteral("--size"), parser.value(size) };
		if (parser.isSet(target)) {
			launch.options.target = parser.value(target);
		}
		if (parser.isSet(options)) {
			const QString flags = parser.value(options);
			launch.options.startMenu = flags.contains(QLatin1Char('s'));
			launch.options.desktop = flags.contains(QLatin1Char('d'));
			launch.options.fileTypes = flags.contains(QLatin1Char('f'));
			launch.options.path = flags.contains(QLatin1Char('p'));
		}
		launch.autoStart = parser.isSet(elevated);
	}

	SetupWindow window(&setup, launch);
	window.show();
	const int code = app.exec();
	if (launch.fromTemp) {
		removeTempCopyLater();
	}
	return code;
}
