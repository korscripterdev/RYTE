#include "core/Diagnostics.h"

#include "lsp/LanguageServers.h"

#include <QDir>

Diagnostics &Diagnostics::instance()
{
	static Diagnostics diagnostics;
	return diagnostics;
}

Diagnostics::Diagnostics()
{
	connect(&LanguageServers::instance(), &LanguageServers::diagnosticsChanged, this,
		[this](const QString &path, const QList<LspDiagnostic> &list) { set(QStringLiteral("lsp"), path, list); });
}

QString Diagnostics::key(const QString &path)
{
	const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
	return clean.toLower();
#else
	return clean;
#endif
}

void Diagnostics::set(const QString &owner, const QString &path, const QList<LspDiagnostic> &diagnostics)
{
	const QString k = key(path);
	Entry &entry = m_entries[k];
	if (entry.path.isEmpty()) {
		entry.path = QDir::cleanPath(QDir::fromNativeSeparators(path));
	}
	if (diagnostics.isEmpty()) {
		if (entry.byOwner.remove(owner) == 0 && !entry.byOwner.isEmpty()) {
			return;
		}
	} else {
		entry.byOwner.insert(owner, diagnostics);
	}
	const QList<LspDiagnostic> merged = forPath(path);
	const QString shownPath = entry.path;
	if (entry.byOwner.isEmpty()) {
		m_entries.remove(k);
	}
	emit changed(shownPath, merged);
}

void Diagnostics::clearOwner(const QString &owner)
{
	QStringList touched;
	for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
		if (it->byOwner.contains(owner)) {
			touched << it->path;
		}
	}
	for (const QString &path : std::as_const(touched)) {
		set(owner, path, {});
	}
}

QList<LspDiagnostic> Diagnostics::forPath(const QString &path) const
{
	QList<LspDiagnostic> merged;
	const auto it = m_entries.constFind(key(path));
	if (it == m_entries.constEnd()) {
		return merged;
	}
	for (auto o = it->byOwner.constBegin(); o != it->byOwner.constEnd(); ++o) {
		merged += o.value();
	}
	return merged;
}

QStringList Diagnostics::paths() const
{
	QStringList out;
	for (const Entry &e : m_entries) {
		out << e.path;
	}
	return out;
}
