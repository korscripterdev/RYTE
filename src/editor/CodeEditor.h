#pragma once

#include "completion/core/Types.h"
#include "editor/InlineCompletion.h"
#include "editor/Languages.h"
#include "editor/SuggestWidget.h"
#include "editor/TextTools.h"
#include "lsp/LspClient.h"

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QTextCursor>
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
	bool colorDecorators = true;
	bool trailingWhitespace = false;
	bool highlightTodo = true;
	bool rainbowGuides = false;
	bool typewriter = false;
	bool autoCloseTags = true;
	bool linkedEditing = true;
};

class QCompleter;
class QMenu;
class QStandardItemModel;
class QVariantAnimation;
class CodeHighlighter;

class CodeEditor : public QPlainTextEdit
{
	Q_OBJECT

public:
	// Mosaic: covers code on screen (for screenshots, streams and screen sharing) until it is removed.
	// The covered text stays in the file and can be edited; the mosaic follows edits.
	void toggleMosaic(); // the selection gets a mosaic, or loses it where it already has one
	void clearMosaics();
	bool hasMosaicAt(int position) const;
	int mosaicCount() const { return int(m_mosaics.size()); }
	// What must stay hidden in pictures of the code: mosaics and masked secrets, as [start, end) positions.
	QList<QPair<int, int>> hiddenRanges() const;
	explicit CodeEditor(QWidget *parent = nullptr);
	~CodeEditor() override;

	void setFilePath(const QString &path) { m_filePath = path; }
	QString filePath() const { return m_filePath; }

	// Markdown files: links image files (copied into the asset folder) at the cursor.
	// Returns false when this isn't a saved Markdown file or nothing could be linked.
	bool insertImageLinks(const QStringList &images);

	// Navigation helpers (CodeEditorNavigation.cpp).
	void markSessionStart();            // lines changed after this get the "edited" mark
	bool isSessionEdited(const QTextBlock &block) const;
	void goToWordOccurrence(int direction); // next / previous use of the word under the cursor
	void showProblemPeek(const LspDiagnostic &diagnostic); // the message under the line (F8)
	void hideProblemPeek();
	int stickyBlockEnd(const QTextBlock &header) const;

	// Convenience edits (CodeEditorConvenience.cpp).
	bool isComposing() const; // an input method is composing a character
	void toggleLineEnding(QChar ch); // Ctrl+; puts or takes away a ';' at the end of each line
	void toggleTrailingCommas();
	void reindentSelection();     // to the indentation of the code around it
	void copyWithoutIndentation();
	void replaceAllText(const QString &text); // one undoable edit
	struct UndoStep
	{
		qint64 time = 0; // ms since epoch
		int line = 0;
		QString text;    // what changed (shortened)
	};
	QList<UndoStep> undoSteps() const { return m_undoSteps; }
	int undoPosition() const; // steps that can be undone now
	void goToUndoStep(int steps); // undo or redo until that many steps are undoable
	// Rich text (HTML with the syntax colors) of a range, for the clipboard.
	QString htmlForRange(int start, int end) const;

	void setLanguage(const LanguageDef &language);
	const LanguageDef &language() const { return *m_lang; }
	CodeHighlighter *highlighter() const { return m_highlighter; }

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
	bool isSuggestOpen() const;
	void dismissSuggest();
	// Inline suggestions (ghost text): Alt+\\ asks, Tab accepts, Ctrl+Right accepts a word, Alt+] / Alt+[ cycle.
	void triggerInlineSuggestion();
	void cycleInlineSuggestion(int direction);
	void acceptGhost(int mode); // 0 all, 1 next word, 2 next line
	bool ghostVisible() const;
	void clearGhost();
	// Every editor (for word suggestions and the inline suggestion model).
	static QList<CodeEditor *> openEditors();

	// Utilities (CodeEditorTools.cpp).
	void applyTextTool(const TextTools::Tool &tool, TextTools::Context &ctx);
	void toggleBookmark();
	void goToBookmark(int direction);
	void clearBookmarks();
	QList<int> bookmarkLines() const;
	void incrementNumber(double delta);
	void addCursorsToLineEnds();
	void removeLastCursor();
	void selectWord();
	void selectParagraph();
	void deleteAllLeft();
	void deleteAllRight();
	void transposeCharacters();
	void goToLastEdit();
	void findSelection(int direction);
	QString pathOrUrlAtCursor(int *line = nullptr) const;
	void insertDocComment();
	bool emmetWrap(const QString &abbreviation);
	void htmlRemoveTag();
	void htmlGoToMatchingTag();
	bool htmlRenameTag(const QString &name);
	void pickColorAtCursor();
	// CodeEditorPeek.cpp
	void peekDefinition(); // Alt+F12
	void closePeek();
	void formatSelection();
	void organizeImports();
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
	void alignCursors();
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
	void gutterMenu(const QPoint &pos); // right click: breakpoint menu in the glyph margin
	void setMinimapVisible(bool visible);

	// Debugging
	void setBreakpointLines(const QList<int> &lines); // does not emit breakpointsEdited

	// Decorations from extensions (TextEditor.setDecorations), by decoration type.
	struct ExtensionDecoration {
		QTextCursor range; // follows edits
		QString hover;
		QString after;     // text shown after the range
	};
	void setExtensionDecorations(const QString &type, const QJsonObject &style, const QList<ExtensionDecoration> &ranges);
	void removeExtensionDecorations(const QString &type); // a type, or "<extension>#" for all of an extension
	int positionAt(int line, int character) const { return positionFor(line, character); }
	void insertSnippetText(const QString &body) { insertSnippet(body, 0); }
	// Adds extension menu items to the editor's context menu (set by the main window).
	static std::function<void(CodeEditor *editor, QMenu *menu)> contextMenuHook;
	QList<int> breakpointLines() const;
	void toggleBreakpointAtCursor();
	void setExecutionLine(int line); // -1 clears
	// How each breakpoint is drawn (lines without an entry: a plain red dot).
	enum class BreakpointStyle { Normal, Conditional, Logpoint, Disabled };
	void setBreakpointStyles(const QHash<int, BreakpointStyle> &styles);
	// Debugger values shown muted after the end of lines ("x = 1, name = 'a'"); empty clears.
	void setInlineValues(const QHash<int, QString> &byLine);
	// Secrets drawn as •••• (document position, length) unless the cursor or mouse is on their line.
	void setMaskedRanges(const QList<QPair<int, int>> &ranges);

	// Convenience edits and moves, part 3 (CodeEditorExtras.cpp).
	void cycleQuotes();                       // '…' → "…" → `…` around the cursor
	bool changeSurroundingPair(const QString &pair); // "()", "[]", "\"\"" …; empty removes the pair
	QString surroundingPair() const;          // the pair around the cursor, e.g. "()", or empty
	void toggleValue();                       // true ↔ false, == ↔ !=, left ↔ right …
	void duplicateAndComment();               // keeps a commented copy of the lines above them
	struct SurroundTemplate
	{
		QString name;
		QString body; // snippet; $SEL is the selected lines, indented one level
	};
	QList<SurroundTemplate> surroundTemplates() const;
	void surroundWith(const SurroundTemplate &surround);
	static bool toggleMacroRecording(); // true when recording starts
	static bool isRecordingMacro();
	static int macroLength();
	void playMacro();
	void moveSubword(bool forward, bool select);
	void deleteSubword(bool forward);
	void scrollByLines(int lines);            // the view only, like Ctrl+↑ / Ctrl+↓
	void cycleCursorLinePosition();           // the cursor line to the center, top, then bottom
	void selectInsidePair();                  // inside the nearest brackets or quotes, again to take them too
	void foldLevel(int level);                // folds the regions nested that deep (1 = top level)
	void foldBlockComments();
	void foldAllExceptCursor();
	void toggleFoldAtCursor();
	void goToEnclosingBlock();
	bool goToChange(int direction);           // next / previous changed lines (git gutter)
	bool goToError(int direction);            // next / previous error, skipping warnings
	const QHash<int, QChar> &lineChanges() const { return m_lineChanges; }
	void setCursors(const QList<QTextCursor> &cursors); // the first becomes the main cursor
	QImage codeImage(int start, int end) const; // the range drawn with its colors (Copy as Image)
	QString bookmarkLabel(int line) const;
	void setBookmarkLabel(int line, const QString &label);
	// Hex, decimal, binary and character of the number literal at a position (hover).
	QString numberInfo(const QTextCursor &at) const;
	// Declaration and doc comment of the word at a spot, from the offline completion engine (no language server).
	void localHoverInfo(const QTextCursor &at, QString *signature, QString *documentation) const;
	void fixAll(); // the language server's "source.fixAll" action for the whole file

signals:
	void replRequested(); // Shift+Enter in a Python file
	void conflictsChanged(int count);
	void compareConflictRequested(const QString &current, const QString &incoming);
	void openAsImageRequested(const QString &path);
	void searchWebRequested(const QString &text);
	void debateSelectionRequested();
	void definitionRequested(const QString &path, int line, int column);
	void referencesFound(const QString &symbol, const QList<LspLocation> &locations);
	void workspaceEditReady(const LspWorkspaceEdit &edit);
	void cursorInfoChanged(int line, int column, int selected, int cursors);
	void statusMessage(const QString &message);
	void breakpointsEdited(const QList<int> &lines);
	void breakpointMenuRequested(int line, const QPoint &globalPos);
	void bookmarksChanged();
	// The git change bar of a line was clicked (left edge of the gutter).
	void gitChangeClicked(int line, const QPoint &globalPos);
	void searchErrorRequested(const QString &message); // the problem box's "Search" link

protected:
	void resizeEvent(QResizeEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void inputMethodEvent(QInputMethodEvent *event) override;
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	// Pasting a screenshot or image files into Markdown inserts image links; tables,
	// web pages and links become Markdown; copied files become paths (CodeEditorConvenience.cpp).
	bool canInsertFromMimeData(const QMimeData *source) const override;
	void insertFromMimeData(const QMimeData *source) override;
	QMimeData *createMimeDataFromSelection() const override;
	// Dragging selected text: Alt copies instead of moving, and a bar shows where it lands.
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	void updateGutterWidth();
	void updateGutter(const QRect &rect, int dy);
	void updateExtraSelections();
	void onCursorMoved();
	void showCompletions(const QList<LspCompletionItem> &items, const QString &prefix, bool explicitRequest);
	// Suggest widget and ghost text (CodeEditorSuggest.cpp).
	void setupSuggest();
	void registerEditor(bool add);
	QList<SuggestWidget::Entry> snippetEntries() const;
	QList<SuggestWidget::Entry> wordEntries(const QString &prefix) const;
	void openSuggest(const QList<SuggestWidget::Entry> &entries, bool explicitRequest, bool serverItems);
	void positionSuggest();
	void refilterSuggest();
	bool handleSuggestKey(QKeyEvent *event);
	void acceptSuggestion();
	void updateSuggestPreview();
	void suggestAfterTyping(const QString &typed);
	QString ghostText() const;
	void setGhost(int position, const QStringList &texts, bool preview);
	void scheduleInlineSuggest();
	InlineCompletion::Context inlineContext() const;
	void requestInlineSuggest(bool explicitRequest);
	void requestAiSuggest();
	bool handleGhostKey(QKeyEvent *event);
	void ghostAfterTyping(const QString &typed);
	void paintGhost(QPainter &p);
	// The offline completion engine (CodeEditorEngine.cpp).
	bool engineActive() const;
	Completion::Request engineRequest(Completion::Mode mode, bool explicitRequest) const;
	// Opens the list with what is known now; the engine's candidates join it when they arrive.
	void openSuggestWithEngine(const QList<SuggestWidget::Entry> &entries, bool explicitRequest, bool serverItems, int requestId);
	void requestEngineInline(bool explicitRequest, int serial, int position);
	void engineResult(int ticket, const Completion::Result &result);
	void engineListResult(const Completion::Result &result);
	void engineInlineResult(const Completion::Result &result);
	// After an engine entry or ghost text was accepted: caret placement and learning.
	bool acceptEngineEntry(const SuggestWidget::Entry &entry, int start, int end);
	void engineGhostAccepted(const QString &text, int insertedAt);
	void engineGhostDismissed();
	QString engineTabCompletion(const QString &prefix);
	struct EngineList {
		int ticket = -1;
		int requestId = 0;
		QList<SuggestWidget::Entry> base;
		bool explicitRequest = false;
		bool serverItems = false;
		Completion::Request request;
	};
	EngineList m_engineList;
	QList<Completion::Candidate> m_engineCandidates; // behind the list's "engine" entries
	struct EngineInline {
		int ticket = -1;
		int serial = 0;
		int position = -1;
		Completion::Request request;
	};
	EngineInline m_engineInline;
	QHash<QString, Completion::Candidate> m_ghostEngine; // ghost alternative text → engine candidate
	bool m_engineOpening = false;
	bool m_suggestNavigated = false;
	SuggestWidget *m_suggest = nullptr;
	void showPeek(const QString &path, int line, int column);
	QPointer<QWidget> m_peek;
	// Path completion inside strings.
	bool m_pathMode = false;
	QList<SuggestWidget::Entry> pathEntries();
	QString suggestPrefix() const; // text from where the suggestion starts to the caret
	// Utilities (CodeEditorTools.cpp).
	struct TagPair
	{
		int openStart = -1;
		int openEnd = -1;
		int closeStart = -1; // -1: self-closing / void element
		int closeEnd = -1;
		QString name;
	};
	bool findTagPair(int position, TagPair *pair) const;
	struct LinkedTag
	{
		bool active = false;
		QTextCursor open;  // at '<'
		QTextCursor close; // at the closing tag's name
		QString oldName;
	};
	LinkedTag m_linkedTag;
	void htmlBeforeKey(QKeyEvent *event);
	void htmlAfterKey(const QString &typed);
	void paintTextDecorations(QPainter &p, const QRect &area, bool under);
	QColor guideColor(int level, const QColor &base) const;
	QSet<int> bookmarkLineSet() const;
	QList<QTextCursor> m_bookmarks;
	QTextCursor m_lastEdit;
	int m_suggestStart = -1;
	bool m_suggestIncomplete = false;
	bool m_suggestExplicit = false;
	QTimer m_resolveTimer;
	QTimer m_requeryTimer;
	struct Ghost
	{
		int position = -1;
		QStringList alternatives;
		int index = 0;
		bool preview = false; // the selected suggestion, shown in place
	};
	Ghost m_ghost;
	QTimer m_inlineTimer;
	QTimer m_aiTimer;
	int m_inlineSerial = 0;
	bool m_ghostAccepting = false;
	bool m_inKeyPress = false;
	// Input methods (Korean, Japanese, Chinese): text being composed, shown in the line but not
	// in the document yet.
	QRectF composingRect() const;
	void commitComposition();
	// Korean (CodeEditorKorean.cpp): word moves that stop before particles (파일|을), double click
	// without the particle, and Markdown punctuation (… “ ”).
	bool hangulWordMove(bool forward, bool select);
	void trimParticleFromSelection();
	bool markdownPunctuation(QKeyEvent *event);
	QString m_preeditText; // being composed (shown faintly at the other cursors)
	void insertSnippet(const QString &body, int prefixLength);
	// Snippet sessions and Tab completion (CodeEditorSnippets.cpp).
	QString snippetVariable(const QString &name) const;
	void selectSnippetStop();
	bool snippetJump(int direction);
	void endSnippet();
	bool inSnippet() const;
	void snippetContentsChanged(int from, int removed, int added);
	void appendSnippetSelections(QList<QTextEdit::ExtraSelection> &selections) const;
	bool tabComplete();
	// Language server decorations (CodeEditorLsp.cpp).
	void scheduleLspDecorations();
	void refreshLspDecorations();
	void clearLspDecorations();
	void requestSemanticTokens();
	void requestInlayHints();
	void requestCodeLenses();
	void paintLspDecorations(QPainter &p);
	bool lspDecorationClicked(const QPoint &pos);
	bool lspDecorationHovered(const QPoint &pos);
	void documentEdited(int position);
	// Occurrences of the symbol at the cursor from the language server (documentHighlight);
	// without a server the word under the cursor is highlighted by matching text.
	void scheduleServerHighlights();
	void requestServerHighlights();
	bool hasServerHighlights() const;
	QTimer m_decorationTimer;
	QTimer m_highlightTimer;
	struct ServerHighlight {
		QTextCursor range; // follows edits
		bool write = false;
	};
	QList<ServerHighlight> m_serverHighlights;
	QList<LspInlayHint> m_inlayHints;
	QList<LspCodeLens> m_codeLenses;
	struct LensRect
	{
		QRect rect;
		int index;
	};
	QList<LensRect> m_lensRects;
	int m_lastBlockCount = 1;
	int m_syncedRevision = -1;
	int m_editSerial = 0; // real edits; answers for an older serial are out of date
	QMetaObject::Connection m_refreshConnection;
	QMetaObject::Connection m_readyConnection;
	struct SnippetRange
	{
		int start;
		int end;
	};
	struct SnippetStop
	{
		int index = 0;
		QList<SnippetRange> ranges;
		QStringList choices;
	};
	QList<SnippetStop> m_snippetStops; // 1, 2, ... then 0
	int m_snippetActive = -1;
	int m_snippetStart = 0;
	int m_snippetEnd = 0;
	bool m_snippetChoice = false;
	QString m_snippetSelection; // $TM_SELECTED_TEXT while expanding
public:
	// Converts the selection (or the word before the caret) typed with the wrong keyboard layout:
	// "dkssud" ↔ "안녕". Returns false when there is nothing to convert.
	bool convertKeyboardLayout();
	// The selection, else the Hangul / word run at the caret (for Korean → identifier).
	QString selectionOrWord(QTextCursor *range) const;
private:
	QStringList m_lastCompletionLabels;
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
	QHash<int, BreakpointStyle> m_breakpointStyles;
	QHash<int, QString> m_inlineValues;
	QList<QTextCursor> m_masked;
	QList<QTextCursor> m_mosaics; // code hidden behind a mosaic (CodeEditorMosaic.cpp)
	void paintMosaics(QPainter &p, const QRect &area);
	int m_maskHoverLine = -1;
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

	// CodeEditorConvenience.cpp
	void setupConvenience();
	bool handleSmartNewline();          // inside a string or a comment
	bool applyAutoCorrect();            // before a word-ending character is typed
	bool breaksUndoGroup(const QKeyEvent *event); // editor.undoGrouping
	void trimLeftWhitespaceLine(int blockNumber);
	void flashRange(int start, int end);
	void rememberAutoClosed(int closerPosition);
	void addConvenienceSelections(QList<QTextEdit::ExtraSelection> &selections);
	void showPasteOptions(const QString &raw, const QString &kind);
	void hidePasteOptions();
	void replacePasted(const QString &text);
	QList<QTextCursor> m_autoClosed; // closing characters typed for you, shown faded
	int m_lastCursorBlock = -1;
	qint64 m_lastTypedAt = 0;
	QList<UndoStep> m_undoSteps;
	int m_lastChangeLine = 0;
	QString m_lastChangeText;
	QTextCursor m_lastEditEnd; // where the last edit ended (for trimming blank lines)
	QTextCursor m_flash;
	QTimer m_flashTimer;
	QPointer<QWidget> m_pasteOptions;
	QTextCursor m_pasteRange;
	bool m_replacingPaste = false;
	QPointer<QWidget> m_dropMarker;
	void showDropMarker(const QPoint &viewportPos);
	void askImageName(const QString &imagePath, int linkStart, int linkEnd);
	bool pasteIntoCursors(); // one clipboard line per cursor
	// Color swatches in front of color codes: click one to pick a new color.
	struct ColorSwatch
	{
		QRectF rect;   // viewport coordinates
		int start = 0; // document position of the color code
		int length = 0;
	};
	QList<ColorSwatch> m_colorSwatches;
	// CodeEditorNavigation.cpp
	void setupNavigation();
	void paintScrollMarks(QPainter &p, const QRect &area);
	void showScrollPreview(const QPoint &scrollbarPos, const QPoint &globalPos);
	QWidget *m_scrollMarks = nullptr;
	int m_revisionBaseline = -1;
	qint64 m_lastEscape = 0;
	QPointer<QWidget> m_problemPeek;
	int colorSwatchAt(const QPoint &viewportPos) const;
	void editColorCode(int start, int length);
	struct ExtensionDecorationSet {
		QJsonObject style;
		QList<ExtensionDecoration> ranges;
	};
	QHash<QString, ExtensionDecorationSet> m_extensionDecorations;
	void appendExtensionSelections(QList<QTextEdit::ExtraSelection> &selections) const;
	void paintExtensionDecorations(QPainter &p);
	// CodeEditorExtras.cpp
	// The quoted string on one line around [start, end]; strict: it must contain the range,
	// not just touch it.
	bool quotesAround(int start, int end, int *open, int *close, bool strict = false) const;
	bool pairAround(int start, int end, int *open, int *close, bool strict = false) const; // brackets or quotes
	int subwordBoundary(int position, bool forward) const;
	void recordMacroKey(const QKeyEvent *event);
	void recordMacroText(const QString &text);
	void paintFocusDim(QPainter &p);
	bool focusRange(int *firstLine, int *lastLine) const;
	void formatPastedRange(int start, int end);
	bool m_focusMode = false;
	bool m_playingMacro = false;
	int m_cursorLinePosition = 0; // cycleCursorLinePosition: 0 center, 1 top, 2 bottom
	qint64 m_cursorLinePositionAt = 0;
	QList<QPair<QTextCursor, QString>> m_bookmarkLabels; // the cursors follow edits like m_bookmarks
	void completeWith(const QList<SuggestWidget::Entry> &extensionEntries, bool extensionIncomplete, bool explicitRequest,
		const QString &triggerCharacter, int requestId);
	void showInlineItems(const QList<LspInlineCompletion> &items, int serial, int position);
};
