#pragma once

#include "reverse/Disassembler.h"
#include "reverse/FunctionScanner.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

// Recognizes library functions in a stripped binary by their bytes, like IDA's FLIRT. A signature is
// the start of a function with the bytes that change from one build to the next (call targets,
// addresses) masked out. Signatures are made from a binary that still has its symbols and kept as
// JSON files ("*.rytesig") in RYTE's data folder.
namespace Signatures {

struct Signature {
	QString name;
	quint64 size = 0;  // the whole function's size, 0 when unknown
	QByteArray bytes;  // the first bytes of the function
	QByteArray mask;   // per byte: 1 must match, 0 any value
	bool operator==(const Signature &) const = default;
};

struct File {
	QString arch; // Disasm::archName
	QString source; // the binary they were made from
	QList<Signature> functions;
};

constexpr int kMaxBytes = 64;
constexpr int kMinFixedBytes = 12; // fewer would match too many unrelated functions

// The signature of the function at address, or one with an empty name when it is too short to be told apart.
Signature make(Disasm::Arch arch, const QByteArray &code, quint64 address, quint64 size, const QString &name);
// Signatures of the named functions in a scan; patterns two functions share are left out.
QList<Signature> makeAll(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, const QList<FunctionScanner::Function> &functions);
bool matches(const Signature &s, const QByteArray &code, quint64 size);
// Names for the scan's unnamed functions (address → name), each matched by exactly one name.
QHash<quint64, QString> apply(const QList<Signature> &signatures, const BinaryFile::Info &info, const QByteArray &data, const QList<FunctionScanner::Function> &functions);

QByteArray toJson(const File &file);
File fromJson(const QByteArray &json, QString *error);
QString folder();
// Every signature file made for this CPU.
QList<Signature> loadFor(Disasm::Arch arch);

} // namespace Signatures
