#pragma once

#include "completion/core/SymbolSource.h"
#include "completion/semantic/ScopeQuery.h"
#include "completion/syntax/LanguageRules.h"

#include <QSet>

#include <optional>

namespace Completion {

// Types of expressions at a place in a file: "items" → std::vector<Item>, "items[0].name" → string,
// "self.repo.find(x)" → the return type of find. Uses the file's declarations, then the project
// index, then a small table of standard library members. Unknown stays empty, never guessed.
class TypeResolver
{
public:
	TypeResolver(const LanguageRules &rules, const FileModel &model, const SymbolSource *project);

	// The type of an expression written in the code at offset.
	QString typeOf(const QString &expression, int offset) const;
	// A symbol's type with "@expr:" / "@elem:" markers resolved.
	QString typeOfSymbol(const Symbol &symbol, int offset) const;
	// Members of a type: fields, methods, properties (bases included), best known first.
	QList<Symbol> membersOf(const QString &type, int limit = 400) const;
	// The declaration of a type by name (file first, then project), for constructors and enums.
	std::optional<Symbol> typeDeclaration(const QString &name) const;
	// Base classes listed in a class declaration.
	QStringList basesOf(const Symbol &classSymbol) const;

	const ScopeQuery &scope() const { return m_scope; }

private:
	QString resolve(const QString &type, int offset, int depth) const;
	QString typeOfChain(const QString &expression, int offset, int depth) const;
	QString memberType(const QString &ownerType, const QString &member, bool call, int depth) const;
	void collectMembers(const QString &typeName, QList<Symbol> *out, QSet<QString> *seen, int depth, int limit) const;

	const LanguageRules &m_rules;
	const FileModel &m_model;
	const SymbolSource *m_project;
	ScopeQuery m_scope;
};

// Members of standard library types that need no project index (vector, string, list, dict, Array,
// Map, Vec, String, Option …). Types are written in the language's own style.
QList<Symbol> builtinMembers(const LanguageRules &rules, const QString &typeName);

} // namespace Completion
