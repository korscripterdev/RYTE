#include "osdev/OsDev.h"
#include "reverse/AnalysisDb.h"
#include "reverse/BinaryDiff.h"
#include "reverse/Signatures.h"
#include "reverse/BinaryFile.h"
#include "reverse/Decompiler.h"
#include "reverse/Disassembler.h"
#include "reverse/FunctionScanner.h"

#include <QCoreApplication>
#include <QFile>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cstring>

namespace {

template<typename T>
void put(QByteArray &d, qsizetype off, T v)
{
	if (d.size() < off + qsizetype(sizeof(T))) {
		d.resize(off + qsizetype(sizeof(T)), '\0');
	}
	std::memcpy(d.data() + off, &v, sizeof(T)); // the test hosts are little-endian
}

// A minimal 64-bit ELF: .text, .shstrtab, .symtab with one function "main", .strtab.
QByteArray tinyElf()
{
	QByteArray d(64, '\0');
	std::memcpy(d.data(), "\x7f" "ELF\x02\x01\x01", 7);
	put<quint16>(d, 16, 2);			 // executable
	put<quint16>(d, 18, 0x3E);		 // x86-64
	put<quint64>(d, 24, 0x401000);	 // entry
	const QByteArray text(16, '\x90');
	const QByteArray shstr("\0.text\0.shstrtab\0.symtab\0.strtab\0", 33);
	const QByteArray str("\0main\0", 6);
	const qsizetype textOff = 64, shstrOff = textOff + text.size(), strOff = shstrOff + shstr.size(), symOff = 128;
	d += text;
	d += shstr;
	d += str;
	d.resize(symOff, '\0');
	QByteArray sym(48, '\0');
	put<quint32>(sym, 24, 1);			// name "main"
	put<quint8>(sym, 28, (1 << 4) | 2); // global function
	put<quint16>(sym, 30, 1);			// in .text
	put<quint64>(sym, 32, 0x401000);
	put<quint64>(sym, 40, 16);
	d += sym;
	const qsizetype shOff = d.size();
	const auto section = [&d](quint32 name, quint32 type, quint64 flags, quint64 addr, quint64 off, quint64 size, quint32 link, quint64 entsize) {
		const qsizetype o = d.size();
		d.resize(o + 64, '\0');
		put<quint32>(d, o, name);
		put<quint32>(d, o + 4, type);
		put<quint64>(d, o + 8, flags);
		put<quint64>(d, o + 16, addr);
		put<quint64>(d, o + 24, off);
		put<quint64>(d, o + 32, size);
		put<quint32>(d, o + 40, link);
		put<quint64>(d, o + 56, entsize);
	};
	section(0, 0, 0, 0, 0, 0, 0, 0);
	section(1, 1, 0x6, 0x401000, textOff, text.size(), 0, 0); // .text, alloc + exec
	section(7, 3, 0, 0, shstrOff, shstr.size(), 0, 0);		  // .shstrtab
	section(17, 2, 0, 0, symOff, sym.size(), 4, 24);		  // .symtab -> .strtab
	section(25, 3, 0, 0, strOff, str.size(), 0, 0);			  // .strtab
	put<quint64>(d, 40, quint64(shOff));
	put<quint16>(d, 58, 64);
	put<quint16>(d, 60, 5);
	put<quint16>(d, 62, 2);
	return d;
}

} // namespace

class TestBinary : public QObject
{
	Q_OBJECT

private slots:

	// A flat Multiboot 1 image with address fields: prints "OK" on COM1 and halts (also booted in QEMU by hand).
	static QByteArray tinyKernel()
	{
		QByteArray d;
		const auto put = [&d](quint32 v) { d.append(reinterpret_cast<const char *>(&v), 4); };
		const quint32 magic = 0x1BADB002, flags = 0x00010000, base = 0x100000;
		put(magic);
		put(flags);
		put(quint32(-(qint64(magic) + flags)));
		put(base);      // header_addr
		put(base);      // load_addr
		put(0);         // load_end_addr: the whole file
		put(0);         // bss_end_addr
		put(base + 32); // entry_addr: right after this header
		d.append(QByteArray::fromHex("66baf803" "b04f" "ee" "b04b" "ee" "b00a" "ee" "f4" "ebfd"));
		return d;
	}

	void osdevMultiboot()
	{
		OsDev::MultibootReport r = OsDev::checkMultiboot(tinyKernel());
		QCOMPARE(r.version, 1);
		QCOMPARE(r.offset, 0);
		QVERIFY(r.checksumOk);
		QVERIFY2(r.problems.isEmpty(), qPrintable(r.problems.join(QLatin1Char('\n'))));
		QByteArray broken = tinyKernel();
		broken[8] = char(broken[8] + 1);
		r = OsDev::checkMultiboot(broken);
		QVERIFY(!r.checksumOk && !r.problems.isEmpty());
		// Multiboot 2: header, a framebuffer tag, the end tag.
		QByteArray m2(64, '\0');
		const auto put32 = [&m2](int at, quint32 v) { memcpy(m2.data() + at, &v, 4); };
		const auto put16 = [&m2](int at, quint16 v) { memcpy(m2.data() + at, &v, 2); };
		put32(16 + 0, 0xE85250D6);
		put32(16 + 4, 0);
		put32(16 + 8, 16 + 24 + 8);
		put32(16 + 12, quint32(-(qint64(0xE85250D6) + 0 + 48)));
		put16(32, 5); put16(34, 0); put32(36, 20); put32(40, 1024); put32(44, 768); put32(48, 32);
		put16(56, 0); put16(58, 0); put32(60, 8);
		r = OsDev::checkMultiboot(m2);
		QCOMPARE(r.version, 2);
		QCOMPARE(r.offset, 16);
		QVERIFY(r.checksumOk);
		QVERIFY2(r.problems.isEmpty(), qPrintable(r.problems.join(QLatin1Char('\n'))));
		QVERIFY(r.facts.join(QLatin1Char('|')).contains(QStringLiteral("1024×768×32")));
		put32(60, 0); // no end tag any more
		r = OsDev::checkMultiboot(m2);
		QVERIFY(!r.problems.isEmpty());
		QVERIFY(!OsDev::checkMultiboot(QByteArray(100, 'x')).problems.isEmpty());
	}

	void osdevDescriptors()
	{
		OsDev::Descriptor d = OsDev::decodeGdt(0x00cf9a000000ffffULL);
		QVERIFY(d.present);
		QCOMPARE(d.base, 0ULL);
		QCOMPARE(d.limit, 0xFFFFFFFFULL);
		QVERIFY(d.flags.contains(QStringLiteral("readable")) && d.flags.contains(QStringLiteral("32-bit")) && d.flags.contains(QStringLiteral("4 KiB granularity")));
		QCOMPARE(d.kind, QStringLiteral("Code segment"));
		QVERIFY(OsDev::decodeGdt(0x00cf92000000ffffULL).flags.contains(QStringLiteral("writable")));
		QVERIFY(OsDev::decodeGdt(0x00af9a000000ffffULL).flags.contains(QStringLiteral("64-bit (long mode)")));
		QCOMPARE(OsDev::decodeGdt(0x00cff2000000ffffULL).dpl, 3);
		QCOMPARE(OsDev::decodeGdt(0).kind, QStringLiteral("Null descriptor"));
		d = OsDev::decodeGdt(0x0000891234560067ULL);
		QCOMPARE(d.kind, QStringLiteral("TSS (available)"));
		QCOMPARE(d.base, 0x123456ULL);
		QCOMPARE(d.limit, 0x67ULL);
		// IDT: a 32-bit interrupt gate to 0x00101234 through selector 0x08…
		const quint64 low32 = (0x0010ULL << 48) | (0x8EULL << 40) | (0x0008ULL << 16) | 0x1234;
		d = OsDev::decodeIdt(low32, 0, false);
		QCOMPARE(d.offset, 0x00101234ULL);
		QCOMPARE(d.selector, quint16(8));
		QCOMPARE(d.kind, QStringLiteral("32-bit interrupt gate"));
		// …and a 64-bit trap gate for user mode with IST 1.
		const quint64 low64 = (0x8000ULL << 48) | (0xEFULL << 40) | (1ULL << 32) | (0x0008ULL << 16) | 0x1234;
		d = OsDev::decodeIdt(low64, 0xffffffffULL, true);
		QCOMPARE(d.offset, 0xffffffff80001234ULL);
		QCOMPARE(d.ist, 1);
		QCOMPARE(d.dpl, 3);
		QCOMPARE(d.kind, QStringLiteral("64-bit trap gate"));
		// The three ways entries are written.
		QCOMPARE(OsDev::parseEntries(QStringLiteral("dq 0x00cf9a000000ffff, 0x00cf92000000ffff")), (QList<quint64> { 0x00cf9a000000ffffULL, 0x00cf92000000ffffULL }));
		QCOMPARE(OsDev::parseEntries(QStringLiteral("dw 0xffff, 0x0000, 0x9a00, 0x00cf")), QList<quint64> { 0x00cf9a000000ffffULL });
		QCOMPARE(OsDev::parseEntries(QStringLiteral("ff ff 00 00 00 9a cf 00")), QList<quint64> { 0x00cf9a000000ffffULL });
		QVERIFY(OsDev::describe(OsDev::decodeGdt(0x00cf9a000000ffffULL), false).contains(QStringLiteral("4 GiB")));
	}

	void osdevQemuAndDebugger()
	{
		OsDev::QemuOptions o;
		o.kernel = QStringLiteral("/k/kernel.elf");
		o.disk = QStringLiteral("/d/a,b.img");
		o.waitForDebugger = true;
		o.extra = QStringLiteral("-d guest_errors");
		const QStringList a = OsDev::qemuArgs(o);
		QVERIFY(a.join(QLatin1Char(' ')).contains(QStringLiteral("-kernel /k/kernel.elf")));
		QVERIFY(a.contains(QStringLiteral("file=/d/a,,b.img,format=raw")));
		QVERIFY(a.contains(QStringLiteral("-s")) && a.contains(QStringLiteral("-S")) && a.contains(QStringLiteral("guest_errors")));
		QCOMPARE(OsDev::qemuBinary(QStringLiteral("x86_64")), QStringLiteral("qemu-system-x86_64"));
		QStringList g = OsDev::debuggerCommand(QStringLiteral("gdb"), QStringLiteral("kernel.elf"), 1234, { QStringLiteral("kernel.c:42") });
		QVERIFY(g.contains(QStringLiteral("target remote localhost:1234")) && g.contains(QStringLiteral("break kernel.c:42")));
		g = OsDev::debuggerCommand(QStringLiteral("/usr/bin/lldb"), QStringLiteral("kernel.elf"), 1234, { QStringLiteral("/src/kernel.c:42") });
		QVERIFY(g.contains(QStringLiteral("gdb-remote 1234")) && g.contains(QStringLiteral("breakpoint set --file /src/kernel.c --line 42")));
		const auto files = OsDev::kernelTemplate(QStringLiteral("MyOS"));
		QCOMPARE(files.size(), 6);
		QVERIFY(files.at(1).second.contains("Hello from MyOS!"));
	}
	void sniff()
	{
		QVERIFY(BinaryFile::sniff(QByteArray("\x7f" "ELF\x02\x01", 6)));
		QVERIFY(BinaryFile::sniff(QByteArray("MZ\x90\x00", 4)));
		QVERIFY(BinaryFile::sniff(QByteArray("\xcf\xfa\xed\xfe", 4)));
		QVERIFY(!BinaryFile::sniff(QByteArray("\xca\xfe\xba\xbe\x00\x00\x00\x34", 8))); // a Java class file
		QVERIFY(!BinaryFile::sniff(QByteArray("hello")));
	}

	void elf()
	{
		const BinaryFile::Info info = BinaryFile::parse(tinyElf());
		QVERIFY2(info.error.isEmpty(), qPrintable(info.error));
		QCOMPARE(info.format, QStringLiteral("ELF"));
		QCOMPARE(info.arch, QStringLiteral("x86-64"));
		QCOMPARE(info.bits, 64);
		QCOMPARE(info.entry, quint64(0x401000));
		QCOMPARE(info.sections.size(), 4);
		QCOMPARE(info.sections.first().name, QStringLiteral(".text"));
		QVERIFY(info.sections.first().flags.contains(QLatin1String("x")));
		QCOMPARE(info.sections.first().entropy, 0.0); // sixteen identical bytes
		QCOMPARE(info.symbols.size(), 1);
		QCOMPARE(info.symbols.first().name, QStringLiteral("main"));
		QCOMPARE(info.symbols.first().kind, QStringLiteral("function"));
		QCOMPARE(BinaryFile::offsetOf(info, 0x401004), qint64(68));
		QCOMPARE(BinaryFile::offsetOf(info, 0x500000), qint64(-1));
	}

	void ownExecutable()
	{
		// This test program is a real Mach-O, PE or ELF file, depending on the platform.
		QFile f(QCoreApplication::applicationFilePath());
		QVERIFY(f.open(QIODevice::ReadOnly));
		const BinaryFile::Info info = BinaryFile::parse(f.readAll());
		QVERIFY2(info.error.isEmpty(), qPrintable(info.error));
#if defined(Q_OS_MACOS)
		QCOMPARE(info.format, QStringLiteral("Mach-O"));
#elif defined(Q_OS_WIN)
		QCOMPARE(info.format, QStringLiteral("PE"));
		QVERIFY(!info.imports.isEmpty());
#else
		QCOMPARE(info.format, QStringLiteral("ELF"));
#endif
#if defined(Q_PROCESSOR_ARM_64)
		QCOMPARE(info.arch, QStringLiteral("ARM64"));
#elif defined(Q_PROCESSOR_X86_64)
		QCOMPARE(info.arch, QStringLiteral("x86-64"));
#endif
		QCOMPARE(info.bits, 64);
		QVERIFY(!info.sections.isEmpty());
		QVERIFY(!info.libraries.isEmpty()); // links Qt at least
		QVERIFY(info.entry != 0);
		QVERIFY(BinaryFile::offsetOf(info, info.entry) > 0);
	}

	void strings()
	{
		QByteArray d("\x01\x02hello world\x00\x03", 16);
		d += QByteArray("w\0i\0d\0e\0s\0t\0r\0\0\0", 18);
		const QList<BinaryFile::StringHit> hits = BinaryFile::strings(d, 5);
		QCOMPARE(hits.size(), 2);
		QCOMPARE(hits.at(0).text, QStringLiteral("hello world"));
		QCOMPARE(hits.at(0).offset, quint64(2));
		QCOMPARE(hits.at(1).text, QStringLiteral("widestr"));
		QVERIFY(hits.at(1).wide);
	}

	void hostileInput()
	{
		// Cut-off and scrambled headers must give errors or partial results, never crash or hang.
		QFile f(QCoreApplication::applicationFilePath());
		QVERIFY(f.open(QIODevice::ReadOnly));
		const QByteArray real = f.read(256 * 1024);
		QByteArray pe("MZ");
		put<quint32>(pe, 0x3C, 64);
		pe += QByteArray("PE\0\0", 4);
		put<quint16>(pe, 68, 0x8664);
		put<quint16>(pe, 70, 3);  // sections
		put<quint16>(pe, 84, 240); // optional header size
		put<quint16>(pe, 88, 0x20b);
		pe.resize(1024, '\0');
		const QList<QByteArray> seeds { tinyElf(), real, pe };
		QRandomGenerator rng(42);
		for (const QByteArray &seed : seeds) {
			for (qsizetype len = 0; len < qMin<qsizetype>(seed.size(), 4096); len += 7) {
				BinaryFile::parse(seed.left(len));
			}
			for (int round = 0; round < 300; ++round) {
				QByteArray d = seed;
				for (int i = 0; i < 16; ++i) {
					const qsizetype at = 4 + qsizetype(rng.bounded(quint32(qMax<qsizetype>(1, qMin<qsizetype>(d.size(), 8192) - 4))));
					d[at] = char(rng.bounded(256));
				}
				BinaryFile::parse(d);
			}
		}
	}
	void disassembleAndBlocks()
	{
		if (!Disasm::available()) {
			QSKIP("built without Capstone");
		}
		// x86-64 at 0x1000:
		//   1000: test edi, edi      85 ff
		//   1002: je 0x100a          74 06
		//   1004: mov eax, 1         b8 01 00 00 00
		//   1009: ret                c3
		//   100a: call 0x2000        e8 f1 0f 00 00
		//   100f: xor eax, eax       31 c0
		//   1011: ret                c3
		const QByteArray code = QByteArray::fromHex("85ff7406b801000000c3e8f10f000031c0c3");
		const QList<Disasm::Insn> insns = Disasm::disassemble(Disasm::Arch::X86_64, code, 0x1000);
		QCOMPARE(insns.size(), 7);
		QCOMPARE(insns.at(1).mnemonic, QStringLiteral("je"));
		QVERIFY(insns.at(1).isJump && insns.at(1).isConditional);
		QCOMPARE(insns.at(1).target, quint64(0x100a));
		QVERIFY(insns.at(3).isReturn);
		QVERIFY(insns.at(4).isCall);
		QCOMPARE(insns.at(4).target, quint64(0x2000));

		const Disasm::Reader read = [&](quint64 a, int n) { return a < 0x1000 ? QByteArray() : code.mid(qsizetype(a - 0x1000), n); };
		const Disasm::Function f = Disasm::analyze(Disasm::Arch::X86_64, read, 0x1000, QStringLiteral("f"));
		QCOMPARE(f.blocks.size(), 3);
		QCOMPARE(f.blocks.value(0x1000).successors, (QList<quint64> { 0x100a, 0x1004 }));
		QVERIFY(f.blocks.value(0x1000).conditional);
		QVERIFY(f.blocks.value(0x1004).successors.isEmpty());
		QCOMPARE(f.blocks.value(0x100a).insns.size(), 3);
		QCOMPARE(f.calls, (QList<quint64> { 0x2000 }));

		// A loop jumping back into the middle of a block splits it.
		//   0: mov ecx, 3 (b9 03 00 00 00)  5: dec ecx (ff c9)  7: jne 5 (75 fc)  9: ret (c3)
		const QByteArray loop = QByteArray::fromHex("b903000000ffc975fcc3");
		const Disasm::Function g = Disasm::analyze(Disasm::Arch::X86_64, [&](quint64 a, int n) { return loop.mid(qsizetype(a), n); }, 0, QStringLiteral("g"));
		QCOMPARE(g.blocks.keys(), (QList<quint64> { 0, 5, 9 }));
		QCOMPARE(g.blocks.value(0).successors, (QList<quint64> { 5 }));
		QCOMPARE(g.blocks.value(5).successors, (QList<quint64> { 5, 9 }));

		// ARM64: cbz x0, #8 ; ret ; ret
		const QByteArray a64 = QByteArray::fromHex("400000b4c0035fd6c0035fd6");
		const QList<Disasm::Insn> ai = Disasm::disassemble(Disasm::Arch::Arm64, a64, 0);
		QCOMPARE(ai.size(), 3);
		QVERIFY(ai.at(0).isJump && ai.at(0).isConditional);
		QCOMPARE(ai.at(0).target, quint64(8));
		QVERIFY(ai.at(1).isReturn);
		QCOMPARE(Disasm::guessArch(QStringLiteral("arm64"), 64), Disasm::Arch::Arm64);
	}
	void dataRefsAndXrefs()
	{
		if (!Disasm::available()) {
			QSKIP("built without Capstone");
		}
		// Raw x86-64 at 0:
		//   0: lea rdi, [rip + 0xd]  → the string at 0x14
		//   7: call 0x10
		//   c: ret ; 3 × nop
		//  10: ret ; 3 × nop
		//  14: "hello world"
		const QByteArray image = QByteArray::fromHex("488d3d0d000000e804000000c3909090c3909090") + QByteArray("hello world", 12);
		const QList<Disasm::Insn> insns = Disasm::disassemble(Disasm::Arch::X86_64, image.left(0x14), 0);
		QCOMPARE(insns.first().ref, quint64(0x14));
		QCOMPARE(insns.at(1).ref, quint64(0)); // a call's target is not data

		BinaryFile::Info raw;
		const FunctionScanner::Result r = FunctionScanner::scan(Disasm::Arch::X86_64, raw, image, { { 0, QStringLiteral("start") } }, FunctionScanner::Limits());
		QCOMPARE(r.functions.size(), 2);
		QCOMPARE(r.xrefs.size(), 2);
		const QList<FunctionScanner::Xref> calls = FunctionScanner::refsTo(r.xrefs, 0x10);
		QCOMPARE(calls.size(), 1);
		QCOMPARE(calls.first().from, quint64(7));
		QCOMPARE(calls.first().function, quint64(0));
		QCOMPARE(calls.first().kind, FunctionScanner::Xref::Call);
		const QList<FunctionScanner::Xref> data = FunctionScanner::refsTo(r.xrefs, 0x14);
		QCOMPARE(data.size(), 1);
		QCOMPARE(data.first().kind, FunctionScanner::Xref::Data);
		QVERIFY(FunctionScanner::refsTo(r.xrefs, 0x11).isEmpty());

		// ARM64 builds an address in two steps: adrp x0, 0x2000 ; add x0, x0, #0x10 ; ret
		const QByteArray a64 = QByteArray::fromHex("000000b000400091c0035fd6");
		const QList<Disasm::Insn> ai = Disasm::disassemble(Disasm::Arch::Arm64, a64, 0x1000);
		QCOMPARE(ai.size(), 3);
		QCOMPARE(ai.at(0).mnemonic, QStringLiteral("adrp"));
		QCOMPARE(ai.at(0).ref, quint64(0)); // a page alone points at nothing yet
		QCOMPARE(ai.at(1).ref, quint64(0x2010));
		const Disasm::Function f = Disasm::analyze(Disasm::Arch::Arm64, [&](quint64 a, int n) { return a < 0x1000 ? QByteArray() : a64.mid(qsizetype(a - 0x1000), n); }, 0x1000, QStringLiteral("f"));
		QCOMPARE(f.blocks.value(0x1000).insns.at(1).ref, quint64(0x2010));

		// Sections map file offsets back to addresses; unloaded sections (address 0) don't.
		BinaryFile::Info elf;
		elf.format = QStringLiteral("ELF");
		elf.sections << BinaryFile::Section { QStringLiteral(".rodata"), 0x402000, 0x2000, 0x100, QStringLiteral("r data") }
					 << BinaryFile::Section { QStringLiteral(".comment"), 0, 0x3000, 0x40, QStringLiteral("") };
		QCOMPARE(BinaryFile::addressOf(elf, 0x2010), qint64(0x402010));
		QCOMPARE(BinaryFile::addressOf(elf, 0x3008), qint64(-1));
		QCOMPARE(BinaryFile::addressOf(raw, 0x33), qint64(0x33));
	}
	void decompilerTypes()
	{
		QCOMPARE(Decompiler::ghidraTypes(QStringLiteral("unsigned long long f(unsigned long a, long b, int c, unsigned d)"), 8, 8),
			QStringLiteral("uint8 f(uint8 a, int8 b, int4 c, uint4 d)"));
		QCOMPARE(Decompiler::ghidraTypes(QStringLiteral("long f(size_t n, double x, unsigned char *p, const char *s)"), 4, 4),
			QStringLiteral("int4 f(uint4 n, float8 x, uint1 *p, const char *s)"));
		QCOMPARE(Decompiler::ghidraTypes(QStringLiteral("uint32_t interval; int8_t sign; long double big; short s"), 8, 8),
			QStringLiteral("uint4 interval; int1 sign; float10 big; int2 s"));
		QCOMPARE(Decompiler::ghidraTypes(QStringLiteral("struct point { int x; }; typedef struct point pt; int f(struct point *p, enum color c)"), 8, 8),
			QStringLiteral("struct point { int4 x; }; typedef point pt; int4 f(point *p, color c)"));
		// Names that merely contain a type stay as they are.
		QCOMPARE(Decompiler::ghidraTypes(QStringLiteral("int print_int(int intval)"), 8, 8), QStringLiteral("int4 print_int(int4 intval)"));

		QCOMPARE(Decompiler::declarations(QStringLiteral("struct point {\n  int x; // across\n  int y;\n};\n/* a\n note */ typedef struct point pt;\nenum e { A, B }")),
			(QStringList { QStringLiteral("struct point { int x; int y; };"), QStringLiteral("typedef struct point pt;"), QStringLiteral("enum e { A, B };") }));
		QVERIFY(Decompiler::declarations(QStringLiteral("  ;\n ")).isEmpty());

		QCOMPARE(Decompiler::prototypeDeclaration(QStringLiteral("int4 old_name(char *s);"), QStringLiteral("parse config")),
			QStringLiteral("extern int4 parse_config(char *s);"));
		QCOMPARE(Decompiler::prototypeDeclaration(QStringLiteral("extern void *f(void)"), QStringLiteral("g")), QStringLiteral("extern void *g(void);"));
		QVERIFY(Decompiler::prototypeDeclaration(QStringLiteral("int4 x"), QStringLiteral("g")).isEmpty());

		const QByteArray script = Decompiler::script(QStringLiteral("/tmp/i.xml"), QStringLiteral("f"), { QStringLiteral("struct p {\n int4 x; };") });
		QVERIFY(script.contains("\nparse line struct p { int4 x; };\nlo fu f\n"));

		const QString transcript = QStringLiteral(
			"[decomp]> parse line extern int4 f(uchar a);\nError in C syntax: Syntax error at line 0 in stream\nextern int4 f(uchar \nExecution error: Bad C syntax\n"
			"[decomp]> lo fu f\nFunction f: 0x1000\n[decomp]> decompile\n[decomp]> print C\n\nint4 f(void)\n\n{\n  return 1;\n}\n[decomp]> quit\n");
		bool ok = false;
		const QString c = Decompiler::parseOutput(transcript, &ok);
		QVERIFY(ok);
		QVERIFY(c.startsWith(QStringLiteral("// Not applied (Syntax error at line 0 in stream): extern int4 f(uchar a);\n")));
		QVERIFY(c.endsWith(QStringLiteral("int4 f(void)\n\n{\n  return 1;\n}")));
	}
	void patchEncodings()
	{
		using Disasm::Arch;
		QCOMPARE(Disasm::nop(Arch::X86_64, 3, false), QByteArray::fromHex("909090"));
		QCOMPARE(Disasm::nop(Arch::Arm64, 8, true), QByteArray::fromHex("1f2003d51f2003d5")); // AArch64 code is little-endian
		QCOMPARE(Disasm::nop(Arch::Arm, 4, false), QByteArray::fromHex("00f020e3"));
		QCOMPARE(Disasm::nop(Arch::Thumb, 4, false), QByteArray::fromHex("00bf00bf"));
		QVERIFY(Disasm::nop(Arch::Thumb, 3, false).isEmpty());
		QCOMPARE(Disasm::nop(Arch::Ppc32, 4, true), QByteArray::fromHex("60000000"));
		QCOMPARE(Disasm::nop(Arch::Ppc64, 4, false), QByteArray::fromHex("00000060"));
		QCOMPARE(Disasm::nop(Arch::RiscV64, 4, false), QByteArray::fromHex("13000000"));
		QCOMPARE(Disasm::nop(Arch::RiscV64, 2, false), QByteArray::fromHex("0100"));
		QCOMPARE(Disasm::nop(Arch::Mips32, 4, true), QByteArray(4, '\0'));

		QCOMPARE(Disasm::invertCondition(Arch::X86_64, QByteArray::fromHex("7405")), QByteArray::fromHex("7505")); // jz → jnz
		QCOMPARE(Disasm::invertCondition(Arch::X86_64, QByteArray::fromHex("7f10")), QByteArray::fromHex("7e10")); // jg → jle
		QCOMPARE(Disasm::invertCondition(Arch::X86_32, QByteArray::fromHex("0f8410000000")), QByteArray::fromHex("0f8510000000"));
		QCOMPARE(Disasm::invertCondition(Arch::X86_64, QByteArray::fromHex("3e7405")), QByteArray::fromHex("3e7505")); // hint prefix stays
		QVERIFY(Disasm::invertCondition(Arch::X86_64, QByteArray::fromHex("eb05")).isEmpty()); // jmp
		QVERIFY(Disasm::invertCondition(Arch::X86_64, QByteArray::fromHex("e305")).isEmpty()); // jrcxz
		QCOMPARE(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("40000054")), QByteArray::fromHex("41000054")); // b.eq → b.ne
		QCOMPARE(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("4b000054")), QByteArray::fromHex("4a000054")); // b.lt → b.ge
		QVERIFY(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("4e000054")).isEmpty()); // b.al
		QCOMPARE(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("600000b4")), QByteArray::fromHex("600000b5")); // cbz → cbnz
		QCOMPARE(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("60000036")), QByteArray::fromHex("60000037")); // tbz → tbnz
		QVERIFY(Disasm::invertCondition(Arch::Arm64, QByteArray::fromHex("02000014")).isEmpty()); // b
		QVERIFY(Disasm::invertCondition(Arch::Mips32, QByteArray::fromHex("10400003")).isEmpty());
		if (Disasm::available()) {
			// What the bytes decode to, so the encodings above are the real ones.
			QCOMPARE(Disasm::disassemble(Arch::Arm64, QByteArray::fromHex("41000054"), 0x1000, 1).first().mnemonic, QStringLiteral("b.ne"));
			QCOMPARE(Disasm::disassemble(Arch::Arm64, QByteArray::fromHex("600000b5"), 0x1000, 1).first().mnemonic, QStringLiteral("cbnz"));
			QCOMPARE(Disasm::disassemble(Arch::Arm64, QByteArray::fromHex("60000037"), 0x1000, 1).first().mnemonic, QStringLiteral("tbnz"));
			QCOMPARE(Disasm::disassemble(Arch::Arm64, Disasm::nop(Arch::Arm64, 4, false), 0, 1).first().mnemonic, QStringLiteral("nop"));
			QCOMPARE(Disasm::disassemble(Arch::Arm, Disasm::nop(Arch::Arm, 4, false), 0, 1).first().mnemonic, QStringLiteral("nop"));
			QCOMPARE(Disasm::disassemble(Arch::Thumb, Disasm::nop(Arch::Thumb, 2, false), 0, 1).first().mnemonic, QStringLiteral("nop"));
			QCOMPARE(Disasm::disassemble(Arch::RiscV64, Disasm::nop(Arch::RiscV64, 4, false), 0, 1).first().mnemonic, QStringLiteral("nop"));
			QCOMPARE(Disasm::disassemble(Arch::Ppc32, Disasm::nop(Arch::Ppc32, 4, true), 0, 1).first().mnemonic, QStringLiteral("nop"));
		}
	}
	void binaryDiff()
	{
		if (!Disasm::available()) {
			QSKIP("built without Capstone");
		}
		const auto image = [](QList<std::pair<int, QByteArray>> parts) {
			QByteArray d(0x40, char(0xcc));
			for (const auto &[at, bytes] : parts) {
				d.replace(at, bytes.size(), bytes);
			}
			return d;
		};
		const auto fn = [](quint64 a) {
			FunctionScanner::Function f;
			f.address = a;
			f.name = QStringLiteral("sub_%1").arg(a, 0, 16);
			return f;
		};
		// A: main calls a helper at 0x20. B: the helper moved to 0x30 and does one more inc; a new function at 0x10.
		BinaryDiff::Side a, b;
		a.data = image({ { 0, QByteArray::fromHex("55e81a0000005dc3") }, { 0x20, QByteArray::fromHex("31c0ffc0c3") } });
		b.data = image({ { 0, QByteArray::fromHex("55e82a0000005dc3") }, { 0x10, QByteArray::fromHex("b807000000c3") }, { 0x30, QByteArray::fromHex("31c0ffc0ffc0c3") } });
		a.functions = { fn(0), fn(0x20) };
		b.functions = { fn(0), fn(0x10), fn(0x30) };
		QCOMPARE(BinaryDiff::body(a.arch, a.info, a.data, 0), BinaryDiff::body(b.arch, b.info, b.data, 0)); // the call target's move doesn't count

		const QList<BinaryDiff::Pair> pairs = BinaryDiff::compare(a, b);
		QCOMPARE(pairs.size(), 3);
		QCOMPARE(pairs.at(0).status, BinaryDiff::Pair::Identical);
		QCOMPARE(pairs.at(0).how, BinaryDiff::Pair::Body);
		QCOMPARE(pairs.at(1).b, quint64(0x30)); // found through main's call
		QCOMPARE(pairs.at(1).how, BinaryDiff::Pair::Calls);
		QCOMPARE(pairs.at(1).status, BinaryDiff::Pair::Changed);
		QCOMPARE(pairs.at(1).similarity, 0.75); // 3 of 4 instructions
		QCOMPARE(pairs.at(2).status, BinaryDiff::Pair::OnlyB);
		QCOMPARE(pairs.at(2).b, quint64(0x10));

		// Names win over code: the same name pairs functions even when their code differs.
		a.functions[1].name = QStringLiteral("helper");
		b.functions[2].name = QStringLiteral("helper");
		QCOMPARE(BinaryDiff::compare(a, b).at(1).how, BinaryDiff::Pair::Name);

		QCOMPARE(BinaryDiff::similarity({}, {}), 1.0);
		QCOMPARE(BinaryDiff::similarity({ QStringLiteral("ret") }, { QStringLiteral("nop") }), 0.0);
	}
	void librarySignatures()
	{
		if (!Disasm::available()) {
			QSKIP("built without Capstone");
		}
		// push rbp; mov rbp, rsp; sub rsp, 0x20; mov [rbp-4], edi; call <rel32>; add rsp, 0x20; pop rbp; ret
		const QByteArray helper = QByteArray::fromHex("554889e54883ec20897dfce8000000004883c4205dc3");
		const Signatures::Signature s = Signatures::make(Disasm::Arch::X86_64, helper, 0, quint64(helper.size()), QStringLiteral("helper"));
		QCOMPARE(s.name, QStringLiteral("helper"));
		QCOMPARE(s.bytes.size(), helper.size());
		QCOMPARE(s.mask.mid(11, 5), QByteArray::fromHex("0100000000")); // the call's opcode stays, its target doesn't
		QCOMPARE(s.mask.count('\0'), 4);

		QByteArray moved = helper;
		moved.replace(12, 4, QByteArray::fromHex("78563412")); // linked elsewhere: another call displacement
		QVERIFY(Signatures::matches(s, moved, quint64(helper.size())));
		QVERIFY(!Signatures::matches(s, moved, 99)); // another size is another function
		QByteArray other = helper;
		other[7] = 0x30; // sub rsp, 0x30
		QVERIFY(!Signatures::matches(s, other, quint64(helper.size())));
		// Too little to tell apart: "ret" alone matches everything.
		QVERIFY(Signatures::make(Disasm::Arch::X86_64, QByteArray::fromHex("c3"), 0, 1, QStringLiteral("r")).name.isEmpty());

		// Made from a binary with symbols, applied to a stripped one.
		BinaryFile::Info raw;
		FunctionScanner::Function named;
		named.name = QStringLiteral("helper");
		named.size = quint64(helper.size());
		named.flags = FunctionScanner::Named;
		const QList<Signatures::Signature> made = Signatures::makeAll(Disasm::Arch::X86_64, raw, helper, { named });
		QCOMPARE(made.size(), 1);
		FunctionScanner::Function unnamed = named;
		unnamed.name = QStringLiteral("sub_0");
		unnamed.flags = FunctionScanner::Discovered;
		QCOMPARE(Signatures::apply(made, raw, moved, { unnamed }), (QHash<quint64, QString> { { 0, QStringLiteral("helper") } }));
		QVERIFY(Signatures::apply(made, raw, other, { unnamed }).isEmpty());
		QVERIFY(Signatures::apply(made, raw, moved, { named }).isEmpty()); // a function with a symbol keeps it

		// One pattern, two names: neither is kept.
		FunctionScanner::Function twin = named;
		twin.name = QStringLiteral("helper2");
		QVERIFY(Signatures::makeAll(Disasm::Arch::X86_64, raw, helper, { named, twin }).isEmpty());

		Signatures::File file { QStringLiteral("x86-64"), QStringLiteral("libhelper.a"), made };
		QString error;
		const Signatures::File back = Signatures::fromJson(Signatures::toJson(file), &error);
		QVERIFY(error.isEmpty());
		QCOMPARE(back.functions, made);
		QCOMPARE(back.arch, file.arch);
		Signatures::fromJson("{}", &error);
		QVERIFY(!error.isEmpty());
	}
	void analysisDatabase()
	{
		QStandardPaths::setTestModeEnabled(true);
		AnalysisDb::Db db;
		db.names.insert(0x401000, QStringLiteral("main"));
		db.comments.insert(0x401004, QStringLiteral("checks the licence"));
		db.prototypes.insert(0x401000, QStringLiteral("int main(int argc, char **argv)"));
		db.types = QStringLiteral("struct p { int x; };");
		db.arch = QStringLiteral("x86-64");
		db.sha256 = AnalysisDb::hashOf("binary");
		QString error;
		const AnalysisDb::Db back = AnalysisDb::fromJson(AnalysisDb::toJson(db), &error);
		QVERIFY(error.isEmpty());
		QCOMPARE(back.names, db.names);
		QCOMPARE(back.comments, db.comments);
		QCOMPARE(back.prototypes, db.prototypes);
		QCOMPARE(back.types, db.types);
		QCOMPARE(back.arch, db.arch);
		QCOMPARE(back.sha256, db.sha256);

		// Patches: runs of original and new bytes; putting a byte back drops it.
		AnalysisDb::Db p;
		AnalysisDb::patch(p, 0x100, QByteArray::fromHex("7405"), QByteArray::fromHex("7505")); // jz → jnz
		QCOMPARE(p.patches.size(), 1);
		QCOMPARE(p.patches.value(0x100), (AnalysisDb::Patch { QByteArray::fromHex("74"), QByteArray::fromHex("75") }));
		AnalysisDb::patch(p, 0x101, QByteArray::fromHex("05c3"), QByteArray::fromHex("9090")); // touching: one run
		QCOMPARE(p.patches.keys(), QList<quint64> { 0x100 });
		QCOMPARE(p.patches.value(0x100), (AnalysisDb::Patch { QByteArray::fromHex("7405c3"), QByteArray::fromHex("759090") }));
		AnalysisDb::patch(p, 0x100, QByteArray::fromHex("759090"), QByteArray::fromHex("cccccc")); // a patch of a patch keeps the file's bytes
		QCOMPARE(AnalysisDb::original(p, 0xff, QByteArray::fromHex("00cccccc00")), QByteArray::fromHex("007405c300"));
		QVERIFY(AnalysisDb::isPatched(p, 0x102, 1));
		QVERIFY(AnalysisDb::isPatched(p, 0xfe, 3));
		QVERIFY(!AnalysisDb::isPatched(p, 0x103, 4));
		QVERIFY(!AnalysisDb::isPatched(p, 0xf0, 0x10));
		AnalysisDb::patch(p, 0x101, QByteArray::fromHex("cc"), QByteArray::fromHex("05")); // back to the original in the middle: split
		QCOMPARE(p.patches.keys(), (QList<quint64> { 0x100, 0x102 }));
		p.breakpoints = { 0x100, 0x200 };
		const AnalysisDb::Db pBack = AnalysisDb::fromJson(AnalysisDb::toJson(p), &error);
		QCOMPARE(pBack.patches, p.patches);
		QCOMPARE(pBack.breakpoints, p.breakpoints);
		AnalysisDb::patch(p, 0x100, QByteArray::fromHex("cc05cc"), QByteArray::fromHex("7405c3"));
		QVERIFY(p.patches.isEmpty());

		// Bad entries are skipped, not fatal; something else entirely is an error.
		const AnalysisDb::Db partial = AnalysisDb::fromJson(R"({"ryteidb":1,"names":{"0x10":"a","zzz":"b","0x20":5,"0x30":""}})", &error);
		QVERIFY(error.isEmpty());
		QCOMPARE(partial.names, (QHash<quint64, QString> { { 0x10, QStringLiteral("a") } }));
		AnalysisDb::fromJson(R"({"names":{}})", &error);
		QVERIFY(!error.isEmpty());
		error.clear();
		AnalysisDb::fromJson(R"({"ryteidb":99})", &error);
		QVERIFY(!error.isEmpty());

		// Saved beside the binary and found there again.
		QTemporaryDir dir;
		const QString binary = dir.filePath(QStringLiteral("a.out"));
		QString path;
		error.clear();
		QVERIFY(AnalysisDb::save(db, binary, &path, &error));
		QCOMPARE(path, AnalysisDb::sidecarPath(binary));
		QString found;
		QCOMPARE(AnalysisDb::load(binary, db.sha256, &found, &error).names, db.names);
		QCOMPARE(found, path);

		// A folder that can't be written (here: one that doesn't exist) falls back to RYTE's data folder, by content.
		const QString elsewhere = dir.filePath(QStringLiteral("missing/b.out"));
		path.clear();
		QVERIFY(AnalysisDb::save(db, elsewhere, &path, &error));
		QCOMPARE(path, AnalysisDb::dataPath(db.sha256));
		QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("missing"))));
		QCOMPARE(AnalysisDb::load(elsewhere, db.sha256, &found, &error).comments, db.comments);
		QFile::remove(path);

		// A database that can't be read is reported, so the caller won't overwrite it.
		QFile junk(AnalysisDb::sidecarPath(binary));
		QVERIFY(junk.open(QIODevice::WriteOnly | QIODevice::Truncate));
		junk.write("not json");
		junk.close();
		error.clear();
		QVERIFY(AnalysisDb::load(binary, db.sha256, &found, &error).isEmpty());
		QVERIFY(!error.isEmpty());
	}
	void decompilerGlue()
	{
		QCOMPARE(Decompiler::languageId(Disasm::Arch::X86_64, QStringLiteral("PE")), QStringLiteral("x86:LE:64:default:windows"));
		QCOMPARE(Decompiler::languageId(Disasm::Arch::X86_64, QStringLiteral("ELF")), QStringLiteral("x86:LE:64:default:gcc"));
		QCOMPARE(Decompiler::safeName(QStringLiteral("operator new(unsigned long)")), QStringLiteral("operator_new_unsigned_long_"));
		QCOMPARE(Decompiler::safeName(QStringLiteral("1x")), QStringLiteral("_1x"));

		// Raw bytes (no headers) become one read-only chunk at 0; names become symbols, escaped.
		BinaryFile::Info raw;
		const QByteArray xml = Decompiler::imageXml(QStringLiteral("x86:LE:64:default:gcc"), raw, QByteArray::fromHex("c3"), { { 0, QStringLiteral("a<b") } });
		QVERIFY(xml.startsWith("<binaryimage arch=\"x86:LE:64:default:gcc\">"));
		QVERIFY(xml.contains("<bytechunk space=\"ram\" offset=\"0x0\" readonly=\"true\">\nc3\n</bytechunk>"));
		QVERIFY(xml.contains("name=\"a_b\""));

		const QString transcript = QStringLiteral(
			"[decomp]> lo fu f\nFunction f: 0x1000\n[decomp]> decompile\nDecompiling f\n[decomp]> print C\n\nint4 f(void)\n\n{\n  return 1;\n}\n[decomp]> quit\n");
		bool ok = false;
		QCOMPARE(Decompiler::parseOutput(transcript, &ok), QStringLiteral("int4 f(void)\n\n{\n  return 1;\n}"));
		QVERIFY(ok);
		Decompiler::parseOutput(QStringLiteral("[decomp]> lo fu g\nUnknown function name: g\n[decomp]> print C\nExecution error: No function selected\n[decomp]> quit\n"), &ok);
		QVERIFY(!ok);
	}
};

QTEST_GUILESS_MAIN(TestBinary)
#include "tst_binary.moc"
