#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

// Memory scanner core (Cheat-Engine style, but reading the debugged process through DAP):
// decode/encode a typed value, find every aligned address holding a target value in a memory
// block, and keep/drop a candidate on a rescan. Pure logic — the DAP reads/writes live in the UI.
namespace MemoryScan {

enum class Type { I32, I64, F32, F64 };
enum class Compare { Exact, Increased, Decreased, Changed, Unchanged };

int size(Type type);
QByteArray encode(Type type, double value);        // little-endian; empty for invalid/out-of-range input
double valueAt(const QByteArray &buf, int offset, Type type); // decode; 0 if out of range
// Text/bytes preserve every Int64 bit, including values above double's exact range.
QByteArray parse(Type type, const QString &text);
QString format(Type type, const QByteArray &bytes);
QList<quint64> first(quint64 base, const QByteArray &buf, Type type, const QByteArray &target);
bool keep(Compare how, Type type, const QByteArray &oldValue, const QByteArray &newValue, const QByteArray &target = {});

// Every aligned address in [base, base+buf.size) whose value equals target.
QList<quint64> first(quint64 base, const QByteArray &buf, Type type, double target);

// On a rescan: should a candidate survive, given its previous and current value and the target?
bool keep(Compare how, double oldValue, double newValue, double target);

}
