#pragma once

#include "editor/Languages.h"
#include "lsp/LspClient.h"

#include <QHash>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTimer>

class Minimap;
class QCompleter;
class QStandardItemModel;
class QVariantAnimation;
class CodeHighlighter;

class CodeEditor : public QPlainTextEdit
{
	Q_OBJECT

public:
	explicit CodeEditor(QWidget *parent = nullptr);
	~CodeEditor() override;

	void setFilePath(const QString &path) { m_filePath = path; }
	QString filePath() const { return m_filePath; }

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }

	// Split view: show another editor's document (text, undo stack and highlighting are shared).
	void shareDocumentWith(CodeEditor *other);
	bool isDocumentShared() const { return m_sharedDocument; }

	void setLspClient(LspClient *client, bool announce = true);
	LspClient *lspClient() const { return m_lsp; }
	void setDiagnostics(const QList<LspDiagnostic> &diagnostics);
	const QList<LspDiagnostic> &diagnostics() const { return m_diagnostics; }
	void setLineChanges(const QHash<int, QChar> &changes); // git gutter: line -> A/M/D

	void setFindHighlights(const QString &term, bool caseSensitive, bool regex);
	void applyTheme();
	void applySettings();

	void goToLine(int line, int column = 0);
	void toggleLineComment();
	void toggleBlockComment();
	void duplicateLines();
	void moveLines(int direction);
	void deleteLines();
	void indentSelection(bool unindent);
	void triggerCompletion(bool explicitRequest);
	void formatDocument();
	void goToDefinition();
	void findReferences();
	void renameSymbol();
	void showCodeActions();
	void applyEdits(QList<LspTextEdit> edits);
	void transformSelection(int mode); // 0 upper, 1 lower, 2 title
	void sortLines();

	// Multi-cursor
	void addCursorVertical(int direction);
	void addNextOccurrence();
	void selectAllOccurrences();
	void clearExtraCursors();
	int cursorCount() const { return int(m_extraCursors.size()) + 1; }

	// Folding
	bool isFoldable(const QTextBlock &block) const;
	void toggleFold(const QTextBlock &block);
	void foldAll();
	void unfoldAll();
	void foldAtCursor(bool fold);

	int gutterWidth() const;
	void paintGutter(QPaintEvent *event);
	void gutterClicked(const QPoint &pos);
	void setMinimapVisible(bool visible);

	// Debugging
	void setBreakpointLines(const QList<int> &lines); // does not emit breakpointsEdited
	QList<int> breakpointLines() const;
	void toggleBreakpointAtCursor();
	void setExecutionLine(int line); // -1 clears

signals:
	void definitionRequested(const QString &path, int line, int column);
	void referencesFound(const QString &symbol, const QList<LspLocation> &locations);
	void workspaceEditReady(const LspWorkspaceEdit &edit);
	void cursorInfoChanged(int line, int column, int selected, int cursors);
	void statusMessage(const QString &message);
	void breakpointsEdited(const QList<int> &lines);

protected:
	void resizeEvent(QResizeEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void updateGutterWidth();
	void updateGutter(const QRect &rect, int dy);
	void updateExtraSelections();
	void onCursorMoved();
	void insertCompletion(const QModelIndex &index);
	void showCompletions(const QList<LspCompletionItem> &items, const QString &prefix, bool explicitRequest);
	void insertSnippet(const QString &body, int prefixLength);
	void requestSignatureHelp();
	QString wordPrefix() const;
	QString wordUnderCursor(QTextCursor *range = nullptr) const;
	QString indentUnit() const;
	QString lineIndent(const QTextBlock &block) const;
	bool handleAutoClose(QKeyEvent *event);
	bool handleNewline();
	bool handleMultiCursorKey(QKeyEvent *event);
	void showHover();
	int positionFor(int line, int character) const;
	QTextBlock foldEnd(const QTextBlock &block) const;
	void setFolded(const QTextBlock &block, bool folded);
	bool isFolded(const QTextBlock &block) const;
	void relayoutAfterFold(const QTextBlock &from);
	void syncLsp();

	// Caret animation
	void moveCaret(bool animate);
	void restartBlink();

	QWidget *m_gutter = nullptr;
	Minimap *m_minimap = nullptr;
	CodeHighlighter *m_highlighter = nullptr;
	const LanguageDef *m_lang = nullptr;
	QString m_filePath;
	bool m_sharedDocument = false;

	QPointer<LspClient> m_lsp;
	QTimer m_changeTimer;
	QList<LspDiagnostic> m_diagnostics;
	QList<QTextEdit::ExtraSelection> m_findSelections;
	QHash<int, QChar> m_lineChanges;
	QList<QTextCursor> m_extraCursors;

	QCompleter *m_completer = nullptr;
	QStandardItemModel *m_completionModel = nullptr;
	int m_completionRequest = 0;
	int m_signatureDepth = 0;

	QVariantAnimation *m_caretAnimation = nullptr;
	QVariantAnimation *m_caretFade = nullptr;
	QRectF m_caretRect;
	qreal m_caretOpacity = 1.0;
	bool m_caretOn = true;
	QTimer m_blinkTimer;

	QVariantAnimation *m_scrollAnimation = nullptr;
	int m_scrollTarget = 0;

	QTimer m_hoverTimer;
	QPoint m_hoverPos;

	int m_tabSize = 4;
	bool m_insertSpaces = true;
	bool m_autoClose = true;
	bool m_indentGuides = true;
	bool m_minimapEnabled = true;
	bool m_wordHighlight = true;
	int m_executionLine = -1;
	int m_breakpointCount = 0;
};
