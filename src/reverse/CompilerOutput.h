#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Reading what a C / C++ compiler prints: assembly (`cc -S -g`) with each instruction tied to its
// source line, and clang's record layouts (`-Xclang -fdump-record-layouts-complete`).
namespace CompilerOutput {

struct AsmLine {
	QString text;
	int sourceLine = 0; // 1-based line in the compiled file, 0 when unknown
	bool label = false;
};
// Keeps function labels and instructions; drops directives, comments, local labels and debug data.
QList<AsmLine> filterAssembly(const QString &assembly, const QString &sourceFileName);

struct Field {
	QString name;
	QString type;
	int offset = 0; // bytes
	int size = 0;	// bytes; -1 when it could not be worked out
	int align = 1;
	bool bitfield = false;
};
struct Record {
	QString kind; // struct, class, union
	QString name;
	int size = 0;
	int align = 1;
	QList<Field> fields;
	int padding() const;
	// sizeof with the fields ordered by alignment, largest first (structs only).
	int packedSize() const;
};
// Records declared in the user's code (compiler and system ones are left out).
QList<Record> parseRecordLayouts(const QString &dump, int pointerSize = 8);

} // namespace CompilerOutput
