#include "osdev/OsDev.h"

#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QtEndian>

namespace OsDev {

namespace {

QString tr(const char *text, const char *disambiguation = nullptr, int n = -1)
{
	return QCoreApplication::translate("OsDev", text, disambiguation, n);
}

quint32 u32(const QByteArray &d, qint64 at)
{
	return at + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + at) : 0;
}

quint16 u16(const QByteArray &d, qint64 at)
{
	return at + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + at) : 0;
}

QString hex(quint64 v, int digits = 8)
{
	return QStringLiteral("0x%1").arg(v, digits, 16, QLatin1Char('0'));
}

QString size(quint64 bytes)
{
	if (bytes >= (1ULL << 30) && bytes % (1ULL << 30) == 0) {
		return QStringLiteral("%1 GiB").arg(bytes >> 30);
	}
	if (bytes >= (1ULL << 20) && bytes % (1ULL << 20) == 0) {
		return QStringLiteral("%1 MiB").arg(bytes >> 20);
	}
	if (bytes >= 1024 && bytes % 1024 == 0) {
		return QStringLiteral("%1 KiB").arg(bytes >> 10);
	}
	return QStringLiteral("%1 bytes").arg(bytes);
}

void checkMultiboot1(const QByteArray &d, qint64 at, MultibootReport *r)
{
	const quint32 magic = u32(d, at);
	const quint32 flags = u32(d, at + 4);
	const quint32 checksum = u32(d, at + 8);
	r->version = 1;
	r->offset = at;
	r->flags = flags;
	r->checksumOk = quint32(magic + flags + checksum) == 0;
	if (!r->checksumOk) {
		r->problems << tr("The checksum is wrong: magic + flags + checksum must be 0 (it is %1).").arg(hex(quint32(magic + flags + checksum)));
	}
	if (flags & 1) {
		r->facts << tr("Modules aligned on 4 KiB pages");
	}
	if (flags & 2) {
		r->facts << tr("Asks for the memory map");
	}
	if (flags & 4) {
		r->facts << tr("Asks for a video mode: type %1, %2×%3×%4").arg(u32(d, at + 32)).arg(u32(d, at + 36)).arg(u32(d, at + 40)).arg(u32(d, at + 44));
	}
	if (const quint32 unknown = flags & 0x0000FFF8) {
		r->problems << tr("Required flag bits %1 are unknown: boot loaders refuse the kernel.").arg(hex(unknown));
	}
	if (flags & 0x10000) {
		const quint32 headerAddr = u32(d, at + 12);
		const quint32 loadAddr = u32(d, at + 16);
		const quint32 loadEnd = u32(d, at + 20);
		const quint32 bssEnd = u32(d, at + 24);
		const quint32 entry = u32(d, at + 28);
		r->facts << tr("Address fields (a.out kludge): header %1, load %2–%3, bss end %4, entry %5")
						.arg(hex(headerAddr), hex(loadAddr), loadEnd ? hex(loadEnd) : tr("end of file"), bssEnd ? hex(bssEnd) : tr("none"), hex(entry));
		if (loadAddr > headerAddr || quint64(headerAddr - loadAddr) != quint64(at)) {
			r->problems << tr("header_addr − load_addr must equal the header's offset in the file (%1).").arg(at);
		}
		if (loadEnd && loadEnd <= loadAddr) {
			r->problems << tr("load_end_addr must be after load_addr.");
		}
		if (bssEnd && loadEnd && bssEnd < loadEnd) {
			r->problems << tr("bss_end_addr must not be before load_end_addr.");
		}
		if (entry < loadAddr || (loadEnd && entry >= loadEnd)) {
			r->problems << tr("entry_addr is outside the loaded part.");
		}
	} else if (!d.startsWith("\x7f" "ELF")) {
		r->problems << tr("Not an ELF file and no address fields (flag bit 16): a boot loader can't tell where to load it.");
	}
	r->facts << tr("QEMU's -kernel boots it directly");
}

void checkMultiboot2(const QByteArray &d, qint64 at, MultibootReport *r)
{
	const quint32 magic = u32(d, at);
	const quint32 arch = u32(d, at + 4);
	const quint32 length = u32(d, at + 8);
	const quint32 checksum = u32(d, at + 12);
	r->version = 2;
	r->offset = at;
	r->flags = arch;
	r->checksumOk = quint32(magic + arch + length + checksum) == 0;
	if (!r->checksumOk) {
		r->problems << tr("The checksum is wrong: magic + architecture + header length + checksum must be 0.");
	}
	r->facts << (arch == 0 ? tr("Architecture: i386 (protected mode)") : arch == 4 ? tr("Architecture: MIPS32") : tr("Architecture %1 is unknown").arg(arch));
	if (arch != 0 && arch != 4) {
		r->problems << tr("Unknown architecture %1.").arg(arch);
	}
	if (length < 24 || at + length > d.size()) {
		r->problems << tr("The header length %1 doesn't fit the file.").arg(length);
		return;
	}
	bool ended = false;
	for (qint64 t = at + 16; t + 8 <= at + length;) {
		const int type = u16(d, t);
		const int tagFlags = u16(d, t + 2);
		const quint32 tagSize = u32(d, t + 4);
		if (tagSize < 8 || t + tagSize > at + length) {
			r->problems << tr("A tag at offset %1 has a bad size (%2).").arg(t - at).arg(tagSize);
			return;
		}
		const QString optional = (tagFlags & 1) ? tr(" (optional)") : QString();
		switch (type) {
		case 0:
			ended = true;
			break;
		case 1: r->facts << tr("Information request: %n type(s)", nullptr, int((tagSize - 8) / 4)) + optional; break;
		case 2: r->facts << tr("Address tag: load at %1").arg(hex(u32(d, t + 12))) + optional; break;
		case 3: r->facts << tr("Entry address %1").arg(hex(u32(d, t + 8))) + optional; break;
		case 4: r->facts << tr("Console flags") + optional; break;
		case 5: r->facts << tr("Framebuffer %1×%2×%3").arg(u32(d, t + 8)).arg(u32(d, t + 12)).arg(u32(d, t + 16)) + optional; break;
		case 6: r->facts << tr("Modules page-aligned"); break;
		case 7: r->facts << tr("Keeps EFI boot services"); break;
		case 8: r->facts << tr("EFI i386 entry %1").arg(hex(u32(d, t + 8))) + optional; break;
		case 9: r->facts << tr("EFI amd64 entry %1").arg(hex(u32(d, t + 8))) + optional; break;
		case 10: r->facts << tr("Relocatable %1–%2, align %3").arg(hex(u32(d, t + 8)), hex(u32(d, t + 12)), hex(u32(d, t + 16))) + optional; break;
		default:
			if (!(tagFlags & 1)) {
				r->problems << tr("Required tag type %1 is unknown: boot loaders refuse the kernel.").arg(type);
			}
		}
		if (ended) {
			break;
		}
		t += (tagSize + 7) & ~7u; // tags are 8-byte aligned
	}
	if (!ended) {
		r->problems << tr("The tag list has no end tag (type 0, size 8).");
	}
	r->facts << tr("QEMU's -kernel boots Multiboot 1 only: boot it from a GRUB ISO (grub-mkrescue)");
}

} // namespace

MultibootReport checkMultiboot(const QByteArray &image)
{
	MultibootReport r;
	for (qint64 at = 0; at + 12 <= qMin<qint64>(image.size(), 8192); at += 4) {
		if (u32(image, at) == 0x1BADB002u) {
			checkMultiboot1(image, at, &r);
			return r;
		}
	}
	for (qint64 at = 0; at + 16 <= qMin<qint64>(image.size(), 32768); at += 8) {
		if (u32(image, at) == 0xE85250D6u) {
			checkMultiboot2(image, at, &r);
			return r;
		}
	}
	r.problems << tr("No Multiboot header: Multiboot 1 must be in the first 8 KiB (4-byte aligned), Multiboot 2 in the first 32 KiB (8-byte aligned).");
	return r;
}

Descriptor decodeGdt(quint64 raw)
{
	Descriptor d;
	if (raw == 0) {
		d.kind = tr("Null descriptor");
		return d;
	}
	quint64 limit = (raw & 0xFFFF) | (((raw >> 48) & 0xF) << 16);
	d.base = ((raw >> 16) & 0xFFFFFF) | (((raw >> 56) & 0xFF) << 24);
	const int access = int((raw >> 40) & 0xFF);
	const int flags = int((raw >> 52) & 0xF);
	d.present = access & 0x80;
	d.dpl = (access >> 5) & 3;
	if (flags & 8) {
		limit = (limit << 12) | 0xFFF;
		d.flags << tr("4 KiB granularity");
	}
	d.limit = limit;
	const int type = access & 0xF;
	if (access & 0x10) {
		const bool code = type & 8;
		d.kind = code ? tr("Code segment") : tr("Data segment");
		if (code) {
			if (type & 4) d.flags << tr("conforming");
			if (type & 2) d.flags << tr("readable");
		} else {
			if (type & 4) d.flags << tr("expands down");
			if (type & 2) d.flags << tr("writable");
		}
		if (type & 1) d.flags << tr("accessed");
		if (flags & 2) {
			d.flags << tr("64-bit (long mode)");
		} else {
			d.flags << ((flags & 4) ? tr("32-bit") : tr("16-bit"));
		}
	} else {
		switch (type) {
		case 0x1: d.kind = tr("16-bit TSS (available)"); break;
		case 0x2: d.kind = tr("LDT"); break;
		case 0x3: d.kind = tr("16-bit TSS (busy)"); break;
		case 0x4: d.kind = tr("16-bit call gate"); break;
		case 0x5: d.kind = tr("Task gate"); break;
		case 0x9: d.kind = tr("TSS (available)"); break;
		case 0xB: d.kind = tr("TSS (busy)"); break;
		case 0xC: d.kind = tr("Call gate"); break;
		case 0xE: d.kind = tr("Interrupt gate"); break;
		case 0xF: d.kind = tr("Trap gate"); break;
		default: d.kind = tr("Reserved system type %1").arg(type);
		}
		d.flags << tr("system descriptor (16 bytes in long mode)");
	}
	if (flags & 1) {
		d.flags << tr("AVL bit set");
	}
	return d;
}

Descriptor decodeIdt(quint64 low, quint64 high, bool longMode)
{
	Descriptor d;
	d.selector = quint16((low >> 16) & 0xFFFF);
	const int attr = int((low >> 40) & 0xFF);
	d.present = attr & 0x80;
	d.dpl = (attr >> 5) & 3;
	d.offset = (low & 0xFFFF) | (((low >> 48) & 0xFFFF) << 16);
	if (longMode) {
		d.offset |= (high & 0xFFFFFFFF) << 32;
		d.ist = int((low >> 32) & 7);
	}
	switch (attr & 0xF) {
	case 0x5: d.kind = tr("Task gate"); break;
	case 0x6: d.kind = tr("16-bit interrupt gate"); break;
	case 0x7: d.kind = tr("16-bit trap gate"); break;
	case 0xE: d.kind = longMode ? tr("64-bit interrupt gate") : tr("32-bit interrupt gate"); break;
	case 0xF: d.kind = longMode ? tr("64-bit trap gate") : tr("32-bit trap gate"); break;
	default: d.kind = tr("Not a gate (type %1)").arg(attr & 0xF);
	}
	if ((attr & 0xF) == 0xE) {
		d.flags << tr("interrupts off while the handler runs");
	} else if ((attr & 0xF) == 0xF) {
		d.flags << tr("interrupts stay on");
	}
	if (d.dpl == 3) {
		d.flags << tr("callable from user mode (int n)");
	}
	return d;
}

QList<quint64> parseEntries(const QString &text)
{
	static const QRegularExpression token(QStringLiteral("(?:0[xX])?([0-9a-fA-F]+)"));
	QStringList hexes;
	QString cleaned = text;
	cleaned.remove(QRegularExpression(QStringLiteral("\\b(dq|dd|dw|db|\\.quad|\\.long|\\.word|\\.byte)\\b"), QRegularExpression::CaseInsensitiveOption));
	for (QRegularExpressionMatchIterator it = token.globalMatch(cleaned); it.hasNext();) {
		hexes << it.next().captured(1);
	}
	QList<quint64> out;
	if (hexes.isEmpty()) {
		return out;
	}
	int width = 0;
	for (const QString &h : std::as_const(hexes)) {
		width = qMax(width, int(h.size()));
	}
	if (width > 4) { // whole values
		for (const QString &h : std::as_const(hexes)) {
			out << h.right(16).toULongLong(nullptr, 16);
		}
		return out;
	}
	const int perValue = width > 2 ? 4 : 8; // 16-bit words or bytes, lowest first
	const int bits = width > 2 ? 16 : 8;
	for (int i = 0; i + perValue <= hexes.size(); i += perValue) {
		quint64 v = 0;
		for (int k = perValue - 1; k >= 0; --k) {
			v = (v << bits) | hexes.at(i + k).toULongLong(nullptr, 16);
		}
		out << v;
	}
	return out;
}

QString describe(const Descriptor &d, bool gate)
{
	QStringList lines { d.kind };
	if (gate) {
		lines << tr("Handler %1, code selector %2 (index %3, %4, RPL %5)")
					 .arg(hex(d.offset, d.offset > 0xFFFFFFFFULL ? 16 : 8), hex(d.selector, 4))
					 .arg(d.selector >> 3)
					 .arg((d.selector & 4) ? QStringLiteral("LDT") : QStringLiteral("GDT"))
					 .arg(d.selector & 3);
		if (d.ist) {
			lines << tr("Stack: IST %1").arg(d.ist);
		}
	} else if (!d.kind.isEmpty() && d.limit + d.base > 0) {
		lines << tr("Base %1, limit %2 (%3)").arg(hex(d.base), hex(d.limit), size(d.limit + 1));
	}
	lines << tr("Present: %1, privilege (DPL): %2").arg(d.present ? tr("yes") : tr("no")).arg(d.dpl);
	if (!d.flags.isEmpty()) {
		lines << d.flags.join(QStringLiteral(", "));
	}
	return lines.join(QLatin1Char('\n'));
}

QString qemuBinary(const QString &arch)
{
	return QStringLiteral("qemu-system-") + (arch.isEmpty() ? QStringLiteral("i386") : arch);
}

QStringList qemuArgs(const QemuOptions &o)
{
	QStringList a;
	if (o.arch == QLatin1String("aarch64")) {
		a << QStringLiteral("-machine") << QStringLiteral("virt") << QStringLiteral("-cpu") << QStringLiteral("cortex-a57");
	} else if (o.arch == QLatin1String("riscv64") || o.arch == QLatin1String("arm")) {
		a << QStringLiteral("-machine") << QStringLiteral("virt");
	}
	a << QStringLiteral("-m") << QString::number(qMax(16, o.memoryMb));
	if (o.cpus > 1) {
		a << QStringLiteral("-smp") << QString::number(o.cpus);
	}
	if (!o.kernel.isEmpty()) {
		a << QStringLiteral("-kernel") << o.kernel;
		if (!o.initrd.isEmpty()) {
			a << QStringLiteral("-initrd") << o.initrd;
		}
		if (!o.append.isEmpty()) {
			a << QStringLiteral("-append") << o.append;
		}
	}
	if (!o.disk.isEmpty()) {
		const bool qcow = o.disk.endsWith(QLatin1String(".qcow2"), Qt::CaseInsensitive);
		QString file = o.disk;
		file.replace(QLatin1Char(','), QStringLiteral(",,")); // QEMU's own escaping inside -drive
		a << QStringLiteral("-drive") << QStringLiteral("file=%1,format=%2").arg(file, qcow ? QStringLiteral("qcow2") : QStringLiteral("raw"));
	}
	if (!o.cdrom.isEmpty()) {
		a << QStringLiteral("-cdrom") << o.cdrom;
		if (o.kernel.isEmpty()) {
			a << QStringLiteral("-boot") << QStringLiteral("d");
		}
	}
	if (o.serialToTerminal) {
		a << QStringLiteral("-serial") << QStringLiteral("stdio");
	}
	if (o.noGraphics) {
		a << QStringLiteral("-display") << QStringLiteral("none");
	}
	if (o.noReboot) {
		a << QStringLiteral("-no-reboot");
	}
	if (o.logInterrupts) {
		a << QStringLiteral("-d") << QStringLiteral("int,cpu_reset");
	}
	if (o.waitForDebugger) {
		a << QStringLiteral("-s") << QStringLiteral("-S");
	}
	a << QProcess::splitCommand(o.extra);
	return a;
}

QStringList debuggerCommand(const QString &debugger, const QString &elf, int port, const QStringList &breakpoints)
{
	const bool gdb = !debugger.contains(QLatin1String("lldb"));
	QStringList c { debugger };
	if (gdb) {
		if (!elf.isEmpty()) {
			c << elf;
		}
		c << QStringLiteral("-ex") << QStringLiteral("target remote localhost:%1").arg(port);
		for (const QString &b : breakpoints) {
			c << QStringLiteral("-ex") << QStringLiteral("break %1").arg(b);
		}
		c << QStringLiteral("-ex") << QStringLiteral("continue");
	} else {
		if (!elf.isEmpty()) {
			c << elf;
		}
		c << QStringLiteral("-o") << QStringLiteral("gdb-remote %1").arg(port);
		for (const QString &b : breakpoints) {
			const int colon = int(b.lastIndexOf(QLatin1Char(':')));
			c << QStringLiteral("-o") << QStringLiteral("breakpoint set --file %1 --line %2").arg(b.left(colon), b.mid(colon + 1));
		}
		c << QStringLiteral("-o") << QStringLiteral("continue");
	}
	return c;
}

QList<std::pair<QString, QByteArray>> kernelTemplate(const QString &name)
{
	const QByteArray n = name.toUtf8();
	QList<std::pair<QString, QByteArray>> files;
	files.append({ QStringLiteral("boot.S"), QByteArrayLiteral(R"(/* Multiboot 1 header and entry: GRUB and QEMU's -kernel load the kernel at 1 MiB and jump to _start. */
.set ALIGN,    1 << 0            /* modules on page boundaries */
.set MEMINFO,  1 << 1            /* ask for the memory map */
.set FLAGS,    ALIGN | MEMINFO
.set MAGIC,    0x1BADB002
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot, "a"
.align 4
.long MAGIC
.long FLAGS
.long CHECKSUM

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .text
.global _start
.type _start, @function
_start:
	mov $stack_top, %esp
	push %ebx            /* the Multiboot information structure */
	push %eax            /* 0x2BADB002 when a Multiboot loader started us */
	call kernel_main
	cli
1:	hlt
	jmp 1b
.size _start, . - _start
)") });
	files.append({ QStringLiteral("kernel.c"), QByteArrayLiteral(R"(// The kernel: text on the VGA screen and the first serial port (COM1), which QEMU's
// -serial stdio shows in RYTE's terminal.
#include <stddef.h>
#include <stdint.h>

static inline void outb(uint16_t port, uint8_t value)
{
	__asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
	uint8_t value;
	__asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
	return value;
}

#define COM1 0x3F8

static void serial_init(void)
{
	outb(COM1 + 1, 0x00); // no interrupts
	outb(COM1 + 3, 0x80); // set the divisor
	outb(COM1 + 0, 0x03); // 38400 baud
	outb(COM1 + 1, 0x00);
	outb(COM1 + 3, 0x03); // 8 bits, no parity, one stop bit
	outb(COM1 + 2, 0xC7); // FIFO on
}

static void serial_putc(char c)
{
	while (!(inb(COM1 + 5) & 0x20)) {
	}
	outb(COM1, (uint8_t)c);
}

static volatile uint16_t *const vga = (uint16_t *)0xB8000;
static size_t column, row;

static void putc(char c)
{
	serial_putc(c);
	if (c == '\n') {
		column = 0;
		row = (row + 1) % 25;
		return;
	}
	vga[row * 80 + column] = (uint16_t)c | (uint16_t)(0x0F << 8); // white on black
	if (++column == 80) {
		column = 0;
		row = (row + 1) % 25;
	}
}

static void print(const char *s)
{
	while (*s) {
		putc(*s++);
	}
}

void kernel_main(uint32_t magic, void *info)
{
	(void)info;
	serial_init();
	for (size_t i = 0; i < 80 * 25; ++i) {
		vga[i] = (uint16_t)' ' | (uint16_t)(0x0F << 8);
	}
	print("Hello from )") + n + QByteArrayLiteral(R"(!\n");
	print(magic == 0x2BADB002 ? "Booted by a Multiboot loader.\n" : "Not booted by a Multiboot loader.\n");
}
)") });
	files.append({ QStringLiteral("linker.ld"), QByteArrayLiteral(R"(/* The kernel at 1 MiB, the Multiboot header first so loaders find it in the first 8 KiB. */
ENTRY(_start)

SECTIONS
{
	. = 1M;
	.text BLOCK(4K) : ALIGN(4K) { *(.multiboot) *(.text*) }
	.rodata BLOCK(4K) : ALIGN(4K) { *(.rodata*) }
	.data BLOCK(4K) : ALIGN(4K) { *(.data*) }
	.bss BLOCK(4K) : ALIGN(4K) { *(COMMON) *(.bss*) }
}
)") });
	files.append({ QStringLiteral("Makefile"), QByteArrayLiteral(R"(# A cross compiler for bare i686: i686-elf-gcc (brew install i686-elf-gcc), or clang with
# ld.lld (brew install llvm lld; apt install clang lld).
ifneq ($(shell command -v i686-elf-gcc 2>/dev/null),)
CC := i686-elf-gcc
LINK = $(CC) -T linker.ld -nostdlib -ffreestanding -o $@ $^ -lgcc
else
CC := clang --target=i686-elf
LINK = ld.lld -T linker.ld -o $@ $^
endif
CFLAGS := -std=gnu11 -ffreestanding -fno-stack-protector -fno-pic -O2 -g -Wall -Wextra
QEMU := qemu-system-i386

kernel.elf: boot.o kernel.o linker.ld
	$(LINK)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	$(CC) -g -c $< -o $@

run: kernel.elf
	$(QEMU) -kernel kernel.elf -serial stdio -no-reboot

# Waits for a debugger on :1234 (RYTE: OS Dev: Debug in QEMU).
debug: kernel.elf
	$(QEMU) -kernel kernel.elf -serial stdio -no-reboot -s -S

# A bootable ISO with GRUB (grub-mkrescue and xorriso).
iso: kernel.elf grub.cfg
	mkdir -p iso/boot/grub
	cp kernel.elf iso/boot/kernel.elf
	cp grub.cfg iso/boot/grub/grub.cfg
	grub-mkrescue -o )") + n + QByteArrayLiteral(R"(.iso iso

clean:
	rm -rf *.o kernel.elf iso *.iso

.PHONY: run debug iso clean
)") });
	files.append({ QStringLiteral("grub.cfg"), QByteArrayLiteral("set timeout=0\nset default=0\n\nmenuentry \"") + n
			+ QByteArrayLiteral("\" {\n\tmultiboot /boot/kernel.elf\n\tboot\n}\n") });
	files.append({ QStringLiteral("README.md"), QByteArrayLiteral("# ") + n + QByteArrayLiteral(R"(

A minimal Multiboot kernel for i686: it writes to the screen and to the serial port.

- `make` builds `kernel.elf` (needs `i686-elf-gcc`, or `clang` with `ld.lld`).
- `make run` boots it in QEMU; serial output appears in the terminal.
- `make debug` waits for a debugger on port 1234: in RYTE, set breakpoints in `kernel.c`
  and use *OS Dev: Debug in QEMU*.
- `make iso` makes a GRUB ISO (needs `grub-mkrescue` and `xorriso`).

In RYTE, *OS Dev: Check Multiboot Header* checks `kernel.elf`.
)") });
	return files;
}

} // namespace OsDev
