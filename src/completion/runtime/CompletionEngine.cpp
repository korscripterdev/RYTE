#include "completion/runtime/CompletionEngine.h"
#include "completion/prediction/Prediction.h"
#include "completion/runtime/Sources.h"

#include <QElapsedTimer>

namespace Completion {

CompletionEngine::CompletionEngine(ProjectIndex *index, LearningStore *learning, AdaptivePerformance *performance)
	: m_index(index)
	, m_learning(learning)
	, m_performance(performance)
{
}

void CompletionEngine::setOptions(const Options &options)
{
	QMutexLocker lock(&m_optionsMutex);
	m_options = options;
	m_results.clear();
}

CompletionEngine::Options CompletionEngine::options() const
{
	QMutexLocker lock(&m_optionsMutex);
	return m_options;
}

qint64 CompletionEngine::cacheBytes() const
{
	return m_outlines.cost() + 2048ll * m_results.size();
}

void CompletionEngine::clearCaches()
{
	m_outlines.clear();
	m_results.clear();
}

CompletionEngine::Window CompletionEngine::window(const QString &text, int position, const Profile &profile)
{
	Window w;
	position = qBound(0, position, int(text.size()));
	int a = qMax(0, position - profile.windowBefore);
	int b = qMin(int(text.size()), position + profile.windowAfter);
	if (a > 0) {
		// Start at a line that begins at the top level so scopes are read correctly.
		int k = a;
		const int limit = qMax(0, a - 20000);
		while (k > limit) {
			const int nl = int(text.lastIndexOf(QLatin1Char('\n'), k - 1));
			if (nl < 0) {
				k = 0;
				break;
			}
			k = nl;
			if (nl + 1 < text.size() && !text.at(nl + 1).isSpace() && text.at(nl + 1) != QLatin1Char('}')) {
				break;
			}
		}
		a = k > 0 ? k + 1 : 0;
	}
	if (b < text.size()) {
		const int nl = int(text.indexOf(QLatin1Char('\n'), b));
		b = nl < 0 ? int(text.size()) : nl;
	}
	w.start = a;
	w.whole = a == 0 && b == text.size();
	w.text = w.whole ? text : text.mid(a, b - a);
	w.position = position - a;
	return w;
}

std::shared_ptr<const FileModel> CompletionEngine::outline(const Request &request, const LanguageRules &rules, const Profile &profile, const Cancellation &cancel)
{
	if (request.text.size() > profile.outlineChars || request.filePath.isEmpty()) {
		return nullptr;
	}
	if (const auto cached = m_outlines.get(request.filePath)) {
		// Declarations far from the caret rarely change while typing: a slightly old outline is fine.
		if (request.version - cached->version < 400) {
			return cached->model;
		}
	}
	const Lexer lexer(rules);
	const QList<Token> tokens = lexer.tokenize(request.text);
	if (cancel.stop()) {
		return nullptr;
	}
	auto model = std::make_shared<const FileModel>(outlineOf(DeclParser(rules).parse(request.text, tokens, &cancel)));
	m_outlines.put(request.filePath, OutlineEntry { model, request.version }, estimateBytes(*model));
	return model;
}

Result CompletionEngine::complete(const Request &request, Stage stage, const Cancellation &cancel)
{
	QElapsedTimer timer;
	timer.start();
	const Profile profile = m_performance ? m_performance->current() : Profile::forLevel(Profile::Balanced);
	const Options options = this->options();
	Result result;
	result.version = request.version;
	result.position = request.position;
	result.partial = stage == Stage::Quick;
	result.profile = profile.name();
	const QString cacheKey = request.filePath + QLatin1Char('\n') + QString::number(request.version) + QLatin1Char('\n') + QString::number(request.position)
		+ QLatin1Char('\n') + QString::number(int(request.mode)) + QString::number(int(stage)) + QString::number(request.explicitRequest);
	if (!request.filePath.isEmpty()) {
		if (const auto cached = m_results.get(cacheKey)) {
			return *cached;
		}
	}
	const LanguageRules &rules = rulesFor(request.languageId);
	const Window win = window(request.text, request.position, profile);
	Request local = request;
	local.text = win.text;
	local.position = win.position;

	const Lexer lexer(rules);
	const QList<Token> tokens = lexer.tokenize(local.text);
	const FileModel model = DeclParser(rules).parse(local.text, tokens, &cancel);
	std::shared_ptr<const FileModel> outlineModel;
	if (stage == Stage::Full && !win.whole) {
		outlineModel = outline(request, rules, profile, cancel);
	}
	std::unique_ptr<OutlineSource> outlineSource = outlineModel ? std::make_unique<OutlineSource>(outlineModel, request.filePath) : nullptr;
	const SymbolSource *project = stage == Stage::Full && options.projectSymbols ? m_index : nullptr;
	const ChainedSource sources(outlineSource.get(), project);
	const TypeResolver types(rules, model, &sources);
	const CursorAnalyzer analyzer(rules, model, tokens, types);
	const CursorContext context = analyzer.analyze(local.text, local.position);
	const SynthesisInput input { local, rules, model, types, context, cancel };
	const CandidateRanker ranker(rules, context, types, m_learning);

	if ((context.place == CursorContext::InString || context.place == CursorContext::InComment) && !request.explicitRequest) {
		result.elapsedMs = timer.elapsed();
		return result;
	}
	QList<Candidate> list;
	if (context.place == CursorContext::Member) {
		list = ListSources::members(input);
	} else if (context.place != CursorContext::InString && context.place != CursorContext::InComment) {
		list = ListSources::scope(input);
		list += ListSources::keywords(input);
		if (stage == Stage::Full) {
			list += ListSources::project(input, &sources);
		}
		if (rules.depth == Depth::Words || list.size() < 5) {
			list += ListSources::words(input, tokens);
		}
	} else {
		list = ListSources::words(input, tokens);
	}
	if (request.mode == Mode::List) {
		if (stage == Stage::Full && options.synthesis) {
			list += m_rules.run(input);
		}
		ranker.rankList(&list, profile.listLimit);
		result.candidates = list;
	} else {
		QList<Candidate> inlined;
		if (options.prediction) {
			inlined += Predictors::sequence(input);
			inlined += Predictors::analogy(input);
		}
		if (stage == Stage::Full) {
			if (options.synthesis) {
				inlined += m_rules.run(input);
			}
			if (options.retrieval && profile.retrieval && !cancel.stop()) {
				inlined += Predictors::retrieval(input, &sources);
			}
		}
		// The rest of a name when one list entry clearly wins.
		ranker.rankList(&list, 4);
		if (!list.isEmpty() && context.prefix.size() >= 2 && list.first().label.size() >= context.prefix.size() + 2
			&& list.first().label.startsWith(context.prefix) && !list.first().isMultiLine()) {
			const double margin = list.size() > 1 ? list.first().score - list.at(1).score : 0.6;
			if (margin > 0.2) {
				Candidate name = list.first();
				name.confidence = qBound(0.0, 0.42 + margin * 0.5, 0.85);
				name.rule = QStringLiteral("name");
				inlined << name;
			}
		}
		ranker.rankInline(&inlined, options.minimumConfidence);
		for (Candidate &c : inlined) {
			// Never more lines than allowed; never a placeholder snippet in ghost text.
			if (c.insertText.count(QLatin1Char('\n')) + 1 > qMax(1, request.maxLines) || c.snippet) {
				c.confidence = -1;
			}
		}
		inlined.removeIf([](const Candidate &c) { return c.confidence < 0; });
		result.candidates = inlined.mid(0, 3);
	}
	result.timedOut = cancel.expired();
	result.elapsedMs = timer.elapsed();
	if (!cancel.cancelled() && !request.filePath.isEmpty()) {
		m_results.put(cacheKey, result);
	}
	return result;
}

std::optional<CompletionEngine::Description> CompletionEngine::describe(const Request &request)
{
	const Profile profile = m_performance ? m_performance->current() : Profile::forLevel(Profile::Balanced);
	const LanguageRules &rules = rulesFor(request.languageId);
	if (rules.depth == Depth::Words) {
		return std::nullopt;
	}
	// The word under the caret: extend the position to its end so it counts as "typed".
	int end = request.position;
	while (end < request.text.size() && isWordChar(request.text.at(end))) {
		++end;
	}
	const Window win = window(request.text, end, profile);
	const Lexer lexer(rules);
	const QList<Token> tokens = lexer.tokenize(win.text);
	const Cancellation cancel(profile.budgetMs);
	const FileModel model = DeclParser(rules).parse(win.text, tokens, &cancel);
	std::shared_ptr<const FileModel> outlineModel = win.whole ? nullptr : outline(request, rules, profile, cancel);
	std::unique_ptr<OutlineSource> outlineSource = outlineModel ? std::make_unique<OutlineSource>(outlineModel, request.filePath) : nullptr;
	const ChainedSource sources(outlineSource.get(), m_index);
	const TypeResolver types(rules, model, &sources);
	const CursorContext context = CursorAnalyzer(rules, model, tokens, types).analyze(win.text, win.position);
	if (context.prefix.isEmpty() || context.place == CursorContext::InComment || context.place == CursorContext::InString) {
		return std::nullopt;
	}
	if (!context.receiverType.isEmpty()) {
		for (const Symbol &m : types.membersOf(context.receiverType)) {
			if (m.name == context.prefix) {
				return Description { m, types.typeOfSymbol(m, win.position) };
			}
		}
		return std::nullopt;
	}
	if (const Symbol *s = types.scope().find(context.prefix, win.position + 1)) {
		return Description { *s, types.typeOfSymbol(*s, s->position >= 0 ? s->position : win.position) };
	}
	// The declaration itself (the caret is on the name being declared), or a function / type
	// declared after the caret.
	const Symbol *best = nullptr;
	for (const Symbol &s : model.symbols) {
		if (s.name != context.prefix) {
			continue;
		}
		if (s.position <= win.position) {
			best = &s;
		} else if (!best && (isCallable(s.kind) || isTypeKind(s.kind))) {
			best = &s;
		}
	}
	if (best) {
		return Description { *best, types.typeOfSymbol(*best, best->position >= 0 ? best->position : win.position) };
	}
	const QList<Symbol> found = sources.lookup(rules.id, context.prefix, 1);
	if (!found.isEmpty()) {
		return Description { found.first(), found.first().type };
	}
	return std::nullopt;
}

} // namespace Completion
