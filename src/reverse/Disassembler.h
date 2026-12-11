#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>

#include <functional>

// Machine code to instructions (Capstone), and functions to basic blocks and control flow.
namespace Disasm {

enum class Arch { X86_16, X86_32, X86_64, Arm, Thumb, Arm64, Mips32, Mips64, RiscV32, RiscV64, Ppc32, Ppc64 };

struct ArchInfo {
	Arch arch;
	QString name;
};
QList<ArchInfo> architectures();
QString archName(Arch a);
// From BinaryFile::Info's arch and bits ("x86-64", 64 …); x86-64 when unknown.
Arch guessArch(const QString &arch, int bits);
bool available(); // built with Capstone

struct Insn {
	quint64 address = 0;
	int size = 0;
	QString bytes; // hex
	QString mnemonic;
	QString operands;
	bool isCall = false;
	bool isJump = false;
	bool isConditional = false;
	bool isReturn = false;
	quint64 target = 0; // direct branch or call target, 0 when indirect
	quint64 ref = 0;	// address an operand points at (rip-relative, absolute, adr, adrp + add/ldr), 0 when none
};

QList<Insn> disassemble(Arch arch, const QByteArray &code, quint64 address, int maxCount = 1000000);

struct Block {
	quint64 start = 0;
	quint64 end = 0; // one past the last instruction
	QList<Insn> insns;
	QList<quint64> successors; // block starts; the first is the taken branch for conditionals
	bool conditional = false;
};

struct Function {
	QString name;
	quint64 address = 0;
	QMap<quint64, Block> blocks;
	QList<quint64> calls; // direct call targets
	bool truncated = false;
};

// Reads `size` bytes at a virtual address (fewer or none outside the image).
using Reader = std::function<QByteArray(quint64 address, int size)>;

// Recursive descent from the entry: follows direct branches, stops at returns and indirect jumps.
Function analyze(Arch arch, const Reader &read, quint64 entry, const QString &name, int maxInsns = 20000);

// No-operation instructions filling exactly `size` bytes; empty when the CPU can't fill that size.
QByteArray nop(Arch arch, int size, bool bigEndian);
// The same branch with the opposite condition (jz ↔ jnz, b.eq ↔ b.ne, cbz ↔ cbnz); empty when
// there is none or the CPU isn't supported (x86 and ARM64 are).
QByteArray invertCondition(Arch arch, const QByteArray &insn);

} // namespace Disasm
