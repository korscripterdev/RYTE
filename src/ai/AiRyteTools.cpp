#include "ai/AiRyteTools.h"

#include <QFile>

#include "editor/TextTools.h"
#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"

#include <QCoreApplication>

namespace AiRyteTools {

namespace {
QString hex(quint64 v)
{
	return QStringLiteral("0x") + QString::number(v, 16);
}
} // namespace

QStringList textToolNames()
{
	QStringList out;
	for (const TextTools::Tool &t : TextTools::all()) out << QString::fromUtf8(t.id);
	return out;
}

QString textTool(const QString &name, const QString &text, QString *error)
{
	for (const TextTools::Tool &t : TextTools::all()) {
		if (QString::fromUtf8(t.id).compare(name.trimmed(), Qt::CaseInsensitive) != 0) continue;
		TextTools::Context ctx;
		QStringList messages;
		bool asked = false;
		ctx.ask = [&asked](const QString &, const QString &) {
			asked = true;
			return QString(); // the chat has no one to ask: the tool is cancelled
		};
		ctx.message = [&messages](const QString &m) { messages << m; };
		ctx.documentText = text;
		const QString out = t.run(text, ctx);
		if (asked || ctx.cancelled) {
			*error = QStringLiteral("%1 asks the user for a value, so the AI cannot run it.").arg(name);
			return {};
		}
		if (!messages.isEmpty() && out.isEmpty()) {
			*error = messages.join(QLatin1Char('\n'));
			return {};
		}
		return messages.isEmpty() ? out : out + QStringLiteral("\n\n(") + messages.join(QStringLiteral("; ")) + QLatin1Char(')');
	}
	*error = QStringLiteral("No text tool named \"%1\". The tools: %2").arg(name, textToolNames().join(QStringLiteral(", ")));
	return {};
}

QString binaryInfo(const QByteArray &data, QString *error)
{
	const BinaryFile::Info info = BinaryFile::parse(data);
	if (!info.error.isEmpty()) {
		*error = info.error;
		return {};
	}
	QStringList out { QStringLiteral("%1 %2, %3-bit %4, %5").arg(info.format, info.type).arg(info.bits).arg(info.arch, info.bigEndian ? QStringLiteral("big-endian") : QStringLiteral("little-endian")),
		QStringLiteral("entry %1, image base %2").arg(hex(info.entry), hex(info.imageBase)) };
	if (!info.libraries.isEmpty()) out << QStringLiteral("libraries: ") + info.libraries.join(QStringLiteral(", "));
	out << QStringLiteral("sections:");
	for (const BinaryFile::Section &s : info.sections) {
		out << QStringLiteral("  %1 at %2, %3 bytes, %4, entropy %5").arg(s.name, hex(s.address)).arg(s.size).arg(s.flags).arg(s.entropy, 0, 'f', 2);
	}
	const auto symbols = [&out](const char *title, const QList<BinaryFile::Symbol> &list) {
		if (list.isEmpty()) return;
		out << QStringLiteral("%1 (%2):").arg(QString::fromLatin1(title)).arg(list.size());
		for (qsizetype i = 0; i < qMin<qsizetype>(list.size(), 200); ++i) {
			const BinaryFile::Symbol &s = list[i];
			out << QStringLiteral("  %1%2%3").arg(s.name, s.address ? QStringLiteral(" at ") + hex(s.address) : QString(), s.library.isEmpty() ? QString() : QStringLiteral(" from ") + s.library);
		}
		if (list.size() > 200) out << QStringLiteral("  … %1 more").arg(list.size() - 200);
	};
	symbols("imports", info.imports);
	symbols("exports", info.exports);
	symbols("symbols", info.symbols);
	for (const QString &n : info.notes) out << QStringLiteral("note: ") + n;
	return out.join(QLatin1Char('\n'));
}

QString binaryStrings(const QByteArray &data, int minLength, int limit)
{
	QStringList out;
	for (const BinaryFile::StringHit &s : BinaryFile::strings(data, qBound(3, minLength, 64), qBound(1, limit, 5000))) {
		out << QStringLiteral("%1%2 %3").arg(hex(s.offset), s.wide ? QStringLiteral(" (UTF-16)") : QString(), s.text);
	}
	return out.join(QLatin1Char('\n'));
}

QString disassemble(const QByteArray &data, const QString &where, int count, QString *error)
{
	if (!Disasm::available()) {
		*error = QStringLiteral("This RYTE was built without the disassembler (Capstone).");
		return {};
	}
	const BinaryFile::Info info = BinaryFile::parse(data);
	if (!info.error.isEmpty()) {
		*error = info.error;
		return {};
	}
	quint64 address = info.entry;
	const QString w = where.trimmed();
	if (w.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) {
		bool ok = false;
		address = w.mid(2).toULongLong(&ok, 16);
		if (!ok) {
			*error = QStringLiteral("%1 is not an address.").arg(w);
			return {};
		}
	} else if (!w.isEmpty()) {
		bool found = false;
		for (const QList<BinaryFile::Symbol> *list : { &info.symbols, &info.exports }) {
			for (const BinaryFile::Symbol &s : *list) {
				if (!found && s.address && (s.name == w || s.name == QLatin1Char('_') + w)) {
					address = s.address;
					found = true;
				}
			}
		}
		if (!found) {
			*error = QStringLiteral("No symbol %1 with an address.").arg(w);
			return {};
		}
	}
	const qint64 offset = BinaryFile::offsetOf(info, address);
	if (offset < 0 || offset >= data.size()) {
		*error = QStringLiteral("%1 is not in the file's bytes.").arg(hex(address));
		return {};
	}
	const int n = qBound(1, count, 2000);
	QStringList out;
	for (const Disasm::Insn &i : Disasm::disassemble(Disasm::guessArch(info.arch, info.bits), data.mid(offset, n * 16), address, n)) {
		out << QStringLiteral("%1  %2 %3").arg(hex(i.address), i.mnemonic, i.operands).trimmed();
	}
	if (out.isEmpty()) *error = QStringLiteral("No instructions could be decoded at %1.").arg(hex(address));
	return out.join(QLatin1Char('\n'));
}

} // namespace AiRyteTools

namespace {
QJsonObject field(const char *type, const QString &description)
{
	return QJsonObject { { QStringLiteral("type"), QString::fromLatin1(type) }, { QStringLiteral("description"), description } };
}
QJsonObject schema(const QJsonObject &properties, const QStringList &required)
{
	return QJsonObject { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), properties },
		{ QStringLiteral("required"), QJsonArray::fromStringList(required) } };
}
QJsonObject tool(const QString &name, const QString &description, const QJsonObject &inputSchema)
{
	return QJsonObject { { QStringLiteral("name"), name }, { QStringLiteral("description"), description }, { QStringLiteral("inputSchema"), inputSchema } };
}
} // namespace

QJsonArray AiRyteTools::definitions()
{
	return {
		tool(QStringLiteral("text_tool"),
			QStringLiteral("Run one of RYTE's text tools on some text and get the result: Base64 / Hex / URL / HTML / JSON-string / Unicode encode and decode, "
						   "Decode JWT, MD5 / SHA / CRC32 hashes, Format / Minify JSON, JSON to YAML, CSV to JSON, Unix Timestamp to Date, number bases, "
						   "case changes, sorting lines and more. Use the menu name, e.g. \"Base64 Decode\"; an unknown name returns the list."),
			schema({ { QStringLiteral("tool"), field("string", QStringLiteral("The tool's name, e.g. Base64 Decode, Decode JWT, SHA-256 Hash")) },
					   { QStringLiteral("text"), field("string", QStringLiteral("The input text")) } },
				{ QStringLiteral("tool"), QStringLiteral("text") })),
		tool(QStringLiteral("binary_inspect"),
			QStringLiteral("Read an executable or library (ELF, PE .exe/.dll, Mach-O): `info` gives format, architecture, sections with entropy, "
						   "libraries, imports and exports; `strings` the readable strings with offsets; `disassemble` instructions at a symbol, "
						   "an address (0x…) or the entry point."),
			schema({ { QStringLiteral("path"), field("string", QStringLiteral("The file, relative to the open folder or absolute")) },
					   { QStringLiteral("what"), field("string", QStringLiteral("info, strings or disassemble")) },
					   { QStringLiteral("at"), field("string", QStringLiteral("disassemble: symbol name or 0x address (empty: entry point)")) },
					   { QStringLiteral("count"), field("integer", QStringLiteral("disassemble: instructions (default 80, max 2000); strings: how many (default 300)")) } },
				{ QStringLiteral("path"), QStringLiteral("what") })),
	};
}

bool AiRyteTools::run(const QString &name, const QJsonObject &a, const QString &path, QString *out, QString *error)
{
	if (name == QLatin1String("text_tool")) {
		*out = textTool(a.value(QStringLiteral("tool")).toString(), a.value(QStringLiteral("text")).toString(), error);
		return true;
	}
	if (name != QLatin1String("binary_inspect")) {
		return false;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxBinaryBytes) {
		*error = QStringLiteral("Cannot read %1: %2").arg(path, f.size() > kMaxBinaryBytes ? QStringLiteral("larger than 256 MB") : f.errorString());
		return true;
	}
	const QByteArray data = f.readAll();
	const QString what = a.value(QStringLiteral("what")).toString();
	if (what == QLatin1String("strings")) {
		*out = binaryStrings(data, 5, a.value(QStringLiteral("count")).toInt(300));
	} else if (what == QLatin1String("disassemble")) {
		*out = disassemble(data, a.value(QStringLiteral("at")).toString(), a.value(QStringLiteral("count")).toInt(80), error);
	} else {
		*out = binaryInfo(data, error);
	}
	return true;
}
