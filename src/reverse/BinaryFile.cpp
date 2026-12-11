#include "reverse/BinaryFile.h"

#include <QFile>
#include <QHash>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace BinaryFile {

namespace {

// Caps that keep a hostile header from making us loop or allocate forever.
constexpr quint32 kMaxSections = 65535;
constexpr quint64 kMaxSymbols = 2000000;
constexpr quint32 kMaxCommands = 20000;

// Bounds-checked reads; an out-of-range read returns 0 and sets bad.
struct Reader {
	const QByteArray &d;
	bool be = false;
	mutable bool bad = false;

	bool has(quint64 off, quint64 n) const { return off <= quint64(d.size()) && n <= quint64(d.size()) - off; }
	template<typename T>
	T get(quint64 off) const
	{
		if (!has(off, sizeof(T))) {
			bad = true;
			return 0;
		}
		T v;
		std::memcpy(&v, d.constData() + off, sizeof(T));
		return be ? qFromBigEndian(v) : qFromLittleEndian(v);
	}
	quint8 u8(quint64 off) const { return get<quint8>(off); }
	quint16 u16(quint64 off) const { return get<quint16>(off); }
	quint32 u32(quint64 off) const { return get<quint32>(off); }
	quint64 u64(quint64 off) const { return get<quint64>(off); }
	quint64 word(quint64 off, int bits) const { return bits == 64 ? u64(off) : u32(off); }
	// NUL-terminated string, at most max bytes.
	QString cstr(quint64 off, int max = 1024) const
	{
		if (!has(off, 1)) {
			return QString();
		}
		const char *p = d.constData() + off;
		const qsizetype n = qMin<qsizetype>(max, d.size() - qsizetype(off));
		const void *end = std::memchr(p, 0, size_t(n));
		return QString::fromUtf8(p, end ? static_cast<const char *>(end) - p : n);
	}
};

double sectionEntropy(const QByteArray &d, quint64 off, quint64 size)
{
	if (off >= quint64(d.size())) {
		return 0;
	}
	return entropy(d.constData() + off, qsizetype(qMin<quint64>(size, quint64(d.size()) - off)));
}

QString hexName(quint32 v)
{
	return QStringLiteral("0x%1").arg(v, 0, 16);
}

// ------------------------------------------------------------------ ELF

void parseElf(const QByteArray &d, Info &info)
{
	info.format = QStringLiteral("ELF");
	const int bits = d.size() > 4 && d.at(4) == 2 ? 64 : 32;
	info.bits = bits;
	info.bigEndian = d.size() > 5 && d.at(5) == 2;
	const Reader r { d, info.bigEndian };
	const quint16 type = r.u16(16);
	const quint16 machine = r.u16(18);
	static const QHash<quint16, QString> machines {
		{ 3, QStringLiteral("x86") }, { 0x3E, QStringLiteral("x86-64") }, { 0x28, QStringLiteral("ARM") }, { 0xB7, QStringLiteral("ARM64") },
		{ 0xF3, QStringLiteral("RISC-V") }, { 8, QStringLiteral("MIPS") }, { 0x14, QStringLiteral("PowerPC") }, { 0x15, QStringLiteral("PowerPC64") },
		{ 0xF7, QStringLiteral("BPF") }, { 0x102, QStringLiteral("LoongArch") },
	};
	info.arch = machines.value(machine, hexName(machine));
	info.type = type == 1 ? QStringLiteral("relocatable object") : type == 2 ? QStringLiteral("executable")
		: type == 3 ? QStringLiteral("shared object or PIE executable") : type == 4 ? QStringLiteral("core dump") : hexName(type);
	const bool w = bits == 64;
	info.entry = r.word(24, bits);
	const quint64 shoff = w ? r.u64(40) : r.u32(32);
	const quint16 shentsize = r.u16(w ? 58 : 46);
	const quint16 shnum = r.u16(w ? 60 : 48);
	const quint16 shstrndx = r.u16(w ? 62 : 50);
	if (r.bad) {
		info.error = QStringLiteral("truncated ELF header");
		return;
	}
	struct Raw {
		quint32 name, type;
		quint64 flags, addr, offset, size;
		quint32 link;
		quint64 entsize;
	};
	QList<Raw> raw;
	if (shoff && shentsize >= (w ? 64 : 40)) {
		for (quint32 i = 0; i < qMin<quint32>(shnum, kMaxSections); ++i) {
			const quint64 o = shoff + quint64(i) * shentsize;
			if (!r.has(o, shentsize)) {
				info.notes << QStringLiteral("section table is cut short");
				break;
			}
			Raw s;
			s.name = r.u32(o);
			s.type = r.u32(o + 4);
			s.flags = r.word(o + 8, bits);
			s.addr = r.word(o + (w ? 16 : 12), bits);
			s.offset = r.word(o + (w ? 24 : 16), bits);
			s.size = r.word(o + (w ? 32 : 20), bits);
			s.link = r.u32(o + (w ? 40 : 24));
			s.entsize = r.word(o + (w ? 56 : 36), bits);
			raw << s;
		}
	}
	const quint64 shstr = shstrndx < raw.size() ? raw.at(shstrndx).offset : 0;
	for (const Raw &s : std::as_const(raw)) {
		if (s.type == 0) {
			continue; // SHT_NULL
		}
		Section sec;
		sec.name = shstr ? r.cstr(shstr + s.name, 256) : QString();
		sec.address = s.addr;
		sec.offset = s.offset;
		const bool nobits = s.type == 8; // SHT_NOBITS (.bss)
		sec.size = nobits ? 0 : s.size;
		sec.flags = QStringLiteral("r") + ((s.flags & 1) ? QStringLiteral("w") : QStringLiteral("-")) + ((s.flags & 4) ? QStringLiteral("x") : QStringLiteral("-"));
		sec.flags += (s.flags & 4) ? QStringLiteral(" code") : nobits ? QStringLiteral(" bss") : (s.flags & 2) ? QStringLiteral(" data") : QString();
		sec.entropy = nobits ? 0 : sectionEntropy(d, s.offset, s.size);
		info.sections << sec;
	}
	// Symbols (static and dynamic tables) and the libraries it needs (DT_NEEDED).
	quint64 count = 0;
	for (const Raw &s : std::as_const(raw)) {
		if ((s.type == 2 || s.type == 11) && s.link < quint32(raw.size())) {
			const quint64 strtab = raw.at(s.link).offset;
			const quint64 ent = s.entsize ? s.entsize : (w ? 24 : 16);
			if (ent < (w ? 24u : 16u)) {
				continue;
			}
			for (quint64 o = s.offset + ent; o + ent <= s.offset + s.size && r.has(o, ent) && count < kMaxSymbols; o += ent, ++count) {
				const quint32 name = r.u32(o);
				const quint8 st_info = r.u8(o + (w ? 4 : 12));
				const quint16 shndx = r.u16(o + (w ? 6 : 14));
				const quint64 value = w ? r.u64(o + 8) : r.u32(o + 4);
				const quint64 size = w ? r.u64(o + 16) : r.u32(o + 8);
				const QString n = r.cstr(strtab + name, 512);
				if (n.isEmpty()) {
					continue;
				}
				const int symType = st_info & 0xf;
				const int bind = st_info >> 4;
				if (symType == 3 || symType == 4) {
					continue; // section and file names
				}
				Symbol sym { n, value, size, symType == 2 ? QStringLiteral("function") : symType == 1 ? QStringLiteral("object") : QStringLiteral("other"), QString() };
				if (shndx == 0) {
					sym.kind = QStringLiteral("import");
					if (s.type == 11) {
						info.imports << sym;
					}
					continue;
				}
				if (s.type == 11 && (bind == 1 || bind == 2)) {
					info.exports << sym;
				} else if (s.type == 2) {
					info.symbols << sym;
				}
			}
		}
		if (s.type == 6 && s.link < quint32(raw.size())) { // SHT_DYNAMIC
			const quint64 strtab = raw.at(s.link).offset;
			const quint64 ent = w ? 16 : 8;
			for (quint64 o = s.offset; o + ent <= s.offset + s.size && r.has(o, ent); o += ent) {
				const quint64 tag = r.word(o, bits);
				if (tag == 0) {
					break;
				}
				if (tag == 1) { // DT_NEEDED
					info.libraries << r.cstr(strtab + r.word(o + ent / 2, bits), 512);
				}
			}
		}
	}
	if (info.symbols.isEmpty() && info.type != QLatin1String("relocatable object")) {
		info.notes << QStringLiteral("stripped: no static symbol table");
	}
}

// ------------------------------------------------------------------ PE

void parsePe(const QByteArray &d, Info &info)
{
	info.format = QStringLiteral("PE");
	const Reader r { d, false };
	const quint32 pe = r.u32(0x3C);
	if (r.u32(pe) != 0x00004550) {
		info.format = QStringLiteral("MS-DOS");
		info.error = QStringLiteral("no PE header (a DOS program or not an executable)");
		return;
	}
	const quint64 coff = pe + 4;
	const quint16 machine = r.u16(coff);
	const quint16 nsections = r.u16(coff + 2);
	const quint16 optSize = r.u16(coff + 16);
	const quint16 characteristics = r.u16(coff + 18);
	static const QHash<quint16, QString> machines {
		{ 0x14c, QStringLiteral("x86") }, { 0x8664, QStringLiteral("x86-64") }, { 0x1c0, QStringLiteral("ARM") }, { 0x1c4, QStringLiteral("ARM (Thumb-2)") },
		{ 0xAA64, QStringLiteral("ARM64") }, { 0xA641, QStringLiteral("ARM64EC") }, { 0x5064, QStringLiteral("RISC-V 64") },
	};
	info.arch = machines.value(machine, hexName(machine));
	info.type = (characteristics & 0x2000) ? QStringLiteral("DLL") : (characteristics & 0x0002) ? QStringLiteral("executable") : QStringLiteral("object");
	const quint64 opt = coff + 20;
	const quint16 magic = r.u16(opt);
	const bool plus = magic == 0x20b;
	info.bits = plus ? 64 : 32;
	info.imageBase = plus ? r.u64(opt + 24) : r.u32(opt + 28);
	const quint32 entryRva = r.u32(opt + 16);
	info.entry = entryRva ? info.imageBase + entryRva : 0;
	const quint32 subsystem = r.u16(opt + 68);
	if (subsystem == 2) {
		info.type += QStringLiteral(", GUI");
	} else if (subsystem == 3) {
		info.type += QStringLiteral(", console");
	}
	const quint32 ndirs = r.u32(opt + (plus ? 108 : 92));
	const quint64 dirs = opt + (plus ? 112 : 96);
	if (r.bad) {
		info.error = QStringLiteral("truncated PE header");
		return;
	}
	struct Raw {
		quint32 va, vsize, raw, rawSize;
	};
	QList<Raw> raws;
	const quint64 table = opt + optSize;
	for (quint32 i = 0; i < nsections && i < 96; ++i) {
		const quint64 o = table + quint64(i) * 40;
		if (!r.has(o, 40)) {
			info.notes << QStringLiteral("section table is cut short");
			break;
		}
		Section s;
		s.name = QString::fromLatin1(d.constData() + o, int(qstrnlen(d.constData() + o, 8)));
		const quint32 vsize = r.u32(o + 8);
		const quint32 va = r.u32(o + 12);
		const quint32 rawSize = r.u32(o + 16);
		const quint32 rawPtr = r.u32(o + 20);
		const quint32 ch = r.u32(o + 36);
		s.address = info.imageBase + va;
		s.offset = rawPtr;
		s.size = rawSize;
		s.flags = QStringLiteral("%1%2%3").arg((ch & 0x40000000) ? QStringLiteral("r") : QStringLiteral("-"), (ch & 0x80000000) ? QStringLiteral("w") : QStringLiteral("-"),
			(ch & 0x20000000) ? QStringLiteral("x") : QStringLiteral("-"));
		s.flags += (ch & 0x20) ? QStringLiteral(" code") : (ch & 0x80) ? QStringLiteral(" bss") : (ch & 0x40) ? QStringLiteral(" data") : QString();
		s.entropy = sectionEntropy(d, rawPtr, rawSize);
		info.sections << s;
		raws << Raw { va, qMax(vsize, rawSize), rawPtr, rawSize };
	}
	const auto rvaToOffset = [&raws](quint32 rva) -> qint64 {
		for (const Raw &s : raws) {
			if (rva >= s.va && rva - s.va < s.vsize && rva - s.va < s.rawSize) {
				return qint64(s.raw) + (rva - s.va);
			}
		}
		return -1;
	};
	// Imports: one descriptor per DLL, each with a list of names (or ordinals).
	if (ndirs > 1) {
		const qint64 imp = rvaToOffset(r.u32(dirs + 8));
		quint64 total = 0;
		for (qint64 o = imp; imp >= 0 && r.has(quint64(o), 20) && total < kMaxSymbols; o += 20) {
			const quint32 lookup = r.u32(quint64(o));
			const quint32 nameRva = r.u32(quint64(o) + 12);
			const quint32 thunkRva = r.u32(quint64(o) + 16);
			if (!nameRva && !thunkRva) {
				break;
			}
			const qint64 nameOff = rvaToOffset(nameRva);
			const QString dll = nameOff >= 0 ? r.cstr(quint64(nameOff), 256) : QString();
			info.libraries << dll;
			const quint32 listRva = lookup ? lookup : thunkRva;
			const qint64 list = rvaToOffset(listRva);
			const int step = plus ? 8 : 4;
			for (qint64 t = list; list >= 0 && r.has(quint64(t), quint64(step)) && total < kMaxSymbols; t += step, ++total) {
				const quint64 v = plus ? r.u64(quint64(t)) : r.u32(quint64(t));
				if (!v) {
					break;
				}
				const quint64 iat = info.imageBase + thunkRva + quint64(t - list);
				const bool ordinal = plus ? (v >> 63) : (v >> 31);
				QString name;
				if (ordinal) {
					name = QStringLiteral("#%1").arg(v & 0xffff);
				} else {
					const qint64 hint = rvaToOffset(quint32(v & 0x7fffffff));
					name = hint >= 0 ? r.cstr(quint64(hint) + 2, 512) : QString();
				}
				info.imports << Symbol { name, iat, 0, QStringLiteral("import"), dll };
			}
		}
	}
	// Exports: names point at ordinals, ordinals at addresses.
	if (ndirs > 0) {
		const qint64 exp = rvaToOffset(r.u32(dirs));
		if (exp >= 0) {
			const quint32 nfuncs = r.u32(quint64(exp) + 20);
			const quint32 nnames = r.u32(quint64(exp) + 24);
			const qint64 funcs = rvaToOffset(r.u32(quint64(exp) + 28));
			const qint64 names = rvaToOffset(r.u32(quint64(exp) + 32));
			const qint64 ords = rvaToOffset(r.u32(quint64(exp) + 36));
			for (quint32 i = 0; names >= 0 && ords >= 0 && funcs >= 0 && i < nnames && i < kMaxSymbols; ++i) {
				const qint64 nameOff = rvaToOffset(r.u32(quint64(names) + i * 4ull));
				const quint16 ord = r.u16(quint64(ords) + i * 2ull);
				if (r.bad || ord >= nfuncs) {
					break;
				}
				const quint32 rva = r.u32(quint64(funcs) + ord * 4ull);
				info.exports << Symbol { nameOff >= 0 ? r.cstr(quint64(nameOff), 512) : QStringLiteral("#%1").arg(ord), info.imageBase + rva, 0,
					QStringLiteral("export"), QString() };
			}
		}
	}
	if (ndirs > 4 && r.u32(dirs + 4 * 8 + 4)) {
		info.notes << QStringLiteral("has an Authenticode signature");
	}
	if (ndirs > 14 && r.u32(dirs + 14 * 8 + 4)) {
		info.notes << QStringLiteral(".NET assembly: the code is CIL, not machine code");
	}
}

// ------------------------------------------------------------------ Mach-O

QString machArch(quint32 cpu, quint32 subtype)
{
	if (cpu == 0x0100000C && (subtype & 0xff) == 2) {
		return QStringLiteral("ARM64e"); // pointer authentication
	}
	switch (cpu) {
	case 7: return QStringLiteral("x86");
	case 0x01000007: return QStringLiteral("x86-64");
	case 12: return QStringLiteral("ARM");
	case 0x0100000C: return QStringLiteral("ARM64");
	case 0x0200000C: return QStringLiteral("ARM64_32");
	case 18: return QStringLiteral("PowerPC");
	default: return hexName(cpu);
	}
}

void parseMachO(const QByteArray &d, Info &info)
{
	info.format = QStringLiteral("Mach-O");
	const Reader r { d, false };
	const quint32 magic = r.u32(0);
	const bool w = magic == 0xfeedfacf;
	info.bits = w ? 64 : 32;
	info.arch = machArch(r.u32(4), r.u32(8));
	const quint32 filetype = r.u32(12);
	static const QHash<quint32, QString> types {
		{ 1, QStringLiteral("object") }, { 2, QStringLiteral("executable") }, { 6, QStringLiteral("dynamic library") },
		{ 8, QStringLiteral("bundle") }, { 7, QStringLiteral("dynamic linker") }, { 0xb, QStringLiteral("kernel extension") },
	};
	info.type = types.value(filetype, hexName(filetype));
	const quint32 ncmds = r.u32(16);
	const quint32 sizeofcmds = r.u32(20);
	quint64 o = w ? 32 : 28;
	const quint64 end = o + sizeofcmds;
	quint64 textAddr = 0;
	quint64 entryOff = 0;
	bool hasMain = false;
	quint32 symoff = 0, nsyms = 0, stroff = 0, strsize = 0;
	QList<quint8> codeSections; // 1-based section numbers holding code, for symbol kinds
	int sectionNo = 0;
	for (quint32 i = 0; i < qMin(ncmds, kMaxCommands); ++i) {
		const quint32 cmd = r.u32(o);
		const quint32 size = r.u32(o + 4);
		if (r.bad || size < 8 || o + size > end || !r.has(o, size)) {
			info.notes << QStringLiteral("load commands are cut short");
			break;
		}
		if (cmd == 0x19 || cmd == 0x1) { // LC_SEGMENT_64 / LC_SEGMENT
			const QString seg = r.cstr(o + 8, 16);
			const quint64 vmaddr = r.word(o + 24, info.bits);
			if (seg == QLatin1String("__TEXT")) {
				textAddr = vmaddr;
			}
			const quint32 nsects = r.u32(o + (w ? 64 : 48));
			const quint64 first = o + (w ? 72 : 56);
			const quint64 secSize = w ? 80 : 68;
			for (quint32 s = 0; s < nsects && first + (s + 1) * secSize <= o + size; ++s) {
				const quint64 so = first + s * secSize;
				Section sec;
				sec.name = r.cstr(so + 16, 16) + QLatin1Char(',') + r.cstr(so, 16);
				sec.address = r.word(so + 32, info.bits);
				sec.size = r.word(so + (w ? 40 : 36), info.bits);
				sec.offset = r.u32(so + (w ? 48 : 40));
				const quint32 flags = r.u32(so + (w ? 64 : 56));
				const quint32 kind = flags & 0xff;
				const bool zerofill = kind == 1 || kind == 0xc || kind == 0x12;
				const bool code = flags & 0x80000400; // S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS
				const int prot = r.u32(o + (w ? 60 : 44)); // initprot of the segment
				sec.flags = QStringLiteral("%1%2%3").arg((prot & 1) ? QStringLiteral("r") : QStringLiteral("-"), (prot & 2) ? QStringLiteral("w") : QStringLiteral("-"),
					(prot & 4) ? QStringLiteral("x") : QStringLiteral("-"));
				sec.flags += code ? QStringLiteral(" code") : zerofill ? QStringLiteral(" bss") : QStringLiteral(" data");
				if (zerofill) {
					sec.size = 0;
				} else {
					sec.entropy = sectionEntropy(d, sec.offset, sec.size);
				}
				info.sections << sec;
				++sectionNo;
				if (code && sectionNo < 256) {
					codeSections << quint8(sectionNo);
				}
			}
		} else if (cmd == 0x2) { // LC_SYMTAB
			symoff = r.u32(o + 8);
			nsyms = r.u32(o + 12);
			stroff = r.u32(o + 16);
			strsize = r.u32(o + 20);
		} else if (cmd == 0xc || cmd == 0x80000018 || cmd == 0x8000001f || cmd == 0x80000023) { // LC_LOAD_(WEAK_|REEXPORT_|UPWARD_)DYLIB
			info.libraries << r.cstr(o + r.u32(o + 8), int(size));
		} else if (cmd == 0x80000028) { // LC_MAIN
			entryOff = r.u64(o + 8);
			hasMain = true;
		} else if (cmd == 0x21 || cmd == 0x2C) { // LC_ENCRYPTION_INFO(_64)
			if (r.u32(o + 16)) {
				info.notes << QStringLiteral("encrypted (App Store FairPlay): code sections are not readable");
			}
		} else if (cmd == 0x1d) {
			info.notes << QStringLiteral("has a code signature");
		}
		o += size;
	}
	if (hasMain) {
		info.entry = textAddr + entryOff;
	}
	info.imageBase = textAddr;
	const quint64 ent = w ? 16 : 12;
	for (quint64 i = 0; i < nsyms && i < kMaxSymbols; ++i) {
		const quint64 so = symoff + i * ent;
		if (!r.has(so, ent)) {
			break;
		}
		const quint32 strx = r.u32(so);
		const quint8 type = r.u8(so + 4);
		const quint8 sect = r.u8(so + 5);
		const quint64 value = r.word(so + 8, info.bits);
		if ((type & 0xe0) || strx >= strsize) {
			continue; // debugger (stab) entries
		}
		QString name = r.cstr(quint64(stroff) + strx, 1024);
		if (name.isEmpty()) {
			continue;
		}
		const bool external = type & 0x01;
		const int kind = type & 0x0e;
		if (kind == 0 && external) { // N_UNDF: comes from a library
			info.imports << Symbol { name, 0, 0, QStringLiteral("import"), QString() };
			continue;
		}
		Symbol sym { name, value, 0, codeSections.contains(sect) ? QStringLiteral("function") : QStringLiteral("object"), QString() };
		if (external) {
			info.exports << sym;
		} else {
			info.symbols << sym;
		}
	}
}

} // namespace

bool sniff(const QByteArray &h)
{
	if (h.size() < 4) {
		return false;
	}
	const auto u = [&h](int i) { return quint8(h.at(i)); };
	if (h.startsWith("\x7f" "ELF")) {
		return true;
	}
	if (h.startsWith("MZ")) {
		return true;
	}
	const quint32 le = u(0) | (u(1) << 8) | (u(2) << 16) | (quint32(u(3)) << 24);
	if (le == 0xfeedface || le == 0xfeedfacf) {
		return true;
	}
	// Universal binary. Java class files share the magic; theirs has a version above 30 next.
	return le == 0xbebafeca && h.size() >= 8 && h.at(4) == 0 && h.at(5) == 0 && h.at(6) == 0 && u(7) > 0 && u(7) < 30;
}

bool sniffFile(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) && sniff(f.read(8));
}

Info parse(const QByteArray &d)
{
	Info info;
	if (!sniff(d.left(8))) {
		info.error = QStringLiteral("not an ELF, PE or Mach-O file");
		return info;
	}
	if (d.startsWith("\x7f" "ELF")) {
		parseElf(d, info);
	} else if (d.startsWith("MZ")) {
		parsePe(d, info);
	} else if (quint8(d.at(0)) == 0xca) {
		// Universal: list the slices and read the one for this machine (else the first).
		const Reader r { d, true };
		const quint32 n = r.u32(4);
		QStringList arches;
		qint64 pick = -1;
		quint64 pickSize = 0;
		bool pickedMine = false;
		for (quint32 i = 0; i < n && i < 32; ++i) {
			const quint64 o = 8 + i * 20ull;
			const quint32 cpu = r.u32(o);
			const quint32 off = r.u32(o + 8);
			const quint32 size = r.u32(o + 12);
			if (r.bad) {
				break;
			}
			arches << machArch(cpu, r.u32(o + 4));
#if defined(Q_PROCESSOR_ARM_64)
			const bool mine = cpu == 0x0100000C;
#else
			const bool mine = cpu == 0x01000007;
#endif
			if (pick < 0 || (mine && !pickedMine)) {
				pick = off;
				pickSize = size;
				pickedMine = mine;
			}
		}
		if (pick < 0 || !r.has(quint64(pick), pickSize)) {
			info.format = QStringLiteral("Mach-O");
			info.error = QStringLiteral("universal file with no readable slice");
			return info;
		}
		// Offsets inside a slice are relative to the slice.
		info = parse(d.mid(pick, qsizetype(pickSize)));
		for (Section &s : info.sections) {
			s.offset += quint64(pick);
		}
		info.notes.prepend(QStringLiteral("universal file: %1 (showing %2)").arg(arches.join(QStringLiteral(", ")), info.arch));
	} else {
		parseMachO(d, info);
	}
	return info;
}

QList<StringHit> strings(const QByteArray &data, int minLength, int limit)
{
	QList<StringHit> out;
	const auto printable = [](uchar c) { return (c >= 0x20 && c < 0x7f) || c == '\t'; };
	const char *p = data.constData();
	const qsizetype n = data.size();
	// ASCII runs.
	for (qsizetype i = 0; i < n && out.size() < limit;) {
		qsizetype j = i;
		while (j < n && printable(uchar(p[j]))) {
			++j;
		}
		if (j - i >= minLength) {
			out << StringHit { quint64(i), QString::fromLatin1(p + i, qMin<qsizetype>(j - i, 4096)), false };
		}
		i = j + 1;
	}
	// UTF-16LE runs (Windows resources and wide strings): printable byte, then zero.
	for (qsizetype i = 0; i + 1 < n && out.size() < limit;) {
		qsizetype j = i;
		while (j + 1 < n && printable(uchar(p[j])) && p[j + 1] == 0) {
			j += 2;
		}
		if ((j - i) / 2 >= minLength) {
			QString s;
			for (qsizetype k = i; k < j && s.size() < 4096; k += 2) {
				s += QLatin1Char(p[k]);
			}
			out << StringHit { quint64(i), s, true };
			i = j;
		} else {
			++i;
		}
	}
	std::sort(out.begin(), out.end(), [](const StringHit &a, const StringHit &b) { return a.offset < b.offset; });
	return out;
}

double entropy(const char *data, qsizetype size)
{
	if (size <= 0) {
		return 0;
	}
	qsizetype counts[256] = {};
	for (qsizetype i = 0; i < size; ++i) {
		++counts[uchar(data[i])];
	}
	double h = 0;
	for (qsizetype c : counts) {
		if (c) {
			const double p = double(c) / double(size);
			h -= p * std::log2(p);
		}
	}
	return h;
}

qint64 offsetOf(const Info &info, quint64 address)
{
	for (const Section &s : info.sections) {
		if (s.size && address >= s.address && address - s.address < s.size) {
			return qint64(s.offset + (address - s.address));
		}
	}
	return -1;
}

quint64 loadBase(const Info &info)
{
	if (info.imageBase) {
		return info.imageBase;
	}
	quint64 base = 0;
	bool found = false;
	for (const Section &s : info.sections) {
		if (s.address && s.size && s.address >= s.offset && !s.flags.contains(QLatin1String("bss"))) {
			base = found ? qMin(base, s.address - s.offset) : s.address - s.offset;
			found = true;
		}
	}
	return base;
}

qint64 addressOf(const Info &info, quint64 offset)
{
	if (info.format.isEmpty()) {
		return qint64(offset);
	}
	for (const Section &s : info.sections) {
		// Address 0 is a section not loaded into memory (ELF .comment, debug info).
		if (s.size && s.address && !s.flags.contains(QLatin1String("bss")) && offset >= s.offset && offset - s.offset < s.size) {
			return qint64(s.address + (offset - s.offset));
		}
	}
	return -1;
}

} // namespace BinaryFile
