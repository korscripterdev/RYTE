#pragma once

#include "lsp/LspClient.h"

#include <QMap>
#include <QTreeWidget>

class ProblemsPanel : public QTreeWidget
{
	Q_OBJECT

public:
	explicit ProblemsPanel(QWidget *parent = nullptr);
	void setDiagnostics(const QString &path, const QList<LspDiagnostic> &diagnostics);
	void setRoot(const QString &root) { m_root = root; }
	int errorCount() const;
	int warningCount() const;
	// Shows only problems whose message, source or file contains text (and only errors).
	void setFilter(const QString &text, bool errorsOnly);
	// Every problem shown, as "file:line:column: severity: message" lines.
	QString allProblemsText() const;

signals:
	void openLocation(const QString &path, int line, int column);
	void countsChanged(int errors, int warnings);
	void searchRequested(const QString &message); // "Search the Web for This Error"
	void compressRequested(const QString &path);  // the Compress button on an asset warning

private:
	void rebuild();
	bool m_rebuildQueued = false;

	QString m_root;
	QMap<QString, QList<LspDiagnostic>> m_diagnostics;
	QString m_filter;
	bool m_errorsOnly = false;
	bool isShown(const QString &path, const LspDiagnostic &d) const;
};
