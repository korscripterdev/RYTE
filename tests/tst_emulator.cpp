// The emulator runs the same C functions compiled for x86-64 and ARM64 (-O0 and -O2) and must give
// what the functions give when run natively.
#include "reverse/Emulator.h"

#include "emulator_fixtures.h"
#include "emulator_functions.c"

#include <QTest>

namespace {

enum { Fib, Fact, Collatz, Hash, Sortsum, Divmix, Bits };

// A 32-bit argument as callers pass it: extended to 32 bits, the rest left to the callee.
quint64 arg32(qint64 v)
{
	return quint64(quint32(qint32(v)));
}

} // namespace

class TestEmulator : public QObject {
	Q_OBJECT

	struct Run {
		Emu::Stop stop;
		quint64 result;
		QString last;
		int steps;
	};

	Run call(const EmulatorFixture &f, int function, const QList<quint64> &args, const QByteArray &string = {})
	{
		const quint64 base = f.address;
		const QByteArray code(reinterpret_cast<const char *>(f.code), int(f.size));
		Emu::Machine m(f.arm64 ? Disasm::Arch::Arm64 : Disasm::Arch::X86_64, [base, code](quint64 address, int size) {
			if (address < base || address - base >= quint64(code.size())) {
				return QByteArray();
			}
			return code.mid(qsizetype(address - base), size);
		});
		m.reset(f.functions[function]);
		static const char *const x86Args[] = { "rdi", "rsi", "rdx", "rcx" };
		for (int i = 0; i < args.size(); ++i) {
			const quint64 value = string.isEmpty() || i ? args.at(i) : Emu::Machine::kStackTop - 0x800;
			if (!m.setRegister(f.arm64 ? QStringLiteral("x%1").arg(i) : QString::fromLatin1(x86Args[i]), value)) {
				qWarning("no register for argument %d", i);
			}
		}
		if (!string.isEmpty()) {
			m.write(Emu::Machine::kStackTop - 0x800, string + '\0');
		}
		Run r;
		r.stop = m.run(10000000, {}, 0, false, &r.last, &r.steps);
		r.result = m.registers().first().value; // rax or x0
		return r;
	}

	void expect(int function, const QList<quint64> &args, quint64 native, int bytes, const QByteArray &string = {})
	{
		const quint64 mask = bytes >= 8 ? ~0ULL : (1ULL << (bytes * 8)) - 1;
		for (const EmulatorFixture &f : kEmulatorFixtures) {
			const Run r = call(f, function, args, string);
			QVERIFY2(r.stop == Emu::Stop::Returned, qPrintable(QStringLiteral("%1, function %2: stopped at %3").arg(QString::fromLatin1(f.name)).arg(function).arg(r.last)));
			QVERIFY2((r.result & mask) == (native & mask),
				qPrintable(QStringLiteral("%1, function %2: got 0x%3, expected 0x%4").arg(QString::fromLatin1(f.name)).arg(function).arg(r.result & mask, 0, 16).arg(native & mask, 0, 16)));
		}
	}

private slots:
	void loops()
	{
		for (unsigned n : { 0u, 1u, 10u, 90u }) {
			expect(Fib, { n }, fib(n), 8);
		}
		for (long n : { 27L, 97L, 1L }) {
			expect(Collatz, { quint64(n) }, quint64(collatz(n)), 4);
		}
	}

	void recursion()
	{
		for (long n : { 1L, 5L, 20L }) {
			expect(Fact, { quint64(n) }, quint64(fact(n)), 8);
		}
	}

	void memoryAndStack()
	{
		for (const char *s : { "hello world", "", "RYTE reversing" }) {
			expect(Hash, { 0 }, hash(s), 4, QByteArray(s).isEmpty() ? QByteArray(1, '\0') : QByteArray(s));
		}
		for (int n : { 1, 5, 16 }) {
			expect(Sortsum, { arg32(n) }, quint64(sortsum(n)), 4);
		}
	}

	void arithmetic()
	{
		const QList<QPair<long, long>> pairs { { 1000, 7 }, { -12345, 13 }, { -7, 2 }, { 1L << 62, -3 } };
		for (const auto &[a, b] : pairs) {
			expect(Divmix, { quint64(a), quint64(b) }, quint64(divmix(a, b)), 8);
		}
		struct B {
			unsigned long x;
			short y;
			signed char z;
		};
		// static_cast: unsigned long is 32-bit on Windows, so the large literal needs an explicit (narrowing) conversion
		for (const B &b : { B { 0xF0F0, 1234, -5 }, B { ~0UL, -3, 100 }, B { 0, 32767, 0 }, B { static_cast<unsigned long>(12345678901UL), -32768, -128 } }) {
			expect(Bits, { quint64(b.x), arg32(b.y), arg32(b.z) }, quint64(bits(b.x, b.y, b.z)), 4);
		}
	}

	void stopsAndImports()
	{
		// An import called through a slot is stepped over; a fault keeps the machine on the instruction.
		// x86-64: call [rip+0x10]; add rax, 5; ret … slot at 0x1016
		QByteArray code = QByteArray::fromHex("ff1510000000" "4883c005" "c3");
		code.resize(0x1016 - 0x1000, '\x90');
		code += QByteArray(8, '\0');
		Emu::Machine m(Disasm::Arch::X86_64, [code](quint64 address, int size) {
			return address >= 0x1000 && address < 0x1000 + quint64(code.size()) ? code.mid(qsizetype(address - 0x1000), size) : QByteArray();
		});
		m.importAt = [](quint64 address) { return address == 0x1016 ? QStringLiteral("puts") : QString(); };
		m.reset(0x1000);
		QString what;
		QCOMPARE(m.step(&what), Emu::Stop::Stepped);
		QVERIFY2(what.contains(QLatin1String("puts")), qPrintable(what));
		QCOMPARE(m.run(100, {}, 0, false, &what), Emu::Stop::Returned);
		QCOMPARE(m.registers().first().value, 5ULL);

		// mov rax, [0x10]: nothing there
		const QByteArray bad = QByteArray::fromHex("488b042510000000");
		Emu::Machine f(Disasm::Arch::X86_64, [bad](quint64 address, int size) { return address >= 0x2000 && address < 0x2008 ? bad.mid(qsizetype(address - 0x2000), size) : QByteArray(); });
		f.reset(0x2000);
		QCOMPARE(f.step(&what), Emu::Stop::Fault);
		QCOMPARE(f.pc(), 0x2000ULL);
	}
};

QTEST_GUILESS_MAIN(TestEmulator)
#include "tst_emulator.moc"
