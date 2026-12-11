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
// The console reads one line per command; `declarations` (C types and the function's prototype, each
// on one line) are parsed before the function is decompiled.
QByteArray script(const QString &imagePath, const QString &function, const QStringList &declarations = {});
// C as people write it ("unsigned long", "size_t", "double") in the base type names Ghidra's parser
// knows ("uint8", "float8"). Sizes of long and pointers vary by platform, so they are given.
QString ghidraTypes(const QString &c, int longBytes, int pointerBytes);
// Top-level declarations of a block of C, comments dropped and each folded onto one line.
QStringList declarations(const QString &c);
// "int f(int a)" → "extern int name(int a);" for the function the console knows as `function`.
QString prototypeDeclaration(const QString &prototype, const QString &function);
// The C printed by "print C", or the console's error text when there is none (ok = false). Errors
// in the declarations are kept as comments above the C.
QString parseOutput(const QString &output, bool *ok);

} // namespace Decompiler
