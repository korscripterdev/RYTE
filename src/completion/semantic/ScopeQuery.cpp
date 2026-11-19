#include "completion/semantic/ScopeQuery.h"

#include <QSet>

namespace Completion {

ScopeQuery::ScopeQuery(const FileModel &model)
	: m_model(model)
{
}

QList<int> ScopeQuery::chain(int offset) const
{
	QList<int> out;
	for (int s = m_model.scopeAt(offset); s >= 0; s = m_model.scopes.at(s).parent) {
		out << s;
		if (out.size() > 256) {
			break; // malformed parent links never loop forever
		}
	}
	if (out.isEmpty() || out.last() != 0) {
		out << 0;
	}
	return out;
}

QString ScopeQuery::classAt(int offset) const
{
	for (int s : chain(offset)) {
		const Scope &scope = m_model.scopes.at(s);
		if (!scope.className.isEmpty()) {
			return scope.className;
		}
	}
	return QString();
}

int ScopeQuery::functionAt(int offset) const
{
	for (int s : chain(offset)) {
		if (m_model.scopes.at(s).kind == Scope::Function) {
			return s;
		}
	}
	return -1;
}

QList<ScopeQuery::Visible> ScopeQuery::visibleAt(int offset) const
{
	QList<Visible> out;
	const QList<int> scopes = chain(offset);
	QHash<int, int> distance;
	for (int i = 0; i < scopes.size(); ++i) {
		distance.insert(scopes.at(i), i);
	}
	const QString className = classAt(offset);
	QSet<QString> seen; // inner declarations shadow outer ones
	// Innermost first: walk symbols grouped by the scope distance.
	QList<QList<int>> byDistance(scopes.size());
	QList<int> members;
	for (int i = 0; i < m_model.symbols.size(); ++i) {
		const int scope = m_model.symbolScope.at(i);
		const auto d = distance.constFind(scope);
		const Symbol &sym = m_model.symbols.at(i);
		if (d != distance.cend()) {
			const Scope &owner = m_model.scopes.at(scope);
			const bool local = owner.kind == Scope::Function || owner.kind == Scope::Block;
			// Locals exist from their statement on; members and globals are visible everywhere.
			if (local && (sym.position > offset || (offset >= sym.position && offset < m_model.symbolEnd.value(i, -1)))) {
				continue;
			}
			byDistance[*d] << i;
		} else if (!className.isEmpty() && sym.container == className && sym.kind != SymbolKind::Parameter && sym.kind != SymbolKind::Variable) {
			members << i; // members declared elsewhere in the file ("void A::f() {}" bodies, other methods)
		}
	}
	for (int d = 0; d < byDistance.size(); ++d) {
		// Later declarations in the same scope are closer to the caret.
		const QList<int> &list = byDistance.at(d);
		for (int k = int(list.size()) - 1; k >= 0; --k) {
			const Symbol &sym = m_model.symbols.at(list.at(k));
			if (seen.contains(sym.name)) {
				continue;
			}
			seen.insert(sym.name);
			out << Visible { &sym, d };
		}
	}
	for (int i : members) {
		const Symbol &sym = m_model.symbols.at(i);
		if (!seen.contains(sym.name)) {
			seen.insert(sym.name);
			out << Visible { &sym, int(scopes.size()) };
		}
	}
	return out;
}

const Symbol *ScopeQuery::find(const QString &name, int offset) const
{
	for (const Visible &v : visibleAt(offset)) {
		if (v.symbol->name == name) {
			return v.symbol;
		}
	}
	return nullptr;
}

} // namespace Completion
