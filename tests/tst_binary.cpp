#include "osdev/OsDev.h"
#include "reverse/BinaryFile.h"
#include "reverse/Decompiler.h"
#include "reverse/Disassembler.h"

#include <QCoreApplication>
#include <QFile>
#include <QRandomGenerator>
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
