#include "editor/CompletionBridge.h"

#include "core/Settings.h"

#include <QCoreApplication>
#include <QStandardPaths>

namespace CompletionBridge {

namespace {

Completion::CompletionService::Settings fromSettings()
{
	Completion::CompletionService::Settings s;
	s.enabled = Settings::boolValue("completion.engine.enabled");
	const QString perf = Settings::stringValue("completion.engine.performance");
	s.performance = perf == QLatin1String("eco") ? Completion::AdaptivePerformance::Mode::Eco
		: perf == QLatin1String("balanced")	   ? Completion::AdaptivePerformance::Mode::Balanced
		: perf == QLatin1String("full")		   ? Completion::AdaptivePerformance::Mode::Full
											   : Completion::AdaptivePerformance::Mode::Auto;
	s.learning = Settings::boolValue("completion.engine.learning");
	s.projectIndex = Settings::boolValue("completion.engine.projectIndex");
	s.excludes = Settings::listValue("completion.engine.exclude");
	s.minimumConfidence = qBound(0.1, Settings::doubleValue("completion.engine.minimumConfidence"), 0.99);
	s.synthesis = Settings::boolValue("completion.engine.synthesis");
	s.prediction = Settings::boolValue("completion.engine.prediction");
	s.retrieval = Settings::boolValue("completion.engine.retrieval");
	s.dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	s.cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/completion");
	return s;
}

} // namespace

Completion::CompletionService &service()
{
	static Completion::CompletionService *instance = [] {
		auto *s = new Completion::CompletionService(qApp);
		s->configure(fromSettings());
		QObject::connect(Settings::notifier(), &Settings::Notifier::changed, s, [s](const QString &key) {
			if (key.startsWith(QLatin1String("completion.engine."))) {
				s->configure(fromSettings());
			}
		});
		return s;
	}();
	return *instance;
}

bool enabledFor(const QString &languageId)
{
	return Settings::boolValue("completion.engine.enabled") && Completion::rulesFor(languageId).id != QLatin1String("other");
}

bool listEnabled()
{
	return Settings::boolValue("completion.engine.list");
}

bool inlineEnabled()
{
	return Settings::boolValue("completion.engine.inline");
}

void setProjectRoot(const QString &root)
{
	service().setProjectRoot(root);
}

void fileSaved(const QString &path, const QString &text)
{
	if (!Completion::languageForFile(path).isEmpty()) {
		service().documentSaved(path, text);
	}
}

void clearLearning()
{
	service().clearLearning();
}

QString statusText()
{
	const Completion::CompletionService::Status s = service().status();
	return QCoreApplication::translate("CompletionBridge", "Completion engine: %1 profile · %2 files, %3 symbols indexed%4 · %5 MB · first results P95 %6 ms · full P95 %7 ms")
		.arg(s.profile)
		.arg(s.index.files)
		.arg(s.index.symbols)
		.arg(s.indexing ? QCoreApplication::translate("CompletionBridge", " (indexing…)") : QString())
		.arg(double(s.memoryBytes) / (1024.0 * 1024.0), 0, 'f', 1)
		.arg(s.first.p95)
		.arg(s.full.p95);
}

} // namespace CompletionBridge
