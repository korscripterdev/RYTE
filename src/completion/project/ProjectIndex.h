#pragma once

#include "completion/core/Cancellation.h"
#include "completion/core/SymbolSource.h"

#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QReadWriteLock>

namespace Completion {

// Declarations of every source file in the project, so names declared in other files complete
// and resolve. Built in the background, file by file; files whose size and time did not change are
// kept, and the whole index is cached on disk between sessions. Only declarations visible from
// other files are kept (types, functions, members, globals), never locals.
class ProjectIndex : public SymbolSource
{
public:
	struct Options {
		QString root;
		QStringList excludes;		   // glob patterns matched against relative paths and folder names
		int maxFiles = 20000;
		qint64 maxFileBytes = 1 << 20; // larger files are skipped (generated / minified)
		qint64 memoryBudget = 48ll << 20; // bytes of symbols and lines kept in memory
		QString cacheFile;			   // empty: no disk cache
		bool retrievalLines = true;	   // keep code lines for retrieval of similar code
	};

	struct Stats {
		int files = 0;
		int symbols = 0;
		int lines = 0;
		qint64 bytes = 0;
		int skipped = 0;		 // excluded by size, binary content or the file limit
		bool truncated = false;	 // the memory budget or the file limit stopped indexing
		qint64 lastScanMs = 0;
	};

	ProjectIndex() = default;

	void setOptions(const Options &options);
	Options options() const;

	// Walks the project and (re)indexes changed files. Safe to call from a worker thread; returns
	// early when cancelled. Returns the number of files that were (re)parsed.
	int scan(const Cancellation &cancel);
	// Re-indexes one file from its current text (on save, or an open document's edits).
	void updateFile(const QString &path, const QString &text);
	void removeFile(const QString &path);
	void clear();
	bool loadCache();
	bool saveCache() const;
	Stats stats() const;

	// SymbolSource
	QList<Symbol> lookup(const QString &languageId, const QString &name, int limit = 8) const override;
	QList<Symbol> members(const QString &languageId, const QString &typeName, int limit = 400) const override;
	QList<Symbol> withPrefix(const QString &languageId, const QString &prefix, int limit = 60) const override;
	QStringList linesStartingWith(const QString &languageId, const QString &linePrefix, int limit = 8) const override;

	// Whether a path (relative to the root) is excluded by the options.
	bool excluded(const QString &relativePath, bool isDirectory) const;

private:
	struct FileEntry {
		QString language;
		qint64 size = 0;
		qint64 modified = 0; // ms since epoch
		QList<Symbol> symbols;
		QStringList lines;	 // distinct code lines for retrieval (trimmed)
		qint64 bytes = 0;
	};
	FileEntry parseFile(const QString &path, const QString &language, const QString &text) const;
	void putLocked(const QString &path, FileEntry entry);
	void dropLocked(const QString &path);
	void rebuildLocked() const;
	static qint64 estimate(const FileEntry &entry);

	mutable QReadWriteLock m_lock;
	Options m_options;
	QHash<QString, FileEntry> m_files; // by absolute path
	Stats m_stats;
	// Lookup tables, rebuilt lazily after changes.
	mutable bool m_dirty = true;
	struct Ref {
		QString file;
		int index = 0;
	};
	mutable QHash<QString, QList<Ref>> m_byName;	   // exact names
	mutable QHash<QString, QList<Ref>> m_byContainer;  // members by class name
	mutable QMap<QString, QList<Ref>> m_byLowerName;   // prefix search (top-level only)
	mutable QHash<QString, QMap<QString, int>> m_lines; // language group → line → files using it
	qint64 m_bytes = 0;
};

} // namespace Completion
