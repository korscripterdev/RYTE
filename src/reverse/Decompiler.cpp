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

QByteArray script(const QString &imagePath, const QString &function)
{
	return "load file " + QDir::toNativeSeparators(imagePath).toUtf8() + "\nlo fu " + safeName(function).toUtf8() + "\ndecompile\nprint C\nquit\n";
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
			return c;
		}
	}
	*ok = false;
	QStringList lines = output.split(QLatin1Char('\n'));
	lines.removeIf([](const QString &l) { return l.trimmed().isEmpty() || l.startsWith(QLatin1String("[decomp]>")) && l.size() < 12; });
	return lines.join(QLatin1Char('\n')).trimmed();
}

} // namespace Decompiler
