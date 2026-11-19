#include "completion/semantic/DeclParser.h"

#include <QRegularExpression>

#include <algorithm>

namespace Completion {

int FileModel::scopeAt(int offset) const
{
	int best = 0;
	for (int i = 1; i < scopes.size(); ++i) {
		const Scope &s = scopes.at(i);
		if (offset > s.start && (s.end < 0 || offset < s.end)) {
			// Deeper scopes start later; the last match is the innermost.
			if (s.start >= scopes.at(best).start) {
				best = i;
			}
		}
	}
	return best;
}

QList<const Symbol *> FileModel::membersOf(const QString &className) const
{
	QList<const Symbol *> out;
	for (const Symbol &s : symbols) {
		if (s.container == className && s.kind != SymbolKind::Parameter && s.kind != SymbolKind::Variable) {
			out << &s;
		}
	}
	return out;
}

const Symbol *FileModel::find(const QString &name) const
{
	for (const Symbol &s : symbols) {
		if (s.name == name) {
			return &s;
		}
	}
	return nullptr;
}

DeclParser::DeclParser(const LanguageRules &rules)
	: m_rules(rules)
{
}

FileModel DeclParser::parse(QStringView text, const QList<Token> &tokens, const Cancellation *cancel) const
{
	FileModel model;
	Scope file;
	file.kind = Scope::File;
	file.end = int(text.size()) + 1;
	model.scopes << file;
	if (m_rules.depth == Depth::Words) {
		return model;
	}
	if (m_rules.indentBlocks) {
		parseIndented(text, tokens, &model, cancel);
	} else {
		parseBraces(text, tokens, &model, cancel);
	}
	return model;
}

namespace {

// Where the declarations of one statement are: they are visible from `position` on, except inside
// their own statement (up to `end`), so "int count = co|" does not offer count itself.
struct Where {
	int position = 0;
	int line = 0;
	int end = 0;
};

Where where(const QList<Token> &tokens, int first, int last)
{
	if (first >= last || first >= tokens.size()) {
		return {};
	}
	const Token &a = tokens.at(first);
	return { a.start, a.line, tokens.at(qMin(last, int(tokens.size())) - 1).end() };
}

void addSymbols(FileModel *model, const QList<Symbol> &symbols, int scope, const QString &doc, const Where &at)
{
	for (Symbol s : symbols) {
		if (s.name.isEmpty()) {
			continue;
		}
		if (s.doc.isEmpty() && s.kind != SymbolKind::Parameter) {
			s.doc = doc;
		}
		s.position = at.position;
		s.line = at.line;
		model->symbols << s;
		model->symbolScope << scope;
		model->symbolEnd << at.end;
	}
}

// The comment right above a statement (on the line before it, or ending there).
QString docBefore(QStringView text, const QList<Token> &tokens, int firstToken)
{
	if (firstToken <= 0 || firstToken > tokens.size()) {
		return QString();
	}
	QStringList parts;
	int line = firstToken < tokens.size() ? tokens.at(firstToken).line : -1;
	for (int i = firstToken - 1; i >= 0 && parts.size() < 12; --i) {
		const Token &t = tokens.at(i);
		if (t.kind != Token::Comment) {
			break;
		}
		const int commentEndLine = t.line + int(tokenText(text, t).count(QLatin1Char('\n')));
		if (line >= 0 && commentEndLine < line - 1) {
			break;
		}
		parts.prepend(tokenText(text, t).toString());
		line = t.line;
	}
	return parts.isEmpty() ? QString() : Patterns::cleanDoc(parts.join(QLatin1Char('\n')));
}

int lineIndent(QStringView text, int offset)
{
	int start = offset;
	while (start > 0 && text.at(start - 1) != QLatin1Char('\n')) {
		--start;
	}
	int indent = 0;
	for (int i = start; i < text.size() && (text.at(i) == QLatin1Char(' ') || text.at(i) == QLatin1Char('\t')); ++i) {
		indent += text.at(i) == QLatin1Char('\t') ? 4 : 1;
	}
	return indent;
}

Scope scopeFrom(const Patterns::Header &h, const Scope &outer, int parent)
{
	Scope scope;
	scope.kind = h.kind;
	scope.name = h.name;
	scope.owner = h.owner;
	scope.returnType = h.returnType;
	scope.parent = parent;
	scope.enumBody = h.enumBody;
	scope.className = h.kind == Scope::Class ? h.name : !h.owner.isEmpty() ? h.owner : outer.className;
	return scope;
}

// Access labels ("public:") change the access of the members after them; a modifier on the
// declaration itself ("private int x;") wins.
void applyAccess(const Patterns::Span &span, Scope *scope, QList<Symbol> *symbols)
{
	const bool explicitAccess = span.is(0, "public") || span.is(0, "private") || span.is(0, "protected");
	if (explicitAccess && span.is(1, ":")) {
		scope->access = span.is(0, "private") ? Access::Private : span.is(0, "protected") ? Access::Protected : Access::Public;
	}
	if (!explicitAccess) {
		for (Symbol &s : *symbols) {
			s.access = scope->access;
		}
	}
}

bool isReturnWord(QStringView word)
{
	return word == QLatin1String("return") || word == QLatin1String("throw") || word == QLatin1String("raise");
}

} // namespace

bool DeclParser::startsNewStatement(QStringView text, const QList<Token> &tokens, int statementStart, int i) const
{
	int prev = i - 1;
	while (prev >= statementStart && (tokens.at(prev).kind == Token::Comment || tokens.at(prev).kind == Token::Preprocessor)) {
		--prev;
	}
	if (prev < statementStart || tokens.at(prev).line == tokens.at(i).line) {
		return false;
	}
	const Token &p = tokens.at(prev);
	const Token &t = tokens.at(i);
	const bool previousEnds = p.kind == Token::Identifier || p.kind == Token::Number || p.kind == Token::String || p.kind == Token::Close
		|| (p.kind == Token::Keyword && !m_rules.controlKeywords.contains(tokenText(text, p).toString()) && !m_rules.declarationKeywords.contains(tokenText(text, p).toString())
			&& !m_rules.typeKeywords.contains(tokenText(text, p).toString()));
	if (!previousEnds || (t.kind != Token::Identifier && t.kind != Token::Keyword)) {
		return false;
	}
	if (m_rules.statementEnd.isEmpty()) {
		return true; // Go, Kotlin, Swift, Lua, Ruby, JavaScript without semicolons
	}
	// With ';' languages: only when the next line clearly starts a declaration or a statement.
	const QString word = tokenText(text, t).toString();
	if (m_rules.typeKeywords.contains(word) || m_rules.declarationKeywords.contains(word) || m_rules.controlKeywords.contains(word)) {
		return true;
	}
	const bool nextIsName = i + 1 < tokens.size() && tokens.at(i + 1).kind == Token::Identifier && tokens.at(i + 1).line == t.line;
	return t.kind == Token::Identifier && nextIsName;
}

void DeclParser::parseBraces(QStringView text, const QList<Token> &tokens, FileModel *model, const Cancellation *cancel) const
{
	struct Open {
		QChar bracket;
		int scope = -1;			 // scope opened by a '{'
		int savedStatement = -1; // statement start to restore after a continuing block
	};
	QList<Open> brackets;
	QList<int> scopeStack { 0 };
	int statementStart = 0;
	const auto innermost = [&] { return scopeStack.last(); };
	const auto skipComments = [&](int from) {
		while (from < tokens.size() && (tokens.at(from).kind == Token::Comment || tokens.at(from).kind == Token::Preprocessor)) {
			++from;
		}
		return from;
	};
	// Access labels ("public:", "public slots:") set the access of what follows; the declaration
	// (and its doc comment) starts after them.
	const auto skipLabels = [&](int from, int end) {
		while (from + 1 < end) {
			const QStringView word = tokenText(text, tokens.at(from));
			if (word != QLatin1String("public") && word != QLatin1String("private") && word != QLatin1String("protected") && word != QLatin1String("signals")
				&& word != QLatin1String("Q_SIGNALS")) {
				break;
			}
			int k = from + 1;
			if (k < end && (tokenText(text, tokens.at(k)) == QLatin1String("slots") || tokenText(text, tokens.at(k)) == QLatin1String("Q_SLOTS"))) {
				++k;
			}
			if (k >= end || tokenText(text, tokens.at(k)) != QLatin1String(":")) {
				break;
			}
			Scope &scope = model->scopes[innermost()];
			scope.access = word == QLatin1String("private") ? Access::Private : word == QLatin1String("protected") ? Access::Protected : Access::Public;
			from = skipComments(k + 1);
		}
		return from;
	};
	const auto flush = [&](int end) {
		const int from = skipLabels(skipComments(statementStart), end);
		if (from >= end) {
			return;
		}
		Patterns::Span span { text, &tokens, from, end };
		const int scope = innermost();
		if (span.is(0, "return") || span.is(0, "throw")) {
			model->scopes[scope].returned = true;
		}
		QList<Symbol> symbols = Patterns::statement(m_rules, span, model->scopes.at(scope), &model->imports);
		applyAccess(span, &model->scopes[scope], &symbols);
		addSymbols(model, symbols, scope, docBefore(text, tokens, from), where(tokens, from, end));
	};
	for (int i = 0; i < tokens.size(); ++i) {
		if (cancel && (i & 1023) == 0 && cancel->stop()) {
			return;
		}
		const Token &t = tokens.at(i);
		if (t.kind == Token::Preprocessor) {
			const QStringView line = tokenText(text, t);
			if (line.contains(QLatin1String("include")) || line.contains(QLatin1String("import"))) {
				const qsizetype a = line.indexOf(QRegularExpression(QStringLiteral("[<\"]")));
				if (a >= 0) {
					model->imports << line.mid(a + 1).toString().section(QRegularExpression(QStringLiteral("[>\"]")), 0, 0);
				}
			}
			statementStart = i + 1;
			continue;
		}
		if (t.kind == Token::Comment) {
			continue;
		}
		if (t.kind == Token::Open) {
			const QChar c = text.at(t.start);
			Open open { c };
			if (c == QLatin1Char('{')) {
				const int from = skipLabels(skipComments(statementStart), i);
				Patterns::Span span { text, &tokens, from, i };
				const bool insideParens = std::any_of(brackets.cbegin(), brackets.cend(), [](const Open &o) { return o.bracket != QLatin1Char('{'); });
				const Patterns::Header h = Patterns::header(m_rules, span, model->scopes.at(innermost()));
				Scope scope = scopeFrom(h, model->scopes.at(innermost()), innermost());
				scope.start = t.start;
				scope.headerStart = from < tokens.size() ? tokens.at(qMin(from, i)).start : t.start;
				const QString doc = docBefore(text, tokens, from);
				QList<Symbol> symbols = h.symbols;
				applyAccess(span, &model->scopes[innermost()], &symbols);
				addSymbols(model, symbols, innermost(), doc, where(tokens, from, i));
				model->scopes << scope;
				const int index = int(model->scopes.size()) - 1;
				addSymbols(model, h.inner, index, QString(), Where { t.start, t.line, t.start });
				scopeStack << index;
				open.scope = index;
				if (h.continues || insideParens) {
					open.savedStatement = statementStart;
				}
				statementStart = i + 1;
			}
			brackets << open;
			continue;
		}
		if (t.kind == Token::Close) {
			if (brackets.isEmpty()) {
				continue; // unbalanced: ignore
			}
			const Open open = brackets.takeLast();
			if (open.scope >= 0) {
				flush(i); // a last statement without ';'
				model->scopes[open.scope].end = t.end();
				while (scopeStack.size() > 1 && scopeStack.last() != open.scope) {
					scopeStack.removeLast();
				}
				if (scopeStack.size() > 1) {
					scopeStack.removeLast();
				}
				statementStart = open.savedStatement >= 0 ? open.savedStatement : i + 1;
			}
			continue;
		}
		const bool topLevel = brackets.isEmpty() || brackets.last().bracket == QLatin1Char('{');
		if (topLevel && i > statementStart && startsNewStatement(text, tokens, statementStart, i)) {
			// A line break ends the statement: languages without ';', or a ';' not typed yet
			// before the next declaration ("int value = co" + "int cobalt = 2;").
			flush(i);
			statementStart = i;
		}
		if (t.kind == Token::Separator && text.at(t.start) == QLatin1Char(';') && topLevel) {
			flush(i);
			statementStart = i + 1;
		} else if (t.kind == Token::Keyword && isReturnWord(tokenText(text, t)) && topLevel && i == skipComments(statementStart)) {
			model->scopes[innermost()].returned = true;
		}
	}
	// The statement being typed at the end.
	flush(int(tokens.size()));
}

void DeclParser::parseIndented(QStringView text, const QList<Token> &tokens, FileModel *model, const Cancellation *cancel) const
{
	QList<int> scopeStack { 0 };
	int lineStart = 0;
	const auto processLine = [&](int end) {
		while (lineStart < end && tokens.at(lineStart).kind == Token::Comment) {
			++lineStart;
		}
		if (lineStart >= end) {
			return;
		}
		const Token &first = tokens.at(lineStart);
		const int indent = lineIndent(text, first.start);
		// Lines indented no deeper than a block's header end it.
		while (scopeStack.size() > 1 && model->scopes.at(scopeStack.last()).indent >= indent) {
			model->scopes[scopeStack.last()].end = first.start;
			scopeStack.removeLast();
		}
		int last = end - 1;
		while (last > lineStart && tokens.at(last).kind == Token::Comment) {
			--last;
		}
		const bool opensBlock = tokens.at(last).kind == Token::Operator && tokenText(text, tokens.at(last)) == QLatin1String(":")
			&& (tokens.at(lineStart).kind == Token::Keyword || tokenText(text, tokens.at(lineStart)) == QLatin1String("async"));
		const QString doc = docBefore(text, tokens, lineStart);
		Patterns::Span span { text, &tokens, lineStart, opensBlock ? last : end };
		if (opensBlock) {
			const Patterns::Header h = Patterns::header(m_rules, span, model->scopes.at(scopeStack.last()));
			Scope scope = scopeFrom(h, model->scopes.at(scopeStack.last()), scopeStack.last());
			scope.start = tokens.at(last).end();
			scope.indent = indent;
			scope.headerStart = first.start;
			addSymbols(model, h.symbols, scopeStack.last(), doc, where(tokens, lineStart, last));
			model->scopes << scope;
			const int index = int(model->scopes.size()) - 1;
			addSymbols(model, h.inner, index, QString(), Where { scope.start, first.line, scope.start });
			scopeStack << index;
		} else {
			if (isReturnWord(tokenText(text, first))) {
				model->scopes[scopeStack.last()].returned = true;
			}
			const int scope = scopeStack.last();
			addSymbols(model, Patterns::statement(m_rules, span, model->scopes.at(scope), &model->imports), scope, doc, where(tokens, lineStart, end));
		}
	};
	for (int i = 0; i < tokens.size(); ++i) {
		if (cancel && (i & 1023) == 0 && cancel->stop()) {
			return;
		}
		if (tokens.at(i).kind == Token::Newline) {
			processLine(i);
			lineStart = i + 1;
		}
	}
	processLine(int(tokens.size()));
}

} // namespace Completion
