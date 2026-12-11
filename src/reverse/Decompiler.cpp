#include "reverse/Decompiler.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace Decompiler {

namespace {

QString specRoot()
{
	const QString app = QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
	if (QFileInfo::exists(app + QStringLiteral("/../Resources/decompiler"))) {
		return QDir::cleanPath(app + QStringLiteral("/../Resources/decompiler"));
	}
#endif
	return app + QStringLiteral("/decompiler");
}

} // namespace

QString executable()
{
#ifdef Q_OS_WIN
	const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/ryte-decompile.exe");
#else
	const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/ryte-decompile");
#endif
	return QFileInfo(path).isExecutable() && !specDirs().isEmpty() ? path : QString();
}

QStringList specDirs()
{
	QStringList dirs;
	const QDir root(specRoot());
	for (const QString &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		dirs << QDir::toNativeSeparators(root.filePath(name));
	}
	return dirs;
}

QString languageId(Disasm::Arch arch, const QString &format)
{
	// x86 specs name their compilers; everything else built here has a "default" one.
	const QString x86Compiler = format == QLatin1String("PE") ? QStringLiteral("windows") : QStringLiteral("gcc");
	switch (arch) {
	case Disasm::Arch::X86_16: return QStringLiteral("x86:LE:16:Real Mode:default");
	case Disasm::Arch::X86_32: return QStringLiteral("x86:LE:32:default:") + x86Compiler;
	case Disasm::Arch::X86_64: return QStringLiteral("x86:LE:64:default:") + x86Compiler;
	case Disasm::Arch::Arm64: return QStringLiteral("AARCH64:LE:64:v8A:default");
	case Disasm::Arch::Arm: return QStringLiteral("ARM:LE:32:v8:default");
	case Disasm::Arch::Thumb: return QStringLiteral("ARM:LE:32:v8T:default");
	// shortcut: big-endian MIPS and PowerPC only (like the disassembler); add the LE specs when someone needs them.
	case Disasm::Arch::Mips32: return QStringLiteral("MIPS:BE:32:default:default");
	case Disasm::Arch::Mips64: return QStringLiteral("MIPS:BE:64:default:default");
	case Disasm::Arch::RiscV32: return QStringLiteral("RISCV:LE:32:default:default");
	case Disasm::Arch::RiscV64: return QStringLiteral("RISCV:LE:64:default:default");
	case Disasm::Arch::Ppc32: return QStringLiteral("PowerPC:BE:32:default:default");
	case Disasm::Arch::Ppc64: return QStringLiteral("PowerPC:BE:64:default:default");
	}
	return QString();
}

QString safeName(const QString &name)
{
	static const QRegularExpression bad(QStringLiteral("[^A-Za-z0-9_.]"));
	QString s = name;
	s.replace(bad, QStringLiteral("_"));
	if (s.isEmpty() || s.at(0).isDigit()) {
		s.prepend(QLatin1Char('_'));
	}
	return s;
}

QByteArray imageXml(const QString &language, const BinaryFile::Info &info, const QByteArray &data, const QHash<quint64, QString> &names)
{
	QByteArray out = "<binaryimage arch=\"" + language.toHtmlEscaped().toUtf8() + "\">\n";
	const auto chunk = [&](quint64 address, const QByteArray &bytes, bool readOnly) {
		out += "<bytechunk space=\"ram\" offset=\"0x" + QByteArray::number(address, 16) + "\"" + (readOnly ? " readonly=\"true\"" : "") + ">\n";
		for (qsizetype i = 0; i < bytes.size(); i += 64) {
			out += bytes.mid(i, 64).toHex() + '\n';
		}
		out += "</bytechunk>\n";
	};
	if (info.format.isEmpty()) {
		chunk(0, data, true);
	} else {
		for (const BinaryFile::Section &s : info.sections) {
			if (!s.size || s.offset >= quint64(data.size()) || s.flags.contains(QLatin1String("bss"))) {
				continue;
			}
			// Read-only lets the decompiler fold constants and show strings instead of loads.
			chunk(s.address, data.mid(qsizetype(s.offset), qsizetype(qMin<quint64>(s.size, quint64(data.size()) - s.offset))), !s.flags.contains(QLatin1Char('w')));
		}
	}
	for (auto it = names.cbegin(); it != names.cend(); ++it) {
		out += "<symbol space=\"ram\" offset=\"0x" + QByteArray::number(it.key(), 16) + "\" name=\"" + safeName(it.value()).toUtf8() + "\"/>\n";
	}
	out += "</binaryimage>\n";
	return out;
}

QByteArray script(const QString &imagePath, const QString &function, const QStringList &declarations)
{
	QByteArray out = "load file " + QDir::toNativeSeparators(imagePath).toUtf8() + '\n';
	for (const QString &d : declarations) {
		out += "parse line " + d.simplified().toUtf8() + '\n'; // a newline inside would end the command
	}
	return out + "lo fu " + safeName(function).toUtf8() + "\ndecompile\nprint C\nquit\n";
}

QString ghidraTypes(const QString &c, int longBytes, int pointerBytes)
{
	const QString l = QString::number(longBytes);
	const QString p = QString::number(pointerBytes);
	// Longest spellings first, so "unsigned long long" isn't read as "unsigned long" + "long".
	const QList<std::pair<const char *, QString>> names {
		{ "unsigned\\s+long\\s+long(?:\\s+int)?|unsigned\\s+__int64|uint64_t|u_int64_t", QStringLiteral("uint8") },
		{ "(?:signed\\s+)?long\\s+long(?:\\s+int)?|__int64|int64_t", QStringLiteral("int8") },
		{ "long\\s+double", QStringLiteral("float10") },
		{ "unsigned\\s+long(?:\\s+int)?", QStringLiteral("uint") + l },
		{ "(?:signed\\s+)?long(?:\\s+int)?", QStringLiteral("int") + l },
		{ "unsigned\\s+short(?:\\s+int)?|uint16_t|u_int16_t", QStringLiteral("uint2") },
		{ "(?:signed\\s+)?short(?:\\s+int)?|int16_t", QStringLiteral("int2") },
		{ "unsigned\\s+char|uint8_t|u_int8_t", QStringLiteral("uint1") },
		{ "signed\\s+char|int8_t", QStringLiteral("int1") },
		{ "unsigned(?:\\s+int)?|uint32_t|u_int32_t", QStringLiteral("uint4") },
		{ "signed(?:\\s+int)?|int|int32_t", QStringLiteral("int4") },
		{ "size_t|uintptr_t", QStringLiteral("uint") + p },
		{ "ssize_t|intptr_t|ptrdiff_t", QStringLiteral("int") + p },
		{ "double", QStringLiteral("float8") },
		{ "float", QStringLiteral("float4") },
		{ "_Bool", QStringLiteral("bool") },
	};
	QString out = c;
	for (const auto &[pattern, name] : names) {
		out.replace(QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(QLatin1String(pattern))), name);
	}
	// The parser names a declared struct, union or enum by its tag alone: "struct p *" is "p *" there.
	static const QRegularExpression tagged(QStringLiteral("\\b(?:struct|union|enum)\\s+([A-Za-z_]\\w*)\\b(?!\\s*\\{)"));
	return out.replace(tagged, QStringLiteral("\\1"));
}

QStringList declarations(const QString &c)
{
	QString text = c;
	text.remove(QRegularExpression(QStringLiteral("/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption));
	text.remove(QRegularExpression(QStringLiteral("//[^\\n]*")));
	QStringList out;
	QString current;
	int depth = 0;
	for (const QChar ch : std::as_const(text)) {
		current += ch;
		depth += ch == QLatin1Char('{') ? 1 : ch == QLatin1Char('}') ? -1 : 0;
		if (ch == QLatin1Char(';') && depth <= 0) {
			if (current.simplified() != QLatin1String(";")) {
				out << current.simplified();
			}
			current.clear();
			depth = 0;
		}
	}
	if (!current.simplified().isEmpty()) {
		out << current.simplified() + QLatin1Char(';'); // a last line without its semicolon
	}
	return out;
}

QString prototypeDeclaration(const QString &prototype, const QString &function)
{
	QString p = prototype.simplified();
	if (p.endsWith(QLatin1Char(';'))) {
		p.chop(1);
	}
	if (p.startsWith(QLatin1String("extern "))) {
		p.remove(0, 7);
	}
	// The name before the parameter list becomes the console's name for the function.
	static const QRegularExpression name(QStringLiteral("([A-Za-z_$][\\w$:.]*)\\s*\\("));
	const QRegularExpressionMatch m = name.match(p);
	if (!m.hasMatch()) {
		return QString();
	}
	p.replace(m.capturedStart(1), m.capturedLength(1), safeName(function));
	return QStringLiteral("extern %1;").arg(p);
}

QString parseOutput(const QString &output, bool *ok)
{
	// The console echoes each command after its "[decomp]> " prompt; "print C" output runs to the next prompt.
	const QString marker = QStringLiteral("[decomp]> print C");
	const qsizetype at = output.indexOf(marker);
	if (at >= 0) {
		qsizetype end = output.indexOf(QStringLiteral("[decomp]>"), at + marker.size());
		const QString c = output.mid(at + marker.size(), end < 0 ? -1 : end - at - marker.size()).trimmed();
		if (!c.isEmpty() && !c.startsWith(QLatin1String("Execution error")) && !c.startsWith(QLatin1String("No function"))) {
			*ok = true;
			QString notes;
			QString command;
			for (const QString &line : output.left(at).split(QLatin1Char('\n'))) {
				if (line.startsWith(QLatin1String("[decomp]> "))) {
					command = line.mid(10).trimmed();
				} else if (line.startsWith(QLatin1String("Error in C syntax: "))) {
					notes += QStringLiteral("// %1\n").arg(QCoreApplication::translate("Decompiler", "Not applied (%1): %2").arg(line.mid(19).trimmed(), command.mid(11)));
				}
			}
			return notes.isEmpty() ? c : notes + QLatin1Char('\n') + c;
		}
	}
	*ok = false;
	QStringList lines = output.split(QLatin1Char('\n'));
	lines.removeIf([](const QString &l) { return l.trimmed().isEmpty() || l.startsWith(QLatin1String("[decomp]>")) && l.size() < 12; });
	return lines.join(QLatin1Char('\n')).trimmed();
}

} // namespace Decompiler
