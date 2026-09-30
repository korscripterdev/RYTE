#pragma once

#include "editor/EditorTab.h"

#include <QFileSystemWatcher>

class CodeEditor;
class FindBar;

class CodeEditorTab : public EditorTab
{
	Q_OBJECT

public:
	explicit CodeEditorTab(const QString &filePath, QWidget *parent = nullptr);
	// Read-only virtual document (e.g. a git diff).
	CodeEditorTab(const QString &title, const QString &content, const QString &languageId, QWidget *parent = nullptr);

	static CodeEditorTab *untitled(const QString &title, QWidget *parent = nullptr);
	bool isUntitled() const { return m_path.isEmpty() && !isReadOnlyView(); }
	bool isReadOnlyView() const;

	CodeEditor *editor() const { return m_editor; }
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file-code"); }
	bool isModified() const override;
	bool save() override;
	bool saveAs(const QString &path) override;
	void reload() override;

	void showFind(bool replace);
	static bool samePath(const QString &a, const QString &b);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void setupEditor();
	void attachLanguageServer();
	bool load();
	void positionFindBar();

	CodeEditor *m_editor = nullptr;
	FindBar *m_findBar = nullptr;
	QString m_path;
	QString m_virtualTitle;
	bool m_crlf = false;
	bool m_bom = false;
	bool m_saving = false;
	QFileSystemWatcher m_watcher;
};
