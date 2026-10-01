#pragma once

#include "editor/EditorTab.h"

class QCheckBox;

// Shown in the tab for files that can be opened two ways (SVG: image or code),
// in the same style as BinaryNotice instead of a modal dialog.
class OpenAsNotice : public EditorTab
{
	Q_OBJECT

public:
	explicit OpenAsNotice(const QString &filePath, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }

	bool rememberChoice() const;

signals:
	void openAsImageRequested(const QString &path);
	void openAsCodeRequested(const QString &path);

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	QString m_path;
	QCheckBox *m_remember;
};
