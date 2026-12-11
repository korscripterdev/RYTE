#include "reverse/Signatures.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <algorithm>

namespace Signatures {

namespace {

bool isX86(Disasm::Arch arch)
{
	return arch == Disasm::Arch::X86_16 || arch == Disasm::Arch::X86_32 || arch == Disasm::Arch::X86_64;
}

QString pattern(const Signature &s)
{
	QStringList parts;
	for (int i = 0; i < s.bytes.size(); ++i) {
		parts << (s.mask.at(i) ? QStringLiteral("%1").arg(quint8(s.bytes.at(i)), 2, 16, QLatin1Char('0')) : QStringLiteral(".."));
	}
	return parts.join(QLatin1Char(' '));
}

bool parsePattern(const QString &text, Signature *s)
{
	for (const QString &part : text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
		if (part == QLatin1String("..")) {
			s->bytes.append('\0');
			s->mask.append('\0');
			continue;
		}
		bool ok = false;
		const uint v = part.toUInt(&ok, 16);
		if (!ok || part.size() != 2) {
			return false;
		}
		s->bytes.append(char(v));
		s->mask.append('\1');
	}
	return !s->bytes.isEmpty() && s->bytes.size() <= kMaxBytes;
}

} // namespace

Signature make(Disasm::Arch arch, const QByteArray &code, quint64 address, quint64 size, const QString &name)
{
	Signature s;
	const QByteArray head = code.left(int(qMin<quint64>(size ? size : kMaxBytes, kMaxBytes)));
	s.bytes = head;
	s.mask = QByteArray(head.size(), '\1');
	s.size = size;
	int covered = 0;
	for (const Disasm::Insn &i : Disasm::disassemble(arch, head, address)) {
		const int at = int(i.address - address);
		covered = at + i.size;
		if (i.target || i.ref) {
			// shortcut: x86 keeps the first byte and masks the rest of the instruction, other CPUs mask all of it; exact operand masks would need Capstone's encoding details.
			for (int b = isX86(arch) ? 1 : 0; b < i.size && at + b < s.mask.size(); ++b) {
				s.mask[at + b] = '\0';
			}
		}
	}
	// Bytes the disassembler couldn't decode (data, a cut instruction) are left out.
	s.bytes.truncate(covered);
	s.mask.truncate(covered);
	if (s.mask.count('\1') >= kMinFixedBytes) {
		s.name = name;
	}
	return s;
}

QList<Signature> makeAll(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, const QList<FunctionScanner::Function> &functions)
{
	QHash<QString, QList<Signature>> byPattern;
	for (const FunctionScanner::Function &f : functions) {
		if (!(f.flags & FunctionScanner::Named) || (f.flags & FunctionScanner::Thunk) || !f.size) {
			continue;
		}
		const Signature s = make(arch, FunctionScanner::read(info, data, f.address, kMaxBytes), f.address, f.size, f.name);
		if (!s.name.isEmpty()) {
			byPattern[pattern(s) + QLatin1Char('/') + QString::number(s.size)] << s;
		}
	}
	QList<Signature> out;
	for (const QList<Signature> &same : std::as_const(byPattern)) {
		if (std::all_of(same.cbegin(), same.cend(), [&](const Signature &s) { return s.name == same.first().name; })) {
			out << same.first(); // two names for one pattern would be a guess
		}
	}
	std::sort(out.begin(), out.end(), [](const Signature &a, const Signature &b) { return a.name < b.name; });
	return out;
}

bool matches(const Signature &s, const QByteArray &code, quint64 size)
{
	if ((s.size && size && s.size != size) || code.size() < s.bytes.size()) {
		return false;
	}
	for (int i = 0; i < s.bytes.size(); ++i) {
		if (s.mask.at(i) && s.bytes.at(i) != code.at(i)) {
			return false;
		}
	}
	return true;
}

QHash<quint64, QString> apply(const QList<Signature> &signatures, const BinaryFile::Info &info, const QByteArray &data, const QList<FunctionScanner::Function> &functions)
{
	QHash<quint64, QString> names;
	if (signatures.isEmpty()) {
		return names;
	}
	// Grouped by their first byte when it is fixed, so each function is compared with few signatures.
	QHash<int, QList<const Signature *>> byFirst;
	for (const Signature &s : signatures) {
		byFirst[s.mask.at(0) ? quint8(s.bytes.at(0)) : -1] << &s;
	}
	for (const FunctionScanner::Function &f : functions) {
		if (f.flags & FunctionScanner::Named) {
			continue;
		}
		const QByteArray code = FunctionScanner::read(info, data, f.address, kMaxBytes);
		if (code.isEmpty()) {
			continue;
		}
		QString found;
		bool ambiguous = false;
		for (int key : { int(quint8(code.at(0))), -1 }) {
			for (const Signature *s : byFirst.value(key)) {
				if (matches(*s, code, f.size)) {
					ambiguous |= !found.isEmpty() && found != s->name;
					found = s->name;
				}
			}
		}
		if (!found.isEmpty() && !ambiguous) {
			names.insert(f.address, found);
		}
	}
	return names;
}

QByteArray toJson(const File &file)
{
	QJsonArray functions;
	for (const Signature &s : file.functions) {
		QJsonObject o { { QStringLiteral("name"), s.name }, { QStringLiteral("pattern"), pattern(s) } };
		if (s.size) {
			o.insert(QStringLiteral("size"), qint64(s.size));
		}
		functions << o;
	}
	return QJsonDocument(QJsonObject {
							 { QStringLiteral("rytesig"), 1 },
							 { QStringLiteral("arch"), file.arch },
							 { QStringLiteral("source"), file.source },
							 { QStringLiteral("functions"), functions },
						 })
		.toJson(QJsonDocument::Indented);
}

File fromJson(const QByteArray &json, QString *error)
{
	File file;
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	if (!o.contains(QStringLiteral("rytesig"))) {
		*error = QCoreApplication::translate("Signatures", "not a RYTE signature file");
		return file;
	}
	file.arch = o.value(QStringLiteral("arch")).toString();
	file.source = o.value(QStringLiteral("source")).toString();
	for (const QJsonValue &v : o.value(QStringLiteral("functions")).toArray()) {
		const QJsonObject f = v.toObject();
		Signature s;
		s.name = f.value(QStringLiteral("name")).toString();
		s.size = quint64(f.value(QStringLiteral("size")).toInteger());
		if (!s.name.isEmpty() && parsePattern(f.value(QStringLiteral("pattern")).toString(), &s) && s.mask.count('\1') >= kMinFixedBytes) {
			file.functions << s;
		}
	}
	return file;
}

QString folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/reverse/signatures");
}

QList<Signature> loadFor(Disasm::Arch arch)
{
	QList<Signature> out;
	const QDir dir(folder());
	for (const QString &name : dir.entryList({ QStringLiteral("*.rytesig") }, QDir::Files, QDir::Name)) {
		QFile f(dir.filePath(name));
		QString error;
		if (f.size() > 64 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const File file = fromJson(f.readAll(), &error);
		if (error.isEmpty() && file.arch == Disasm::archName(arch)) {
			out += file.functions;
		}
	}
	return out;
}

} // namespace Signatures
