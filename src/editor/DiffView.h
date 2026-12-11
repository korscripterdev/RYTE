#pragma once

#include "core/Diff.h"
#include "editor/EditorTab.h"

#include <QPointer>
#include <QTimer>

class CodeEditor;
class QLabel;
class QToolButton;

// Side-by-side diff editor: the original on the left (read-only), the changed
// version on the right. With a live editor the right side is that editor's
// document, so edits made here go to the file and the diff follows them.
class DiffView : public EditorTab
{
	Q_OBJECT

public:
	struct Side
	{
		QString label; // shown in the header, e.g. "main.cpp (HEAD)"
		QString text;
	};

	DiffView(const QString &title, const Side &left, const Side &right, const QString &languagePath, CodeEditor *liveRight = nullptr,
		QWidget *parent = nullptr);

	QString title() const override { return m_title; }
	QString iconName() const override { return QStringLiteral("split"); }
	QString comparedFile() const { return m_languagePath; }

	void nextChange();
	void previousChange();
	// Puts the left side's lines back in place of the change at the cursor (live right side only; undoable).
	void revertChange();

signals:
	void openFileRequested(const QString &path);

private:
	void recompute();
	void syncScroll(bool fromLeft);
	void showChange(int index);

	QString m_title;
	QString m_languagePath;
	CodeEditor *m_left;
	CodeEditor *m_right;
	QLabel *m_stats;
	QList<Diff::Hunk> m_hunks;
	int m_current = -1;
	bool m_syncing = false;
	QTimer m_recompute;
};
