#pragma once

#include "lsp/LspClient.h"

#include <QTreeWidget>

class ReferencesPanel : public QTreeWidget
{
	Q_OBJECT

public:
	explicit ReferencesPanel(QWidget *parent = nullptr);
	void setRoot(const QString &root) { m_root = root; }
	void showReferences(const QString &symbol, const QList<LspLocation> &locations);

signals:
	void openLocation(const QString &path, int line, int column);

private:
	QString m_root;
};
