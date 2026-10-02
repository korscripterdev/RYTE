#pragma once

#include "core/EditorConfig.h"
#include "editor/EditorTab.h"
#include "lsp/LspClient.h"

#include <QFileSystemWatcher>
#include <QTimer>

class CodeEditor;
class FindBar;
class QHBoxLayout;
class QWidget;

class CodeEditorTab : public EditorTab
{
	Q_OBJECT

public:
	explicit CodeEditorTab(const QString &filePath, QWidget *parent = nullptr);
	// Read-only virtual document (e.g. a git diff).
	CodeEditorTab(const QString &title, const QString &content, const QString &languageId, QWidget *parent = nullptr);
	// Second view of the same document (split editor).
	CodeEditorTab(CodeEditorTab *source, QWidget *parent);

	static CodeEditorTab *untitled(const QString &title, QWidget *parent = nullptr);
	bool isUntitled() const { return m_path.isEmpty() && !isReadOnlyView(); }
	bool isReadOnlyView() const;

	CodeEditor *editor() const { return m_editor; }
	// Line endings and encoding (status bar pickers).
	bool isCrlf() const { return m_crlf; }
	void setLineEnding(bool crlf);
	QString encoding() const { return m_encoding; }
	bool reopenWithEncoding(const QString &encoding);
	bool saveWithEncoding(const QString &encoding);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file-code"); }
	bool isModified() const override;
	bool save() override;
	bool saveWithoutFormatting();
	bool saveAs(const QString &path) override;
	void reload() override;

	void showFind(bool replace);
	const QList<LspSymbol> &symbols() const { return m_symbols; }
	void refreshSymbols();
	void refreshGitGutter();
	static bool samePath(const QString &a, const QString &b);

signals:
	void fileDeleted();
	void symbolsChanged();
	void breadcrumbFileClicked(const QString &path);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void setupEditor();
	void wireBreakpoints();
	void attachLanguageServer();
	bool load();
	void positionFindBar();
	void updateBreadcrumbs();
	QList<LspSymbol> fallbackSymbols() const;

	CodeEditor *m_editor = nullptr;
	FindBar *m_findBar = nullptr;
	QWidget *m_breadcrumbs = nullptr;
	QHBoxLayout *m_crumbLayout = nullptr;
	QString m_path;
	QString m_virtualTitle;
	bool m_crlf = false;
	QString m_encoding = QStringLiteral("utf8"); // TextCodec id
	EditorConfig::Properties m_editorConfig;      // .editorconfig rules for this file
	QString m_forcedEncoding;                     // set by reopenWithEncoding for the next load
	bool m_saving = false;
	bool m_formatPass = false;
	bool m_tooLarge = false;
	QFileSystemWatcher m_watcher;
	QList<LspSymbol> m_symbols;
	QTimer m_symbolTimer;
	QTimer m_gitTimer;
	QString m_lastCrumbSymbol;
};
