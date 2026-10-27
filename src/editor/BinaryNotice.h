#pragma once

#include "editor/EditorTab.h"

// Shown instead of the text editor for files that look binary, like VS Code's
// "The file is not displayed in the text editor…" page.
class BinaryNotice : public EditorTab
{
	Q_OBJECT

public:
	explicit BinaryNotice(const QString &filePath, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file"); }

signals:
	void openAnywayRequested(const QString &path);
	void openHexRequested(const QString &path);

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	QString m_path;
};
