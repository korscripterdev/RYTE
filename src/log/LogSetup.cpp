#include "log/LogSetup.h"

#include "core/Settings.h"
#include "log/CrashHandler.h"
#include "log/Log.h"
#include "log/LogDiagnostics.h"
#include "log/LogQtBridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QSysInfo>
#include <QTimer>

#include <algorithm>

namespace Log::Setup {

namespace {

Diagnostics::Sampler *g_sampler = nullptr;
std::function<bool()> g_consentPrompt;
bool g_asking = false;

const QString kConsentKey = QStringLiteral("logging.privateConsent");

Level levelSetting(const QString &value, Level fallback)
{
	Level l = fallback;
	return levelFromName(value, &l) ? l : fallback;
}

QHash<QString, int> levelMap(const QJsonValue &value)
{
	QHash<QString, int> out;
	const QJsonObject o = value.toObject();
	for (auto it = o.begin(); it != o.end(); ++it) {
		Level l;
		if (levelFromName(it.value().isDouble() ? QString::number(it.value().toInt()) : it.value().toString(), &l)) out.insert(it.key(), int(l));
	}
	return out;
}

QStringList homeFolders()
{
	QStringList homes { QDir::homePath(), QDir::toNativeSeparators(QDir::homePath()) };
	std::sort(homes.begin(), homes.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
	homes.removeDuplicates();
	return homes;
}

QString userName()
{
	QString name = qEnvironmentVariable("USERNAME");
	if (name.isEmpty()) name = qEnvironmentVariable("USER");
	if (name.isEmpty()) name = QDir::home().dirName();
	return name;
}

void apply()
{
	Engine::instance().configure(configFromSettings());
	if (g_sampler) g_sampler->setEnabled(Settings::boolValue("logging.detailedDiagnostics"));
}

void settingChanged(const QString &key)
{
	// Which setting, never its value (some hold paths, addresses or tokens).
	Log::write(Level::Info, QStringLiteral("Configuration"), QStringLiteral("Setting changed: %1").arg(key),
		{ QStringLiteral("core"), QJsonObject { { QStringLiteral("key"), key } } });
	if (!key.startsWith(QLatin1String("logging."))) return;
	if (key == QLatin1String("logging.privateLog") && Settings::boolValue("logging.privateLog") && !privateConsented() && !g_asking) {
		// Turned on in the Settings editor: ask now, on the next turn of the event loop.
		g_asking = true;
		QTimer::singleShot(0, [] {
			const bool agreed = g_consentPrompt && g_consentPrompt();
			g_asking = false;
			if (agreed) {
				setPrivateConsent(true);
				apply();
			} else {
				Settings::setValue(QStringLiteral("logging.privateLog"), false);
			}
		});
		return;
	}
	apply();
}

} // namespace

bool privateConsented()
{
	return Settings::rawValue(kConsentKey).toBool();
}

void setPrivateConsent(bool given)
{
	Settings::setRawValue(kConsentKey, given);
}

void setConsentPrompt(const std::function<bool()> &prompt)
{
	g_consentPrompt = prompt;
	// Turned on before there was anyone to ask (settings.json edited by hand): ask now.
	if (prompt && Settings::boolValue("logging.privateLog") && !privateConsented()) settingChanged(QStringLiteral("logging.privateLog"));
}

EngineConfig configFromSettings()
{
	EngineConfig c;
	c.files = Settings::boolValue("logging.files");
	c.level = levelSetting(Settings::stringValue("logging.level"), Level::Info);
	c.moduleLevels = levelMap(Settings::rawValue(QStringLiteral("logging.moduleLevels")));
	c.categoryLevels = levelMap(Settings::rawValue(QStringLiteral("logging.categoryLevels")));
	c.disabledCategories = Settings::listValue("logging.disabledCategories");
	c.queueSize = Settings::intValue("logging.queueSize");
	c.memoryEvents = Settings::intValue("logging.memoryEvents");
	c.flushIntervalMs = Settings::intValue("logging.flushIntervalMs");
	c.echoStderr = Settings::boolValue("logging.stderr") || qEnvironmentVariableIsSet("RYTE_LOG_STDERR");
	c.detailed = Settings::boolValue("logging.detailedDiagnostics");
	LogStorage::Options &s = c.storage;
	s.root = Settings::stringValue("logging.folder").trimmed();
	if (qEnvironmentVariableIsSet("RYTE_LOG_DIR")) s.root = qEnvironmentVariable("RYTE_LOG_DIR");
	// The private log needs consent (asked when it is turned on; see settingChanged).
	s.privateLog = Settings::boolValue("logging.privateLog") && privateConsented();
	s.generalLog = Settings::boolValue("logging.generalLog");
	const QString format = Settings::stringValue("logging.format");
	s.text = format != QLatin1String("jsonl");
	s.json = format != QLatin1String("text");
	s.categoryFiles = Settings::boolValue("logging.categoryFiles");
	s.projectFiles = Settings::boolValue("logging.projectFiles");
	s.maxFileBytes = qint64(Settings::intValue("logging.maxFileSizeMB")) * 1024 * 1024;
	s.maxTotalBytes = qint64(Settings::intValue("logging.maxTotalSizeMB")) * 1024 * 1024;
	s.retentionDays = Settings::intValue("logging.retentionDays");
	s.compress = Settings::boolValue("logging.compress");
	s.autoClean = Settings::boolValue("logging.autoClean");
	s.timestampFormat = Settings::stringValue("logging.timestampFormat");
	c.rules.userName = userName();
	c.rules.homeFolders = homeFolders();
	c.rules.extraPatterns = Settings::listValue("logging.redaction");
	return c;
}

void start()
{
	Engine &engine = Engine::instance();
	QString error;
	engine.start(configFromSettings(), &error);
	CrashHandler::install(engine.root(), engine.session());
	QtBridge::install();
	QObject::connect(Settings::notifier(), &Settings::Notifier::changed, Settings::notifier(), &settingChanged);
	g_sampler = new Diagnostics::Sampler(Settings::notifier());
	g_sampler->setEnabled(Settings::boolValue("logging.detailedDiagnostics"));

	const QJsonObject sys = Diagnostics::system();
	Log::write(Level::Info, QStringLiteral("Startup"),
		QStringLiteral("RYTE %1 started on %2 (%3)").arg(QCoreApplication::applicationVersion(), sys.value(QStringLiteral("os")).toString(), sys.value(QStringLiteral("cpuArchitecture")).toString()),
		{ QStringLiteral("app"), sys });
	if (!error.isEmpty()) Log::write(Level::Error, QStringLiteral("Logging"), QStringLiteral("Log files could not be opened: %1").arg(error), { QStringLiteral("log") });
	const QStringList unclean = engine.uncleanSessions();
	if (!unclean.isEmpty()) {
		const QStringList reports = CrashHandler::reportUnclean(engine.root(), unclean);
		Log::write(Level::Warning, QStringLiteral("Recovery"), QStringLiteral("%1 earlier session(s) ended without quitting").arg(unclean.size()),
			{ QStringLiteral("log"), QJsonObject { { "sessions", QJsonArray::fromStringList(unclean) }, { "reports", QJsonArray::fromStringList(reports) } } });
	}
}

void shutdown(bool cleanExit)
{
	Engine &engine = Engine::instance();
	if (!engine.running()) return;
	const EngineStats s = engine.stats();
	Log::write(Level::Info, QStringLiteral("Shutdown"), QStringLiteral("RYTE is quitting"),
		{ QStringLiteral("app"), QJsonObject { { "events", double(s.submitted) }, { "dropped", double(s.dropped) } } });
	QtBridge::uninstall();
	engine.stop(cleanExit);
	CrashHandler::uninstall();
}

} // namespace Log::Setup
