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

signals:
	void openLocation(const QString &path, int line, int column);
	void countsChanged(int errors, int warnings);

private:
	void rebuild();

	QString m_root;
	QMap<QString, QList<LspDiagnostic>> m_diagnostics;
};
