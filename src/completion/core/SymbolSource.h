#pragma once

#include "completion/core/Types.h"

namespace Completion {

// Symbols declared outside the current file (the project index, tests' fakes). Implementations are
// thread-safe: lookups run on completion worker threads.
class SymbolSource
{
public:
	virtual ~SymbolSource() = default;
	// Declarations named exactly `name` (classes, functions, globals), best first.
	virtual QList<Symbol> lookup(const QString &languageId, const QString &name, int limit = 8) const = 0;
	// Members of a class / struct / interface (fields, methods, enum members).
	virtual QList<Symbol> members(const QString &languageId, const QString &typeName, int limit = 400) const = 0;
	// Top-level names starting with `prefix` (case-insensitive), at most `limit`.
	virtual QList<Symbol> withPrefix(const QString &languageId, const QString &prefix, int limit = 60) const = 0;
	// Lines of project code starting with `linePrefix` (trimmed), for retrieval of similar code.
	virtual QStringList linesStartingWith(const QString &languageId, const QString &linePrefix, int limit = 8) const
	{
		Q_UNUSED(languageId)
		Q_UNUSED(linePrefix)
		Q_UNUSED(limit)
		return {};
	}
};

} // namespace Completion
