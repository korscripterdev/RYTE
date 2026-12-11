#include "reverse/Emulator.h"

#include <QCoreApplication>

#include <cstring>

#ifdef RYTE_HAS_DISASM
#include <capstone/capstone.h>
#endif

namespace Emu {

namespace {

constexpr quint64 kPage = 4096;
constexpr quint64 kTls = 0x7ff100000000ULL; // fs/gs and tpidr_el0: a zeroed page (stack canaries are read there)

quint64 maskOf(int bytes)
{
	return bytes >= 8 ? ~0ULL : (1ULL << (bytes * 8)) - 1;
}

qint64 sext(quint64 v, int bytes)
{
	if (bytes >= 8) {
		return qint64(v);
	}
	const int s = 64 - bytes * 8;
	return qint64(v << s) >> s;
}

QString hex(quint64 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

// High 64 bits of a 64 × 64 product, without __int128 (MSVC has none).
quint64 mulHigh(quint64 a, quint64 b)
{
	const quint64 al = a & 0xffffffffULL, ah = a >> 32, bl = b & 0xffffffffULL, bh = b >> 32;
	const quint64 ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
	const quint64 mid = (ll >> 32) + (lh & 0xffffffffULL) + (hl & 0xffffffffULL);
	return hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
}

qint64 mulHighSigned(qint64 a, qint64 b)
{
	quint64 h = mulHigh(quint64(a), quint64(b));
	if (a < 0) {
		h -= quint64(b);
	}
	if (b < 0) {
		h -= quint64(a);
	}
	return qint64(h);
}

bool parity(quint64 v)
{
	v &= 0xff;
	v ^= v >> 4;
	v ^= v >> 2;
	v ^= v >> 1;
	return !(v & 1);
}

} // namespace

#ifdef RYTE_HAS_DISASM

struct Machine::Impl {
	Disasm::Arch arch;
	Disasm::Reader reader;
	QList<QPair<quint64, quint64>> zeroed;
	std::function<QString(quint64)> *importAt = nullptr;
	csh cs = 0;
	bool opened = false;
	quint64 r[34] {}; // x86-64: rax rcx rdx rbx rsp rbp rsi rdi r8-r15, rip at 16; ARM64: x0-x30, sp 31, pc 32, zero 33
	quint64 v[32][2] {}; // xmm0-15 / v0-31: low, high
	bool cf = false, zf = false, sf = false, of = false, pf = false; // ARM64: C Z N V
	QHash<quint64, QByteArray> pages; // written pages, over the file
	struct Slot {
		int index = -1;
		int offset = 0; // bytes (ah, bh, …)
		int size = 8;
		bool vector = false;
	};
	QHash<int, Slot> regs;			 // Capstone register → where it lives
	QHash<QString, quint64> fakes;	 // import name → its address in kImports
	QHash<quint64, QString> fakeNames;
	int depth = 0;
	QString error;	 // a fault or an unsupported instruction in the current step
	QStringList notes; // what the current step did besides registers

	bool x86() const { return arch == Disasm::Arch::X86_64; }
	int pcIndex() const { return x86() ? 16 : 32; }
	int spIndex() const { return x86() ? 4 : 31; }

	// ---- memory ----

	bool zeroMapped(quint64 a) const
	{
		if ((a >= kStackTop - kStackSize && a < kStackTop) || (a >= kTls && a < kTls + kPage) || (a >= kImports && a < kImports + 1024 * 64)) {
			return true;
		}
		for (const auto &z : zeroed) {
			if (a >= z.first && a - z.first < z.second) {
				return true;
			}
		}
		return false;
	}

	bool load(quint64 a, int n, quint8 *out) const
	{
		for (int i = 0; i < n;) {
			const quint64 at = a + quint64(i);
			const int inPage = int(qMin<quint64>(quint64(n - i), kPage - at % kPage));
			if (const auto it = pages.constFind(at / kPage); it != pages.cend()) {
				std::memcpy(out + i, it->constData() + at % kPage, size_t(inPage));
				i += inPage;
				continue;
			}
			const QByteArray b = reader(at, inPage);
			if (!b.isEmpty()) {
				std::memcpy(out + i, b.constData(), size_t(qMin<qsizetype>(b.size(), inPage)));
				i += int(qMin<qsizetype>(b.size(), inPage));
				continue;
			}
			if (!zeroMapped(at)) {
				return false;
			}
			out[i++] = 0;
		}
		return true;
	}

	QByteArray &page(quint64 index)
	{
		auto it = pages.find(index);
		if (it == pages.end()) {
			QByteArray p(int(kPage), '\0');
			const quint64 start = index * kPage;
			QByteArray b = reader(start, int(kPage));
			if (b.size() == qsizetype(kPage)) {
				p = b;
			} else {
				for (quint64 i = 0; i < kPage; ++i) { // part of the page is in the file
					quint8 c = 0;
					if (load(start + i, 1, &c)) {
						p[qsizetype(i)] = char(c);
					}
				}
			}
			it = pages.insert(index, p);
		}
		return it.value();
	}

	bool store(quint64 a, int n, const quint8 *in)
	{
		for (int i = 0; i < n;) {
			const quint64 at = a + quint64(i);
			const int inPage = int(qMin<quint64>(quint64(n - i), kPage - at % kPage));
			quint8 probe;
			if (!pages.contains(at / kPage) && !load(at, 1, &probe)) {
				return false;
			}
			std::memcpy(page(at / kPage).data() + at % kPage, in + i, size_t(inPage));
			i += inPage;
		}
		return true;
	}

	quint64 loadU(quint64 a, int bytes)
	{
		quint8 b[8] {};
		if (!load(a, qMin(bytes, 8), b)) {
			error = QCoreApplication::translate("Emulator", "reading %1: no memory there").arg(hex(a));
			return 0;
		}
		quint64 v = 0;
		for (int i = qMin(bytes, 8) - 1; i >= 0; --i) {
			v = (v << 8) | b[i];
		}
		// An imported variable's slot: point at zeros of our own (stack canaries, stdout …).
		if (bytes == 8 && importAt && *importAt) {
			if (const QString name = (*importAt)(a); !name.isEmpty()) {
				v = fake(name);
			}
		}
		return v;
	}

	void storeU(quint64 a, int bytes, quint64 v)
	{
		quint8 b[8];
		for (int i = 0; i < 8; ++i) {
			b[i] = quint8(v >> (8 * i));
		}
		if (!store(a, qMin(bytes, 8), b)) {
			error = QCoreApplication::translate("Emulator", "writing %1: no memory there").arg(hex(a));
			return;
		}
		notes << QStringLiteral("[%1]=%2").arg(hex(a), hex(v & maskOf(bytes)));
	}

	void loadVector(quint64 a, int bytes, quint64 *lo, quint64 *hi)
	{
		*lo = loadU(a, qMin(bytes, 8));
		*hi = bytes > 8 ? loadU(a + 8, bytes - 8) : 0;
	}

	void storeVector(quint64 a, int bytes, quint64 lo, quint64 hi)
	{
		storeU(a, qMin(bytes, 8), lo);
		if (bytes > 8) {
			storeU(a + 8, bytes - 8, hi);
		}
	}

	quint64 fake(const QString &name)
	{
		if (!fakes.contains(name)) {
			const quint64 a = kImports + quint64(fakes.size()) * 64;
			fakes.insert(name, a);
			fakeNames.insert(a, name);
		}
		return fakes.value(name);
	}

	QString importName(quint64 target) const
	{
		if (fakeNames.contains(target)) {
			return fakeNames.value(target);
		}
		return importAt && *importAt ? (*importAt)(target) : QString();
	}

	// ---- registers ----

	Slot slot(int reg)
	{
		const Slot s = regs.value(reg);
		if (s.index < 0) {
			error = QCoreApplication::translate("Emulator", "register %1 isn't emulated").arg(QString::fromLatin1(cs_reg_name(cs, unsigned(reg))));
		}
		return s;
	}

	quint64 get(int reg)
	{
		const Slot s = slot(reg);
		if (s.index < 0) {
			return 0;
		}
		if (s.vector) {
			return v[s.index][0] & maskOf(s.size);
		}
		return (r[s.index] >> (s.offset * 8)) & maskOf(s.size);
	}

	void set(int reg, quint64 value)
	{
		const Slot s = slot(reg);
		if (s.index < 0) {
			return;
		}
		if (s.vector) {
			v[s.index][0] = value & maskOf(s.size);
			v[s.index][1] = 0;
		} else if (s.size >= 4) {
			r[s.index] = value & maskOf(s.size); // a 32-bit write clears the upper half on both
		} else {
			const quint64 m = maskOf(s.size) << (s.offset * 8);
			r[s.index] = (r[s.index] & ~m) | ((value << (s.offset * 8)) & m);
		}
		r[33] = 0;
	}

	int width(int reg) { return slot(reg).size; }
	bool isVector(int reg) { return regs.value(reg).vector; }

	void build()
	{
		QHash<QString, Slot> byName;
		const auto add = [&](const QString &name, int index, int size, int offset = 0, bool vector = false) {
			Slot s;
			s.index = index;
			s.size = size;
			s.offset = offset;
			s.vector = vector;
			byName.insert(name, s);
		};
		int ending = 0;
		if (x86()) {
			static const char *const names[16][5] = { { "rax", "eax", "ax", "al", "ah" }, { "rcx", "ecx", "cx", "cl", "ch" }, { "rdx", "edx", "dx", "dl", "dh" },
				{ "rbx", "ebx", "bx", "bl", "bh" }, { "rsp", "esp", "sp", "spl", nullptr }, { "rbp", "ebp", "bp", "bpl", nullptr },
				{ "rsi", "esi", "si", "sil", nullptr }, { "rdi", "edi", "di", "dil", nullptr } };
			for (int i = 0; i < 16; ++i) {
				if (i < 8) {
					add(QString::fromLatin1(names[i][0]), i, 8);
					add(QString::fromLatin1(names[i][1]), i, 4);
					add(QString::fromLatin1(names[i][2]), i, 2);
					add(QString::fromLatin1(names[i][3]), i, 1);
					if (names[i][4]) {
						add(QString::fromLatin1(names[i][4]), i, 1, 1);
					}
				} else {
					const QString n = QStringLiteral("r%1").arg(i);
					add(n, i, 8);
					add(n + QLatin1Char('d'), i, 4);
					add(n + QLatin1Char('w'), i, 2);
					add(n + QLatin1Char('b'), i, 1);
				}
				add(QStringLiteral("xmm%1").arg(i), i, 16, 0, true);
			}
			add(QStringLiteral("rip"), 16, 8);
			ending = X86_REG_ENDING;
		} else {
			for (int i = 0; i <= 30; ++i) {
				add(QStringLiteral("x%1").arg(i), i, 8);
				add(QStringLiteral("w%1").arg(i), i, 4);
			}
			add(QStringLiteral("fp"), 29, 8);
			add(QStringLiteral("lr"), 30, 8);
			add(QStringLiteral("sp"), 31, 8);
			add(QStringLiteral("wsp"), 31, 4);
			add(QStringLiteral("xzr"), 33, 8);
			add(QStringLiteral("wzr"), 33, 4);
			for (int i = 0; i < 32; ++i) {
				add(QStringLiteral("q%1").arg(i), i, 16, 0, true);
				add(QStringLiteral("v%1").arg(i), i, 16, 0, true);
				add(QStringLiteral("d%1").arg(i), i, 8, 0, true);
				add(QStringLiteral("s%1").arg(i), i, 4, 0, true);
				add(QStringLiteral("h%1").arg(i), i, 2, 0, true);
				add(QStringLiteral("b%1").arg(i), i, 1, 0, true);
			}
			ending = ARM64_REG_ENDING;
		}
		for (int id = 1; id < ending; ++id) {
			const char *name = cs_reg_name(cs, unsigned(id));
			if (name && byName.contains(QString::fromLatin1(name))) {
				regs.insert(id, byName.value(QString::fromLatin1(name)));
			}
		}
	}

	// ---- shared ----

	quint64 addFlags(quint64 a, quint64 b, bool carry, int bytes)
	{
		const quint64 m = maskOf(bytes);
		a &= m;
		b &= m;
		const quint64 res = (a + b + (carry ? 1 : 0)) & m;
		cf = carry ? res <= a : res < a;
		const quint64 top = 1ULL << (bytes * 8 - 1);
		of = (~(a ^ b) & (a ^ res) & top) != 0;
		zf = res == 0;
		sf = (res & top) != 0;
		pf = parity(res);
		return res;
	}

	quint64 subFlags(quint64 a, quint64 b, bool borrow, int bytes)
	{
		const quint64 m = maskOf(bytes);
		a &= m;
		b &= m;
		const quint64 res = (a - b - (borrow ? 1 : 0)) & m;
		cf = borrow ? a <= b : a < b; // x86's borrow; ARM64's carry is its inverse
		const quint64 top = 1ULL << (bytes * 8 - 1);
		of = ((a ^ b) & (a ^ res) & top) != 0;
		zf = res == 0;
		sf = (res & top) != 0;
		pf = parity(res);
		return res;
	}

	void logicFlags(quint64 res, int bytes)
	{
		res &= maskOf(bytes);
		zf = res == 0;
		sf = (res >> (bytes * 8 - 1)) & 1;
		cf = of = false;
		pf = parity(res);
	}

	void push(quint64 value)
	{
		r[spIndex()] -= 8;
		storeU(r[spIndex()], 8, value);
	}

	quint64 pop()
	{
		const quint64 value = loadU(r[spIndex()], 8);
		r[spIndex()] += 8;
		return value;
	}

	Stop unsupported(const cs_insn *insn)
	{
		error = QCoreApplication::translate("Emulator", "%1 isn't emulated").arg(QString::fromLatin1(insn->mnemonic));
		return Stop::Unsupported;
	}

	// ---- x86-64 ----

	bool x86Cond(const QString &c, bool *ok)
	{
		*ok = true;
		if (c == QLatin1String("o")) return of;
		if (c == QLatin1String("no")) return !of;
		if (c == QLatin1String("b") || c == QLatin1String("c") || c == QLatin1String("nae")) return cf;
		if (c == QLatin1String("ae") || c == QLatin1String("nb") || c == QLatin1String("nc")) return !cf;
		if (c == QLatin1String("e") || c == QLatin1String("z")) return zf;
		if (c == QLatin1String("ne") || c == QLatin1String("nz")) return !zf;
		if (c == QLatin1String("be") || c == QLatin1String("na")) return cf || zf;
		if (c == QLatin1String("a") || c == QLatin1String("nbe")) return !cf && !zf;
		if (c == QLatin1String("s")) return sf;
		if (c == QLatin1String("ns")) return !sf;
		if (c == QLatin1String("p") || c == QLatin1String("pe")) return pf;
		if (c == QLatin1String("np") || c == QLatin1String("po")) return !pf;
		if (c == QLatin1String("l") || c == QLatin1String("nge")) return sf != of;
		if (c == QLatin1String("ge") || c == QLatin1String("nl")) return sf == of;
		if (c == QLatin1String("le") || c == QLatin1String("ng")) return zf || sf != of;
		if (c == QLatin1String("g") || c == QLatin1String("nle")) return !zf && sf == of;
		*ok = false;
		return false;
	}

	quint64 x86Address(const cs_x86_op &o)
	{
		quint64 a = quint64(o.mem.disp);
		if (o.mem.base == X86_REG_RIP) {
			a += r[16];
		} else if (o.mem.base != X86_REG_INVALID) {
			a += get(o.mem.base);
		}
		if (o.mem.index != X86_REG_INVALID) {
			a += get(o.mem.index) * quint64(o.mem.scale);
		}
		if (o.mem.segment == X86_REG_FS || o.mem.segment == X86_REG_GS) {
			a += kTls;
		}
		return a;
	}

	Stop callTo(quint64 target, quint64 next, quint64 slotAddress, bool tail)
	{
		QString name = importName(target);
		if (name.isEmpty() && slotAddress) {
			name = importName(slotAddress);
		}
		if (!name.isEmpty()) {
			// shortcut: imports are stepped over returning 0; emulating libc is out of scope.
			r[x86() ? 0 : 0] = 0;
			notes << QCoreApplication::translate("Emulator", "skipped %1 (returns 0)").arg(name);
			if (tail) {
				return ret(); // a jump to an import returns from this function with its result
			}
			r[pcIndex()] = next;
			return Stop::Stepped;
		}
		if (!tail) {
			if (x86()) {
				push(next);
			} else {
				r[30] = next;
			}
			++depth;
		}
		r[pcIndex()] = target;
		return Stop::Stepped;
	}

	Stop ret(int extra = 0, int reg = -1)
	{
		if (x86()) {
			r[16] = pop();
			r[4] += quint64(extra);
		} else {
			r[32] = reg >= 0 ? get(reg) : r[30];
		}
		--depth;
		return Stop::Stepped;
	}

	Stop execX86(const cs_insn *insn)
	{
		const cs_x86 &x = insn->detail->x86;
		const cs_x86_op *op = x.operands;
		const int n = x.op_count;
		QString m = QString::fromLatin1(insn->mnemonic);
		bool rep = false;
		for (const char *p : { "lock ", "rep ", "repe ", "repz ", "repne ", "repnz ", "notrack ", "bnd " }) {
			if (m.startsWith(QLatin1String(p))) {
				rep = rep || QByteArray(p).startsWith("rep");
				m = m.mid(int(qstrlen(p)));
			}
		}
		const quint64 next = r[16];
		const auto val = [&](int i) -> quint64 {
			const cs_x86_op &o = op[i];
			switch (o.type) {
			case X86_OP_REG: return get(o.reg);
			case X86_OP_IMM: return quint64(o.imm) & maskOf(o.size);
			case X86_OP_MEM: return loadU(x86Address(o), o.size);
			default: error = QCoreApplication::translate("Emulator", "operand not understood"); return 0;
			}
		};
		const auto put = [&](int i, quint64 value) {
			const cs_x86_op &o = op[i];
			if (o.type == X86_OP_REG) {
				set(o.reg, value);
			} else if (o.type == X86_OP_MEM) {
				storeU(x86Address(o), o.size, value);
			} else {
				error = QCoreApplication::translate("Emulator", "operand not understood");
			}
		};
		const int bytes = n ? op[0].size : 8;
		const quint64 mask = maskOf(bytes);
		const int bits = bytes * 8;
		bool ok = true;

		// Vector registers: moves and clearing, what compilers emit for memcpy/memset of structs.
		const bool anyXmm = [&] {
			for (int i = 0; i < n; ++i) {
				if (op[i].type == X86_OP_REG && isVector(op[i].reg)) {
					return true;
				}
			}
			return false;
		}();
		if (anyXmm) {
			const auto vget = [&](int i, quint64 *lo, quint64 *hi) {
				const cs_x86_op &o = op[i];
				*hi = 0;
				if (o.type == X86_OP_REG && isVector(o.reg)) {
					*lo = v[regs.value(o.reg).index][0];
					*hi = v[regs.value(o.reg).index][1];
				} else if (o.type == X86_OP_MEM) {
					loadVector(x86Address(o), o.size, lo, hi);
				} else {
					*lo = val(i);
				}
			};
			const auto vput = [&](int i, quint64 lo, quint64 hi, int size, bool keepUpper) {
				const cs_x86_op &o = op[i];
				if (o.type == X86_OP_REG && isVector(o.reg)) {
					quint64 *dst = v[regs.value(o.reg).index];
					if (keepUpper && size < 16) {
						dst[0] = (dst[0] & ~maskOf(size)) | (lo & maskOf(size));
					} else {
						dst[0] = size >= 8 ? lo : lo & maskOf(size);
						dst[1] = size > 8 ? hi : 0;
					}
				} else if (o.type == X86_OP_MEM) {
					storeVector(x86Address(o), size, lo, hi);
				} else {
					put(i, lo);
				}
			};
			quint64 lo = 0, hi = 0, lo2 = 0, hi2 = 0;
			if (n == 2 && (m == QLatin1String("movaps") || m == QLatin1String("movups") || m == QLatin1String("movdqa") || m == QLatin1String("movdqu")
					|| m == QLatin1String("movapd") || m == QLatin1String("movupd") || m == QLatin1String("lddqu"))) {
				vget(1, &lo, &hi);
				vput(0, lo, hi, 16, false);
			} else if (n == 2 && (m == QLatin1String("movq") || m == QLatin1String("movd") || m == QLatin1String("movsd") || m == QLatin1String("movss"))) {
				vget(1, &lo, &hi);
				const int size = m == QLatin1String("movd") || m == QLatin1String("movss") ? 4 : 8;
				// movsd/movss between two registers keep the rest of the destination
				const bool keep = (m == QLatin1String("movsd") || m == QLatin1String("movss")) && op[1].type == X86_OP_REG;
				vput(0, lo, 0, size, keep);
			} else if (n == 2 && (m == QLatin1String("pxor") || m == QLatin1String("xorps") || m == QLatin1String("xorpd") || m == QLatin1String("por")
					|| m == QLatin1String("orps") || m == QLatin1String("pand") || m == QLatin1String("andps"))) {
				vget(0, &lo, &hi);
				vget(1, &lo2, &hi2);
				if (m.contains(QLatin1String("xor"))) {
					lo ^= lo2;
					hi ^= hi2;
				} else if (m.contains(QLatin1String("or"))) {
					lo |= lo2;
					hi |= hi2;
				} else {
					lo &= lo2;
					hi &= hi2;
				}
				vput(0, lo, hi, 16, false);
			} else {
				return unsupported(insn);
			}
			return Stop::Stepped;
		}

		if (m == QLatin1String("nop") || m.startsWith(QLatin1String("endbr")) || m == QLatin1String("pause") || m.startsWith(QLatin1String("prefetch"))) {
			return Stop::Stepped;
		}
		if (m == QLatin1String("mov") || m == QLatin1String("movabs") || m == QLatin1String("movzx")) {
			put(0, val(1));
		} else if (m == QLatin1String("movsx") || m == QLatin1String("movsxd")) {
			put(0, quint64(sext(val(1), op[1].size)));
		} else if (m == QLatin1String("lea")) {
			put(0, x86Address(op[1]));
		} else if (m == QLatin1String("cdqe")) {
			r[0] = quint64(sext(r[0], 4));
		} else if (m == QLatin1String("cwde")) {
			r[0] = quint64(sext(r[0], 2)) & 0xffffffffULL;
		} else if (m == QLatin1String("cdq")) {
			r[2] = (r[0] & 0x80000000ULL) ? 0xffffffffULL : 0;
		} else if (m == QLatin1String("cqo")) {
			r[2] = (r[0] >> 63) ? ~0ULL : 0;
		} else if (m == QLatin1String("add") || m == QLatin1String("adc")) {
			put(0, addFlags(val(0), val(1), m == QLatin1String("adc") && cf, bytes));
		} else if (m == QLatin1String("sub") || m == QLatin1String("sbb") || m == QLatin1String("cmp")) {
			const quint64 res = subFlags(val(0), val(1), m == QLatin1String("sbb") && cf, bytes);
			if (m != QLatin1String("cmp")) {
				put(0, res);
			}
		} else if (m == QLatin1String("and") || m == QLatin1String("or") || m == QLatin1String("xor") || m == QLatin1String("test")) {
			const quint64 a = val(0), b = val(1);
			const quint64 res = m == QLatin1String("or") ? a | b : m == QLatin1String("xor") ? a ^ b : a & b;
			logicFlags(res, bytes);
			if (m != QLatin1String("test")) {
				put(0, res);
			}
		} else if (m == QLatin1String("not")) {
			put(0, ~val(0));
		} else if (m == QLatin1String("neg")) {
			const quint64 a = val(0);
			put(0, subFlags(0, a, false, bytes));
			cf = (a & mask) != 0;
		} else if (m == QLatin1String("inc") || m == QLatin1String("dec")) {
			const bool carry = cf;
			put(0, m == QLatin1String("inc") ? addFlags(val(0), 1, false, bytes) : subFlags(val(0), 1, false, bytes));
			cf = carry;
		} else if (m == QLatin1String("shl") || m == QLatin1String("sal") || m == QLatin1String("shr") || m == QLatin1String("sar") || m == QLatin1String("rol")
			|| m == QLatin1String("ror")) {
			const int count = int((n > 1 ? val(1) : 1) & (bytes == 8 ? 63 : 31));
			if (count) {
				const quint64 a = val(0) & mask;
				const quint64 top = 1ULL << (bits - 1);
				quint64 res = 0;
				if (m == QLatin1String("shl") || m == QLatin1String("sal")) {
					res = count < bits ? (a << count) & mask : 0;
					cf = count <= bits && ((a >> (bits - count)) & 1);
					of = ((res & top) != 0) != cf;
				} else if (m == QLatin1String("shr")) {
					res = count < bits ? a >> count : 0;
					cf = count <= bits && ((a >> (count - 1)) & 1);
					of = (a & top) != 0;
				} else if (m == QLatin1String("sar")) {
					const qint64 s = sext(a, bytes);
					res = quint64(s >> qMin(count, 63)) & mask;
					cf = (s >> qMin(count - 1, 63)) & 1;
					of = false;
				} else {
					const int c = count % bits;
					res = c ? (m == QLatin1String("rol") ? (a << c) | (a >> (bits - c)) : (a >> c) | (a << (bits - c))) & mask : a;
					cf = m == QLatin1String("rol") ? (res & 1) : (res & top) != 0;
					put(0, res);
					return Stop::Stepped; // rotations leave the other flags alone
				}
				zf = res == 0;
				sf = (res & top) != 0;
				pf = parity(res);
				put(0, res);
			}
		} else if (m == QLatin1String("imul") || m == QLatin1String("mul")) {
			const bool isSigned = m == QLatin1String("imul");
			if (n == 1) {
				const quint64 a = r[0] & mask, b = val(0);
				if (bytes == 8) {
					r[0] = a * b;
					r[2] = isSigned ? quint64(mulHighSigned(qint64(a), qint64(b))) : mulHigh(a, b);
					cf = of = isSigned ? r[2] != ((r[0] >> 63) ? ~0ULL : 0) : r[2] != 0;
				} else if (bytes == 4) {
					const quint64 p = isSigned ? quint64(sext(a, 4) * sext(b, 4)) : a * b;
					r[0] = p & 0xffffffffULL;
					r[2] = (p >> 32) & 0xffffffffULL;
					cf = of = isSigned ? qint64(p) != sext(p, 4) : (p >> 32) != 0;
				} else {
					return unsupported(insn);
				}
			} else {
				const quint64 a = n == 3 ? val(1) : val(0), b = n == 3 ? val(2) : val(1);
				const qint64 sa = sext(a, bytes), sb = sext(b, bytes);
				const quint64 p = quint64(sa) * quint64(sb);
				put(0, p);
				cf = of = bytes == 8 ? mulHighSigned(sa, sb) != (qint64(p) >> 63) : qint64(p) != sext(p, bytes);
			}
		} else if (m == QLatin1String("div") || m == QLatin1String("idiv")) {
			const quint64 divisor = val(0);
			if (!divisor) {
				error = QCoreApplication::translate("Emulator", "division by zero");
				return Stop::Fault;
			}
			const bool isSigned = m == QLatin1String("idiv");
			if (bytes == 8) {
				const bool fits = isSigned ? r[2] == ((r[0] >> 63) ? ~0ULL : 0) : r[2] == 0;
				if (!fits) {
					error = QCoreApplication::translate("Emulator", "128-bit division isn't emulated");
					return Stop::Unsupported;
				}
				if (isSigned) {
					const qint64 a = qint64(r[0]), b = qint64(divisor);
					if (b == -1) {
						r[0] = quint64(0) - r[0];
						r[2] = 0;
					} else {
						r[0] = quint64(a / b);
						r[2] = quint64(a % b);
					}
				} else {
					const quint64 a = r[0];
					r[0] = a / divisor;
					r[2] = a % divisor;
				}
			} else if (bytes == 4) {
				const quint64 a = ((r[2] & 0xffffffffULL) << 32) | (r[0] & 0xffffffffULL);
				if (isSigned) {
					const qint64 sa = qint64(a), sb = sext(divisor, 4);
					r[0] = quint64(sa / sb) & 0xffffffffULL;
					r[2] = quint64(sa % sb) & 0xffffffffULL;
				} else {
					r[0] = (a / divisor) & 0xffffffffULL;
					r[2] = (a % divisor) & 0xffffffffULL;
				}
			} else {
				return unsupported(insn);
			}
		} else if (m == QLatin1String("push")) {
			push(op[0].type == X86_OP_IMM ? quint64(op[0].imm) : val(0));
		} else if (m == QLatin1String("pop")) {
			put(0, pop());
		} else if (m == QLatin1String("leave")) {
			r[4] = r[5];
			r[5] = pop();
		} else if (m == QLatin1String("call") || m == QLatin1String("jmp")) {
			const quint64 slotAddress = op[0].type == X86_OP_MEM ? x86Address(op[0]) : 0;
			const quint64 target = val(0);
			if (!error.isEmpty()) {
				return Stop::Fault;
			}
			return callTo(target, next, slotAddress, m == QLatin1String("jmp"));
		} else if (m == QLatin1String("ret")) {
			return ret(n ? int(op[0].imm) : 0);
		} else if (m == QLatin1String("jrcxz") || m == QLatin1String("jecxz")) {
			if ((r[1] & (m == QLatin1String("jecxz") ? 0xffffffffULL : ~0ULL)) == 0) {
				r[16] = val(0);
			}
		} else if (m.startsWith(QLatin1Char('j'))) {
			if (x86Cond(m.mid(1), &ok)) {
				r[16] = val(0);
			}
		} else if (m.startsWith(QLatin1String("set"))) {
			put(0, x86Cond(m.mid(3), &ok) ? 1 : 0);
		} else if (m.startsWith(QLatin1String("cmov"))) {
			put(0, x86Cond(m.mid(4), &ok) ? val(1) : val(0));
		} else if (m == QLatin1String("xchg")) {
			const quint64 a = val(0), b = val(1);
			put(0, b);
			put(1, a);
		} else if (m == QLatin1String("bswap")) {
			const quint64 a = val(0);
			quint64 res = 0;
			for (int i = 0; i < bytes; ++i) {
				res = (res << 8) | ((a >> (8 * i)) & 0xff);
			}
			put(0, res);
		} else if (m == QLatin1String("bt")) {
			cf = (val(0) >> (val(1) & quint64(bits - 1))) & 1;
		} else if (m.startsWith(QLatin1String("stos")) || m.startsWith(QLatin1String("movs"))) {
			const QChar last = m.at(m.size() - 1);
			const int size = last == QLatin1Char('b') ? 1 : last == QLatin1Char('w') ? 2 : last == QLatin1Char('d') ? 4 : 8;
			quint64 count = rep ? r[1] : 1;
			if (count > 64 * 1024 * 1024) {
				error = QCoreApplication::translate("Emulator", "a string instruction over %1 bytes").arg(count);
				return Stop::Unsupported;
			}
			const bool stos = m.startsWith(QLatin1String("stos"));
			for (; count && error.isEmpty(); --count) {
				storeU(r[7], size, stos ? r[0] : loadU(r[6], size));
				r[7] += quint64(size);
				if (!stos) {
					r[6] += quint64(size);
				}
				if (rep) {
					--r[1];
				}
			}
			if (notes.size() > 4) { // one line, not one per byte
				const QString first = notes.first();
				notes = { first, QCoreApplication::translate("Emulator", "… %n more write(s)", nullptr, int(notes.size() - 1)) };
			}
		} else if (m == QLatin1String("syscall") || m == QLatin1String("int") || m == QLatin1String("int3") || m == QLatin1String("hlt") || m == QLatin1String("ud2")) {
			error = QCoreApplication::translate("Emulator", "%1: the program would leave its own code here").arg(m);
			return Stop::Unsupported;
		} else {
			return unsupported(insn);
		}
		if (!ok) {
			return unsupported(insn);
		}
		return Stop::Stepped;
	}

	// ---- ARM64 ----

	bool armCond(int cc)
	{
		const bool n = sf, z = zf, c = cf, vv = of;
		switch (cc) {
		case ARM64_CC_EQ: return z;
		case ARM64_CC_NE: return !z;
		case ARM64_CC_HS: return c;
		case ARM64_CC_LO: return !c;
		case ARM64_CC_MI: return n;
		case ARM64_CC_PL: return !n;
		case ARM64_CC_VS: return vv;
		case ARM64_CC_VC: return !vv;
		case ARM64_CC_HI: return c && !z;
		case ARM64_CC_LS: return !c || z;
		case ARM64_CC_GE: return n == vv;
		case ARM64_CC_LT: return n != vv;
		case ARM64_CC_GT: return !z && n == vv;
		case ARM64_CC_LE: return z || n != vv;
		default: return true;
		}
	}

	static quint64 extend(quint64 value, int ext)
	{
		switch (ext) {
		case ARM64_EXT_UXTB: return value & 0xff;
		case ARM64_EXT_UXTH: return value & 0xffff;
		case ARM64_EXT_UXTW: return value & 0xffffffffULL;
		case ARM64_EXT_SXTB: return quint64(sext(value, 1));
		case ARM64_EXT_SXTH: return quint64(sext(value, 2));
		case ARM64_EXT_SXTW: return quint64(sext(value, 4));
		default: return value;
		}
	}

	static quint64 shifted(quint64 value, int type, unsigned amount, int bytes)
	{
		const int bits = bytes * 8;
		amount %= unsigned(bits);
		value &= maskOf(bytes);
		switch (type) {
		case ARM64_SFT_LSL: return value << amount;
		case ARM64_SFT_LSR: return value >> amount;
		case ARM64_SFT_ASR: return quint64(sext(value, bytes) >> amount);
		case ARM64_SFT_ROR: return amount ? (value >> amount) | (value << (unsigned(bits) - amount)) : value;
		case ARM64_SFT_MSL: return (value << amount) | ((1ULL << amount) - 1);
		default: return value;
		}
	}

	// Sets N Z C V the ARM way from an add or a subtraction.
	quint64 armAdd(quint64 a, quint64 b, bool carry, int bytes)
	{
		return addFlags(a, b, carry, bytes);
	}

	quint64 armSub(quint64 a, quint64 b, bool carryIn, int bytes)
	{
		// a - b - !C; ARM's C is set when there is no borrow
		const quint64 res = subFlags(a, b, !carryIn, bytes);
		cf = !cf;
		return res;
	}

	Stop execArm64(const cs_insn *insn)
	{
		const cs_arm64 &a = insn->detail->arm64;
		const cs_arm64_op *op = a.operands;
		const int n = a.op_count;
		const QString m = QString::fromLatin1(insn->mnemonic);
		const quint64 next = r[32];
		const auto w = [&](int i) { return op[i].type == ARM64_OP_REG ? width(op[i].reg) : 8; };
		const auto val = [&](int i, int bytes) -> quint64 {
			const cs_arm64_op &o = op[i];
			quint64 value = 0;
			if (o.type == ARM64_OP_REG) {
				value = get(o.reg);
				if (o.ext) {
					value = extend(value, o.ext);
				}
			} else if (o.type == ARM64_OP_IMM || o.type == ARM64_OP_CIMM) {
				value = quint64(o.imm);
			} else {
				error = QCoreApplication::translate("Emulator", "operand not understood");
			}
			if (o.shift.type) {
				value = shifted(value, o.shift.type, o.shift.value, o.ext ? 8 : bytes);
			}
			return value & maskOf(bytes);
		};
		const auto address = [&](const cs_arm64_op &o) {
			quint64 at = get(o.mem.base) + quint64(qint64(o.mem.disp));
			if (o.mem.index != ARM64_REG_INVALID) {
				quint64 index = get(o.mem.index);
				if (o.ext) {
					index = extend(index, o.ext);
				}
				if (o.shift.type == ARM64_SFT_LSL) {
					index <<= o.shift.value;
				}
				at += index;
			}
			return at;
		};
		const int bytes = n && op[0].type == ARM64_OP_REG ? w(0) : 8;
		const int bits = bytes * 8;
		const auto is = [&](std::initializer_list<const char *> names) {
			for (const char *name : names) {
				if (m == QLatin1String(name)) {
					return true;
				}
			}
			return false;
		};

		if (is({ "nop", "hint", "paciasp", "autiasp", "pacibsp", "autibsp", "paciaz", "autiaz", "pacibz", "autibz", "bti", "xpaclri", "dmb", "dsb", "isb", "prfm",
				"prfum", "clrex", "yield" })) {
			return Stop::Stepped;
		}
		// Loads and stores, one register or a pair.
		const bool load = m.startsWith(QLatin1String("ld")), store = m.startsWith(QLatin1String("st"));
		if ((load || store) && !m.startsWith(QLatin1String("ld1")) && !m.startsWith(QLatin1String("st1"))) {
			const bool pair = m.startsWith(QLatin1String("ldp")) || m.startsWith(QLatin1String("stp")) || m.startsWith(QLatin1String("ldnp"))
				|| m.startsWith(QLatin1String("stnp"));
			const bool exclusive = m.startsWith(QLatin1String("stxr")) || m.startsWith(QLatin1String("stlxr"));
			const int first = exclusive ? 1 : 0; // stxr w status, x value, [x addr]
			const int count = pair ? 2 : 1;
			const int memIndex = first + count;
			if (memIndex >= n) {
				return unsupported(insn);
			}
			quint64 at = 0;
			bool literal = false;
			if (op[memIndex].type == ARM64_OP_MEM) {
				at = a.writeback && a.post_index ? get(op[memIndex].mem.base) : address(op[memIndex]);
			} else if (op[memIndex].type == ARM64_OP_IMM) {
				at = quint64(op[memIndex].imm); // ldr x0, label
				literal = true;
			} else {
				return unsupported(insn);
			}
			// Size: from the name (b, h, sb, sh, sw), else the register's.
			const QString base = m.section(QLatin1Char('.'), 0, 0);
			int size = 0;
			bool isSigned = false;
			if (base.endsWith(QLatin1String("sw")) || base == QLatin1String("ldpsw")) {
				size = 4;
				isSigned = true;
			} else if (base.endsWith(QLatin1String("sb")) || base.endsWith(QLatin1String("sh"))) {
				size = base.endsWith(QLatin1Char('b')) ? 1 : 2;
				isSigned = true;
			} else if (!base.startsWith(QLatin1String("ldp")) && !base.startsWith(QLatin1String("stp")) && (base.endsWith(QLatin1Char('b')) || base.endsWith(QLatin1Char('h')))) {
				size = base.endsWith(QLatin1Char('b')) ? 1 : 2;
			}
			for (int k = 0; k < count && error.isEmpty(); ++k) {
				const int reg = op[first + k].reg;
				const int regSize = width(reg);
				const int s = size ? size : regSize;
				const quint64 where = at + quint64(k * s);
				if (isVector(reg)) {
					const int index = regs.value(reg).index;
					if (load) {
						loadVector(where, s, &v[index][0], &v[index][1]);
					} else {
						storeVector(where, s, v[index][0], v[index][1]);
					}
				} else if (load) {
					const quint64 value = loadU(where, s);
					set(reg, isSigned ? quint64(sext(value, s)) : value);
				} else {
					storeU(where, s, get(reg));
				}
			}
			if (exclusive) {
				set(op[0].reg, 0); // the exclusive store always succeeds here
			}
			if (a.writeback && !literal) {
				const int baseReg = op[memIndex].mem.base;
				qint64 delta = op[memIndex].mem.disp;
				if (a.post_index && memIndex + 1 < n && op[memIndex + 1].type == ARM64_OP_IMM) {
					delta = op[memIndex + 1].imm;
				}
				set(baseReg, (a.post_index ? get(baseReg) : address(op[memIndex]) - quint64(op[memIndex].mem.disp)) + quint64(delta));
			}
			return error.isEmpty() ? Stop::Stepped : Stop::Fault;
		}

		if (m == QLatin1String("mov") || m == QLatin1String("movz")) {
			if (op[0].type == ARM64_OP_REG && isVector(op[0].reg)) {
				if (op[1].type == ARM64_OP_REG && isVector(op[1].reg)) {
					const int d = regs.value(op[0].reg).index, s = regs.value(op[1].reg).index;
					v[d][0] = v[s][0];
					v[d][1] = v[s][1];
				} else {
					return unsupported(insn);
				}
			} else if (op[1].type == ARM64_OP_REG && isVector(op[1].reg)) {
				set(op[0].reg, v[regs.value(op[1].reg).index][op[1].vector_index > 0 ? 1 : 0]); // mov x0, v0.d[0]
			} else {
				set(op[0].reg, val(1, bytes));
			}
		} else if (m == QLatin1String("movn")) {
			set(op[0].reg, ~val(1, 8));
		} else if (m == QLatin1String("movk")) {
			const unsigned shift = op[1].shift.value;
			const quint64 old = get(op[0].reg);
			set(op[0].reg, (old & ~(0xffffULL << shift)) | ((quint64(op[1].imm) & 0xffff) << shift));
		} else if (m == QLatin1String("movi") || m == QLatin1String("fmov")) {
			if (m == QLatin1String("movi") && op[1].type == ARM64_OP_IMM && op[1].imm == 0) {
				const int d = regs.value(op[0].reg).index;
				v[d][0] = v[d][1] = 0;
			} else if (m == QLatin1String("fmov") && op[1].type == ARM64_OP_REG) {
				set(op[0].reg, get(op[1].reg)); // the bits, between general and vector registers
			} else {
				return unsupported(insn);
			}
		} else if (is({ "add", "adds", "sub", "subs", "cmp", "cmn", "adc", "adcs", "sbc", "sbcs", "neg", "negs", "ngc", "ngcs" })) {
			const bool compare = m == QLatin1String("cmp") || m == QLatin1String("cmn");
			const bool negate = m.startsWith(QLatin1String("neg")) || m.startsWith(QLatin1String("ngc"));
			const quint64 x = compare ? val(0, bytes) : negate ? 0 : val(1, bytes);
			const quint64 y = compare ? val(1, bytes) : negate ? val(1, bytes) : val(2, bytes);
			const bool saved[4] = { sf, zf, cf, of };
			const bool withCarry = m.startsWith(QLatin1String("adc")) || m.startsWith(QLatin1String("sbc")) || m.startsWith(QLatin1String("ngc"));
			const bool subtract = m.startsWith(QLatin1String("sub")) || m == QLatin1String("cmp") || m.startsWith(QLatin1String("sbc")) || negate;
			const quint64 res = subtract ? armSub(x, y, withCarry ? cf : true, bytes) : armAdd(x, y, withCarry && cf, bytes);
			const bool setsFlags = compare || m.endsWith(QLatin1Char('s'));
			if (!setsFlags) {
				sf = saved[0];
				zf = saved[1];
				cf = saved[2];
				of = saved[3];
			}
			if (!compare) {
				set(op[0].reg, res);
			}
		} else if (is({ "and", "ands", "orr", "eor", "bic", "bics", "orn", "eon", "tst", "mvn" })) {
			const bool test = m == QLatin1String("tst");
			quint64 res = 0;
			if (m == QLatin1String("mvn")) {
				res = ~val(1, bytes);
			} else {
				const quint64 x = val(test ? 0 : 1, bytes), y = val(test ? 1 : 2, bytes);
				if (m.startsWith(QLatin1String("and")) || test) {
					res = x & y;
				} else if (m == QLatin1String("orr")) {
					res = x | y;
				} else if (m == QLatin1String("eor")) {
					res = x ^ y;
				} else if (m.startsWith(QLatin1String("bic"))) {
					res = x & ~y;
				} else if (m == QLatin1String("orn")) {
					res = x | ~y;
				} else {
					res = x ^ ~y;
				}
			}
			res &= maskOf(bytes);
			if (test || m == QLatin1String("ands") || m == QLatin1String("bics")) {
				logicFlags(res, bytes);
			}
			if (!test) {
				set(op[0].reg, res);
			}
		} else if (is({ "lsl", "lsr", "asr", "ror" })) {
			const int type = m == QLatin1String("lsl") ? ARM64_SFT_LSL : m == QLatin1String("lsr") ? ARM64_SFT_LSR : m == QLatin1String("asr") ? ARM64_SFT_ASR : ARM64_SFT_ROR;
			set(op[0].reg, shifted(val(1, bytes), type, unsigned(val(2, 8) % unsigned(bits)), bytes));
		} else if (is({ "mul", "madd", "msub", "mneg" })) {
			const quint64 p = val(1, bytes) * val(2, bytes);
			const quint64 res = m == QLatin1String("madd") ? p + val(3, bytes) : m == QLatin1String("msub") ? val(3, bytes) - p : m == QLatin1String("mneg") ? 0 - p : p;
			set(op[0].reg, res);
		} else if (is({ "smull", "umull", "smaddl", "umaddl", "smsubl", "umsubl", "smnegl", "umnegl" })) {
			const bool s = m.startsWith(QLatin1Char('s'));
			const quint64 x = s ? quint64(sext(get(op[1].reg), 4)) : get(op[1].reg) & 0xffffffffULL;
			const quint64 y = s ? quint64(sext(get(op[2].reg), 4)) : get(op[2].reg) & 0xffffffffULL;
			const quint64 p = x * y;
			set(op[0].reg, m.contains(QLatin1String("add")) ? get(op[3].reg) + p : m.contains(QLatin1String("sub")) ? get(op[3].reg) - p : m.contains(QLatin1String("neg")) ? 0 - p : p);
		} else if (m == QLatin1String("smulh") || m == QLatin1String("umulh")) {
			const quint64 x = get(op[1].reg), y = get(op[2].reg);
			set(op[0].reg, m == QLatin1String("smulh") ? quint64(mulHighSigned(qint64(x), qint64(y))) : mulHigh(x, y));
		} else if (m == QLatin1String("udiv") || m == QLatin1String("sdiv")) {
			const quint64 x = val(1, bytes), y = val(2, bytes);
			quint64 res = 0; // ARM: dividing by zero gives zero
			if (y && m == QLatin1String("udiv")) {
				res = x / y;
			} else if (y) {
				const qint64 sx = sext(x, bytes), sy = sext(y, bytes);
				res = sy == -1 ? quint64(0) - quint64(sx) : quint64(sx / sy);
			}
			set(op[0].reg, res);
		} else if (is({ "sxtb", "sxth", "sxtw", "uxtb", "uxth" })) {
			const int from = m.endsWith(QLatin1Char('b')) ? 1 : m.endsWith(QLatin1Char('h')) ? 2 : 4;
			const quint64 x = get(op[1].reg);
			set(op[0].reg, m.startsWith(QLatin1Char('s')) ? quint64(sext(x, from)) : x & maskOf(from));
		} else if (is({ "ubfx", "sbfx", "ubfiz", "sbfiz", "bfi", "bfxil", "bfc" })) {
			const bool clear = m == QLatin1String("bfc");
			const unsigned lsb = unsigned(op[clear ? 1 : 2].imm), widthBits = unsigned(op[clear ? 2 : 3].imm);
			const quint64 field = widthBits >= 64 ? ~0ULL : (1ULL << widthBits) - 1;
			const quint64 x = clear ? 0 : get(op[1].reg);
			const quint64 old = get(op[0].reg);
			quint64 res = 0;
			if (m == QLatin1String("ubfx")) {
				res = (x >> lsb) & field;
			} else if (m == QLatin1String("sbfx")) {
				res = quint64(qint64(((x >> lsb) & field) << (64 - widthBits)) >> (64 - widthBits));
			} else if (m == QLatin1String("ubfiz")) {
				res = (x & field) << lsb;
			} else if (m == QLatin1String("sbfiz")) {
				res = quint64(qint64((x & field) << (64 - widthBits)) >> (64 - widthBits)) << lsb;
			} else if (m == QLatin1String("bfxil")) {
				res = (old & ~field) | ((x >> lsb) & field);
			} else { // bfi, bfc
				res = (old & ~(field << lsb)) | ((x & field) << lsb);
			}
			set(op[0].reg, res & maskOf(bytes));
		} else if (m == QLatin1String("extr")) {
			const unsigned lsb = unsigned(op[3].imm);
			const quint64 hi = get(op[1].reg), lo = get(op[2].reg);
			set(op[0].reg, lsb ? ((lo >> lsb) | (hi << (unsigned(bits) - lsb))) & maskOf(bytes) : lo);
		} else if (m == QLatin1String("clz") || m == QLatin1String("rbit") || m == QLatin1String("rev")) {
			const quint64 x = get(op[1].reg);
			quint64 res = 0;
			if (m == QLatin1String("clz")) {
				int count = 0;
				while (count < bits && !((x >> (bits - 1 - count)) & 1)) {
					++count;
				}
				res = quint64(count);
			} else {
				const int unit = m == QLatin1String("rbit") ? 1 : 8;
				for (int i = 0; i < bits; i += unit) {
					res = (res << unit) | ((x >> i) & ((1ULL << unit) - 1));
				}
			}
			set(op[0].reg, res);
		} else if (is({ "csel", "csinc", "csinv", "csneg" })) {
			const bool c = armCond(a.cc);
			const quint64 x = val(1, bytes), y = val(2, bytes);
			set(op[0].reg, c ? x : m == QLatin1String("csel") ? y : m == QLatin1String("csinc") ? y + 1 : m == QLatin1String("csinv") ? ~y : 0 - y);
		} else if (m == QLatin1String("cset") || m == QLatin1String("csetm")) {
			set(op[0].reg, armCond(a.cc) ? (m == QLatin1String("cset") ? 1 : ~0ULL) : 0);
		} else if (is({ "cinc", "cinv", "cneg" })) {
			const quint64 x = val(1, bytes);
			set(op[0].reg, !armCond(a.cc) ? x : m == QLatin1String("cinc") ? x + 1 : m == QLatin1String("cinv") ? ~x : 0 - x);
		} else if (m == QLatin1String("ccmp") || m == QLatin1String("ccmn")) {
			if (armCond(a.cc)) {
				const quint64 x = val(0, bytes), y = val(1, bytes);
				if (m == QLatin1String("ccmp")) {
					armSub(x, y, true, bytes);
				} else {
					armAdd(x, y, false, bytes);
				}
			} else {
				const quint64 nzcv = quint64(op[2].imm);
				sf = nzcv & 8;
				zf = nzcv & 4;
				cf = nzcv & 2;
				of = nzcv & 1;
			}
		} else if (m == QLatin1String("adr") || m == QLatin1String("adrp")) {
			set(op[0].reg, quint64(op[1].imm)); // Capstone gives the address itself
		} else if (m == QLatin1String("b") || m == QLatin1String("bl")) {
			return callTo(quint64(op[0].imm), next, 0, m == QLatin1String("b"));
		} else if (m == QLatin1String("br") || m == QLatin1String("blr") || m == QLatin1String("braaz") || m == QLatin1String("blraaz")) {
			return callTo(get(op[0].reg), next, 0, !m.startsWith(QLatin1String("bl")));
		} else if (m == QLatin1String("ret") || m == QLatin1String("retaa") || m == QLatin1String("retab")) {
			return ret(0, n ? int(op[0].reg) : -1);
		} else if (m.startsWith(QLatin1String("b."))) {
			if (armCond(a.cc)) {
				r[32] = quint64(op[0].imm);
			}
		} else if (m == QLatin1String("cbz") || m == QLatin1String("cbnz")) {
			if ((get(op[0].reg) == 0) == (m == QLatin1String("cbz"))) {
				r[32] = quint64(op[1].imm);
			}
		} else if (m == QLatin1String("tbz") || m == QLatin1String("tbnz")) {
			const bool bit = (get(op[0].reg) >> op[1].imm) & 1;
			if (bit == (m == QLatin1String("tbnz"))) {
				r[32] = quint64(op[2].imm);
			}
		} else if (m == QLatin1String("mrs")) {
			set(op[0].reg, kTls); // tpidr_el0 and friends: our zeroed page
			notes << QCoreApplication::translate("Emulator", "system register read as %1").arg(hex(kTls));
		} else if (is({ "svc", "brk", "hlt", "udf", "hvc", "smc" })) {
			error = QCoreApplication::translate("Emulator", "%1: the program would leave its own code here").arg(m);
			return Stop::Unsupported;
		} else {
			return unsupported(insn);
		}
		return Stop::Stepped;
	}
};

bool Machine::supports(Disasm::Arch arch)
{
	return arch == Disasm::Arch::X86_64 || arch == Disasm::Arch::Arm64;
}

Machine::Machine(Disasm::Arch arch, Disasm::Reader read, const QList<QPair<quint64, quint64>> &zeroed)
	: d(std::make_unique<Impl>())
{
	d->arch = arch;
	d->reader = std::move(read);
	d->zeroed = zeroed;
	d->importAt = &importAt;
	if (supports(arch)) {
		d->opened = cs_open(arch == Disasm::Arch::X86_64 ? CS_ARCH_X86 : CS_ARCH_ARM64, arch == Disasm::Arch::X86_64 ? CS_MODE_64 : CS_MODE_ARM, &d->cs) == CS_ERR_OK;
		if (d->opened) {
			cs_option(d->cs, CS_OPT_DETAIL, CS_OPT_ON);
			d->build();
		}
	}
	reset(0);
}

Machine::~Machine()
{
	if (d->opened) {
		cs_close(&d->cs);
	}
}

void Machine::reset(quint64 pc)
{
	std::memset(d->r, 0, sizeof d->r);
	std::memset(d->v, 0, sizeof d->v);
	d->cf = d->zf = d->sf = d->of = d->pf = false;
	d->pages.clear();
	d->depth = 0;
	d->r[d->pcIndex()] = pc;
	d->r[d->spIndex()] = kStackTop - 0x1000; // room above for a caller's arguments
	if (d->x86()) {
		d->push(kReturn);
		d->notes.clear();
	} else {
		d->r[30] = kReturn;
	}
}

quint64 Machine::pc() const
{
	return d->r[d->pcIndex()];
}

quint64 Machine::sp() const
{
	return d->r[d->spIndex()];
}

int Machine::depth() const
{
	return d->depth;
}

QList<Register> Machine::registers() const
{
	QList<Register> out;
	if (d->x86()) {
		static const char *const order[] = { "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp" };
		static const int index[] = { 0, 3, 1, 2, 6, 7, 5, 4 };
		for (int i = 0; i < 8; ++i) {
			out.append({ QString::fromLatin1(order[i]), d->r[index[i]] });
		}
		for (int i = 8; i < 16; ++i) {
			out.append({ QStringLiteral("r%1").arg(i), d->r[i] });
		}
		out.append({ QStringLiteral("rip"), d->r[16] });
		out.append({ QStringLiteral("rflags"), quint64(d->cf) | quint64(d->pf) << 2 | quint64(d->zf) << 6 | quint64(d->sf) << 7 | quint64(d->of) << 11 });
	} else {
		for (int i = 0; i <= 28; ++i) {
			out.append({ QStringLiteral("x%1").arg(i), d->r[i] });
		}
		out.append({ QStringLiteral("fp"), d->r[29] });
		out.append({ QStringLiteral("lr"), d->r[30] });
		out.append({ QStringLiteral("sp"), d->r[31] });
		out.append({ QStringLiteral("pc"), d->r[32] });
		out.append({ QStringLiteral("nzcv"), quint64(d->sf) << 31 | quint64(d->zf) << 30 | quint64(d->cf) << 29 | quint64(d->of) << 28 });
	}
	return out;
}

bool Machine::setRegister(const QString &name, quint64 value)
{
	if (name == QLatin1String("rflags")) {
		d->cf = value & 1;
		d->pf = value & 4;
		d->zf = value & 0x40;
		d->sf = value & 0x80;
		d->of = value & 0x800;
		return true;
	}
	if (name == QLatin1String("nzcv")) {
		d->sf = value >> 31 & 1;
		d->zf = value >> 30 & 1;
		d->cf = value >> 29 & 1;
		d->of = value >> 28 & 1;
		return true;
	}
	if (name == QLatin1String("pc")) {
		d->r[32] = value;
		return true;
	}
	for (auto it = d->regs.cbegin(); it != d->regs.cend(); ++it) {
		if (QString::fromLatin1(cs_reg_name(d->cs, unsigned(it.key()))) == name && !it->vector && it->size == 8) {
			d->r[it->index] = value;
			d->r[33] = 0;
			return true;
		}
	}
	return false;
}

QByteArray Machine::read(quint64 address, int size) const
{
	QByteArray out(size, '\0');
	int got = 0;
	while (got < size && d->load(address + quint64(got), 1, reinterpret_cast<quint8 *>(out.data()) + got)) {
		++got;
	}
	out.truncate(got);
	return out;
}

bool Machine::write(quint64 address, const QByteArray &bytes)
{
	return d->store(address, int(bytes.size()), reinterpret_cast<const quint8 *>(bytes.constData()));
}

Stop Machine::step(QString *what)
{
	const quint64 pc = this->pc();
	if (pc == kReturn) {
		*what = QCoreApplication::translate("Emulator", "The function returned.");
		return Stop::Returned;
	}
	if (!d->opened) {
		*what = QCoreApplication::translate("Emulator", "Emulation needs x86-64 or ARM64 code.");
		return Stop::Unsupported;
	}
	quint8 code[16];
	int size = 16;
	while (size > 0 && !d->load(pc, size, code)) {
		--size;
	}
	cs_insn *insn = nullptr;
	if (!size || cs_disasm(d->cs, code, size_t(size), pc, 1, &insn) != 1) {
		*what = size ? QCoreApplication::translate("Emulator", "%1: not an instruction").arg(hex(pc)) : QCoreApplication::translate("Emulator", "%1: no code there").arg(hex(pc));
		return Stop::Fault;
	}
	quint64 before[34];
	std::memcpy(before, d->r, sizeof before);
	const bool flagsBefore[4] = { d->sf, d->zf, d->cf, d->of };
	d->error.clear();
	d->notes.clear();
	d->r[d->pcIndex()] = pc + insn->size;
	Stop s = d->x86() ? d->execX86(insn) : d->execArm64(insn);
	if (!d->error.isEmpty() && s == Stop::Stepped) {
		s = Stop::Fault;
	}
	QString text = QStringLiteral("%1  %2 %3").arg(hex(pc), QString::fromLatin1(insn->mnemonic), QString::fromLatin1(insn->op_str)).trimmed();
	cs_free(insn, 1);
	if (s != Stop::Stepped) {
		std::memcpy(d->r, before, sizeof before); // stay on it, so it shows where it stopped
		*what = text + QStringLiteral("    ; ") + d->error;
		return s;
	}
	QStringList changes;
	const QList<Register> names = registers();
	for (const Register &reg : names) {
		// the register list's order; pc, sp's pushes and flags are noise in the log
		if (reg.name == QLatin1String("rip") || reg.name == QLatin1String("pc") || reg.name == QLatin1String("rflags") || reg.name == QLatin1String("nzcv")) {
			continue;
		}
		const int index = [&] {
			if (!d->x86()) {
				return reg.name == QLatin1String("fp") ? 29 : reg.name == QLatin1String("lr") ? 30 : reg.name == QLatin1String("sp") ? 31 : reg.name.mid(1).toInt();
			}
			static const QStringList order { "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi" };
			const int i = int(order.indexOf(reg.name));
			return i >= 0 ? i : reg.name.mid(1).toInt();
		}();
		if (before[index] != d->r[index]) {
			changes << QStringLiteral("%1=%2").arg(reg.name, hex(d->r[index]));
		}
	}
	if (flagsBefore[0] != d->sf || flagsBefore[1] != d->zf || flagsBefore[2] != d->cf || flagsBefore[3] != d->of) {
		changes << (d->x86() ? QStringLiteral("flags") : QStringLiteral("nzcv"));
	}
	changes << d->notes;
	*what = changes.isEmpty() ? text : text + QStringLiteral("    ; ") + changes.join(QStringLiteral(", "));
	if (this->pc() == kReturn) {
		*what += QStringLiteral("    ; ") + QCoreApplication::translate("Emulator", "returned %1").arg(hex(d->r[0]));
		return Stop::Returned;
	}
	return Stop::Stepped;
}

Stop Machine::run(int limit, const QSet<quint64> &breakpoints, quint64 until, bool outOf, QString *what, int *count)
{
	const int start = d->depth;
	int i = 0;
	Stop s = Stop::Limit;
	while (i < limit) {
		s = step(what);
		if (s != Stop::Stepped) {
			if (s == Stop::Returned) {
				++i;
			}
			break;
		}
		++i;
		const quint64 p = pc();
		if (outOf && d->depth < start) {
			s = Stop::Reached;
			break;
		}
		if (until && p == until && d->depth <= start) {
			s = Stop::Reached;
			break;
		}
		if (breakpoints.contains(p)) {
			s = Stop::Breakpoint;
			break;
		}
		s = Stop::Limit;
	}
	if (count) {
		*count = i;
	}
	return s;
}

#else // built without Capstone

struct Machine::Impl {
};

bool Machine::supports(Disasm::Arch)
{
	return false;
}

Machine::Machine(Disasm::Arch, Disasm::Reader, const QList<QPair<quint64, quint64>> &)
	: d(std::make_unique<Impl>())
{
}

Machine::~Machine() = default;
void Machine::reset(quint64) { }
quint64 Machine::pc() const { return 0; }
quint64 Machine::sp() const { return 0; }
int Machine::depth() const { return 0; }
QList<Register> Machine::registers() const { return {}; }
bool Machine::setRegister(const QString &, quint64) { return false; }
QByteArray Machine::read(quint64, int) const { return {}; }
bool Machine::write(quint64, const QByteArray &) { return false; }

Stop Machine::step(QString *what)
{
	*what = QCoreApplication::translate("Emulator", "RYTE was built without the disassembler.");
	return Stop::Unsupported;
}

Stop Machine::run(int, const QSet<quint64> &, quint64, bool, QString *what, int *count)
{
	if (count) {
		*count = 0;
	}
	return step(what);
}

#endif

} // namespace Emu
