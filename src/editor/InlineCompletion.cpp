#include "editor/InlineCompletion.h"

#include "ai/AiClient.h"

#include "core/Settings.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace InlineCompletion {

namespace {

enum class Kind { Ident, Number, String, Punct };

struct Token
{
	QString text;
	int start = 0;
	int end = 0;
	Kind kind = Kind::Punct;
};

QList<Token> tokenize(const QString &s)
{
	static const QStringList ops = { QStringLiteral("==="), QStringLiteral("!=="), QStringLiteral("<<="), QStringLiteral(">>="),
		QStringLiteral("=="), QStringLiteral("!="), QStringLiteral("<="), QStringLiteral(">="), QStringLiteral("->"), QStringLiteral("::"),
		QStringLiteral("&&"), QStringLiteral("||"), QStringLiteral("+="), QStringLiteral("-="), QStringLiteral("*="), QStringLiteral("/="),
		QStringLiteral("++"), QStringLiteral("--"), QStringLiteral("=>"), QStringLiteral("<<"), QStringLiteral(">>"), QStringLiteral(":=") };
	QList<Token> out;
	const int n = int(s.size());
	int i = 0;
	while (i < n) {
		const QChar c = s.at(i);
		if (c.isSpace()) {
			++i;
			continue;
		}
		Token t;
		t.start = i;
		if (c.isLetter() || c == QLatin1Char('_') || c == QLatin1Char('$')) {
			while (i < n && (s.at(i).isLetterOrNumber() || s.at(i) == QLatin1Char('_') || s.at(i) == QLatin1Char('$'))) {
				++i;
			}
			t.kind = Kind::Ident;
		} else if (c.isDigit()) {
			while (i < n && (s.at(i).isLetterOrNumber() || s.at(i) == QLatin1Char('.') || s.at(i) == QLatin1Char('_'))) {
				++i;
			}
			t.kind = Kind::Number;
		} else if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
			++i;
			while (i < n && s.at(i) != c) {
				i += s.at(i) == QLatin1Char('\\') ? 2 : 1;
			}
			i = qMin(n, i + 1);
			t.kind = Kind::String;
		} else {
			int len = 1;
			for (const QString &op : ops) {
				if (QStringView(s).mid(i).startsWith(op)) {
					len = int(op.size());
					break;
				}
			}
			i += len;
			t.kind = Kind::Punct;
		}
		t.end = i;
		t.text = s.mid(t.start, t.end - t.start);
		out << t;
	}
	return out;
}

QString indentOf(const QString &line)
{
	int i = 0;
	while (i < line.size() && (line.at(i) == QLatin1Char(' ') || line.at(i) == QLatin1Char('\t'))) {
		++i;
	}
	return line.left(i);
}

bool isWordChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

// Text of `line` from `from` on, with mapped tokens replaced.
QString rebuild(const QString &line, const QList<Token> &tokens, int fromToken, const QHash<QString, QString> &mapping)
{
	if (fromToken >= tokens.size()) {
		return QString();
	}
	QString out;
	int pos = fromToken > 0 ? tokens.at(fromToken - 1).end : 0;
	for (int i = fromToken; i < tokens.size(); ++i) {
		const Token &t = tokens.at(i);
		out += line.mid(pos, t.start - pos);
		out += t.kind == Kind::Punct ? t.text : mapping.value(t.text, t.text);
		pos = t.end;
	}
	out += line.mid(pos);
	return out;
}

QString applyMapping(const QString &line, const QHash<QString, QString> &mapping)
{
	if (mapping.isEmpty()) {
		return line;
	}
	return rebuild(line, tokenize(line), 0, mapping);
}

// Lines that repeat a nearby line with some identifiers / numbers / strings changed.
void analogies(const Context &ctx, QList<Proposal> *out)
{
	const QString typed = ctx.before.trimmed();
	if (typed.isEmpty()) {
		return;
	}
	const QList<Token> tp = tokenize(typed);
	if (tp.isEmpty()) {
		return;
	}
	const bool partial = isWordChar(ctx.before.back());
	const int k = int(tp.size());
	const QString currentIndent = indentOf(ctx.before);
	const int maxLines = qMax(1, Settings::intValue("editor.inlineSuggest.maxLines"));

	QList<int> candidates;
	for (int d = 1; d <= 60; ++d) {
		if (ctx.line - d >= 0) {
			candidates << ctx.line - d;
		}
		if (d <= 15 && ctx.line + d < ctx.lines.size()) {
			candidates << ctx.line + d;
		}
	}
	for (const int lineNo : std::as_const(candidates)) {
		const QString raw = ctx.lines.at(lineNo);
		const QString cand = raw.trimmed();
		if (cand.isEmpty() || cand == typed || cand.size() <= typed.size() - 1) {
			continue;
		}
		const QList<Token> tl = tokenize(cand);
		if (tl.size() < k || (!partial && tl.size() == k)) {
			continue;
		}
		QHash<QString, QString> mapping;
		int equal = 0;
		int diffs = 0;
		QString partialTail;
		bool ok = true;
		for (int i = 0; i < k && ok; ++i) {
			const Token &a = tp.at(i);
			const Token &b = tl.at(i);
			if (i == k - 1 && partial) {
				if (b.text == a.text) {
					++equal;
				} else if (b.kind == Kind::Ident && b.text.startsWith(a.text)) {
					partialTail = b.text.mid(a.text.size());
					++equal;
				} else {
					ok = false;
				}
				continue;
			}
			if (a.text == b.text) {
				++equal;
			} else if (a.kind == b.kind && a.kind != Kind::Punct && (!mapping.contains(b.text) || mapping.value(b.text) == a.text)) {
				mapping.insert(b.text, a.text);
				++diffs;
			} else {
				ok = false;
			}
		}
		if (!ok || diffs > 2 || equal == 0 || (diffs > 0 && (k < 2 || equal < 1))) {
			continue;
		}
		QString text = partialTail + rebuild(cand, tl, k, mapping);
		if (ctx.before.back().isSpace()) {
			while (!text.isEmpty() && text.front().isSpace()) {
				text.remove(0, 1);
			}
		}
		// A block opener: bring its body along (re-indented, mapped).
		const QString trimmedEnd = cand;
		if ((trimmedEnd.endsWith(QLatin1Char('{')) || trimmedEnd.endsWith(QLatin1Char(':'))) && maxLines > 1 && lineNo < ctx.line) {
			const QString baseIndent = indentOf(raw);
			QStringList body;
			for (int j = lineNo + 1; j < ctx.lines.size() && j < ctx.line && body.size() < maxLines - 1; ++j) {
				const QString l = ctx.lines.at(j);
				if (l.trimmed().isEmpty()) {
					break;
				}
				const QString ind = indentOf(l);
				const bool closing = l.trimmed().startsWith(QLatin1Char('}'));
				if (ind.size() <= baseIndent.size() && !closing) {
					break;
				}
				body << currentIndent + ind.mid(baseIndent.size()) + applyMapping(l.trimmed(), mapping);
				if (closing && ind.size() <= baseIndent.size()) {
					break;
				}
			}
			if (!body.isEmpty()) {
				text += QLatin1Char('\n') + body.join(QLatin1Char('\n'));
			}
		}
		if (text.trimmed().isEmpty()) {
			continue;
		}
		const int distance = qAbs(lineNo - ctx.line);
		Proposal p;
		p.text = text;
		p.source = diffs == 0 ? QStringLiteral("repeat") : QStringLiteral("analogy");
		p.score = 10 * equal + 4 * k - 3 * diffs - distance / 3 + (diffs == 0 ? 2 : 6);
		out->append(p);
		if (out->size() > 12) {
			return;
		}
	}
}

// Next tokens from trigram / bigram counts over the open documents.
void tokenModel(const Context &ctx, QList<Proposal> *out)
{
	const QList<Token> context = tokenize(ctx.before);
	if (context.isEmpty()) {
		return;
	}
	const QString nl = QStringLiteral("\n");
	QHash<QString, QHash<QString, int>> tri;
	QHash<QString, QHash<QString, int>> bi;
	QHash<QString, int> spaced; // "a\x1fb" -> +1 spaced / -1 tight
	const QChar sep(0x1f);
	const auto learn = [&](const QStringList &lines, int skipLine) {
		QString p2 = nl;
		QString p1 = nl;
		const int from = skipLine >= 0 ? qMax(0, skipLine - 4000) : 0;
		const int to = skipLine >= 0 ? qMin(int(lines.size()), skipLine + 4000) : qMin(int(lines.size()), 4000);
		for (int i = from; i < to; ++i) {
			if (i == skipLine) {
				continue;
			}
			const QString &line = lines.at(i);
			const QList<Token> tokens = tokenize(line);
			int prevEnd = -1;
			for (const Token &t : tokens) {
				tri[p2 + sep + p1][t.text] += 1;
				bi[p1][t.text] += 1;
				if (prevEnd >= 0) {
					spaced[p1 + sep + t.text] += t.start > prevEnd ? 1 : -1;
				}
				prevEnd = t.end;
				p2 = p1;
				p1 = t.text;
			}
			tri[p2 + sep + p1][nl] += 1;
			bi[p1][nl] += 1;
			p2 = p1;
			p1 = nl;
		}
	};
	learn(ctx.lines, ctx.line);
	for (const QStringList &doc : ctx.others) {
		learn(doc, -1);
	}

	const auto pick = [&](const QString &a, const QString &b, const QString &startsWith, QString *best) {
		const auto choose = [&](const QHash<QString, int> &dist, double minShare) {
			int total = 0;
			int top = 0;
			QString winner;
			for (auto it = dist.constBegin(); it != dist.constEnd(); ++it) {
				if (!startsWith.isEmpty() && (!it.key().startsWith(startsWith) || it.key() == startsWith)) {
					continue;
				}
				total += it.value();
				if (it.value() > top) {
					top = it.value();
					winner = it.key();
				}
			}
			if (top >= 2 && double(top) / total >= minShare) {
				*best = winner;
				return true;
			}
			return false;
		};
		const auto triIt = tri.constFind(a + sep + b);
		if (triIt != tri.constEnd() && choose(*triIt, 0.5)) {
			return true;
		}
		const auto biIt = bi.constFind(b);
		return biIt != bi.constEnd() && choose(*biIt, 0.65);
	};

	QStringList history { nl, nl };
	for (const Token &t : context) {
		history << t.text;
	}
	const bool partial = isWordChar(ctx.before.back());
	QString text;
	if (partial) {
		const QString stem = history.takeLast();
		QString word;
		if (!pick(history.at(history.size() - 2), history.last(), stem, &word)) {
			return;
		}
		text = word.mid(stem.size());
		history << word;
	}
	int added = 0;
	for (int step = 0; step < 16; ++step) {
		QString next;
		if (!pick(history.at(history.size() - 2), history.last(), QString(), &next) || next == nl) {
			break;
		}
		const int space = spaced.value(history.last() + sep + next);
		if (space > 0 && !(text.isEmpty() && !partial && ctx.before.back().isSpace())) {
			text += QLatin1Char(' ');
		}
		text += next;
		history << next;
		++added;
	}
	if (text.trimmed().isEmpty() || (!partial && added == 0)) {
		return;
	}
	Proposal p;
	p.text = text;
	p.source = QStringLiteral("model");
	p.score = 4 + added;
	out->append(p);
}

} // namespace

QList<Proposal> propose(const Context &context, int maxResults)
{
	QList<Proposal> out;
	if (context.before.trimmed().size() < 2) {
		return out;
	}
	// Only at the end of the line, or before closing characters.
	static const QRegularExpression closers(QStringLiteral("^[\\s)\\]}\"'`;,>]*$"));
	if (!closers.match(context.after).hasMatch()) {
		return out;
	}
	analogies(context, &out);
	tokenModel(context, &out);
	std::stable_sort(out.begin(), out.end(), [](const Proposal &a, const Proposal &b) { return a.score > b.score; });
	QList<Proposal> result;
	const QString after = context.after.trimmed();
	for (Proposal p : std::as_const(out)) {
		if (!after.isEmpty()) {
			// The closing characters after the caret stay where they are.
			QString first = p.text.section(QLatin1Char('\n'), 0, 0);
			if (!first.trimmed().endsWith(after) || p.text.contains(QLatin1Char('\n'))) {
				continue;
			}
			first = first.trimmed().chopped(after.size());
			p.text = (p.text.front().isSpace() ? QStringLiteral(" ") : QString()) + first;
			if (p.text.trimmed().isEmpty()) {
				continue;
			}
		}
		bool duplicate = false;
		for (const Proposal &r : std::as_const(result)) {
			duplicate = duplicate || r.text == p.text;
		}
		if (!duplicate) {
			result << p;
		}
		if (result.size() >= maxResults) {
			break;
		}
	}
	return result;
}

QString cleanAiText(QString text, const QString &before, const QString &after)
{
	// ```lang ... ``` around the answer.
	static const QRegularExpression fence(QStringLiteral("^\\s*```[\\w+#-]*\\n([\\s\\S]*?)\\n?```\\s*$"));
	const QRegularExpressionMatch m = fence.match(text);
	if (m.hasMatch()) {
		text = m.captured(1);
	}
	// The model sometimes repeats the start of the line.
	const QString lineStart = before.trimmed();
	if (!lineStart.isEmpty() && text.trimmed().startsWith(lineStart) && !text.startsWith(before)) {
		text = text.trimmed().mid(lineStart.size());
	} else if (text.startsWith(before) && !before.isEmpty()) {
		text = text.mid(before.size());
	}
	// ... or the rest of the line that is already there.
	const QString rest = after.trimmed();
	if (!rest.isEmpty()) {
		QString first = text.section(QLatin1Char('\n'), 0, 0);
		if (first.trimmed().endsWith(rest) && !text.contains(QLatin1Char('\n'))) {
			text = first.trimmed().chopped(rest.size());
		}
	}
	while (text.endsWith(QLatin1Char('\n'))) {
		text.chop(1);
	}
	return text;
}

AiProvider &AiProvider::instance()
{
	// Owned by the application (its QObject parent), so it must live on the heap: a static
	// object would be deleted again by ~QCoreApplication, which aborted on quit.
	static AiProvider *provider = new AiProvider;
	return *provider;
}

AiProvider::AiProvider()
	: QObject(QCoreApplication::instance())
	, m_network(new QNetworkAccessManager(this))
{
}

bool AiProvider::isEnabled() const
{
	return Settings::boolValue("ai.enabled") && Settings::stringValue("ai.inlineSuggest.provider") != QLatin1String("off");
}

void AiProvider::cancel(QObject *receiver)
{
	if (QPointer<QNetworkReply> reply = m_pending.take(receiver)) {
		reply->abort();
	}
}

void AiProvider::complete(const QString &languageId, const QString &fileName, const QString &prefix, const QString &suffix,
	QObject *receiver, std::function<void(QString, QString)> callback)
{
	cancel(receiver);
	const QString provider = Settings::stringValue("ai.inlineSuggest.provider");
	QNetworkRequest request;
	request.setTransferTimeout(20000);
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	QJsonObject body;
	bool anthropic = false;
	if (provider == QLatin1String("anthropic")) {
		anthropic = true;
		// The same key and address as the AI chat's Anthropic provider (keychain, then ANTHROPIC_API_KEY).
		const Ai::Provider claude = Ai::provider(QStringLiteral("anthropic"));
		const QString key = Ai::apiKey(claude);
		if (key.isEmpty()) {
			callback(QString(), tr("Add an Anthropic API key with AI: Set API Key… (or set ANTHROPIC_API_KEY) to use Claude for inline suggestions."));
			return;
		}
		QString model = Settings::stringValue("ai.anthropic.model").trimmed();
		if (model.isEmpty()) {
			model = claude.model;
		}
		if (model.isEmpty()) {
			callback(QString(), tr("Choose a Claude model in Settings › AI › Claude Model."));
			return;
		}
		request.setUrl(QUrl((claude.baseUrl.isEmpty() ? QStringLiteral("https://api.anthropic.com") : claude.baseUrl) + QStringLiteral("/v1/messages")));
		request.setRawHeader("x-api-key", key.toUtf8());
		request.setRawHeader("anthropic-version", "2023-06-01");
		const QString system = QStringLiteral(
			"You are the inline code completion engine of a code editor. Reply with only the exact text to insert at the cursor - "
			"no explanation, no code fences, and do not repeat code that is already before or after the cursor. "
			"Prefer finishing the current statement or a few lines; never more than 12 lines. If nothing fits, reply with an empty message.");
		const QString user = QStringLiteral("File: %1 (language: %2)\n\n<before_cursor>\n%3</before_cursor>\n<after_cursor>\n%4</after_cursor>\n\n"
											"Write the text that belongs at the cursor, between before_cursor and after_cursor.")
								 .arg(fileName, languageId, prefix, suffix);
		body = QJsonObject {
			{ "model", model },
			{ "max_tokens", 4000 },
			{ "system", system },
			{ "messages", QJsonArray { QJsonObject { { "role", "user" }, { "content", user } } } },
		};
		// Current Opus / Sonnet / Fable models: keep latency down and fall back when a request is declined.
		const bool effortModel = model.startsWith(QLatin1String("claude-opus-")) || model.startsWith(QLatin1String("claude-sonnet-"))
			|| model.startsWith(QLatin1String("claude-fable-"));
		if (effortModel) {
			body["output_config"] = QJsonObject { { "effort", "low" } };
		}
		if (model == QLatin1String("claude-opus-5-5") || model == QLatin1String("claude-opus-5") || model == QLatin1String("claude-fable-5-1")
			|| model == QLatin1String("claude-sonnet-5-5")) {
			request.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
			body["fallbacks"] = QStringLiteral("default");
		}
	} else if (provider == QLatin1String("ollama")) {
		QString base = Settings::stringValue("ai.ollama.url").trimmed();
		while (base.endsWith(QLatin1Char('/'))) {
			base.chop(1);
		}
		request.setUrl(QUrl(base + QStringLiteral("/api/generate")));
		body = QJsonObject {
			{ "model", Settings::stringValue("ai.ollama.model") },
			{ "prompt", prefix },
			{ "suffix", suffix },
			{ "stream", false },
			{ "raw", false },
			{ "options", QJsonObject { { "temperature", 0.2 }, { "num_predict", 160 } } },
		};
	} else {
		callback(QString(), QString());
		return;
	}
	emit statusChanged(tr("Asking %1…").arg(anthropic ? QStringLiteral("Claude") : QStringLiteral("Ollama")));
	QNetworkReply *reply = m_network->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
	m_pending.insert(receiver, reply);
	QPointer<QObject> guard(receiver);
	connect(reply, &QNetworkReply::finished, this, [this, reply, guard, receiver, callback, anthropic] {
		reply->deleteLater();
		if (m_pending.value(receiver) == reply) {
			m_pending.remove(receiver);
		}
		emit statusChanged(QString());
		if (!guard || reply->error() == QNetworkReply::OperationCanceledError) {
			return;
		}
		const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
		if (reply->error() != QNetworkReply::NoError) {
			const QString message = o.value("error").toObject().value("message").toString(o.value("error").toString(reply->errorString()));
			callback(QString(), message);
			return;
		}
		QString text;
		if (anthropic) {
			if (o.value("stop_reason").toString() == QLatin1String("refusal")) {
				callback(QString(), QString());
				return;
			}
			for (const QJsonValue &block : o.value("content").toArray()) {
				if (block.toObject().value("type").toString() == QLatin1String("text")) {
					text += block.toObject().value("text").toString();
				}
			}
		} else {
			text = o.value("response").toString();
		}
		callback(text, QString());
	});
}

} // namespace InlineCompletion
