#pragma once

#include "lsp/LspClient.h"

#include <QHash>
#include <QObject>

// Problems from every source, by file: language servers ("lsp") and task
// output read by problem matchers ("task:<owner>"). The Problems panel,
// editors and file decorations show the merged list.
class Diagnostics : public QObject
{
	Q_OBJECT

public:
	static Diagnostics &instance();

	void set(const QString &owner, const QString &path, const QList<LspDiagnostic> &diagnostics);
	// Removes everything an owner reported (before a task runs again).
	void clearOwner(const QString &owner);
	QList<LspDiagnostic> forPath(const QString &path) const;
	QStringList paths() const;

signals:
	void changed(const QString &path, const QList<LspDiagnostic> &merged);

private:
	Diagnostics();
	static QString key(const QString &path);

	struct Entry {
		QString path;
		QHash<QString, QList<LspDiagnostic>> byOwner;
	};
	QHash<QString, Entry> m_entries;
};
