#pragma once

// Tools for operating-system work: Multiboot header checks, GDT and IDT entry decoding, and the
// QEMU and debugger command lines for booting a kernel and stopping at breakpoints inside it.
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace OsDev {

// ---- Multiboot ---------------------------------------------------------------------------------

struct MultibootReport
{
	int version = 0;     // 1 or 2; 0 when no header was found
	qint64 offset = -1;  // where the header starts in the file
	quint32 flags = 0;   // Multiboot 1 flags, or the Multiboot 2 architecture
	bool checksumOk = false;
	QStringList facts;   // what the header asks for ("page-aligned modules", "framebuffer tag 1024×768×32")
	QStringList problems; // what a boot loader will refuse
};

// Looks for a Multiboot 1 header in the first 8 KB (4-byte aligned) and a Multiboot 2 header in the
// first 32 KB (8-byte aligned) of a kernel image, and checks it the way GRUB and QEMU do.
MultibootReport checkMultiboot(const QByteArray &image);

// ---- Descriptor tables -------------------------------------------------------------------------

struct Descriptor
{
	quint64 base = 0;
	quint64 limit = 0;   // in bytes, the granularity applied
	int dpl = 0;
	bool present = false;
	QString kind;        // "Code", "Data", "TSS (available)", "Interrupt gate"…
	QStringList flags;   // "readable", "conforming", "64-bit", "4 KiB granularity"…
	quint16 selector = 0; // gates: the code segment
	quint64 offset = 0;   // gates: the handler address
	int ist = 0;          // 64-bit gates
};

// One 8-byte GDT/LDT descriptor (as the 64-bit number in memory, little-endian).
Descriptor decodeGdt(quint64 raw);
// An IDT gate: 8 bytes (32-bit) or 16 bytes (64-bit, `high` holds bytes 8–15).
Descriptor decodeIdt(quint64 low, quint64 high, bool longMode);
// The entries in text as 64-bit values (two per entry for 16-byte gates): whole values
// ("0x00cf9a000000ffff", "dq 0x…"), 16-bit words as `dw` lists them ("0xffff, 0x0000, 0x9a00, 0x00cf"),
// or bytes as a memory dump shows them ("ff ff 00 00 00 9a cf 00").
QList<quint64> parseEntries(const QString &text);
QString describe(const Descriptor &d, bool gate);

// ---- QEMU --------------------------------------------------------------------------------------

struct QemuOptions
{
	QString arch = QStringLiteral("i386"); // i386, x86_64, aarch64, riscv64, arm
	QString kernel;   // -kernel (Multiboot ELF or flat image, Linux bzImage…)
	QString disk;     // -drive file=…,format=raw
	QString cdrom;    // -cdrom (an ISO, e.g. from grub-mkrescue)
	QString initrd;
	QString append;   // kernel command line
	int memoryMb = 128;
	int cpus = 1;
	bool serialToTerminal = true; // -serial stdio: printf to COM1 shows in RYTE's terminal
	bool noGraphics = false;      // -display none
	bool waitForDebugger = false; // -s -S: stop before the first instruction, GDB stub on :1234
	bool noReboot = true;         // a triple fault stops QEMU instead of looping
	bool logInterrupts = false;   // -d int,cpu_reset
	QString extra;    // more arguments, as typed
};

QString qemuBinary(const QString &arch); // "qemu-system-i386"…
QStringList qemuArgs(const QemuOptions &o);

// The debugger command that attaches to QEMU's GDB stub on `port` with the symbols of `elf`,
// sets the breakpoints ("file:line") and continues. gdb when installed, else lldb.
QStringList debuggerCommand(const QString &debugger, const QString &elf, int port, const QStringList &breakpoints);

// ---- A new kernel project ----------------------------------------------------------------------

// Files of a minimal Multiboot kernel (boot.S, kernel.c, linker.ld, Makefile, grub.cfg, README.md)
// that prints to the screen and the serial port and boots with `make run`.
QList<std::pair<QString, QByteArray>> kernelTemplate(const QString &name);

} // namespace OsDev
