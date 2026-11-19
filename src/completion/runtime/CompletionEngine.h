#pragma once

#include "completion/project/ProjectIndex.h"
#include "completion/ranking/Ranking.h"
#include "completion/runtime/LruCache.h"
#include "completion/runtime/Performance.h"
#include "completion/synthesis/Synthesis.h"

#include <memory>
#include <optional>

namespace Completion {

// The synchronous core: one request in, ranked candidates out. Thread-safe; the service runs it
// on worker threads, the tests and the C interface call it directly.
class CompletionEngine
{
public:
	enum class Stage : quint8 {
		Quick, // local names and cheap predictors, within the profile's first-pass time
		Full,  // everything: project symbols, synthesis, retrieval
	};

	struct Options {
		bool synthesis = true;
		bool prediction = true;
		bool retrieval = true;
		bool projectSymbols = true;
		double minimumConfidence = 0.5; // ghost text below this is not shown
	};

	CompletionEngine(ProjectIndex *index, LearningStore *learning, AdaptivePerformance *performance);

	void setOptions(const Options &options);
	Options options() const;
	Result complete(const Request &request, Stage stage, const Cancellation &cancel);

	// The declaration under (or right before) the caret with its type resolved: hover information
	// when no language server answers.
	struct Description {
		Symbol symbol;
		QString resolvedType;
	};
	std::optional<Description> describe(const Request &request);

	// Bytes held by the engine's own caches (outlines, results); the index reports its own.
	qint64 cacheBytes() const;
	void clearCaches();

private:
	struct Window {
		int start = 0;
		QString text;
		int position = 0;
		bool whole = true;
	};
	static Window window(const QString &text, int position, const Profile &profile);
	std::shared_ptr<const FileModel> outline(const Request &request, const LanguageRules &rules, const Profile &profile, const Cancellation &cancel);

	ProjectIndex *m_index;
	LearningStore *m_learning;
	AdaptivePerformance *m_performance;
	RuleEngine m_rules;
	mutable QMutex m_optionsMutex;
	Options m_options;
	struct OutlineEntry {
		std::shared_ptr<const FileModel> model;
		int version = 0;
	};
	LruCache<QString, OutlineEntry> m_outlines { 8, 8ll << 20 };
	LruCache<QString, Result> m_results { 128 };
};

} // namespace Completion
