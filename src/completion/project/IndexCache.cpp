// The project index on disk: one binary file per project, so the next session starts with every
// declaration known and only re-parses files that changed since.
#include "completion/project/ProjectIndex.h"

#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace Completion {

namespace {

constexpr quint32 kMagic = 0x52594349; // "RYCI"
constexpr quint32 kVersion = 1;

QDataStream &operator<<(QDataStream &out, const Symbol &s)
{
	out << s.name << quint8(s.kind) << s.type << s.signature << s.container << s.doc << s.params << quint8(s.access) << s.isStatic << s.isConst
		<< qint32(s.line);
	return out;
}

QDataStream &operator>>(QDataStream &in, Symbol &s)
{
	quint8 kind = 0;
	quint8 access = 0;
	qint32 line = 0;
	in >> s.name >> kind >> s.type >> s.signature >> s.container >> s.doc >> s.params >> access >> s.isStatic >> s.isConst >> line;
	s.kind = SymbolKind(kind);
	s.access = Access(access);
	s.line = line;
	return in;
}

} // namespace

bool ProjectIndex::saveCache() const
{
	QReadLocker lock(&m_lock);
	if (m_options.cacheFile.isEmpty()) {
		return false;
	}
	QDir().mkpath(QFileInfo(m_options.cacheFile).absolutePath());
	QSaveFile file(m_options.cacheFile);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	QDataStream out(&file);
	out.setVersion(QDataStream::Qt_6_5);
	out << kMagic << kVersion << m_options.root << quint32(m_files.size());
	for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
		out << it.key() << it->language << it->size << it->modified << quint32(it->symbols.size());
		for (const Symbol &s : it->symbols) {
			out << s;
		}
		out << it->lines;
	}
	return file.commit();
}

bool ProjectIndex::loadCache()
{
	const Options options = this->options();
	if (options.cacheFile.isEmpty()) {
		return false;
	}
	QFile file(options.cacheFile);
	if (!file.open(QIODevice::ReadOnly)) {
		return false;
	}
	QDataStream in(&file);
	in.setVersion(QDataStream::Qt_6_5);
	quint32 magic = 0;
	quint32 version = 0;
	QString root;
	quint32 count = 0;
	in >> magic >> version >> root >> count;
	if (magic != kMagic || version != kVersion || root != options.root || count > quint32(options.maxFiles) * 2) {
		return false; // another format or project: rebuilt by the next scan
	}
	QHash<QString, FileEntry> files;
	for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
		QString path;
		FileEntry entry;
		quint32 symbols = 0;
		in >> path >> entry.language >> entry.size >> entry.modified >> symbols;
		if (symbols > 200000) {
			return false;
		}
		entry.symbols.reserve(int(symbols));
		for (quint32 k = 0; k < symbols; ++k) {
			Symbol s;
			in >> s;
			s.file = path;
			entry.symbols << s;
		}
		in >> entry.lines;
		if (!options.retrievalLines) {
			entry.lines.clear();
		}
		files.insert(path, std::move(entry));
	}
	if (in.status() != QDataStream::Ok) {
		return false;
	}
	QWriteLocker lock(&m_lock);
	m_files.clear();
	m_bytes = 0;
	for (auto it = files.begin(); it != files.end(); ++it) {
		putLocked(it.key(), std::move(it.value()));
	}
	return true;
}

} // namespace Completion
