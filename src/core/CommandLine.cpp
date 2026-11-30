#include "core/CommandLine.h"

#include <QCoreApplication>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

namespace CommandLine {

QStringList tokenize(const QString &line, QString *error)
{
	QStringList out;
	QString cur;
	bool inToken = false;
	QChar quote;
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line.at(i);
		if (!quote.isNull()) {
			if (ch == QLatin1Char('\\') && i + 1 < line.size() && (line.at(i + 1) == quote || line.at(i + 1) == QLatin1Char('\\'))) {
				cur += line.at(++i);
			} else if (ch == quote) {
				quote = QChar();
			} else {
				cur += ch;
			}
			continue;
		}
		if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
			quote = ch;
			inToken = true;
		} else if (ch.isSpace()) {
			if (inToken) {
				out << cur;
				cur.clear();
				inToken = false;
			}
		} else {
			cur += ch;
			inToken = true;
		}
	}
	if (!quote.isNull() && error) {
		*error = QCoreApplication::translate("CommandSystem", "A quote is not closed");
	}
	if (inToken) {
		out << cur;
	}
	return out;
}

static QString stripPrefix(QString name)
{
	name = name.toUpper();
	if (name.startsWith(QLatin1String("COMMAND."))) {
		name.remove(0, 8);
	} else if (name == QLatin1String("COMMAND")) {
		name.clear();
	}
	return name;
}

Call parse(const QString &line)
{
	Call call;
	QStringList tokens = tokenize(line.trimmed(), &call.error);
	if (tokens.isEmpty()) {
		return call;
	}
	call.name = stripPrefix(tokens.takeFirst());
	static const QRegularExpression namedArg(QStringLiteral("^([A-Za-z_][A-Za-z0-9_-]*)=(.*)$"), QRegularExpression::DotMatchesEverythingOption);
	for (const QString &t : std::as_const(tokens)) {
		const QRegularExpressionMatch m = namedArg.match(t);
		if (m.hasMatch()) {
			call.named.insert(m.captured(1).toLower(), m.captured(2));
		} else {
			call.args << t;
		}
	}
	return call;
}

QString slug(const QString &text)
{
	QString out;
	bool gap = false;
	for (const QChar ch : text.section(QLatin1Char('\t'), 0, 0)) {
		if (ch.isLetterOrNumber()) {
			if (gap && !out.isEmpty()) {
				out += QLatin1Char('_');
			}
			out += ch.toUpper();
			gap = false;
		} else if (ch != QLatin1Char('&') && ch != QLatin1Char('\'')) {
			gap = true;
		}
	}
	return out;
}

QString canonicalName(const QString &commandId, const QString &category, const QString &extensionId)
{
	if (!extensionId.isEmpty()) {
		QStringList parts { slug(extensionId) };
		for (const QString &p : commandId.split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
			parts << slug(p);
		}
		return QStringLiteral("EXT.") + parts.join(QLatin1Char('.'));
	}
	const int colon = commandId.indexOf(QStringLiteral(": "));
	if (colon > 0 && colon < 30) {
		return slug(commandId.left(colon)) + QLatin1Char('.') + slug(commandId.mid(colon + 2));
	}
	return (category.isEmpty() ? QStringLiteral("GENERAL") : category.toUpper()) + QLatin1Char('.') + slug(commandId);
}

QString resolve(const QString &name, const QStringList &names, QStringList *ambiguous)
{
	const QString n = stripPrefix(name);
	if (n.isEmpty()) {
		return QString();
	}
	if (names.contains(n)) {
		return n;
	}
	QStringList hits;
	for (const QString &c : names) {
		if (c.endsWith(QLatin1Char('.') + n)) {
			hits << c;
		}
	}
	if (hits.isEmpty()) {
		for (const QString &c : names) {
			if (c.startsWith(n)) {
				hits << c;
			}
		}
	}
	if (hits.size() == 1) {
		return hits.first();
	}
	if (ambiguous) {
		*ambiguous = hits;
	}
	return QString();
}

static int distance(const QString &a, const QString &b)
{
	QList<int> prev(b.size() + 1), cur(b.size() + 1);
	for (int j = 0; j <= b.size(); ++j) {
		prev[j] = j;
	}
	for (int i = 1; i <= a.size(); ++i) {
		cur[0] = i;
		for (int j = 1; j <= b.size(); ++j) {
			cur[j] = std::min({ prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a.at(i - 1) == b.at(j - 1) ? 0 : 1) });
		}
		std::swap(prev, cur);
	}
	return prev[b.size()];
}

QStringList suggestions(const QString &name, const QStringList &names, int max)
{
	const QString n = stripPrefix(name);
	const QString last = n.section(QLatin1Char('.'), -1);
	QList<QPair<int, QString>> scored;
	for (const QString &c : names) {
		const int d = std::min(distance(n, c), distance(last, c.section(QLatin1Char('.'), -1)) + 1);
		// Too far to be a typo: more than a third of the name changed.
		if (d <= std::max(2, int(last.size()) / 3) || c.contains(last)) {
			scored << qMakePair(c.contains(last) && !last.isEmpty() ? std::min(d, 2) : d, c);
		}
	}
	std::sort(scored.begin(), scored.end());
	QStringList out;
	for (int i = 0; i < scored.size() && out.size() < max; ++i) {
		out << scored.at(i).second;
	}
	return out;
}

QStringList complete(const QString &prefix, const QStringList &names, int max)
{
	const QString p = stripPrefix(prefix);
	QStringList out;
	for (const QString &c : names) {
		if (c.startsWith(p) || c.contains(QLatin1Char('.') + p)) {
			out << c;
		}
	}
	std::sort(out.begin(), out.end());
	if (out.size() > max) {
		out.erase(out.begin() + max, out.end());
	}
	return out;
}

namespace {

struct Node {
	enum Kind { Line, Repeat, If, Group, Call, Set } kind = Line;
	QString text; // the line, the count, the condition, the function name, "name value"
	int line = 0;
	QList<Node> body;
	QList<Node> elseBody;
};

QString keyword(const QString &line, QString *rest)
{
	QString head = line.section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty);
	*rest = line.section(QLatin1Char(' '), 1, -1, QString::SectionSkipEmpty).trimmed();
	return stripPrefix(head);
}

} // namespace

QList<Step> expand(const QString &script, QHash<QString, QString> variables, QString *error, int maxSteps)
{
	const auto fail = [error](int line, const QString &message) {
		if (error && error->isEmpty()) {
			*error = QCoreApplication::translate("CommandSystem", "Line %1: %2").arg(line).arg(message);
		}
	};
	// Parse into blocks.
	QHash<QString, QList<Node>> functions;
	QList<Node> root;
	QList<QList<Node> *> stack { &root };
	QList<Node *> open; // the REPEAT / IF / BEGIN / FUNCTION each END closes
	QList<bool> inElse;
	QString functionName;
	const QStringList lines = script.split(QLatin1Char('\n'));
	for (int i = 0; i < lines.size(); ++i) {
		const QString text = lines.at(i).trimmed();
		const int number = i + 1;
		if (text.isEmpty() || text.startsWith(QLatin1Char('#'))) {
			continue;
		}
		QString rest;
		const QString kw = keyword(text, &rest);
		Node node;
		node.line = number;
		node.text = rest;
		if (kw == QLatin1String("REPEAT") || kw == QLatin1String("IF") || kw == QLatin1String("BEGIN") || kw == QLatin1String("FUNCTION")) {
			node.kind = kw == QLatin1String("REPEAT") ? Node::Repeat : kw == QLatin1String("IF") ? Node::If : Node::Group;
			if (kw == QLatin1String("FUNCTION")) {
				if (rest.isEmpty() || !open.isEmpty()) {
					fail(number, QCoreApplication::translate("CommandSystem", "FUNCTION needs a name and can't be inside another block"));
					return {};
				}
				functionName = rest.toUpper();
			}
			stack.last()->append(node);
			Node *added = &stack.last()->last();
			open << added;
			inElse << false;
			stack << &added->body;
			continue;
		}
		if (kw == QLatin1String("ELSE")) {
			if (open.isEmpty() || open.last()->kind != Node::If || inElse.last()) {
				fail(number, QCoreApplication::translate("CommandSystem", "ELSE without IF"));
				return {};
			}
			inElse.last() = true;
			stack.last() = &open.last()->elseBody;
			continue;
		}
		if (kw == QLatin1String("END")) {
			if (open.isEmpty()) {
				fail(number, QCoreApplication::translate("CommandSystem", "END without a block to close"));
				return {};
			}
			open.removeLast();
			inElse.removeLast();
			stack.removeLast();
			if (open.isEmpty() && !functionName.isEmpty()) {
				functions.insert(functionName, root.takeLast().body);
				functionName.clear();
			}
			continue;
		}
		if (kw == QLatin1String("CALL")) {
			node.kind = Node::Call;
		} else if (kw == QLatin1String("SET")) {
			node.kind = Node::Set;
		} else {
			node.text = text;
		}
		stack.last()->append(node);
	}
	if (!open.isEmpty()) {
		fail(open.last()->line, QCoreApplication::translate("CommandSystem", "This block has no END"));
		return {};
	}

	// Run the blocks with the variables.
	QList<Step> steps;
	static const QRegularExpression var(QStringLiteral("\\$\\{([A-Za-z_][A-Za-z0-9_]*)\\}|\\$([A-Za-z_][A-Za-z0-9_]*)"));
	const auto substitute = [&variables](const QString &s) {
		QString out;
		int last = 0;
		auto it = var.globalMatch(s);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			const QString name = (m.captured(1).isEmpty() ? m.captured(2) : m.captured(1)).toLower();
			out += s.mid(last, m.capturedStart() - last);
			out += variables.contains(name) ? variables.value(name) : m.captured(0);
			last = m.capturedEnd();
		}
		return out + s.mid(last);
	};
	int depth = 0;
	std::function<bool(const QList<Node> &)> run = [&](const QList<Node> &nodes) -> bool {
		for (const Node &n : nodes) {
			switch (n.kind) {
			case Node::Line:
				if (steps.size() >= maxSteps) {
					fail(n.line, QCoreApplication::translate("CommandSystem", "More than %1 steps; stopped so it can't run forever").arg(maxSteps));
					return false;
				}
				steps << Step { substitute(n.text), n.line };
				break;
			case Node::Set: {
				const QString name = n.text.section(QLatin1Char(' '), 0, 0).toLower();
				QString value = substitute(n.text.section(QLatin1Char(' '), 1).trimmed());
				if (value.size() >= 2 && (value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))) {
					value = value.mid(1, value.size() - 2);
				}
				if (name.isEmpty()) {
					fail(n.line, QCoreApplication::translate("CommandSystem", "SET needs a name"));
					return false;
				}
				variables.insert(name, value);
				break;
			}
			case Node::Repeat: {
				bool ok = false;
				const int count = substitute(n.text).toInt(&ok);
				if (!ok || count < 0) {
					fail(n.line, QCoreApplication::translate("CommandSystem", "REPEAT needs a count of 0 or more"));
					return false;
				}
				for (int k = 0; k < count; ++k) {
					variables.insert(QStringLiteral("index"), QString::number(k + 1));
					if (!run(n.body)) {
						return false;
					}
				}
				break;
			}
			case Node::If: {
				const QStringList t = tokenize(substitute(n.text));
				bool truth;
				if (t.size() == 3 && (t.at(1) == QLatin1String("==") || t.at(1) == QLatin1String("!="))) {
					truth = (t.at(0) == t.at(2)) == (t.at(1) == QLatin1String("=="));
				} else if (t.size() == 1) {
					truth = !t.first().isEmpty() && t.first() != QLatin1String("0") && t.first().compare(QLatin1String("false"), Qt::CaseInsensitive) != 0;
				} else {
					fail(n.line, QCoreApplication::translate("CommandSystem", "IF takes \"value\", \"a == b\" or \"a != b\""));
					return false;
				}
				if (!run(truth ? n.body : n.elseBody)) {
					return false;
				}
				break;
			}
			case Node::Group:
				if (!run(n.body)) {
					return false;
				}
				break;
			case Node::Call: {
				const QString name = substitute(n.text).toUpper();
				if (!functions.contains(name)) {
					fail(n.line, QCoreApplication::translate("CommandSystem", "No FUNCTION %1").arg(name));
					return false;
				}
				if (++depth > 64) {
					fail(n.line, QCoreApplication::translate("CommandSystem", "CALL goes more than 64 levels deep"));
					return false;
				}
				const bool ok = run(functions.value(name));
				--depth;
				if (!ok) {
					return false;
				}
				break;
			}
			}
		}
		return true;
	};
	if (!run(root)) {
		return {};
	}
	return steps;
}

}
