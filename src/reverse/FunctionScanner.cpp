#include "reverse/FunctionScanner.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSet>

#include <algorithm>

namespace FunctionScanner {

namespace {

const BinaryFile::Section *sectionOf(const BinaryFile::Info &info, quint64 address)
{
	for (const BinaryFile::Section &s : info.sections) {
		if (address >= s.address && address < s.address + s.size) {
			return &s;
		}
	}
	return nullptr;
}

bool hasCodeSections(const BinaryFile::Info &info)
{
	return std::any_of(info.sections.cbegin(), info.sections.cend(),
		[](const BinaryFile::Section &s) { return s.flags.contains(QLatin1Char('x')) || s.flags.contains(QLatin1String("code")); });
}

// A call target worth listing: inside the image and, when the format marks code, in a code section.
bool isCode(const BinaryFile::Info &info, bool codeKnown, quint64 address)
{
	if (info.format.isEmpty()) {
		return true; // raw image: every offset is a candidate
	}
	const BinaryFile::Section *s = sectionOf(info, address);
	if (!s) {
		return false;
	}
	return !codeKnown || s->flags.contains(QLatin1Char('x')) || s->flags.contains(QLatin1String("code"));
}

} // namespace

QByteArray read(const BinaryFile::Info &info, const QByteArray &data, quint64 address, int size)
{
	if (info.format.isEmpty()) {
		return address < quint64(data.size()) ? data.mid(qsizetype(address), size) : QByteArray();
	}
	const qint64 offset = BinaryFile::offsetOf(info, address);
	if (offset < 0 || offset >= data.size()) {
		return QByteArray();
	}
	if (const BinaryFile::Section *s = sectionOf(info, address)) {
		return data.mid(offset, int(qMin<quint64>(quint64(size), s->address + s->size - address)));
	}
	return data.mid(offset, size);
}

QHash<quint64, QString> seeds(const BinaryFile::Info &info)
{
	QHash<quint64, QString> names;
	const auto add = [&](quint64 address, const QString &name) {
		if (!address || names.contains(address) || (!info.format.isEmpty() && BinaryFile::offsetOf(info, address) < 0)) {
			return;
		}
		names.insert(address, name);
	};
	for (const BinaryFile::Symbol &s : info.symbols) {
		if (s.kind == QLatin1String("function")) {
			add(s.address, s.name);
		}
	}
	for (const BinaryFile::Symbol &s : info.exports) {
		add(s.address, s.name);
	}
	add(info.entry, QStringLiteral("entry")); // last, so a symbol's own name wins
	return names;
}

Result scan(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, const QHash<quint64, QString> &seeds,
	const Limits &limits, const std::atomic_bool *cancel)
{
	QElapsedTimer clock;
	clock.start();
	const bool codeKnown = hasCodeSections(info);
	QSet<quint64> exported;
	for (const BinaryFile::Symbol &s : info.exports) {
		exported.insert(s.address);
	}
	QHash<quint64, quint64> symbolSizes;
	for (const BinaryFile::Symbol &s : info.symbols) {
		if (s.size) {
			symbolSizes.insert(s.address, s.size);
		}
	}

	QHash<quint64, Function> found;
	QList<quint64> queue;
	const auto enqueue = [&](quint64 address, const QString &name, quint32 flags) {
		if (found.contains(address) || found.size() >= limits.maxFunctions) {
			if (found.contains(address)) {
				found[address].flags |= flags;
			}
			return;
		}
		Function f;
		f.address = address;
		f.name = name.isEmpty() ? QStringLiteral("sub_%1").arg(address, 0, 16) : name;
		f.flags = flags;
		if (const BinaryFile::Section *s = sectionOf(info, address)) {
			f.section = s->name;
		}
		f.size = symbolSizes.value(address);
		found.insert(address, f);
		queue << address;
	};
	// Seeds sorted so the scan is deterministic.
	QList<quint64> seedAddresses = seeds.keys();
	std::sort(seedAddresses.begin(), seedAddresses.end());
	for (quint64 a : std::as_const(seedAddresses)) {
		quint32 flags = Named;
		if (a == info.entry) {
			flags |= Entry;
		}
		if (exported.contains(a)) {
			flags |= Exported;
		}
		enqueue(a, seeds.value(a), flags);
	}

	QHash<quint64, int> callers;
	Result result;
	QSet<QPair<quint64, quint64>> seenRefs; // an instruction shared by two functions is listed once
	const auto addRef = [&](quint64 from, quint64 to, quint64 function, Xref::Kind kind) {
		if (!seenRefs.contains({ from, to })) {
			seenRefs.insert({ from, to });
			result.xrefs << Xref { from, to, function, kind };
		}
	};
	const bool canDisassemble = Disasm::available();
	for (int i = 0; i < queue.size() && canDisassemble; ++i) {
		if ((cancel && cancel->load()) || clock.elapsed() > limits.timeBudgetMs) {
			break;
		}
		const quint64 address = queue.at(i);
		const Disasm::Function fn = Disasm::analyze(arch, [&](quint64 a, int n) { return read(info, data, a, n); }, address, QString(),
			limits.maxInstructionsPerFunction);
		Function &f = found[address];
		f.blocks = int(fn.blocks.size());
		quint64 end = address;
		bool returns = false;
		bool loops = false;
		for (const Disasm::Block &b : fn.blocks) {
			end = qMax(end, b.end);
			f.instructions += int(b.insns.size());
			for (const Disasm::Insn &insn : b.insns) {
				returns |= insn.isReturn;
				if (insn.target && (insn.isCall || insn.isJump)) {
					addRef(insn.address, insn.target, address, insn.isCall ? Xref::Call : Xref::Jump);
				}
				if (insn.ref && (info.format.isEmpty() ? insn.ref < quint64(data.size()) : sectionOf(info, insn.ref) != nullptr)) {
					addRef(insn.address, insn.ref, address, Xref::Data);
				}
			}
			for (quint64 s : b.successors) {
				loops |= s <= b.start && fn.blocks.contains(s);
			}
		}
		if (end > address && !symbolSizes.contains(address)) {
			f.size = end - address;
		}
		f.calls = int(fn.calls.size());
		if (fn.calls.isEmpty()) {
			f.flags |= Leaf;
		}
		if (loops) {
			f.flags |= Loops;
		}
		if (fn.truncated) {
			f.flags |= Truncated;
		}
		if (fn.blocks.size() == 1) {
			const Disasm::Block &only = fn.blocks.first();
			if (only.insns.size() == 1 && only.insns.first().isJump && !only.insns.first().isConditional) {
				f.flags |= Thunk;
			}
		}
		if (!returns && !fn.blocks.isEmpty() && !(f.flags & Thunk)) {
			f.flags |= NoReturn;
		}
		for (quint64 target : fn.calls) {
			++callers[target];
			if (isCode(info, codeKnown, target)) {
				enqueue(target, QString(), Discovered);
			}
		}
	}
	QList<Function> &out = result.functions;
	out.reserve(found.size());
	for (auto it = found.begin(); it != found.end(); ++it) {
		it->callers = callers.value(it.key());
		out << it.value();
	}
	std::sort(out.begin(), out.end(), [](const Function &a, const Function &b) { return a.address < b.address; });
	std::sort(result.xrefs.begin(), result.xrefs.end(), [](const Xref &a, const Xref &b) { return a.to != b.to ? a.to < b.to : a.from < b.from; });
	return result;
}

QList<Xref> refsTo(const QList<Xref> &sorted, quint64 address)
{
	const auto lo = std::lower_bound(sorted.cbegin(), sorted.cend(), address, [](const Xref &x, quint64 a) { return x.to < a; });
	QList<Xref> out;
	for (auto it = lo; it != sorted.cend() && it->to == address; ++it) {
		out << *it;
	}
	return out;
}

QString flagLetters(quint32 flags)
{
	// Fixed positions, like IDA's attribute columns: a dot where the flag is off.
	const struct {
		quint32 flag;
		char letter;
	} order[] = { { Entry, 'E' }, { Exported, 'X' }, { Named, 'S' }, { Library, 'F' }, { Leaf, 'L' }, { Thunk, 'T' }, { NoReturn, 'N' }, { Loops, 'R' } };
	QString s;
	for (const auto &o : order) {
		s += (flags & o.flag) ? QLatin1Char(o.letter) : QLatin1Char('.');
	}
	return s;
}

QStringList flagDescriptions(quint32 flags)
{
	QStringList out;
	const auto add = [&](quint32 flag, const char *text) {
		if (flags & flag) {
			out << QCoreApplication::translate("FunctionScanner", text);
		}
	};
	add(Entry, QT_TRANSLATE_NOOP("FunctionScanner", "E: entry point"));
	add(Exported, QT_TRANSLATE_NOOP("FunctionScanner", "X: exported"));
	add(Named, QT_TRANSLATE_NOOP("FunctionScanner", "S: named by a symbol"));
	add(Library, QT_TRANSLATE_NOOP("FunctionScanner", "F: library function, recognized by a signature"));
	add(Discovered, QT_TRANSLATE_NOOP("FunctionScanner", "Found as a call target"));
	add(Leaf, QT_TRANSLATE_NOOP("FunctionScanner", "L: leaf (calls nothing)"));
	add(Thunk, QT_TRANSLATE_NOOP("FunctionScanner", "T: thunk (a single jump)"));
	add(NoReturn, QT_TRANSLATE_NOOP("FunctionScanner", "N: never returns"));
	add(Loops, QT_TRANSLATE_NOOP("FunctionScanner", "R: has loops"));
	add(Truncated, QT_TRANSLATE_NOOP("FunctionScanner", "Analysis stopped at the instruction limit"));
	return out;
}

} // namespace FunctionScanner
