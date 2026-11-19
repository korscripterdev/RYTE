#include "completion/integration/ryte_completion_c.h"
#include "completion/runtime/CompletionEngine.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdlib>
#include <cstring>

using namespace Completion;

struct ryte_completion {
	ProjectIndex index;
	LearningStore learning;
	AdaptivePerformance performance;
	CompletionEngine engine { &index, &learning, &performance };
	QString dataDir;
	QString cacheDir;
	QStringList excludes;
	bool projectIndex = true;
};

namespace {

QJsonObject parse(const char *json)
{
	return json ? QJsonDocument::fromJson(QByteArray(json)).object() : QJsonObject();
}

char *copy(const QByteArray &bytes)
{
	char *out = static_cast<char *>(std::malloc(size_t(bytes.size()) + 1));
	if (out) {
		std::memcpy(out, bytes.constData(), size_t(bytes.size()));
		out[bytes.size()] = '\0';
	}
	return out;
}

Request requestFrom(const QJsonObject &o)
{
	Request r;
	r.languageId = o.value(QStringLiteral("language")).toString();
	r.filePath = o.value(QStringLiteral("file")).toString();
	r.text = o.value(QStringLiteral("text")).toString();
	r.position = qBound(0, o.value(QStringLiteral("position")).toInt(), int(r.text.size()));
	r.version = o.value(QStringLiteral("version")).toInt();
	r.mode = o.value(QStringLiteral("mode")).toString() == QLatin1String("inline") ? Mode::Inline : Mode::List;
	r.explicitRequest = o.value(QStringLiteral("explicit")).toBool();
	r.maxLines = o.value(QStringLiteral("maxLines")).toInt(8);
	r.budgetMs = o.value(QStringLiteral("budgetMs")).toInt(1000);
	r.indentUnit = o.value(QStringLiteral("indent")).toString(QStringLiteral("    "));
	return r;
}

QJsonObject toJson(const Candidate &c)
{
	return QJsonObject { { QStringLiteral("label"), c.label }, { QStringLiteral("insert"), c.insertText }, { QStringLiteral("replaceBefore"), c.replaceBefore },
		{ QStringLiteral("caretOffset"), c.caretOffset }, { QStringLiteral("detail"), c.detail }, { QStringLiteral("documentation"), c.documentation },
		{ QStringLiteral("kind"), kindName(c.kind) }, { QStringLiteral("origin"), originName(c.origin) }, { QStringLiteral("rule"), c.rule },
		{ QStringLiteral("confidence"), c.confidence }, { QStringLiteral("context"), c.context } };
}

Candidate candidateFrom(const QJsonObject &o)
{
	Candidate c;
	c.label = o.value(QStringLiteral("label")).toString();
	c.insertText = o.value(QStringLiteral("insert")).toString();
	c.rule = o.value(QStringLiteral("rule")).toString();
	c.context = o.value(QStringLiteral("context")).toString();
	const QString origin = o.value(QStringLiteral("origin")).toString();
	for (int i = 0; i <= int(Origin::Ai); ++i) {
		if (originName(Origin(i)) == origin) {
			c.origin = Origin(i);
		}
	}
	return c;
}

} // namespace

extern "C" {

ryte_completion *ryte_completion_create(const char *options_json)
{
	auto *e = new ryte_completion;
	const QJsonObject o = parse(options_json);
	const QString perf = o.value(QStringLiteral("performance")).toString(QStringLiteral("auto"));
	e->performance.setMode(perf == QLatin1String("eco") ? AdaptivePerformance::Mode::Eco
			: perf == QLatin1String("balanced")			? AdaptivePerformance::Mode::Balanced
			: perf == QLatin1String("full")				? AdaptivePerformance::Mode::Full
														: AdaptivePerformance::Mode::Auto);
	e->learning.setEnabled(o.value(QStringLiteral("learning")).toBool(true));
	e->projectIndex = o.value(QStringLiteral("projectIndex")).toBool(true);
	for (const QJsonValue &v : o.value(QStringLiteral("excludes")).toArray()) {
		e->excludes << v.toString();
	}
	e->dataDir = o.value(QStringLiteral("dataDir")).toString();
	e->cacheDir = o.value(QStringLiteral("cacheDir")).toString();
	CompletionEngine::Options options;
	options.minimumConfidence = o.value(QStringLiteral("minimumConfidence")).toDouble(0.5);
	options.projectSymbols = e->projectIndex;
	e->engine.setOptions(options);
	if (!e->dataDir.isEmpty()) {
		e->learning.load(QDir(e->dataDir).filePath(QStringLiteral("completion-learning.json")));
	}
	return e;
}

void ryte_completion_destroy(ryte_completion *engine)
{
	if (!engine) {
		return;
	}
	if (!engine->dataDir.isEmpty() && engine->learning.enabled()) {
		engine->learning.save(QDir(engine->dataDir).filePath(QStringLiteral("completion-learning.json")));
	}
	engine->index.saveCache();
	delete engine;
}

int ryte_completion_set_project(ryte_completion *engine, const char *root, int budget_ms)
{
	if (!engine || !root || !engine->projectIndex) {
		return 0;
	}
	const Profile profile = engine->performance.current();
	ProjectIndex::Options options;
	options.root = QString::fromUtf8(root);
	options.excludes = engine->excludes;
	options.maxFiles = profile.projectFiles;
	options.memoryBudget = profile.indexMemory;
	options.retrievalLines = profile.retrieval;
	if (!engine->cacheDir.isEmpty()) {
		options.cacheFile = QDir(engine->cacheDir).filePath(QStringLiteral("completion-index-terminal.bin"));
	}
	engine->index.setOptions(options);
	engine->index.loadCache();
	const Cancellation cancel(budget_ms > 0 ? budget_ms : 24 * 3600 * 1000);
	const int parsed = engine->index.scan(cancel);
	engine->index.saveCache();
	return parsed;
}

char *ryte_completion_complete(ryte_completion *engine, const char *request_json)
{
	if (!engine) {
		return copy("{}");
	}
	const Request request = requestFrom(parse(request_json));
	const Cancellation cancel(qMin(request.budgetMs, engine->performance.current().budgetMs));
	const Result r = engine->engine.complete(request, CompletionEngine::Stage::Full, cancel);
	engine->performance.record(r.elapsedMs);
	QJsonArray candidates;
	for (const Candidate &c : r.candidates) {
		candidates << toJson(c);
	}
	const QJsonObject out { { QStringLiteral("version"), r.version }, { QStringLiteral("elapsedMs"), double(r.elapsedMs) },
		{ QStringLiteral("profile"), r.profile }, { QStringLiteral("timedOut"), r.timedOut }, { QStringLiteral("candidates"), candidates } };
	return copy(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

char *ryte_completion_describe(ryte_completion *engine, const char *request_json)
{
	if (!engine) {
		return copy("null");
	}
	const auto d = engine->engine.describe(requestFrom(parse(request_json)));
	if (!d) {
		return copy("null");
	}
	const QJsonObject out { { QStringLiteral("name"), d->symbol.name }, { QStringLiteral("kind"), kindName(d->symbol.kind) },
		{ QStringLiteral("type"), d->resolvedType }, { QStringLiteral("signature"), d->symbol.signature }, { QStringLiteral("documentation"), d->symbol.doc } };
	return copy(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

void ryte_completion_feedback(ryte_completion *engine, const char *feedback_json)
{
	if (!engine) {
		return;
	}
	const QJsonObject o = parse(feedback_json);
	const Candidate c = candidateFrom(o.value(QStringLiteral("candidate")).toObject());
	const QString language = o.value(QStringLiteral("language")).toString();
	if (o.value(QStringLiteral("accepted")).toBool()) {
		engine->learning.accepted(language, c.context, c);
	} else {
		engine->learning.rejected(language, c.context, c);
	}
}

void ryte_completion_file_saved(ryte_completion *engine, const char *path, const char *text)
{
	if (engine && path && text && engine->projectIndex) {
		engine->index.updateFile(QString::fromUtf8(path), QString::fromUtf8(text));
	}
}

void ryte_completion_free(char *text)
{
	std::free(text);
}

int ryte_completion_api_version(void)
{
	return 1;
}

} // extern "C"
