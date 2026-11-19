// Symbolic prediction from the code around the caret: a line written like an earlier one with
// names exchanged, and sequences over ordered lists (fields, parameters, enum members).
#include "completion/prediction/Prediction.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace Completion::Predictors {

QList<LineToken> splitLine(const QString &line)
{
	QList<LineToken> out;
	int i = 0;
	while (i < line.size()) {
		const QChar c = line.at(i);
		if (c.isSpace()) {
			++i;
			continue;
		}
		LineToken t;
		t.start = i;
		if (isWordChar(c)) {
			while (i < line.size() && isWordChar(line.at(i))) {
				++i;
			}
			t.word = true;
		} else {
			++i;
		}
		t.text = line.mid(t.start, i - t.start);
		out << t;
	}
	return out;
}

namespace {

// Replaces whole words and camel / snake parts of words: width→height turns setWidth into setHeight.
QString exchange(const QString &word, const QHash<QString, QString> &map)
{
	const auto exact = map.constFind(word);
	if (exact != map.cend()) {
		return *exact;
	}
	for (auto it = map.cbegin(); it != map.cend(); ++it) {
		if (it.key().size() < 3) {
			continue; // "x" inside "max" is not the same name
		}
		const QString from = it.key();
		const QString to = it.value();
		const QString fromCap = from.at(0).toUpper() + from.mid(1);
		const QString toCap = to.isEmpty() ? to : to.at(0).toUpper() + to.mid(1);
		if (word.contains(fromCap)) {
			return QString(word).replace(fromCap, toCap);
		}
		if (word.startsWith(from + QLatin1Char('_')) || word.endsWith(QLatin1Char('_') + from) || (word.startsWith(from) && word.size() > from.size() && word.at(from.size()).isUpper())) {
			return QString(word).replace(from, to);
		}
	}
	return word;
}

QString applyMap(const QString &text, const QHash<QString, QString> &map)
{
	QString out;
	int i = 0;
	while (i < text.size()) {
		if (isWordChar(text.at(i))) {
			const int start = i;
			while (i < text.size() && isWordChar(text.at(i))) {
				++i;
			}
			out += exchange(text.mid(start, i - start), map);
		} else {
			out += text.at(i++);
		}
	}
	return out;
}

} // namespace

QList<Candidate> analogy(const SynthesisInput &in)
{
	QList<Candidate> out;
	const CursorContext &c = in.context;
	const QString current = c.linePrefix.trimmed();
	if (current.size() < 3 || !c.lineSuffix.trimmed().remove(QRegularExpression(QStringLiteral("^[)\\]};,\"']*$"))).isEmpty()) {
		return out;
	}
	const QList<LineToken> typed = splitLine(current);
	if (typed.size() < 2) {
		return out;
	}
	const bool partial = !c.prefix.isEmpty();
	const QStringView text(in.request.text);
	const int lineStart = in.request.position - int(c.linePrefix.size());
	QSet<QString> seen;
	int pos = lineStart - 1;
	for (int scanned = 0; scanned < 300 && pos > 0 && !in.cancel.stop(); ++scanned) {
		const int begin = int(text.lastIndexOf(QLatin1Char('\n'), pos - 1)) + 1;
		const QString line = text.mid(begin, pos - begin).toString().trimmed();
		pos = begin - 1;
		if (line.size() <= current.size() || line.startsWith(QLatin1String("//")) || line.startsWith(QLatin1Char('#'))) {
			continue;
		}
		const QList<LineToken> earlier = splitLine(line);
		if (earlier.size() <= typed.size() - (partial ? 1 : 0)) {
			continue;
		}
		QHash<QString, QString> map; // earlier name → current name
		QHash<QString, QString> back;
		int same = 0;
		bool ok = true;
		for (int i = 0; i < typed.size() && ok; ++i) {
			const LineToken &a = typed.at(i);
			const LineToken &b = earlier.at(i);
			const bool last = i == typed.size() - 1;
			if (a.text == b.text) {
				same += a.word || a.text.size() > 0 ? 1 : 0;
				continue;
			}
			if (last && partial && b.word && b.text.startsWith(a.text)) {
				continue; // the word being typed
			}
			if (a.word && b.word && !in.rules.isKeyword(a.text) && !in.rules.isKeyword(b.text) && !(last && partial)) {
				if ((map.contains(b.text) && map.value(b.text) != a.text) || (back.contains(a.text) && back.value(a.text) != b.text)) {
					ok = false;
				}
				map.insert(b.text, a.text);
				back.insert(a.text, b.text);
				continue;
			}
			ok = false;
		}
		if (!ok || same < 2 || map.size() > 2 || map.size() >= same) {
			continue;
		}
		// The rest of the earlier line after the matched tokens.
		const LineToken &lastTyped = typed.last();
		const LineToken &lastEarlier = earlier.at(typed.size() - 1);
		QString rest;
		if (partial && lastEarlier.text != lastTyped.text) {
			rest = lastEarlier.text.mid(lastTyped.text.size()) + line.mid(lastEarlier.start + lastEarlier.text.size());
		} else {
			rest = line.mid(lastEarlier.start + lastEarlier.text.size());
			if (c.linePrefix.endsWith(QLatin1Char(' '))) {
				rest = rest.trimmed(); // the space is typed already
			}
		}
		rest = applyMap(rest, map);
		if (rest.trimmed().isEmpty() || seen.contains(rest)) {
			continue;
		}
		seen.insert(rest);
		Candidate cand;
		cand.origin = Origin::Prediction;
		cand.rule = map.isEmpty() ? QStringLiteral("repeat") : QStringLiteral("analogy");
		cand.insertText = c.prefix + rest;
		cand.replaceBefore = int(c.prefix.size());
		cand.label = current + rest;
		const double distance = qMin(1.0, scanned / 120.0);
		cand.confidence = qBound(0.2, 0.42 + 0.06 * qMin(same, 6) - 0.08 * map.size() - 0.2 * distance, 0.9);
		out << cand;
		if (out.size() >= 3) {
			break;
		}
	}
	return out;
}

QList<Candidate> sequence(const SynthesisInput &in)
{
	QList<Candidate> out;
	const CursorContext &c = in.context;
	if (in.request.mode != Mode::Inline || !c.linePrefix.trimmed().isEmpty() || !c.lineSuffix.trimmed().isEmpty()) {
		return out;
	}
	// The two lines above.
	const QStringView text(in.request.text);
	const int lineStart = in.request.position - int(c.linePrefix.size());
	QStringList above;
	int pos = lineStart - 1;
	while (above.size() < 2 && pos > 0) {
		const int begin = int(text.lastIndexOf(QLatin1Char('\n'), pos - 1)) + 1;
		const QString line = text.mid(begin, pos - begin).toString();
		pos = begin - 1;
		if (line.trimmed().isEmpty()) {
			break; // a blank line ends the sequence
		}
		above.prepend(line);
	}
	if (above.size() < 2) {
		return out;
	}
	const QList<LineToken> a = splitLine(above.at(0));
	const QList<LineToken> b = splitLine(above.at(1));
	if (a.size() != b.size() || a.size() < 2) {
		return out;
	}
	QList<QPair<QString, QString>> diffs;
	for (int i = 0; i < a.size(); ++i) {
		if (a.at(i).text != b.at(i).text) {
			if (!a.at(i).word || !b.at(i).word) {
				return out;
			}
			diffs << qMakePair(a.at(i).text, b.at(i).text);
		}
	}
	if (diffs.isEmpty()) {
		return out;
	}
	// The base pair: the shortest; every other difference must be a variant of it.
	auto base = diffs.first();
	for (const auto &d : diffs) {
		if (d.first.size() < base.first.size()) {
			base = d;
		}
	}
	QHash<QString, QString> map { { base.first, base.second } };
	for (const auto &d : diffs) {
		if (exchange(d.first, map) != d.second) {
			return out;
		}
	}
	// Ordered lists the pair may come from.
	QList<QStringList> lists;
	QHash<QString, QStringList> byContainer;
	QHash<int, QStringList> params;
	for (int i = 0; i < in.model.symbols.size(); ++i) {
		const Symbol &s = in.model.symbols.at(i);
		if ((s.kind == SymbolKind::Field || s.kind == SymbolKind::EnumMember || s.kind == SymbolKind::Property) && !s.container.isEmpty()) {
			byContainer[s.container] << s.name;
		} else if (s.kind == SymbolKind::Parameter) {
			params[in.model.symbolScope.at(i)] << s.name;
		}
	}
	for (const QStringList &l : std::as_const(byContainer)) {
		lists << l;
	}
	if (c.function >= 0) {
		lists << params.value(c.function);
	}
	const auto candidates = [&](const QString &name) {
		// Fields are often written without their prefix: m_width ~ width.
		QStringList names { name };
		const QString bare = Template::bareName(name);
		if (bare != name) {
			names << bare;
		}
		return names;
	};
	for (const QStringList &list : lists) {
		for (int i = 0; i + 2 < list.size() + 1; ++i) {
			if (i + 1 >= list.size()) {
				break;
			}
			const QString x = list.at(i);
			const QString y = list.at(i + 1);
			const bool match = (candidates(x).contains(base.first) || Template::bareName(x) == base.first)
				&& (candidates(y).contains(base.second) || Template::bareName(y) == base.second);
			if (!match || i + 2 >= list.size()) {
				continue;
			}
			const QString nextFull = list.at(i + 2);
			const QString next = base.second == y ? nextFull : Template::bareName(nextFull);
			const QString line = applyMap(above.at(1), { { base.second, next } });
			Candidate cand;
			cand.origin = Origin::Prediction;
			cand.rule = QStringLiteral("sequence");
			cand.insertText = line.trimmed();
			cand.label = cand.insertText;
			cand.confidence = 0.78;
			// The new line's indentation is the one of the lines above.
			const QString indent = above.at(1).left(above.at(1).size() - QString(above.at(1)).remove(QRegularExpression(QStringLiteral("^\\s+"))).size());
			if (indent != c.linePrefix) {
				cand.insertText = indent.mid(c.linePrefix.size()) + cand.insertText;
				if (c.linePrefix.size() > indent.size()) {
					continue;
				}
			}
			out << cand;
			return out;
		}
	}
	return out;
}

} // namespace Completion::Predictors
