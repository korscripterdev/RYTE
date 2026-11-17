#pragma once

#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"

#include <QHash>
#include <QStringList>

// F5: Ghidra's decompiler, run as the ryte-decompile helper. RYTE hands it the file's bytes as
// Ghidra's XML image format and reads the C back from its console output.
namespace Decompiler {

QString executable();	 // empty when the helper isn't installed
QStringList specDirs(); // one folder per processor: .ldefs, .pspec, .cspec, .sla
// Ghidra language id with compiler, e.g. "x86:LE:64:default:gcc"; empty when there is no spec.
QString languageId(Disasm::Arch arch, const QString &format);
// Names Ghidra's console can take as one word.
QString safeName(const QString &name);
// <binaryimage>: every section with bytes in the file (or the whole file when it has no
// headers), plus a symbol per named function.
QByteArray imageXml(const QString &language, const BinaryFile::Info &info, const QByteArray &data, const QHash<quint64, QString> &names);
QByteArray script(const QString &imagePath, const QString &function);
// The C printed by "print C", or the console's error text when there is none (ok = false).
QString parseOutput(const QString &output, bool *ok);

} // namespace Decompiler
