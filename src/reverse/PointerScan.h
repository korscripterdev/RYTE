#pragma once

#include <QByteArray>
#include <QList>

// Pointer scanning for the memory scanner: in a block of the debugged process's memory, find the
// aligned slots that hold a pointer landing on (or just below) a target address — i.e. "what points
// here", giving a base+offset that tends to survive restarts. Pure logic; the DAP read lives in the
// UI, like MemoryScan.
// shortcut: single region, depth 1 (direct pointers). Multi-level chains need a full-memory snapshot
// across regions — add that if depth-1 proves too shallow.
namespace PointerScan {

struct Hit
{
	quint64 address = 0; // the slot that holds the pointer
	qint64 offset = 0;   // target - *slot  (0..maxOffset)
};

// Aligned slots in [base, base+buf.size) whose stored pointer is in [target-maxOffset, target].
// ptrSize is 4 or 8. Capped at `limit` hits.
QList<Hit> pointersInto(quint64 base, const QByteArray &buf, quint64 target, quint64 maxOffset, int ptrSize, int limit = 1000);

} // namespace PointerScan
