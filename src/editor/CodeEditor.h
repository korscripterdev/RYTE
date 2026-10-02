#pragma once

#include "editor/Languages.h"
#include "lsp/LspClient.h"

#include <QHash>
#include <functional>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTimer>

class Minimap;

// Snapshot of the editor-related settings for this editor's language.
struct EditorOptions {
	int tabSize = 4;
	bool insertSpaces = true;
	bool autoIndent = true;
	QString autoCloseBrackets = QStringLiteral("always");
	QString autoCloseQuotes = QStringLiteral("always");
	bool overtype = true;
	bool deletePairs = true;
	bool surround = true;
	bool outdentBrace = true;
	bool smartBackspace = true;
	bool snippets = true;
	bool commentSpace = true;
	QString lineNumbers = QStringLiteral("on");
	QString lineHighlight = QStringLiteral("line");
	bool whitespace = false;
	bool controlChars = false;
	QList<int> rulers;
	bool indentGuides = true;
	bool activeGuide = true;
	bool glyphMargin = true;
	bool folding = true;
	QString foldControls = QStringLiteral("mouseover");
	bool foldByIndentation = false;
	bool matchBrackets = true;
	bool emmet = true;
	bool occurrences = true;
	bool selectionHighlight = true;
	QString wordWrap = QStringLiteral("off");
	int wrapColumn = 80;
	int paddingTop = 4;
	bool diagUnderline = true;
	bool diagGutter = true;
	bool gitDecorations = true;
	QString cursorStyle = QStringLiteral("line");
	int cursorWidth = 2;
	QString blinking = QStringLiteral("smooth");
	int blinkInterval = 530;
	int surroundingLines = 0;
	bool cursorModifierAlt = true;
	bool mergeCursors = true;
	bool columnSelection = true;
	bool emptySelectionClipboard = true;
	bool selectionClipboard = false;
	bool doubleClickWord = true;
	bool quickSuggestions = true;
	int suggestDelay = 10;
	int suggestMinChars = 2;
	bool triggerCharacters = true;
	bool acceptOnEnter = true;
	bool suggestIcons = true;
	QString snippetSuggestions = QStringLiteral("top");
	bool wordBased = true;
	bool parameterHints = true;
	bool hover = true;
	bool ctrlClickDefinition = true;
	bool minimap = true;
	double wheelSensitivity = 1.0;
	double fastScroll = 5.0;
	bool wheelZoom = true;
	bool debugHover = true;
};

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
	void setLineAnnotations(const QHash<int, QString> &annotations); // shown after the cursor line (git blame)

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
	void formatDocument(std::function<void()> done);
	const EditorOptions &options() const { return m_opt; }
	void goToDefinition();
	enum class Navigation { Definition, Declaration, TypeDefinition, Implementation };
	void goTo(Navigation kind);
	void findReferences();
	void renameSymbol();
	void showCodeActions();
	void applyEdits(QList<LspTextEdit> edits);
	enum Transform { Upper, Lower, Title, Snake, Camel, Kebab, Pascal };
	void transformSelection(int mode); // Transform
	void sortLines();
	// Line and selection commands (CodeEditorCommands.cpp).
	void sortLinesDescending();
	void reverseLines();
	void deleteDuplicateLines();
	void joinLines();
	void trimTrailingWhitespace();
	void convertIndentation(bool toTabs);
	void selectLine();                 // Ctrl+L, again to extend
	void insertLine(bool above);       // Ctrl+Enter / Ctrl+Shift+Enter
	void expandSelection();            // Shift+Alt+Right
	void shrinkSelection();            // Shift+Alt+Left
	void jumpToBracket(bool select);   // Ctrl+Shift+Backslash
	void copyLines(bool up);           // Shift+Alt+Up / Down
	bool expandEmmet();                // HTML/CSS abbreviation before the caret
	// Merge conflicts (CodeEditorConflicts.cpp).
	enum ConflictMode { AcceptCurrent, AcceptIncoming, AcceptBoth };
	int conflictCount() const { return int(m_conflicts.size()); }
	void resolveConflict(int index, int mode);
	void resolveAllConflicts(int mode);
	void goToConflict(int direction);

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
	// Backgrounds painted under the text (diff editor): whole lines and character ranges.
	struct RangeMark
	{
		int position;
		int length;
		QColor color;
	};
	void setDecorations(const QHash<int, QColor> &lines, const QList<RangeMark> &ranges);
	// Sticky scroll: the lines that open the scopes around the top of the view.
	void paintStickyScroll(QWidget *widget, QPaintEvent *event);
	void stickyScrollClicked(int y);
	void updateStickyScroll();
	void paintGutter(QPaintEvent *event);
	void gutterClicked(const QPoint &pos);
	void setMinimapVisible(bool visible);

	// Debugging
	void setBreakpointLines(const QList<int> &lines); // does not emit breakpointsEdited
	QList<int> breakpointLines() const;
	void toggleBreakpointAtCursor();
	void setExecutionLine(int line); // -1 clears

signals:
	void replRequested(); // Shift+Enter in a Python file
	void conflictsChanged(int count);
	void compareConflictRequested(const QString &current, const QString &incoming);
	void openAsImageRequested(const QString &path);
	void searchWebRequested(const QString &text);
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
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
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
	// Lines touched by the selection (or the whole document); fn edits them as a list.
	void editSelectedLines(const std::function<QStringList(const QStringList &)> &fn, bool wholeDocumentWithoutSelection);
	bool enclosingBrackets(int start, int end, int *open, int *close) const;
	QList<QTextBlock> stickyHeaders(int y) const;
	QWidget *m_sticky = nullptr;
	QHash<int, QString> m_annotations;
	struct Conflict
	{
		int start = -1;
		int base = -1;
		int middle = -1;
		int end = -1;
	};
	struct ConflictLink
	{
		QRect rect;
		int conflict;
		int action; // ConflictMode, or 3 for Compare Changes
	};
	void scanConflicts();
	QString conflictPart(int index, bool incoming) const;
	void paintConflictBackgrounds(QPainter &p, const QRect &area);
	void paintConflictActions(QPainter &p);
	bool conflictLinkClicked(const QPoint &pos);
	QList<Conflict> m_conflicts;
	QList<ConflictLink> m_conflictLinks;
	QTimer m_conflictTimer;
	QHash<int, QColor> m_lineMarks;
	QList<RangeMark> m_rangeMarks;
	QList<QTextBlock> m_stickyBlocks;
	bool m_stickyEnabled = true;
	int m_stickyMax = 5;
	QList<QPair<int, int>> m_selectionHistory; // selections before each expandSelection step
	QPair<int, int> m_expandedSelection { -1, -1 };
	void updateColumnSelection(const QPoint &pos);
	void keepSurroundingLines();
	int wrapMargin() const;
	void scheduleSettings();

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
	EditorOptions m_opt;
	QTimer m_suggestTimer;
	bool m_columnSelecting = false;
	int m_columnAnchorLine = 0;
	int m_columnAnchorX = 0;
	bool m_settingsQueued = false;
	int m_executionLine = -1;
	int m_breakpointCount = 0;
};
