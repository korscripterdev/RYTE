#include "completion/runtime/Sources.h"

#include <QSet>

namespace Completion {

OutlineSource::OutlineSource(std::shared_ptr<const FileModel> model, QString filePath)
	: m_model(std::move(model))
	, m_file(std::move(filePath))
{
}

QList<Symbol> OutlineSource::lookup(const QString &languageId, const QString &name, int limit) const
{
	Q_UNUSED(languageId)
	QList<Symbol> out;
	for (const Symbol &s : m_model->symbols) {
		if (s.name == name && (s.container.isEmpty() || isTypeKind(s.kind)) && out.size() < limit) {
			out << s;
		}
	}
	return out;
}

QList<Symbol> OutlineSource::members(const QString &languageId, const QString &typeName, int limit) const
{
	Q_UNUSED(languageId)
	QList<Symbol> out;
	for (const Symbol *s : m_model->membersOf(typeName)) {
		if (out.size() >= limit) {
			break;
		}
		Symbol m = *s;
		m.file = m_file;
		out << m;
	}
	return out;
}

QList<Symbol> OutlineSource::withPrefix(const QString &languageId, const QString &prefix, int limit) const
{
	Q_UNUSED(languageId)
	QList<Symbol> out;
	QSet<QString> seen;
	for (const Symbol &s : m_model->symbols) {
		if (out.size() >= limit) {
			break;
		}
		if ((s.container.isEmpty() || isTypeKind(s.kind)) && s.name.startsWith(prefix, Qt::CaseInsensitive) && !seen.contains(s.name)) {
			seen.insert(s.name);
			Symbol m = s;
			m.file = m_file;
			out << m;
		}
	}
	return out;
}

ChainedSource::ChainedSource(const SymbolSource *first, const SymbolSource *second)
	: m_first(first)
	, m_second(second)
{
}

QList<Symbol> ChainedSource::lookup(const QString &languageId, const QString &name, int limit) const
{
	QList<Symbol> out = m_first ? m_first->lookup(languageId, name, limit) : QList<Symbol>();
	if (out.size() < limit && m_second) {
		out += m_second->lookup(languageId, name, limit - int(out.size()));
	}
	return out;
}

QList<Symbol> ChainedSource::members(const QString &languageId, const QString &typeName, int limit) const
{
	QList<Symbol> out = m_first ? m_first->members(languageId, typeName, limit) : QList<Symbol>();
	if (m_second && out.size() < limit) {
		QSet<QString> seen;
		for (const Symbol &s : out) {
			seen.insert(s.name);
		}
		for (const Symbol &s : m_second->members(languageId, typeName, limit)) {
			if (!seen.contains(s.name) && out.size() < limit) {
				out << s;
			}
		}
	}
	return out;
}

QList<Symbol> ChainedSource::withPrefix(const QString &languageId, const QString &prefix, int limit) const
{
	QList<Symbol> out = m_first ? m_first->withPrefix(languageId, prefix, limit) : QList<Symbol>();
	if (out.size() < limit && m_second) {
		out += m_second->withPrefix(languageId, prefix, limit - int(out.size()));
	}
	return out;
}

QStringList ChainedSource::linesStartingWith(const QString &languageId, const QString &linePrefix, int limit) const
{
	QStringList out = m_first ? m_first->linesStartingWith(languageId, linePrefix, limit) : QStringList();
	if (out.size() < limit && m_second) {
		out += m_second->linesStartingWith(languageId, linePrefix, limit - int(out.size()));
	}
	return out;
}

FileModel outlineOf(const FileModel &model)
{
	FileModel out;
	out.scopes << model.scopes.value(0);
	out.imports = model.imports;
	for (int i = 0; i < model.symbols.size(); ++i) {
		const Scope &scope = model.scopes.at(model.symbolScope.at(i));
		const Symbol &s = model.symbols.at(i);
		if (scope.kind == Scope::Function || scope.kind == Scope::Block || s.kind == SymbolKind::Parameter) {
			continue;
		}
		Symbol kept = s;
		if (kept.type.startsWith(QLatin1Char('@'))) {
			kept.type.clear();
		}
		out.symbols << kept;
		out.symbolScope << 0;
		out.symbolEnd << s.position;
	}
	return out;
}

qint64 estimateBytes(const FileModel &model)
{
	qint64 bytes = 256 + 96 * model.scopes.size();
	for (const Symbol &s : model.symbols) {
		bytes += 160 + 2 * (s.name.size() + s.type.size() + s.signature.size() + s.container.size() + s.doc.size());
	}
	return bytes;
}

} // namespace Completion
