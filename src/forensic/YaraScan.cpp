#include "forensic/YaraScan.h"

#include <QRegularExpression>

namespace YaraScan {

namespace {
QByteArray hexToBytes(const QString &inside)
{
	QString hex = inside;
	hex.remove(QRegularExpression(QStringLiteral("\\s")));
	if (hex.isEmpty() || hex.size() % 2 != 0) {
		return {};
	}
	return QByteArray::fromHex(hex.toLatin1());
}
} // namespace

QList<Rule> parseRules(const QString &text, QStringList *errors)
{
	QList<Rule> rules;
	// rule NAME { ... }  — brace-balanced bodies, one level (no nested braces but hex { .. } handled).
	static const QRegularExpression head(QStringLiteral("\\brule\\s+([A-Za-z_][A-Za-z0-9_]*)\\s*\\{"));
	QRegularExpressionMatchIterator it = head.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		Rule rule;
		rule.name = m.captured(1);
		const int bodyStart = m.capturedEnd();
		// Find the matching closing brace, counting braces (hex strings use braces too).
		int depth = 1, i = bodyStart;
		for (; i < text.size() && depth > 0; ++i) {
			if (text[i] == QLatin1Char('{')) ++depth;
			else if (text[i] == QLatin1Char('}')) --depth;
		}
		const QString body = text.mid(bodyStart, i - bodyStart - 1);

		// strings: $id = "text"  or  $id = { AA BB }
		static const QRegularExpression txt(QStringLiteral("\\$\\w+\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\""));
		for (auto t = txt.globalMatch(body); t.hasNext();) {
			QString s = t.next().captured(1);
			s.replace(QLatin1String("\\\\"), QLatin1String("\\")).replace(QLatin1String("\\\""), QLatin1String("\""))
				.replace(QLatin1String("\\n"), QLatin1String("\n")).replace(QLatin1String("\\t"), QLatin1String("\t"));
			rule.strings.append(s.toUtf8());
		}
		static const QRegularExpression hx(QStringLiteral("\\$\\w+\\s*=\\s*\\{([0-9A-Fa-f\\s]+)\\}"));
		for (auto t = hx.globalMatch(body); t.hasNext();) {
			const QByteArray b = hexToBytes(t.next().captured(1));
			if (!b.isEmpty()) rule.strings.append(b);
		}

		// condition
		static const QRegularExpression anyOf(QStringLiteral("(?i)any\\s+of\\s+them"));
		static const QRegularExpression allOf(QStringLiteral("(?i)all\\s+of\\s+them"));
		static const QRegularExpression nOf(QStringLiteral("(?i)\\b(\\d+)\\s+of\\s+them"));
		const QRegularExpressionMatch nm = nOf.match(body);
		if (allOf.match(body).hasMatch()) {
			rule.mode = Mode::AllOf;
		} else if (nm.hasMatch()) {
			rule.mode = Mode::NOf;
			rule.n = nm.captured(1).toInt();
		} else {
			rule.mode = Mode::AnyOf; // default and "any of them"
		}

		if (rule.strings.isEmpty()) {
			if (errors) *errors << QStringLiteral("rule %1: no supported strings").arg(rule.name);
			continue;
		}
		rules.append(rule);
	}
	return rules;
}

int matchCount(const QByteArray &data, const Rule &rule)
{
	int hits = 0;
	for (const QByteArray &s : rule.strings) {
		if (!s.isEmpty() && data.contains(s)) {
			++hits;
		}
	}
	return hits;
}

bool matches(const QByteArray &data, const Rule &rule)
{
	const int hits = matchCount(data, rule);
	switch (rule.mode) {
	case Mode::AllOf: return hits == rule.strings.size();
	case Mode::NOf: return hits >= rule.n;
	case Mode::AnyOf: default: return hits > 0;
	}
}

QStringList scan(const QByteArray &data, const QList<Rule> &rules)
{
	QStringList hit;
	for (const Rule &r : rules) {
		if (matches(data, r)) {
			hit << r.name;
		}
	}
	return hit;
}

} // namespace YaraScan
