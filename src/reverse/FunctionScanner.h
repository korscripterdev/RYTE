#pragma once

#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"

#include <QHash>
#include <QList>
#include <QString>

#include <atomic>
#include <functional>

// Finds the functions of a binary the way IDA's function list does: symbols, exports and the
// entry point first, then every direct call target reached from them ("sub_…"). Each function is
// analyzed once for its size, blocks and attributes. Pure logic, safe to run on a worker thread.
namespace FunctionScanner {

enum Flag : quint32 {
	Entry = 1 << 0,		// the program's entry point
	Exported = 1 << 1,	// in the export table
	Named = 1 << 2,		// has a symbol name
	Discovered = 1 << 3, // found as a call target (sub_…)
	Leaf = 1 << 4,		// calls nothing
	Thunk = 1 << 5,		// a single jump to somewhere else
	NoReturn = 1 << 6,	// no path ends in a return
	Loops = 1 << 7,		// has a back edge
	Truncated = 1 << 8, // analysis stopped at the instruction limit
	Library = 1 << 9,	// named by a library signature
};

struct Function {
	quint64 address = 0;
	QString name;
	QString section;
	quint64 size = 0; // from the start to the end of the last block
	int blocks = 0;
	int instructions = 0;
	int calls = 0;	 // direct calls it makes
	int callers = 0; // direct calls it receives
	quint32 flags = 0;
};

// A reference from one instruction to an address: a call, a branch, or an operand naming data.
struct Xref {
	enum Kind : quint8 { Call, Jump, Data };
	quint64 from = 0;	  // the instruction
	quint64 to = 0;		  // what it refers to
	quint64 function = 0; // the function the instruction was found in
	Kind kind = Call;
};

struct Result {
	QList<Function> functions; // sorted by address
	QList<Xref> xrefs;		   // sorted by target, then source; data references only into the image's sections
};

// The references to an address, from a result's sorted xrefs.
QList<Xref> refsTo(const QList<Xref> &sorted, quint64 address);

struct Limits {
	int maxFunctions = 20000;
	int maxInstructionsPerFunction = 6000;
	qint64 timeBudgetMs = 15000;
};

// Where a scan starts: function symbols, exports and the entry point ("entry" unless a symbol names it).
QHash<quint64, QString> seeds(const BinaryFile::Info &info);

// Reads `size` bytes at a virtual address of the image (bounds-checked, never past a section).
QByteArray read(const BinaryFile::Info &info, const QByteArray &data, quint64 address, int size);

// Seeds: address → name. Progress gets the functions found so far (call it from any thread;
// return false to stop).
Result scan(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, const QHash<quint64, QString> &seeds,
	const Limits &limits, const std::atomic_bool *cancel = nullptr);

// "E X L T …" letters and their meanings for the attribute column.
QString flagLetters(quint32 flags);
QStringList flagDescriptions(quint32 flags);

} // namespace FunctionScanner
