#pragma once

#include "reverse/Disassembler.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>

#include <functional>
#include <memory>

// Runs machine code without running the program: x86-64 and ARM64 integer instructions, plus the
// vector moves compilers use to copy and clear memory, over a copy-on-write view of the file and a
// stack of its own. For seeing what a function computes from arguments you give it, decoding a string,
// or checking where a branch goes. Not a whole-program runner: no system calls, no libraries; calls to
// imported functions are stepped over and return 0.
namespace Emu {

enum class Stop {
	Stepped,	 // one instruction done
	Returned,	 // the function it started in returned
	Breakpoint,	 // reached one of run()'s breakpoints
	Reached,	 // reached run()'s `until`, or left the current call
	Limit,		 // ran run()'s number of steps
	Unsupported, // an instruction it doesn't emulate
	Fault,		 // memory that isn't there, division by zero
};

struct Register {
	QString name;
	quint64 value = 0;
};

class Machine {
public:
	static constexpr quint64 kStackTop = 0x7ff000000000ULL;
	static constexpr quint64 kStackSize = 1024 * 1024;
	static constexpr quint64 kReturn = 0x7ffdead00000ULL; // the first function returns here
	static constexpr quint64 kImports = 0x7ff200000000ULL; // imported data a slot points to: zeros
	static bool supports(Disasm::Arch arch);

	// read: the file's bytes at an address. zeroed: (address, size) the program has but the file
	// doesn't hold (.bss).
	Machine(Disasm::Arch arch, Disasm::Reader read, const QList<QPair<quint64, quint64>> &zeroed = {});
	~Machine();

	// The import at an address: a stub that jumps to it, or the slot holding its address. Empty when
	// none. Calls to imports are stepped over (returning 0); loading a slot gives zero-filled memory.
	std::function<QString(quint64 address)> importAt;

	void reset(quint64 pc); // registers zero, a fresh stack, returning to kReturn
	quint64 pc() const;
	quint64 sp() const;
	int depth() const; // calls entered and not yet returned from
	QList<Register> registers() const; // general registers, sp, pc and the flags
	bool setRegister(const QString &name, quint64 value);
	QByteArray read(quint64 address, int size) const; // shorter where nothing is mapped
	bool write(quint64 address, const QByteArray &bytes);

	// One instruction. *what: the instruction and what it changed, or why it stopped.
	Stop step(QString *what);
	// Steps until a breakpoint, `until` (when not 0, at this depth or above), leaving the current call
	// (outOf), the first function's return, an error, or `limit` steps. *count: steps taken.
	Stop run(int limit, const QSet<quint64> &breakpoints, quint64 until, bool outOf, QString *what, int *count = nullptr);

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace Emu
