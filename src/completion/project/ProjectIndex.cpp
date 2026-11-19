// Storage and lookups of the project index. Scanning is in IndexScanner.cpp, the disk cache in
// IndexCache.cpp.
#include "completion/project/ProjectIndex.h"
#include "completion/syntax/LanguageRules.h"

#include <QSet>

namespace Completion {

namespace {

QString groupOf(const QString &language)
{
	if (sameLanguageGroup(language, QStringLiteral("cpp"))) {
		return QStringLiteral("c-family");
	}
	if (sameLanguageGroup(language, QStringLiteral("typescript"))) {
		return QStringLiteral("script");
	}
	return language;
}

bool topLevel(const Symbol &s)
{
	return s.container.isEmpty() || isTypeKind(s.kind) || s.kind == SymbolKind::Namespace;
}

} // namespace

void ProjectIndex::setOptions(const Options &options)
{
	QWriteLocker lock(&m_lock);
	if (options.root != m_options.root) {
		m_files.clear();
		m_bytes = 0;
		m_stats = {};
		m_dirty = true;
	}
	m_options = options;
}

ProjectIndex::Options ProjectIndex::options() const
{
	QReadLocker lock(&m_lock);
	return m_options;
}

void ProjectIndex::clear()
{
	QWriteLocker lock(&m_lock);
	m_files.clear();
	m_bytes = 0;
	m_stats = {};
	m_dirty = true;
}

ProjectIndex::Stats ProjectIndex::stats() const
{
	QReadLocker lock(&m_lock);
	Stats s = m_stats;
	s.files = int(m_files.size());
	s.bytes = m_bytes;
	s.symbols = 0;
	s.lines = 0;
	for (const FileEntry &f : m_files) {
		s.symbols += int(f.symbols.size());
		s.lines += int(f.lines.size());
	}
	return s;
}

qint64 ProjectIndex::estimate(const FileEntry &entry)
{
	// QString payloads (2 bytes per character) plus container and object overhead.
	qint64 bytes = 96;
	for (const Symbol &s : entry.symbols) {
		bytes += 160 + 2 * (s.name.size() + s.type.size() + s.signature.size() + s.container.size() + s.doc.size() + s.file.size());
		for (const QString &p : s.params) {
			bytes += 24 + 2 * p.size();
		}
	}
	for (const QString &l : entry.lines) {
		bytes += 48 + 2 * l.size();
	}
	return bytes;
}

void ProjectIndex::putLocked(const QString &path, FileEntry entry)
{
	dropLocked(path);
	entry.bytes = estimate(entry);
	if (m_bytes + entry.bytes > m_options.memoryBudget) {
		// Over budget: keep the declarations, drop the retrieval lines; still too much → skip.
		entry.lines.clear();
		entry.bytes = estimate(entry);
		if (m_bytes + entry.bytes > m_options.memoryBudget) {
			m_stats.truncated = true;
			++m_stats.skipped;
			return;
		}
	}
	m_bytes += entry.bytes;
	m_files.insert(path, std::move(entry));
	m_dirty = true;
}

void ProjectIndex::dropLocked(const QString &path)
{
	const auto it = m_files.find(path);
	if (it != m_files.end()) {
		m_bytes -= it->bytes;
		m_files.erase(it);
		m_dirty = true;
	}
}

void ProjectIndex::removeFile(const QString &path)
{
	QWriteLocker lock(&m_lock);
	dropLocked(path);
}

void ProjectIndex::rebuildLocked() const
{
	m_byName.clear();
	m_byContainer.clear();
	m_byLowerName.clear();
	m_lines.clear();
	for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
		const QString group = groupOf(it->language);
		for (int i = 0; i < it->symbols.size(); ++i) {
			const Symbol &s = it->symbols.at(i);
			const Ref ref { it.key(), i };
			if (topLevel(s)) {
				m_byName[group + QLatin1Char('\n') + s.name] << ref;
				m_byLowerName[group + QLatin1Char('\n') + s.name.toLower()] << ref;
			}
			if (!s.container.isEmpty() && !isTypeKind(s.kind)) {
				m_byContainer[group + QLatin1Char('\n') + s.container] << ref;
				m_byName[group + QLatin1Char('\n') + s.container + QLatin1String("::") + s.name] << ref;
			}
		}
		QMap<QString, int> &lines = m_lines[group];
		for (const QString &l : it->lines) {
			++lines[l];
		}
	}
	m_dirty = false;
}

#define RYTE_INDEX_READ                    \
	{                                      \
		QWriteLocker write(&m_lock);       \
		if (m_dirty) {                     \
			rebuildLocked();               \
		}                                  \
	}                                      \
	QReadLocker lock(&m_lock);

QList<Symbol> ProjectIndex::lookup(const QString &languageId, const QString &name, int limit) const
{
	RYTE_INDEX_READ
	QList<Symbol> out;
	const auto it = m_byName.constFind(groupOf(languageId) + QLatin1Char('\n') + name);
	if (it == m_byName.cend()) {
		return out;
	}
	// Types and definitions with a body first: they carry members and documentation.
	QList<Symbol> rest;
	for (const Ref &r : *it) {
		const Symbol &s = m_files.value(r.file).symbols.value(r.index);
		(isTypeKind(s.kind) || !s.doc.isEmpty() ? out : rest) << s;
	}
	out += rest;
	return out.mid(0, limit);
}

QList<Symbol> ProjectIndex::members(const QString &languageId, const QString &typeName, int limit) const
{
	RYTE_INDEX_READ
	QList<Symbol> out;
	QHash<QString, int> seen;
	const auto it = m_byContainer.constFind(groupOf(languageId) + QLatin1Char('\n') + typeName);
	if (it == m_byContainer.cend()) {
		return out;
	}
	for (const Ref &r : *it) {
		const Symbol &s = m_files.value(r.file).symbols.value(r.index);
		// A method declared in a header and defined in a source file is one member; the
		// declaration with documentation wins.
		const auto known = seen.constFind(s.name);
		if (known != seen.cend()) {
			if (out.at(*known).doc.isEmpty() && !s.doc.isEmpty()) {
				out[*known] = s;
			}
			continue;
		}
		if (out.size() < limit) {
			seen.insert(s.name, int(out.size()));
			out << s;
		}
	}
	return out;
}

QList<Symbol> ProjectIndex::withPrefix(const QString &languageId, const QString &prefix, int limit) const
{
	RYTE_INDEX_READ
	QList<Symbol> out;
	if (prefix.isEmpty()) {
		return out;
	}
	const QString key = groupOf(languageId) + QLatin1Char('\n') + prefix.toLower();
	QSet<QString> seen;
	for (auto it = m_byLowerName.lowerBound(key); it != m_byLowerName.cend() && it.key().startsWith(key) && out.size() < limit; ++it) {
		for (const Ref &r : *it) {
			const Symbol &s = m_files.value(r.file).symbols.value(r.index);
			if (!seen.contains(s.name)) {
				seen.insert(s.name);
				out << s;
				break;
			}
		}
	}
	return out;
}

QStringList ProjectIndex::linesStartingWith(const QString &languageId, const QString &linePrefix, int limit) const
{
	RYTE_INDEX_READ
	QStringList out;
	const QString key = linePrefix.trimmed();
	if (key.size() < 3) {
		return out;
	}
	const auto group = m_lines.constFind(groupOf(languageId));
	if (group == m_lines.cend()) {
		return out;
	}
	// Most used first among the matches.
	QList<QPair<int, QString>> found;
	for (auto it = group->lowerBound(key); it != group->cend() && it.key().startsWith(key) && found.size() < 200; ++it) {
		if (it.key().size() > key.size()) {
			found << qMakePair(it.value(), it.key());
		}
	}
	std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	for (const auto &f : found) {
		if (out.size() >= limit) {
			break;
		}
		out << f.second;
	}
	return out;
}

#undef RYTE_INDEX_READ

} // namespace Completion
