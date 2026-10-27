#include "editor/TextMate.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QXmlStreamReader>

#include <climits>

namespace TextMate {

struct Rule
{
	const Grammar *grammar = nullptr;
	QString name;
	QString contentName;
	QRegularExpression match;
	QRegularExpression begin;
	QString end;           // as written (may hold \1 back-references)
	bool endBackrefs = false;
	bool applyEndPatternLast = false;
	QHash<int, QString> captures;
	QHash<int, QString> beginCaptures;
	QHash<int, QString> endCaptures;
	struct Item
	{
		const Rule *rule = nullptr; // a nested rule …
		QString include;            // … or a reference
	};
	QList<Item> items;
	mutable QList<const Rule *> resolved; // match / begin rules to try inside this one
	mutable bool isResolved = false;

	bool matches() const { return match.isValid() && !match.pattern().isEmpty(); }
	bool begins() const { return begin.isValid() && !begin.pattern().isEmpty(); }
};

namespace {

QRegularExpression compile(const QString &pattern)
{
	QRegularExpression re(translatePattern(pattern));
	if (!re.isValid()) {
		return QRegularExpression(); // left out
	}
	re.optimize();
	return re;
}

QHash<int, QString> captureNames(const QJsonValue &v)
{
	QHash<int, QString> out;
	const QJsonObject o = v.toObject();
	for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
		bool ok = false;
		const int index = it.key().toInt(&ok);
		const QString name = it.value().toObject().value(QStringLiteral("name")).toString();
		if (ok && !name.isEmpty()) {
			out.insert(index, name);
		}
	}
	return out;
}

const Rule *lookup(const Grammar *grammar, const QHash<QString, Rule *> &repository, const Rule *root, const QString &include);

} // namespace

struct Builder
{
	Grammar *grammar;

	Rule *build(const QJsonObject &o)
	{
		auto *r = new Rule;
		r->grammar = grammar;
		grammar->m_rules << r;
		r->name = o.value(QStringLiteral("name")).toString();
		r->contentName = o.value(QStringLiteral("contentName")).toString();
		if (o.contains(QStringLiteral("match"))) {
			r->match = compile(o.value(QStringLiteral("match")).toString());
		}
		if (o.contains(QStringLiteral("begin"))) {
			r->begin = compile(o.value(QStringLiteral("begin")).toString());
			r->end = o.value(QStringLiteral("end")).toString(o.value(QStringLiteral("while")).toString(QStringLiteral("$")));
			static const QRegularExpression backref(QStringLiteral("\\\\\\d"));
			r->endBackrefs = r->end.contains(backref);
		}
		r->applyEndPatternLast = o.value(QStringLiteral("applyEndPatternLast")).toVariant().toBool();
		r->captures = captureNames(o.value(QStringLiteral("captures")));
		r->beginCaptures = captureNames(o.value(QStringLiteral("beginCaptures")));
		r->endCaptures = captureNames(o.value(QStringLiteral("endCaptures")));
		if (r->beginCaptures.isEmpty()) {
			r->beginCaptures = r->captures;
		}
		if (r->endCaptures.isEmpty()) {
			r->endCaptures = r->captures;
		}
		if (o.contains(QStringLiteral("include"))) {
			r->items << Rule::Item { nullptr, o.value(QStringLiteral("include")).toString() };
		}
		for (const QJsonValue &p : o.value(QStringLiteral("patterns")).toArray()) {
			const QJsonObject po = p.toObject();
			if (po.size() == 1 && po.contains(QStringLiteral("include"))) {
				r->items << Rule::Item { nullptr, po.value(QStringLiteral("include")).toString() };
			} else {
				r->items << Rule::Item { build(po), QString() };
			}
		}
		return r;
	}
};

namespace {

const Rule *lookup(const Grammar *grammar, const QHash<QString, Rule *> &repository, const Rule *root, const QString &include)
{
	Q_UNUSED(grammar);
	if (include == QLatin1String("$self") || include == QLatin1String("$base")) {
		return root;
	}
	if (include.startsWith(QLatin1Char('#'))) {
		return repository.value(include.mid(1));
	}
	return nullptr; // another grammar: resolved through the registry
}

void collect(const Rule *rule, QList<const Rule *> &out, QSet<const Rule *> &visiting);

void collectItem(const Rule *owner, const Rule::Item &item, QList<const Rule *> &out, QSet<const Rule *> &visiting)
{
	const Rule *target = item.rule;
	if (!target) {
		const QString scope = item.include.section(QLatin1Char('#'), 0, 0);
		const QString name = item.include.contains(QLatin1Char('#')) ? item.include.section(QLatin1Char('#'), 1) : QString();
		if (item.include.startsWith(QLatin1Char('#')) || item.include.startsWith(QLatin1Char('$'))) {
			const Grammar *g = owner->grammar;
			target = g->ruleFor(item.include);
		} else {
			const std::shared_ptr<const Grammar> other = Registry::instance().grammar(scope);
			if (other) {
				target = other->ruleFor(name.isEmpty() ? QStringLiteral("$self") : QLatin1Char('#') + name);
			}
		}
	}
	if (!target) {
		return;
	}
	if (target->matches() || target->begins()) {
		if (!out.contains(target)) {
			out << target;
		}
	} else {
		collect(target, out, visiting); // a group of patterns
	}
}

void collect(const Rule *rule, QList<const Rule *> &out, QSet<const Rule *> &visiting)
{
	if (visiting.contains(rule)) {
		return; // include cycles
	}
	visiting.insert(rule);
	for (const Rule::Item &item : rule->items) {
		collectItem(rule, item, out, visiting);
	}
	visiting.remove(rule);
}

const QList<const Rule *> &candidates(const Rule *rule)
{
	if (!rule->isResolved) {
		QSet<const Rule *> visiting;
		rule->resolved.clear();
		collect(rule, rule->resolved, visiting);
		rule->isResolved = true;
	}
	return rule->resolved;
}

QStringList withScope(QStringList scopes, const QString &name)
{
	for (const QString &part : name.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		if (!part.contains(QLatin1Char('$'))) {
			scopes << part;
		}
	}
	return scopes;
}

void addCaptures(QList<Token> &tokens, const QRegularExpressionMatch &m, const QHash<int, QString> &names, const QStringList &base)
{
	QList<int> groups = names.keys();
	std::sort(groups.begin(), groups.end());
	for (int group : std::as_const(groups)) {
		if (group > m.lastCapturedIndex() || m.capturedLength(group) <= 0) {
			continue;
		}
		tokens << Token { int(m.capturedStart(group)), int(m.capturedLength(group)), withScope(base, names.value(group)) };
	}
}

QString fillBackrefs(const QString &end, const QRegularExpressionMatch &begin)
{
	QString out;
	for (int i = 0; i < end.size(); ++i) {
		if (end.at(i) == QLatin1Char('\\') && i + 1 < end.size() && end.at(i + 1).isDigit()) {
			out += QRegularExpression::escape(begin.captured(end.at(i + 1).digitValue()));
			++i;
		} else {
			out += end.at(i);
			if (end.at(i) == QLatin1Char('\\') && i + 1 < end.size()) {
				out += end.at(++i); // keep \\ and other escapes intact
			}
		}
	}
	return out;
}

const QRegularExpression &endRegex(const QString &pattern)
{
	static QHash<QString, QRegularExpression> cache;
	auto it = cache.find(pattern);
	if (it == cache.end()) {
		if (cache.size() > 4000) {
			cache.clear();
		}
		it = cache.insert(pattern, compile(pattern));
	}
	return it.value();
}

} // namespace

const Rule *Grammar::ruleFor(const QString &include) const
{
	return lookup(this, m_repository, m_root, include);
}

Grammar::~Grammar()
{
	qDeleteAll(m_rules);
}

QString stackKey(const Stack &stack)
{
	QString key;
	for (const Frame &f : stack) {
		key += QString::number(quintptr(f.rule), 16) + QLatin1Char('|') + f.end + QLatin1Char('|') + f.scopes.join(QLatin1Char(' ')) + QLatin1Char('|')
			+ f.outer.join(QLatin1Char(' ')) + QLatin1Char('\n');
	}
	return key;
}

QList<Token> Grammar::tokenizeLine(const QString &line, Stack &stack) const
{
	QList<Token> tokens;
	// Grammars match the line break ($ and \n), so the line is matched with one.
	const QString text = line + QLatin1Char('\n');
	const int length = int(text.size());
	int pos = 0;
	int stuck = 0;
	for (int guard = 0; pos < length && guard < 5000; ++guard) {
		const Frame *frame = stack.isEmpty() ? nullptr : &stack.last();
		const QStringList scopes = frame ? frame->scopes : QStringList { m_scopeName };
		const Rule *container = frame ? frame->rule : m_root;

		QRegularExpressionMatch best;
		const Rule *bestRule = nullptr;
		int bestStart = INT_MAX;
		for (const Rule *rule : candidates(container)) {
			const QRegularExpression &re = rule->matches() ? rule->match : rule->begin;
			const QRegularExpressionMatch m = re.match(text, pos);
			if (m.hasMatch() && m.capturedStart() < bestStart) {
				best = m;
				bestRule = rule;
				bestStart = int(m.capturedStart());
				if (bestStart == pos) {
					break; // nothing can come earlier
				}
			}
		}
		QRegularExpressionMatch endMatch;
		if (frame) {
			endMatch = endRegex(frame->end).match(text, pos);
		}
		const bool useEnd = endMatch.hasMatch()
			&& (int(endMatch.capturedStart()) < bestStart || (int(endMatch.capturedStart()) == bestStart && !frame->rule->applyEndPatternLast));
		if (!useEnd && !bestRule) {
			tokens << Token { pos, length - pos, scopes };
			break;
		}
		const QRegularExpressionMatch &m = useEnd ? endMatch : best;
		const int start = int(m.capturedStart());
		const int end = int(m.capturedEnd());
		if (start > pos) {
			tokens << Token { pos, start - pos, scopes };
		}
		const int depthBefore = int(stack.size());
		if (useEnd) {
			const QStringList outer = frame->outer;
			const QHash<int, QString> names = frame->rule->endCaptures;
			stack.removeLast();
			tokens << Token { start, end - start, outer };
			addCaptures(tokens, m, names, outer);
		} else if (bestRule->matches()) {
			const QStringList s = withScope(scopes, bestRule->name);
			tokens << Token { start, end - start, s };
			addCaptures(tokens, m, bestRule->captures, s);
		} else {
			const QStringList outer = withScope(scopes, bestRule->name);
			tokens << Token { start, end - start, outer };
			addCaptures(tokens, m, bestRule->beginCaptures, outer);
			Frame f;
			f.rule = bestRule;
			f.end = bestRule->endBackrefs ? fillBackrefs(bestRule->end, m) : bestRule->end;
			f.outer = outer;
			f.scopes = withScope(outer, bestRule->contentName);
			stack << f;
		}
		if (end == pos) {
			// An empty match: fine once (a begin or end that only changes the stack), but a rule
			// that matches nothing again and again would loop forever.
			if (int(stack.size()) == depthBefore || ++stuck > 2) {
				tokens << Token { pos, 1, scopes };
				++pos;
				stuck = 0;
			}
		} else {
			pos = end;
			stuck = 0;
		}
	}
	// Clip to the line itself (the added line break is not part of it).
	QList<Token> out;
	for (Token t : std::as_const(tokens)) {
		t.length = qMin(t.start + t.length, int(line.size())) - t.start;
		if (t.length > 0) {
			out << t;
		}
	}
	return out;
}

Registry &Registry::instance()
{
	static Registry r;
	return r;
}

QString Registry::addFile(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = f.errorString();
		}
		return QString();
	}
	const QByteArray data = f.readAll();
	const QByteArray head = data.left(200).trimmed();
	if (head.startsWith('<')) {
		return add(plistToJson(data, error), error);
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
	if (parseError.error != QJsonParseError::NoError) {
		if (error) {
			*error = parseError.errorString();
		}
		return QString();
	}
	return add(doc.object(), error);
}

QString Registry::add(const QJsonObject &json, QString *error)
{
	const QString scope = json.value(QStringLiteral("scopeName")).toString();
	if (scope.isEmpty()) {
		if (error && error->isEmpty()) {
			*error = QStringLiteral("no scopeName");
		}
		return QString();
	}
	auto grammar = std::make_shared<Grammar>();
	grammar->m_scopeName = scope;
	Builder builder { grammar.get() };
	QJsonObject root;
	root.insert(QStringLiteral("patterns"), json.value(QStringLiteral("patterns")));
	grammar->m_root = builder.build(root);
	const QJsonObject repository = json.value(QStringLiteral("repository")).toObject();
	for (auto it = repository.constBegin(); it != repository.constEnd(); ++it) {
		grammar->m_repository.insert(it.key(), builder.build(it.value().toObject()));
	}
	// Grammars stay alive for the whole run: open editors keep stacks that point into them.
	static QList<std::shared_ptr<Grammar>> keepAlive;
	keepAlive << grammar;
	m_grammars.insert(scope, grammar);
	return scope;
}

std::shared_ptr<const Grammar> Registry::grammar(const QString &scopeName) const
{
	return m_grammars.value(scopeName);
}

void Registry::clear()
{
	m_grammars.clear();
}

QString translatePattern(const QString &p)
{
	// Oniguruma's \h is a hex digit; PCRE's is horizontal space.
	QString out;
	out.reserve(p.size());
	bool inClass = false;
	for (int i = 0; i < p.size(); ++i) {
		const QChar c = p.at(i);
		if (c == QLatin1Char('\\') && i + 1 < p.size()) {
			const QChar n = p.at(i + 1);
			if (n == QLatin1Char('h')) {
				out += inClass ? QStringLiteral("0-9A-Fa-f") : QStringLiteral("[0-9A-Fa-f]");
			} else if (n == QLatin1Char('H') && !inClass) {
				out += QStringLiteral("[^0-9A-Fa-f]");
			} else {
				out += c;
				out += n;
			}
			++i;
			continue;
		}
		if (c == QLatin1Char('[') && !inClass) {
			inClass = true;
		} else if (c == QLatin1Char(']') && inClass) {
			inClass = false;
		}
		out += c;
	}
	return out;
}

namespace {

QJsonValue readPlistValue(QXmlStreamReader &xml);

QJsonObject readDict(QXmlStreamReader &xml)
{
	QJsonObject o;
	QString key;
	while (xml.readNextStartElement()) {
		if (xml.name() == QLatin1String("key")) {
			key = xml.readElementText();
		} else {
			o.insert(key, readPlistValue(xml));
		}
	}
	return o;
}

QJsonValue readPlistValue(QXmlStreamReader &xml)
{
	const QStringView name = xml.name();
	if (name == QLatin1String("dict")) {
		return readDict(xml);
	}
	if (name == QLatin1String("array")) {
		QJsonArray a;
		while (xml.readNextStartElement()) {
			a.append(readPlistValue(xml));
		}
		return a;
	}
	if (name == QLatin1String("true") || name == QLatin1String("false")) {
		const bool value = name == QLatin1String("true");
		xml.skipCurrentElement();
		return value;
	}
	if (name == QLatin1String("integer")) {
		return xml.readElementText().toLongLong();
	}
	return xml.readElementText(); // string, real, date
}

} // namespace

QJsonObject plistToJson(const QByteArray &data, QString *error)
{
	QXmlStreamReader xml(data);
	while (xml.readNextStartElement()) {
		if (xml.name() == QLatin1String("plist")) {
			continue;
		}
		if (xml.name() == QLatin1String("dict")) {
			return readDict(xml);
		}
		xml.skipCurrentElement();
	}
	if (error) {
		*error = xml.hasError() ? xml.errorString() : QStringLiteral("no <dict> in the plist");
	}
	return {};
}

} // namespace TextMate
