#include "reverse/Disassembler.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#ifdef RYTE_HAS_DISASM
#include <capstone/capstone.h>
#endif

namespace Disasm {

QList<ArchInfo> architectures()
{
	return {
		{ Arch::X86_64, QStringLiteral("x86-64") },
		{ Arch::X86_32, QStringLiteral("x86 (32-bit)") },
		{ Arch::X86_16, QStringLiteral("x86 (16-bit, real mode)") },
		{ Arch::Arm64, QStringLiteral("ARM64 (AArch64)") },
		{ Arch::Arm, QStringLiteral("ARM (32-bit)") },
		{ Arch::Thumb, QStringLiteral("ARM Thumb") },
		{ Arch::Mips32, QStringLiteral("MIPS32") },
		{ Arch::Mips64, QStringLiteral("MIPS64") },
		{ Arch::RiscV32, QStringLiteral("RISC-V 32") },
		{ Arch::RiscV64, QStringLiteral("RISC-V 64") },
		{ Arch::Ppc32, QStringLiteral("PowerPC 32") },
		{ Arch::Ppc64, QStringLiteral("PowerPC 64") },
	};
}

QString archName(Arch a)
{
	for (const ArchInfo &i : architectures()) {
		if (i.arch == a) {
			return i.name;
		}
	}
	return QString();
}

Arch guessArch(const QString &arch, int bits)
{
	const QString a = arch.toLower();
	if (a.contains(QLatin1String("arm64")) || a.contains(QLatin1String("aarch64"))) {
		return Arch::Arm64;
	}
	if (a.startsWith(QLatin1String("arm"))) {
		return Arch::Arm;
	}
	if (a.contains(QLatin1String("mips"))) {
		return bits == 64 ? Arch::Mips64 : Arch::Mips32;
	}
	if (a.contains(QLatin1String("risc"))) {
		return bits == 64 ? Arch::RiscV64 : Arch::RiscV32;
	}
	if (a.contains(QLatin1String("powerpc")) || a.contains(QLatin1String("ppc"))) {
		return bits == 64 ? Arch::Ppc64 : Arch::Ppc32;
	}
	if (a == QLatin1String("x86") || bits == 32) {
		return Arch::X86_32;
	}
	return Arch::X86_64;
}

#ifdef RYTE_HAS_DISASM

bool available()
{
	return true;
}

namespace {

bool open(Arch a, csh *h)
{
	cs_arch arch = CS_ARCH_X86;
	int mode = CS_MODE_64;
	switch (a) {
	case Arch::X86_16: mode = CS_MODE_16; break;
	case Arch::X86_32: mode = CS_MODE_32; break;
	case Arch::X86_64: mode = CS_MODE_64; break;
	case Arch::Arm: arch = CS_ARCH_ARM; mode = CS_MODE_ARM; break;
	case Arch::Thumb: arch = CS_ARCH_ARM; mode = CS_MODE_THUMB; break;
	case Arch::Arm64: arch = CS_ARCH_ARM64; mode = CS_MODE_ARM; break;
	case Arch::Mips32: arch = CS_ARCH_MIPS; mode = CS_MODE_MIPS32 | CS_MODE_BIG_ENDIAN; break;
	case Arch::Mips64: arch = CS_ARCH_MIPS; mode = CS_MODE_MIPS64 | CS_MODE_BIG_ENDIAN; break;
	case Arch::RiscV32: arch = CS_ARCH_RISCV; mode = CS_MODE_RISCV32 | CS_MODE_RISCVC; break;
	case Arch::RiscV64: arch = CS_ARCH_RISCV; mode = CS_MODE_RISCV64 | CS_MODE_RISCVC; break;
	case Arch::Ppc32: arch = CS_ARCH_PPC; mode = CS_MODE_32 | CS_MODE_BIG_ENDIAN; break;
	case Arch::Ppc64: arch = CS_ARCH_PPC; mode = CS_MODE_64 | CS_MODE_BIG_ENDIAN; break;
	}
	if (cs_open(arch, cs_mode(mode), h) != CS_ERR_OK) {
		return false;
	}
	cs_option(*h, CS_OPT_DETAIL, CS_OPT_ON);
	cs_option(*h, CS_OPT_SKIPDATA, CS_OPT_ON); // undecodable bytes become ".byte", not the end
	return true;
}

// Unconditional jumps by name; everything else in the jump group has a condition.
bool unconditional(const QString &m)
{
	static const QSet<QString> names { QStringLiteral("jmp"), QStringLiteral("ljmp"), QStringLiteral("b"), QStringLiteral("br"), QStringLiteral("bx"),
		QStringLiteral("j"), QStringLiteral("jr"), QStringLiteral("ba"), QStringLiteral("bra"), QStringLiteral("bctr"), QStringLiteral("blr"),
		QStringLiteral("c.j"), QStringLiteral("c.jr"), QStringLiteral("jal"), QStringLiteral("b.al") };
	return names.contains(m);
}

// Data addresses an x86 or ARM64 operand names. ARM64 builds an address in two steps (adrp loads
// the 4 KiB page, add or ldr adds the rest), so the pages loaded so far are kept per register.
class Refs
{
public:
	explicit Refs(Arch arch)
		: m_arch(arch)
	{
	}
	void reset() { m_pages.clear(); }
	quint64 of(const cs_insn &in, const Insn &i);

private:
	Arch m_arch;
	QHash<unsigned, quint64> m_pages;
};

quint64 Refs::of(const cs_insn &in, const Insn &i)
{
	if (!in.detail || in.id == 0) {
		return 0;
	}
	if (m_arch == Arch::X86_16 || m_arch == Arch::X86_32 || m_arch == Arch::X86_64) {
		const cs_x86 &x = in.detail->x86;
		for (int k = 0; k < x.op_count; ++k) {
			const cs_x86_op &op = x.operands[k];
			if (op.type == X86_OP_MEM && op.mem.base == X86_REG_RIP) {
				return in.address + in.size + quint64(op.mem.disp);
			}
			if (op.type == X86_OP_MEM && op.mem.base == X86_REG_INVALID && op.mem.index == X86_REG_INVALID && op.mem.segment == X86_REG_INVALID && op.mem.disp > 0) {
				return quint64(op.mem.disp);
			}
			// shortcut: any immediate from 0x1000 up may be an address; callers keep only those inside a section, as IDA's heuristic does.
			if (op.type == X86_OP_IMM && !i.isJump && !i.isCall && op.imm >= 0x1000) {
				return quint64(op.imm);
			}
		}
		return 0;
	}
	if (m_arch != Arch::Arm64) {
		return 0;
	}
	const cs_arm64 &a = in.detail->arm64;
	const unsigned written = a.op_count && a.operands[0].type == ARM64_OP_REG ? a.operands[0].reg : 0;
	quint64 ref = 0;
	if (in.id == ARM64_INS_ADRP && a.op_count == 2 && a.operands[1].type == ARM64_OP_IMM) {
		m_pages.insert(written, quint64(a.operands[1].imm));
		return 0;
	}
	if (in.id == ARM64_INS_ADR && a.op_count == 2 && a.operands[1].type == ARM64_OP_IMM) {
		ref = quint64(a.operands[1].imm);
	} else if (in.id == ARM64_INS_ADD && a.op_count == 3 && a.operands[1].type == ARM64_OP_REG && a.operands[2].type == ARM64_OP_IMM
		&& m_pages.contains(a.operands[1].reg)) {
		ref = m_pages.value(a.operands[1].reg) + quint64(a.operands[2].imm);
	} else {
		for (int k = 0; k < a.op_count; ++k) {
			const cs_arm64_op &op = a.operands[k];
			if (op.type == ARM64_OP_MEM && m_pages.contains(op.mem.base)) {
				ref = m_pages.value(op.mem.base) + quint64(qint64(op.mem.disp));
			}
		}
	}
	m_pages.remove(written); // the register now holds something else (for a store this is merely cautious)
	return ref;
}

Insn convert(csh h, const cs_insn &in)
{
	Insn i;
	i.address = in.address;
	i.size = in.size;
	i.mnemonic = QString::fromLatin1(in.mnemonic);
	i.operands = QString::fromLatin1(in.op_str);
	for (int k = 0; k < in.size; ++k) {
		i.bytes += QStringLiteral("%1 ").arg(in.bytes[k], 2, 16, QLatin1Char('0'));
	}
	i.bytes.chop(1);
	if (in.id == 0) {
		return i; // data shown as .byte
	}
	i.isCall = cs_insn_group(h, &in, CS_GRP_CALL);
	i.isReturn = cs_insn_group(h, &in, CS_GRP_RET);
	i.isJump = cs_insn_group(h, &in, CS_GRP_JUMP) && !i.isCall;
	// ARM: "bx lr" and "pop {…, pc}" return; RISC-V "ret" is "c.jr ra" / "jalr x0, 0(ra)".
	if (i.mnemonic == QLatin1String("ret") || i.mnemonic == QLatin1String("retq") || (i.mnemonic == QLatin1String("bx") && i.operands == QLatin1String("lr"))
		|| (i.mnemonic.startsWith(QLatin1String("pop")) && i.operands.contains(QLatin1String("pc")))) {
		i.isReturn = true;
		i.isJump = false;
	}
	if (i.mnemonic == QLatin1String("jal") || i.mnemonic == QLatin1String("bl") || i.mnemonic == QLatin1String("blx")) {
		i.isCall = true; // MIPS jal and ARM bl are calls even when a build reports them as jumps
		i.isJump = false;
	}
	if (i.isJump) {
		i.isConditional = !unconditional(i.mnemonic);
	}
	if (i.isJump || i.isCall) {
		// Direct targets end the operand text as an address ("0x1234", "#0x1234"); registers do not.
		static const QRegularExpression target(QStringLiteral("(?:#|\\b)(0x[0-9a-fA-F]+|\\d+)\\s*$"));
		const QRegularExpressionMatch m = target.match(i.operands);
		if (m.hasMatch() && !i.operands.contains(QLatin1Char('['))) {
			bool ok = false;
			const quint64 v = m.captured(1).toULongLong(&ok, 0);
			if (ok) {
				i.target = v;
			}
		}
	}
	return i;
}

} // namespace

QList<Insn> disassemble(Arch arch, const QByteArray &code, quint64 address, int maxCount)
{
	QList<Insn> out;
	csh h;
	if (!open(arch, &h)) {
		return out;
	}
	cs_insn *insn = cs_malloc(h);
	const uint8_t *p = reinterpret_cast<const uint8_t *>(code.constData());
	size_t size = size_t(code.size());
	uint64_t addr = address;
	Refs refs(arch);
	while (int(out.size()) < maxCount && cs_disasm_iter(h, &p, &size, &addr, insn)) {
		Insn i = convert(h, *insn);
		i.ref = refs.of(*insn, i);
		out.append(i);
	}
	cs_free(insn, 1);
	cs_close(&h);
	return out;
}

Function analyze(Arch arch, const Reader &read, quint64 entry, const QString &name, int maxInsns)
{
	Function f;
	f.name = name;
	f.address = entry;
	csh h;
	if (!open(arch, &h)) {
		return f;
	}
	cs_insn *insn = cs_malloc(h);
	QList<quint64> work { entry };
	QSet<quint64> seen;
	Refs refs(arch);
	int count = 0;
	// First pass: walk every path, cutting blocks at branches.
	while (!work.isEmpty() && count < maxInsns) {
		const quint64 start = work.takeLast();
		if (seen.contains(start)) {
			continue;
		}
		// Starting inside an existing block splits it.
		bool split = false;
		for (auto it = f.blocks.begin(); it != f.blocks.end(); ++it) {
			Block &b = it.value();
			if (start > b.start && start < b.end) {
				Block tail;
				tail.start = start;
				tail.end = b.end;
				int cut = 0;
				while (cut < b.insns.size() && b.insns.at(cut).address < start) {
					++cut;
				}
				tail.insns = b.insns.mid(cut);
				tail.successors = b.successors;
				tail.conditional = b.conditional;
				b.insns = b.insns.mid(0, cut);
				b.end = start;
				b.successors = { start };
				b.conditional = false;
				f.blocks.insert(start, tail);
				seen.insert(start);
				split = true;
				break;
			}
		}
		if (split) {
			continue;
		}
		seen.insert(start);
		Block b;
		b.start = start;
		quint64 pc = start;
		refs.reset(); // registers are unknown where a block starts
		while (count < maxInsns) {
			const QByteArray bytes = read(pc, 16);
			if (bytes.isEmpty()) {
				break;
			}
			const uint8_t *p = reinterpret_cast<const uint8_t *>(bytes.constData());
			size_t size = size_t(bytes.size());
			uint64_t addr = pc;
			if (!cs_disasm_iter(h, &p, &size, &addr, insn)) {
				break;
			}
			Insn i = convert(h, *insn);
			i.ref = refs.of(*insn, i);
			++count;
			b.insns.append(i);
			pc += quint64(i.size);
			if (i.isCall && i.target && !f.calls.contains(i.target)) {
				f.calls.append(i.target);
			}
			if (i.isReturn || insn->id == 0) {
				break;
			}
			if (i.isJump) {
				if (i.target) {
					b.successors.append(i.target);
					work.append(i.target);
				}
				if (i.isConditional) {
					b.successors.append(pc);
					work.append(pc);
					b.conditional = true;
				}
				break;
			}
			// Falling into a block that already exists ends this one.
			if (f.blocks.contains(pc) || work.contains(pc)) {
				b.successors.append(pc);
				break;
			}
		}
		b.end = pc;
		if (!b.insns.isEmpty()) {
			f.blocks.insert(b.start, b);
		}
	}
	f.truncated = count >= maxInsns;
	cs_free(insn, 1);
	cs_close(&h);
	return f;
}

#else

bool available()
{
	return false;
}

QList<Insn> disassemble(Arch, const QByteArray &, quint64, int)
{
	return {};
}

Function analyze(Arch, const Reader &, quint64 entry, const QString &name, int)
{
	Function f;
	f.name = name;
	f.address = entry;
	return f;
}

#endif

QByteArray nop(Arch arch, int size, bool bigEndian)
{
	quint32 word = 0;
	int unit = 4;
	switch (arch) {
	case Arch::X86_16:
	case Arch::X86_32:
	case Arch::X86_64:
		return QByteArray(size, char(0x90));
	case Arch::Arm64:
		word = 0xd503201f;
		bigEndian = false; // AArch64 code is little-endian even on big-endian data
		break;
	case Arch::Arm:
		word = 0xe320f000;
		break;
	case Arch::Thumb:
		word = 0xbf00;
		unit = 2;
		break;
	case Arch::Mips32:
	case Arch::Mips64:
		word = 0;
		break;
	case Arch::RiscV32:
	case Arch::RiscV64:
		word = size % 4 ? 0x0001 : 0x00000013; // c.nop fills what a 4-byte addi can't
		unit = size % 4 ? 2 : 4;
		break;
	case Arch::Ppc32:
	case Arch::Ppc64:
		word = 0x60000000;
		break;
	}
	if (size <= 0 || size % unit) {
		return {};
	}
	QByteArray one(unit, '\0');
	for (int i = 0; i < unit; ++i) {
		one[bigEndian ? unit - 1 - i : i] = char((word >> (8 * i)) & 0xff);
	}
	return one.repeated(size / unit);
}

QByteArray invertCondition(Arch arch, const QByteArray &insn)
{
	QByteArray out = insn;
	if (arch == Arch::X86_16 || arch == Arch::X86_32 || arch == Arch::X86_64) {
		int i = 0;
		while (i < out.size() && (quint8(out.at(i)) == 0x2e || quint8(out.at(i)) == 0x3e || quint8(out.at(i)) == 0x66)) {
			++i; // branch hints and the operand size prefix
		}
		const quint8 op = i < out.size() ? quint8(out.at(i)) : 0;
		if (op >= 0x70 && op <= 0x7f) {
			out[i] = char(op ^ 1); // jcc rel8: the low bit picks the opposite condition
			return out;
		}
		if (op == 0x0f && i + 1 < out.size() && quint8(out.at(i + 1)) >= 0x80 && quint8(out.at(i + 1)) <= 0x8f) {
			out[i + 1] = char(quint8(out.at(i + 1)) ^ 1);
			return out;
		}
		return {}; // jcxz, loop: no opposite form
	}
	if (arch == Arch::Arm64 && out.size() == 4) {
		quint32 w = quint8(out.at(0)) | quint32(quint8(out.at(1))) << 8 | quint32(quint8(out.at(2))) << 16 | quint32(quint8(out.at(3))) << 24;
		if ((w & 0xff000010) == 0x54000000 && (w & 0xf) < 0xe) {
			w ^= 1; // b.cond; AL and NV have no opposite
		} else if ((w & 0x7e000000) == 0x34000000 || (w & 0x7e000000) == 0x36000000) {
			w ^= 1u << 24; // cbz ↔ cbnz, tbz ↔ tbnz
		} else {
			return {};
		}
		for (int i = 0; i < 4; ++i) {
			out[i] = char((w >> (8 * i)) & 0xff);
		}
		return out;
	}
	return {};
}

} // namespace Disasm
