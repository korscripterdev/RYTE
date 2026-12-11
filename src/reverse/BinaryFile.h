#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Reads executables and libraries: ELF (Linux, Android), PE (Windows .exe/.dll) and Mach-O (macOS,
// iOS, including universal files). Pure parsing with every read bounds-checked, so a truncated or
// hostile file gives an error or partial result, never a crash.
namespace BinaryFile {

struct Section {
	QString name;
	quint64 address = 0;
	quint64 offset = 0; // in the file
	quint64 size = 0;	// bytes in the file
	QString flags;		// r w x, plus kind ("code", "data", "bss")
	double entropy = 0; // 0..8 bits per byte; above ~7.2 looks packed or encrypted
};

struct Symbol {
	QString name;
	quint64 address = 0;
	quint64 size = 0;
	QString kind;	 // function, object, import, export, …
	QString library; // for imports, when the format says which one
};

struct Info {
	QString format; // ELF, PE, Mach-O
	QString arch;	// x86, x86-64, ARM, ARM64, …
	int bits = 0;
	bool bigEndian = false;
	QString type; // executable, shared library, object, …
	quint64 entry = 0;
	quint64 imageBase = 0;
	QStringList libraries;
	QList<Section> sections;
	QList<Symbol> symbols;
	QList<Symbol> imports;
	QList<Symbol> exports;
	QStringList notes; // other slices of a universal file, oddities found while reading
	QString error;	   // empty when the headers were read
};

struct StringHit {
	quint64 offset = 0;
	QString text;
	bool wide = false; // UTF-16LE
};

// True when the first bytes are an ELF, PE or Mach-O header.
bool sniff(const QByteArray &head);
bool sniffFile(const QString &path);
Info parse(const QByteArray &data);
// Printable ASCII and UTF-16LE runs of at least minLength characters, in file order.
QList<StringHit> strings(const QByteArray &data, int minLength = 5, int limit = 100000);
double entropy(const char *data, qsizetype size);
// File offset of a virtual address, or -1 when no section holds it.
qint64 offsetOf(const Info &info, quint64 address);
// The address the start of the image has before relocation (PE's image base, Mach-O's __TEXT,
// ELF's lowest section less its offset); a loaded module's address minus this is its slide.
quint64 loadBase(const Info &info);
// Virtual address of a file offset, or -1 when no section holds it (the offset itself for raw bytes).
qint64 addressOf(const Info &info, quint64 offset);

} // namespace BinaryFile
