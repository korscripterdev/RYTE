#include "reverse/CompilerOutput.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>

namespace CompilerOutput {

QList<AsmLine> filterAssembly(const QString &assembly, const QString &sourceFileName)
{
	QList<AsmLine> out;
	QHash<QString, bool> mainFile; // .file id → is it the compiled file
	static const QRegularExpression fileDirective(QStringLiteral("^\\s*\\.file\\s+(\\d+)\\s+(.*)$"));
	static const QRegularExpression locDirective(QStringLiteral("^\\s*\\.loc\\s+(\\d+)\\s+(\\d+)"));
	static const QRegularExpression label(QStringLiteral("^([A-Za-z_.$?@][\\w.$?@]*):"));
	static const QRegularExpression localLabel(QStringLiteral("^(L|\\.L|Ltmp|Lfunc|LBB|Lloh|_?ltmp|\\.Ltmp|\\.Lfunc|\\.LBB|LCPI|\\.LCPI)"));
	const QString base = QFileInfo(sourceFileName).fileName();
	int current = 0;
	for (const QString &raw : assembly.split(QLatin1Char('\n'))) {
		const QString t = raw.trimmed();
		if (t.startsWith(QLatin1String(".section")) && (t.contains(QLatin1String("DWARF")) || t.contains(QLatin1String(".debug")))) {
			break; // debug data follows
		}
		if (const QRegularExpressionMatch f = fileDirective.match(raw); f.hasMatch()) {
			mainFile.insert(f.captured(1), f.captured(2).contains(QLatin1Char('"') + base + QLatin1Char('"')) || f.captured(2).endsWith(base + QLatin1Char('"')));
			continue;
		}
		if (const QRegularExpressionMatch l = locDirective.match(raw); l.hasMatch()) {
			// Without a matching .file the compiler numbers the main file 0 or 1.
			const bool main = mainFile.value(l.captured(1), l.captured(1) == QLatin1String("0") || l.captured(1) == QLatin1String("1"));
			current = main ? l.captured(2).toInt() : 0;
			continue;
		}
		if (t.isEmpty() || t.startsWith(QLatin1Char(';')) || t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1String("//"))
			|| t.startsWith(QLatin1Char('.')) || t.startsWith(QLatin1Char('@'))) {
			continue;
		}
		// Comments after the code (";", "##", "//", "@" on ARM32).
		QString code = raw;
		for (const QString &mark : { QStringLiteral(" ;"), QStringLiteral("\t;"), QStringLiteral(" ##"), QStringLiteral(" //"), QStringLiteral("\t//"), QStringLiteral(" @ ") }) {
			const qsizetype at = code.indexOf(mark);
			if (at > 0) {
				code.truncate(at);
			}
		}
		code = code.trimmed().isEmpty() ? QString() : code;
		while (code.endsWith(QLatin1Char(' ')) || code.endsWith(QLatin1Char('\t'))) {
			code.chop(1);
		}
		if (code.isEmpty()) {
			continue;
		}
		if (const QRegularExpressionMatch m = label.match(code); m.hasMatch() && !code.startsWith(QLatin1Char('\t')) && !code.startsWith(QLatin1Char(' '))) {
			if (localLabel.match(m.captured(1)).hasMatch() && !m.captured(1).startsWith(QLatin1String("LBB")) && !m.captured(1).startsWith(QLatin1String(".LBB"))) {
				continue;
			}
			out << AsmLine { code, 0, true };
			continue;
		}
		if (code.contains(QLatin1Char('=')) && !code.startsWith(QLatin1Char('\t'))) {
			continue; // "Lset0 = ..." assignments
		}
		code.replace(QLatin1Char('\t'), QLatin1Char(' '));
		out << AsmLine { QStringLiteral("    ") + code.trimmed().replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" ")), current, false };
	}
	return out;
}

int Record::padding() const
{
	if (kind == QLatin1String("union")) {
		return 0;
	}
	int used = 0;
	for (const Field &f : fields) {
		if (f.size < 0) {
			return -1;
		}
		used += f.bitfield ? 0 : f.size;
	}
	return size - used;
}

int Record::packedSize() const
{
	QList<Field> sorted;
	for (const Field &f : fields) {
		if (f.size < 0 || f.bitfield) {
			return size; // unknown or bit-fields: leave it
		}
		sorted << f;
	}
	std::stable_sort(sorted.begin(), sorted.end(), [](const Field &a, const Field &b) { return a.align > b.align; });
	int offset = 0;
	for (const Field &f : std::as_const(sorted)) {
		offset = (offset + f.align - 1) / f.align * f.align + f.size;
	}
	return (offset + align - 1) / qMax(1, align) * qMax(1, align);
}

namespace {

struct Builtin {
	const char *name;
	int size;
};

int builtinSize(QString type, int pointerSize, const QHash<QString, QPair<int, int>> &records, int *align)
{
	type = type.simplified();
	type.remove(QRegularExpression(QStringLiteral("\\b(const|volatile|mutable|static)\\b")));
	type = type.simplified();
	if (type.endsWith(QLatin1Char('*')) || type.endsWith(QLatin1Char('&')) || type.contains(QLatin1String("(*)"))) {
		*align = pointerSize;
		return pointerSize;
	}
	static const QRegularExpression array(QStringLiteral("^(.*)\\[(\\d+)\\]$"));
	if (const QRegularExpressionMatch m = array.match(type); m.hasMatch()) {
		const int element = builtinSize(m.captured(1), pointerSize, records, align);
		return element < 0 ? -1 : element * m.captured(2).toInt();
	}
	static const QHash<QString, int> sizes {
		{ QStringLiteral("char"), 1 }, { QStringLiteral("signed char"), 1 }, { QStringLiteral("unsigned char"), 1 }, { QStringLiteral("bool"), 1 },
		{ QStringLiteral("_Bool"), 1 }, { QStringLiteral("int8_t"), 1 }, { QStringLiteral("uint8_t"), 1 }, { QStringLiteral("char8_t"), 1 },
		{ QStringLiteral("short"), 2 }, { QStringLiteral("unsigned short"), 2 }, { QStringLiteral("int16_t"), 2 }, { QStringLiteral("uint16_t"), 2 },
		{ QStringLiteral("char16_t"), 2 }, { QStringLiteral("int"), 4 }, { QStringLiteral("unsigned int"), 4 }, { QStringLiteral("int32_t"), 4 },
		{ QStringLiteral("uint32_t"), 4 }, { QStringLiteral("float"), 4 }, { QStringLiteral("char32_t"), 4 }, { QStringLiteral("wchar_t"), 4 },
		{ QStringLiteral("long long"), 8 }, { QStringLiteral("unsigned long long"), 8 }, { QStringLiteral("int64_t"), 8 }, { QStringLiteral("uint64_t"), 8 },
		{ QStringLiteral("double"), 8 }, { QStringLiteral("size_t"), 8 }, { QStringLiteral("ptrdiff_t"), 8 }, { QStringLiteral("intptr_t"), 8 },
		{ QStringLiteral("uintptr_t"), 8 }, { QStringLiteral("long double"), 16 }, { QStringLiteral("__int128"), 16 },
	};
	int size = sizes.value(type, 0);
	if (type == QLatin1String("long") || type == QLatin1String("unsigned long")) {
		size = pointerSize; // LP64 (macOS, Linux); Windows' LLP64 differs
	}
	if (size > 0) {
		*align = size;
		return size;
	}
	// A record dumped earlier in the same output.
	QString name = type;
	name.remove(QRegularExpression(QStringLiteral("^(struct|class|union|enum)\\s+")));
	if (records.contains(name)) {
		*align = records.value(name).second;
		return records.value(name).first;
	}
	if (type.startsWith(QLatin1String("enum "))) {
		*align = 4;
		return 4;
	}
	*align = 1;
	return -1;
}

} // namespace

QList<Record> parseRecordLayouts(const QString &dump, int pointerSize)
{
	QList<Record> records;
	QHash<QString, QPair<int, int>> known; // name → size, align
	static const QRegularExpression header(QStringLiteral("^\\s*(\\d+) \\|\\s(struct|class|union) (.+?)\\s*$"));
	static const QRegularExpression member(QStringLiteral("^\\s*(\\d+)(?::(\\d+)-(\\d+))? \\|(\\s+)(.+)$"));
	static const QRegularExpression sizes(QStringLiteral("\\[sizeof=(\\d+)(?:,\\s*dsize=\\d+)?,\\s*align=(\\d+)"));
	const QStringList blocks = dump.split(QStringLiteral("*** Dumping AST Record Layout"));
	for (const QString &block : blocks) {
		const QStringList lines = block.split(QLatin1Char('\n'));
		Record r;
		int memberIndent = -1;
		for (const QString &line : lines) {
			if (r.name.isEmpty()) {
				const QRegularExpressionMatch h = header.match(line);
				if (h.hasMatch()) {
					r.kind = h.captured(2);
					r.name = h.captured(3);
				}
				continue;
			}
			if (const QRegularExpressionMatch s = sizes.match(line); s.hasMatch()) {
				r.size = s.captured(1).toInt();
				r.align = s.captured(2).toInt();
				break;
			}
			const QRegularExpressionMatch m = member.match(line);
			if (!m.hasMatch()) {
				continue;
			}
			const int indent = int(m.captured(4).size());
			if (memberIndent < 0) {
				memberIndent = indent;
			}
			if (indent != memberIndent) {
				continue; // inside a nested record
			}
			Field f;
			f.offset = m.captured(1).toInt();
			f.bitfield = !m.captured(2).isEmpty();
			QString decl = m.captured(5).trimmed();
			if (decl.startsWith(QLatin1Char('(')) && decl.contains(QLatin1String("vtable pointer"))) {
				f.name = QStringLiteral("(vtable)");
				f.type = QStringLiteral("void *");
				f.size = pointerSize;
				f.align = pointerSize;
				r.fields << f;
				continue;
			}
			const bool base = decl.endsWith(QLatin1String("(base)")) || decl.endsWith(QLatin1String("(primary base)")) || decl.endsWith(QLatin1String("(virtual base)"));
			if (base) {
				decl = decl.section(QLatin1Char('('), 0, 0).trimmed();
				f.name = QStringLiteral("(base) ") + decl.section(QLatin1Char(' '), 1);
				f.type = decl;
			} else {
				// "type name": the name is the last word; arrays keep their brackets on the type.
				static const QRegularExpression split(QStringLiteral("^(.*?[\\w*&>\\]\\)])\\s+(\\w+)((?:\\[\\d+\\])*)$"));
				const QRegularExpressionMatch d = split.match(decl);
				f.type = d.hasMatch() ? d.captured(1) + d.captured(3) : decl;
				f.name = d.hasMatch() ? d.captured(2) : decl;
			}
			if (f.bitfield) {
				const int bits = m.captured(3).toInt() - m.captured(2).toInt() + 1;
				f.size = (bits + 7) / 8;
				f.align = 1;
				f.type += QStringLiteral(" : %1").arg(bits);
			} else {
				f.size = builtinSize(f.type, pointerSize, known, &f.align);
			}
			r.fields << f;
		}
		if (r.name.isEmpty()) {
			continue;
		}
		known.insert(r.name.section(QLatin1Char(' '), -1), qMakePair(r.size, r.align));
		known.insert(r.name, qMakePair(r.size, r.align));
		// Sizes the type table couldn't tell: the gap to the next field (padding included).
		for (int i = 0; i < r.fields.size(); ++i) {
			Field &f = r.fields[i];
			if (f.size < 0) {
				const int next = i + 1 < r.fields.size() ? r.fields.at(i + 1).offset : r.size;
				f.size = r.kind == QLatin1String("union") ? r.size : qMax(0, next - f.offset);
			}
		}
		if (r.name.startsWith(QLatin1String("__")) || r.name.contains(QLatin1String("::__")) || r.name.startsWith(QLatin1String("std::"))) {
			continue; // compiler and library internals
		}
		records << r;
	}
	return records;
}

} // namespace CompilerOutput
