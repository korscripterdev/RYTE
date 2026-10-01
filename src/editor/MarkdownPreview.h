#pragma once

#include "editor/EditorTab.h"

#include <QPointer>
#include <QTimer>

class CodeEditorTab;
class ReadableBrowser;

// Live preview of a Markdown document that follows edits in its source tab.
class MarkdownPreview : public EditorTab
{
	Q_OBJECT

public:
	MarkdownPreview(CodeEditorTab *source, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("eye"); }
	CodeEditorTab *source() const { return m_source; }

private:
	void render();

	QPointer<CodeEditorTab> m_source;
	ReadableBrowser *m_view;
	QTimer m_timer;
};
