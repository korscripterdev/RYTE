#include "reverse/BinaryDiff.h"

#include "core/Diff.h"

#include <QHash>
#include <QRegularExpression>

namespace BinaryDiff {

namespace {

struct Facts {
	QStringList body;
	QList<quint64> calls; // in the order they appear, each once
	size_t hash = 0;
};

Facts factsOf(const Side &side, quint64 address, const std::function<QString(quint64)> &nameOf = {})
{
	Facts f;
	const Disasm::Function fn = Disasm::analyze(side.arch, [&](quint64 a, int n) { return FunctionScanner::read(side.info, side.data, a, n); }, address, QString());
	static const QRegularExpression number(QStringLiteral("(?<![\\w])#?-?(0x[0-9a-fA-F]+|\\d+)\\b")); // not the 16 of x16
	for (const Disasm::Block &b : fn.blocks) {
		for (const Disasm::Insn &i : b.insns) {
			QString operands = i.operands;
			if (const QString name = i.target && nameOf ? nameOf(i.target) : QString(); !name.isEmpty()) {
				operands = name;
			} else if (i.target || i.ref) {
				// shortcut: every number in an instruction that points somewhere becomes "addr"; offsets in the same instruction are lost too.
				operands.replace(number, QStringLiteral("addr"));
			}
			f.body << (operands.isEmpty() ? i.mnemonic : i.mnemonic + QLatin1Char(' ') + operands);
			if (i.isCall && i.target && !f.calls.contains(i.target)) {
				f.calls << i.target;
			}
		}
	}
	f.hash = qHash(f.body.join(QLatin1Char('\n')));
	return f;
}

bool autoNamed(const QString &name)
{
	return name.isEmpty() || name.startsWith(QLatin1String("sub_"));
}

} // namespace

QStringList body(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, quint64 address, const std::function<QString(quint64)> &nameOf)
{
	return factsOf(Side { arch, info, data, {} }, address, nameOf).body;
}

double similarity(const QStringList &a, const QStringList &b)
{
	if (a.isEmpty() && b.isEmpty()) {
		return 1;
	}
	qsizetype changed = 0;
	for (const Diff::Hunk &h : Diff::lines(a, b)) {
		changed += qMax(h.leftCount, h.rightCount);
	}
	return qMax(0.0, 1.0 - double(changed) / double(qMax(a.size(), b.size())));
}

QList<Pair> compare(const Side &a, const Side &b, const std::atomic_bool *cancel)
{
	QHash<quint64, Facts> factsA, factsB;
	QHash<quint64, QString> namesA, namesB;
	for (const FunctionScanner::Function &f : a.functions) {
		if (cancel && cancel->load()) {
			return {};
		}
		factsA.insert(f.address, factsOf(a, f.address));
		namesA.insert(f.address, f.name);
	}
	for (const FunctionScanner::Function &f : b.functions) {
		if (cancel && cancel->load()) {
			return {};
		}
		factsB.insert(f.address, factsOf(b, f.address));
		namesB.insert(f.address, f.name);
	}
	QHash<quint64, quint64> aToB, bToA;
	QHash<quint64, Pair::How> how;
	const auto match = [&](quint64 x, quint64 y, Pair::How h) {
		aToB.insert(x, y);
		bToA.insert(y, x);
		how.insert(x, h);
	};
	// 1. The same name on both sides, when it names one function on each.
	const auto byName = [](const QHash<quint64, QString> &names) {
		QHash<QString, QList<quint64>> out;
		for (auto it = names.cbegin(); it != names.cend(); ++it) {
			if (!autoNamed(it.value())) {
				out[it.value()] << it.key();
			}
		}
		return out;
	};
	const QHash<QString, QList<quint64>> nameToA = byName(namesA), nameToB = byName(namesB);
	for (auto it = nameToA.cbegin(); it != nameToA.cend(); ++it) {
		const QList<quint64> other = nameToB.value(it.key());
		if (it->size() == 1 && other.size() == 1) {
			match(it->first(), other.first(), Pair::Name);
		}
	}
	// 2. The same instructions, when only one unmatched function on each side has them.
	const auto byHash = [](const QHash<quint64, Facts> &facts, const QHash<quint64, quint64> &matched) {
		QHash<size_t, QList<quint64>> out;
		for (auto it = facts.cbegin(); it != facts.cend(); ++it) {
			if (!matched.contains(it.key()) && !it->body.isEmpty()) {
				out[it->hash] << it.key();
			}
		}
		return out;
	};
	const QHash<size_t, QList<quint64>> hashA = byHash(factsA, aToB), hashB = byHash(factsB, bToA);
	for (auto it = hashA.cbegin(); it != hashA.cend(); ++it) {
		const QList<quint64> other = hashB.value(it.key());
		if (it->size() == 1 && other.size() == 1) {
			match(it->first(), other.first(), Pair::Body);
		}
	}
	// 3. Calls: the functions a matched pair calls, lined up in call order. Where the lists agree on the
	// code they pair up; where one build added or changed calls, the most alike functions pair up.
	constexpr double kAlike = 0.3;
	for (bool grew = true; grew;) {
		grew = false;
		const QList<quint64> matched = aToB.keys();
		for (quint64 x : matched) {
			QList<quint64> ca, cb;
			QStringList ha, hb;
			for (quint64 c : factsA.value(x).calls) {
				if (!aToB.contains(c) && factsA.contains(c)) {
					ca << c;
					ha << QString::number(factsA.value(c).hash);
				}
			}
			for (quint64 c : factsB.value(aToB.value(x)).calls) {
				if (!bToA.contains(c) && factsB.contains(c)) {
					cb << c;
					hb << QString::number(factsB.value(c).hash);
				}
			}
			if (ca.isEmpty() || cb.isEmpty()) {
				continue;
			}
			// Code that several callees share (import stubs, which carry no names here) can't say which is which.
			const auto pair = [&](qsizetype i, qsizetype j) {
				if (!aToB.contains(ca.at(i)) && !bToA.contains(cb.at(j)) && ha.count(ha.at(i)) == 1 && hb.count(hb.at(j)) == 1) {
					match(ca.at(i), cb.at(j), Pair::Calls);
					grew = true;
				}
			};
			qsizetype i = 0, j = 0;
			const auto alike = [&](qsizetype leftStart, qsizetype leftCount, qsizetype rightStart, qsizetype rightCount) {
				// Each one's most similar on the other side, when that one picks it back.
				const auto best = [&](quint64 from, bool fromA, qsizetype start, qsizetype count) {
					qsizetype pick = -1;
					double top = kAlike;
					bool tie = false;
					for (qsizetype k = start; k < start + count; ++k) {
						const double s = fromA ? similarity(factsA.value(from).body, factsB.value(cb.at(k)).body)
											   : similarity(factsA.value(ca.at(k)).body, factsB.value(from).body);
						if (s > top) {
							top = s;
							pick = k;
							tie = false;
						} else if (s == top && pick >= 0) {
							tie = true;
						}
					}
					return tie ? -1 : pick; // two equally good: neither
				};
				for (qsizetype l = leftStart; l < leftStart + leftCount; ++l) {
					const qsizetype r = best(ca.at(l), true, rightStart, rightCount);
					if (r >= 0 && best(cb.at(r), false, leftStart, leftCount) == l) {
						pair(l, r);
					}
				}
			};
			for (const Diff::Hunk &h : Diff::lines(ha, hb)) {
				while (i < h.leftStart && j < h.rightStart) {
					pair(i++, j++);
				}
				alike(h.leftStart, h.leftCount, h.rightStart, h.rightCount);
				i = h.leftStart + h.leftCount;
				j = h.rightStart + h.rightCount;
			}
			while (i < ca.size() && j < cb.size()) {
				pair(i++, j++);
			}
		}
	}
	QList<Pair> out;
	for (const FunctionScanner::Function &f : a.functions) {
		Pair p;
		p.a = f.address;
		p.nameA = f.name;
		if (aToB.contains(f.address)) {
			p.b = aToB.value(f.address);
			p.nameB = namesB.value(p.b);
			p.how = how.value(f.address);
			const Facts &fa = factsA[p.a];
			const Facts &fb = factsB[p.b];
			p.status = fa.body == fb.body ? Pair::Identical : Pair::Changed;
			p.similarity = p.status == Pair::Identical ? 1 : similarity(fa.body, fb.body);
		}
		out << p;
	}
	for (const FunctionScanner::Function &f : b.functions) {
		if (!bToA.contains(f.address)) {
			Pair p;
			p.b = f.address;
			p.nameB = f.name;
			p.status = Pair::OnlyB;
			out << p;
		}
	}
	return out;
}

} // namespace BinaryDiff
