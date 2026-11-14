#include "reverse/BinaryFile.h"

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
};

QTEST_GUILESS_MAIN(TestBinary)
#include "tst_binary.moc"
