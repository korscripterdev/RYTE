#include "editor/CodeEditor.h"

#include "editor/CodeScreenshot.h"
#include "editor/HoverCard.h"

#include "core/Hangul.h"
#include "extensions/ExtensionManager.h"

#include "editor/Minimap.h"
#include "editor/Emmet.h"
#include "editor/MarkdownAssets.h"
#include "editor/Snippets.h"
#include "core/Keybindings.h"
#include "core/Settings.h"
#include "debug/DebugManager.h"
#include "editor/CodeHighlighter.h"
#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QInputDialog>
#include <QImage>
#include <QMimeData>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QTextBlock>
#include <QToolTip>
#include <QVariantAnimation>

#include <algorithm>
#include <memory>

namespace {

constexpr int kRoundedBackground = QTextFormat::UserProperty + 0x5259;

class Gutter : public QWidget
{
public:
	explicit Gutter(CodeEditor *editor)
		: QWidget(editor)
		, m_editor(editor)
	{
		setMouseTracking(true);
	}
	QSize sizeHint() const override { return QSize(m_editor->gutterWidth(), 0); }

protected:
	void paintEvent(QPaintEvent *event) override { m_editor->paintGutter(event); }
	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::RightButton) {
			m_editor->gutterMenu(event->position().toPoint());
		} else {
			m_editor->gutterClicked(event->position().toPoint());
		}
	}

private:
	CodeEditor *m_editor;
};

// The scope lines pinned to the top of the editor while scrolling.
class StickyScroll : public QWidget
{
public:
	explicit StickyScroll(CodeEditor *editor)
		: QWidget(editor)
		, m_editor(editor)
	{
		setCursor(Qt::PointingHandCursor);
		hide();
	}

protected:
	void paintEvent(QPaintEvent *event) override { m_editor->paintStickyScroll(this, event); }
	void mousePressEvent(QMouseEvent *event) override { m_editor->stickyScrollClicked(int(event->position().y())); }
	void wheelEvent(QWheelEvent *event) override { QCoreApplication::sendEvent(m_editor->viewport(), event); }

private:
	CodeEditor *m_editor;
};

// Per-line state that must follow the text as lines are inserted or removed.
class FoldData : public QTextBlockUserData
{
public:
	bool folded = false;
	bool breakpoint = false;
};

FoldData *blockData(QTextBlock block, bool create)
{
	auto *data = dynamic_cast<FoldData *>(block.userData());
	if (!data && create) {
		data = new FoldData;
		block.setUserData(data);
	}
	return data;
}

enum CompletionRoles {
	InsertTextRole = Qt::UserRole + 1,
	FilterRole,
	DetailRole,
	SnippetRole,
};

constexpr int kFoldZone = 22;
constexpr int kLeftZone = 18;

bool isWordChar(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_');
}

QColor severityColor(int severity)
{
	const Theme &t = RYTE_THEME.theme();
	switch (severity) {
	case 1: return t.color("error");
	case 2: return t.color("warning");
	case 3: return t.color("info");
	default: return t.color("textMuted");
	}
}

int indentWidth(const QString &text, int tabSize)
{
	int columns = 0;
	for (const QChar c : text) {
		if (c == QLatin1Char(' ')) {
			++columns;
		} else if (c == QLatin1Char('\t')) {
			columns += tabSize - (columns % tabSize);
		} else {
			break;
		}
	}
	return columns;
}

} // namespace

std::function<void(CodeEditor *editor, QMenu *menu)> CodeEditor::contextMenuHook;

CodeEditor::CodeEditor(QWidget *parent)
	: QPlainTextEdit(parent)
	, m_lang(&Languages::plainText())
{
	setObjectName(QStringLiteral("CodeEditor"));
	setFrameShape(QFrame::NoFrame);
	setLineWrapMode(QPlainTextEdit::NoWrap);
	setCenterOnScroll(false);
	viewport()->setMouseTracking(true);

	m_gutter = new Gutter(this);
	m_minimap = new Minimap(this);
	m_sticky = new StickyScroll(this);
	m_highlighter = new CodeHighlighter(document(), *m_lang);

	connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateGutterWidth);
	connect(this, &QPlainTextEdit::blockCountChanged, this, [this] {
		if (m_breakpointCount > 0) {
			const QList<int> lines = breakpointLines();
			m_breakpointCount = int(lines.size());
			emit breakpointsEdited(lines);
		}
	});
	connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateGutter);
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::onCursorMoved);
	connect(this, &QPlainTextEdit::selectionChanged, this, &CodeEditor::onCursorMoved);
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
		moveCaret(false);
		updateExtraSelections();
		updateStickyScroll();
	});
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] {
		if (m_sticky->isVisible()) {
			m_sticky->update();
		}
	});
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { moveCaret(false); });

	m_conflictTimer.setSingleShot(true);
	m_conflictTimer.setInterval(300);
	connect(&m_conflictTimer, &QTimer::timeout, this, &CodeEditor::scanConflicts);
	connect(document(), &QTextDocument::contentsChanged, &m_conflictTimer, qOverload<>(&QTimer::start));
	m_changeTimer.setSingleShot(true);
	m_changeTimer.setInterval(250);
	connect(&m_changeTimer, &QTimer::timeout, this, &CodeEditor::syncLsp);
	m_highlightTimer.setSingleShot(true);
	m_highlightTimer.setInterval(220);
	connect(&m_highlightTimer, &QTimer::timeout, this, &CodeEditor::requestServerHighlights);
	m_decorationTimer.setSingleShot(true);
	m_decorationTimer.setInterval(350);
	connect(&m_decorationTimer, &QTimer::timeout, this, &CodeEditor::refreshLspDecorations);
	connect(document(), &QTextDocument::contentsChange, this, [this](int position, int removed, int added) {
		// Highlighting reports (pos, n, n) without changing the text; only real edits count.
		if ((removed || added) && document()->revision() != m_syncedRevision) {
			m_syncedRevision = document()->revision();
			++m_editSerial;
			documentEdited(position);
			m_changeTimer.start();
		}
	});

	// IntelliSense list and inline suggestions.
	setupSuggest();

	// Smooth caret.
	m_caretAnimation = new QVariantAnimation(this);
	connect(m_caretAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		const QRectF old = m_caretRect;
		m_caretRect = v.toRectF();
		viewport()->update(old.united(m_caretRect).toAlignedRect().adjusted(-4, -4, int(QFontMetricsF(font()).horizontalAdvance(QLatin1Char('M'))) + 4, 4));
	});
	m_caretFade = new QVariantAnimation(this);
	connect(m_caretFade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		m_caretOpacity = v.toReal();
		if (m_extraCursors.isEmpty()) {
			viewport()->update(m_caretRect.toAlignedRect().adjusted(-4, -4, int(QFontMetricsF(font()).horizontalAdvance(QLatin1Char('M'))) + 4, 4));
		} else {
			viewport()->update();
		}
	});
	m_blinkTimer.setInterval(530);
	connect(&m_blinkTimer, &QTimer::timeout, this, [this] {
		m_caretOn = !m_caretOn;
		const qreal target = m_caretOn ? 1.0 : 0.0;
		const int ms = RYTE_THEME.theme().caretFade ? RYTE_THEME.duration(160) : 0;
		m_caretFade->stop();
		if (ms <= 0) {
			m_caretOpacity = target;
			viewport()->update();
			return;
		}
		m_caretFade->setStartValue(m_caretOpacity);
		m_caretFade->setEndValue(target);
		m_caretFade->setDuration(ms);
		m_caretFade->setEasingCurve(QEasingCurve::InOutSine);
		m_caretFade->start();
	});

	// Smooth scrolling.
	m_scrollAnimation = new QVariantAnimation(this);
	connect(m_scrollAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		verticalScrollBar()->setValue(v.toInt());
	});

	m_hoverTimer.setSingleShot(true);
	m_hoverTimer.setInterval(450);
	connect(&m_hoverTimer, &QTimer::timeout, this, &CodeEditor::showHover);

	m_suggestTimer.setSingleShot(true);
	connect(&m_suggestTimer, &QTimer::timeout, this, [this] { triggerCompletion(false); });

	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("editor.")) || key.startsWith(QLatin1String("debug.hover"))) {
			scheduleSettings();
		}
	});
	connect(this, &QPlainTextEdit::selectionChanged, this, [this] {
		if (m_opt.selectionClipboard && textCursor().hasSelection()) {
			QApplication::clipboard()->setText(textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
		}
	});

	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &CodeEditor::applyTheme);

	applySettings();
	applyTheme();
	setupConvenience();
	setupNavigation();
	updateGutterWidth();
	onCursorMoved();
}

CodeEditor::~CodeEditor()
{
	registerEditor(false);
	InlineCompletion::AiProvider::instance().cancel(this);
	QTextDocument *doc = document();
	bool lastReference = true;
	if (m_sharedDocument) {
		const int refs = doc->property("ryteRefs").toInt() - 1;
		doc->setProperty("ryteRefs", refs);
		lastReference = refs <= 0;
		if (lastReference) {
			doc->deleteLater();
		}
	}
	if (m_lsp && !m_filePath.isEmpty() && lastReference && property("ryteAnnounced").toBool()) {
		m_lsp->closeDocument(m_filePath);
	}
}

void CodeEditor::shareDocumentWith(CodeEditor *other)
{
	QTextDocument *doc = other->document();
	if (!doc->property("ryteShared").toBool()) {
		// Detach from the original editor so the text outlives whichever view closes first.
		doc->setParent(nullptr);
		doc->setProperty("ryteShared", true);
		doc->setProperty("ryteRefs", 1);
		other->m_sharedDocument = true;
	}
	doc->setProperty("ryteRefs", doc->property("ryteRefs").toInt() + 1);
	m_sharedDocument = true;
	m_highlighter = other->m_highlighter;
	m_lang = other->m_lang;
	m_filePath = other->m_filePath;
	setDocument(doc);
	connect(doc, &QTextDocument::contentsChanged, &m_conflictTimer, qOverload<>(&QTimer::start));
	connect(doc, &QTextDocument::contentsChange, this, [this](int position, int removed, int added) {
		if ((removed || added) && document()->revision() != m_syncedRevision) {
			m_syncedRevision = document()->revision();
			++m_editSerial;
			documentEdited(position);
			m_changeTimer.start();
		}
	});
	delete m_minimap;
	m_minimap = new Minimap(this);
	m_minimap->setVisible(m_minimapEnabled);
	setTextCursor(QTextCursor(doc));
	m_diagnostics = other->m_diagnostics;
	m_lineChanges = other->m_lineChanges;
	applySettings();
	updateGutterWidth();
	onCursorMoved();
}

void CodeEditor::setLanguage(const LanguageDef &language)
{
	m_lang = &language;
	m_highlighter->setLanguage(language);
	applySettings(); // language-specific settings
}

void CodeEditor::setLspClient(LspClient *client, bool announce)
{
	if (m_lsp == client) {
		return;
	}
	disconnect(m_refreshConnection);
	disconnect(m_readyConnection);
	m_lsp = client;
	setProperty("ryteAnnounced", false);
	if (m_lsp && !m_filePath.isEmpty() && announce) {
		m_lsp->openDocument(m_filePath, m_lang->id, toPlainText());
		setProperty("ryteAnnounced", true);
	}
	if (!m_lsp) {
		clearLspDecorations();
		return;
	}
	m_refreshConnection = connect(m_lsp, &LspClient::refreshRequested, this, &CodeEditor::scheduleLspDecorations);
	m_readyConnection = connect(m_lsp, &LspClient::ready, this, &CodeEditor::scheduleLspDecorations);
	m_lastBlockCount = blockCount();
	scheduleLspDecorations();
}

void CodeEditor::syncLsp()
{
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty() && property("ryteAnnounced").toBool()) {
		m_lsp->changeDocument(m_filePath, toPlainText());
		scheduleLspDecorations();
	}
}

void CodeEditor::setDiagnostics(const QList<LspDiagnostic> &diagnostics)
{
	m_diagnostics = diagnostics;
	updateExtraSelections();
	m_gutter->update();
}

void CodeEditor::setLineChanges(const QHash<int, QChar> &changes)
{
	m_lineChanges = changes;
	m_gutter->update();
}

void CodeEditor::scheduleSettings()
{
	if (m_settingsQueued) {
		return;
	}
	m_settingsQueued = true;
	QTimer::singleShot(0, this, [this] {
		m_settingsQueued = false;
		applySettings();
	});
}

void CodeEditor::applySettings()
{
	const QString lang = m_lang ? m_lang->id : QString();
	EditorOptions &o = m_opt;
	m_focusMode = Settings::boolValue("editor.focusMode");
	o.tabSize = qBound(1, Settings::intValue("editor.tabSize", lang), 16);
	o.insertSpaces = Settings::boolValue("editor.insertSpaces", lang);
	// Detected indentation (set when the file was loaded) wins over the defaults.
	if (property("ryteDetectedTab").isValid() && Settings::boolValue("editor.detectIndentation", lang)) {
		o.tabSize = property("ryteDetectedTab").toInt();
		o.insertSpaces = property("ryteDetectedSpaces").toBool();
	}
	if (property("ryteIndentTab").isValid()) {
		// Chosen for this file in the status bar's indentation picker.
		o.tabSize = property("ryteIndentTab").toInt();
		o.insertSpaces = property("ryteIndentSpaces").toBool();
	}
	o.autoIndent = Settings::boolValue("editor.autoIndent", lang);
	o.autoCloseBrackets = Settings::stringValue("editor.autoClosingBrackets", lang);
	o.autoCloseQuotes = Settings::stringValue("editor.autoClosingQuotes", lang);
	o.overtype = Settings::boolValue("editor.autoClosingOvertype");
	o.deletePairs = Settings::boolValue("editor.autoClosingDelete");
	o.surround = Settings::boolValue("editor.autoSurround");
	o.outdentBrace = Settings::boolValue("editor.outdentOnCloseBrace");
	o.smartBackspace = Settings::boolValue("editor.smartBackspace");
	o.snippets = Settings::boolValue("editor.snippets", lang);
	o.commentSpace = Settings::boolValue("editor.commentAddSpace");
	o.lineNumbers = Settings::stringValue("editor.lineNumbers");
	o.lineHighlight = Settings::stringValue("editor.renderLineHighlight");
	o.whitespace = Settings::stringValue("editor.renderWhitespace") == QLatin1String("all");
	o.controlChars = Settings::boolValue("editor.renderControlCharacters");
	o.rulers.clear();
	for (const QString &r : Settings::listValue("editor.rulers")) {
		const int col = r.trimmed().toInt();
		if (col > 0) {
			o.rulers << col;
		}
	}
	o.indentGuides = Settings::boolValue("editor.guides.indentation", lang);
	o.activeGuide = Settings::boolValue("editor.guides.highlightActiveIndentation");
	o.glyphMargin = Settings::boolValue("editor.glyphMargin");
	o.folding = Settings::boolValue("editor.folding", lang);
	o.foldControls = Settings::stringValue("editor.showFoldingControls");
	o.foldByIndentation = Settings::stringValue("editor.foldingStrategy", lang) == QLatin1String("indentation");
	o.matchBrackets = Settings::stringValue("editor.matchBrackets") != QLatin1String("never");
	o.occurrences = Settings::boolValue("editor.occurrencesHighlight");
	o.selectionHighlight = Settings::boolValue("editor.selectionHighlight");
	o.wordWrap = Settings::stringValue("editor.wordWrap", lang);
	o.wrapColumn = Settings::intValue("editor.wordWrapColumn", lang);
	o.paddingTop = Settings::intValue("editor.padding.top");
	o.diagUnderline = Settings::boolValue("editor.diagnostics.underline");
	o.diagGutter = Settings::boolValue("editor.diagnostics.gutter");
	o.gitDecorations = Settings::boolValue("editor.gitDecorations");
	o.cursorStyle = Settings::stringValue("editor.cursorStyle");
	o.cursorWidth = Settings::intValue("editor.cursorWidth");
	o.blinking = Settings::stringValue("editor.cursorBlinking");
	o.blinkInterval = Settings::intValue("editor.cursorBlinkInterval");
	o.surroundingLines = Settings::intValue("editor.cursorSurroundingLines");
	o.cursorModifierAlt = Settings::stringValue("editor.multiCursorModifier") == QLatin1String("alt");
	o.mergeCursors = Settings::boolValue("editor.multiCursorMergeOverlapping");
	o.columnSelection = Settings::boolValue("editor.columnSelection");
	o.emptySelectionClipboard = Settings::boolValue("editor.emptySelectionClipboard");
	o.selectionClipboard = Settings::boolValue("editor.selectionClipboard");
	o.doubleClickWord = Settings::boolValue("editor.doubleClickSelectsWord");
	// editor.autocomplete.enabled turns every automatic completion off at once.
	const bool autocomplete = Settings::boolValue("editor.autocomplete.enabled");
	o.quickSuggestions = autocomplete && Settings::boolValue("editor.quickSuggestions", lang);
	o.suggestDelay = Settings::intValue("editor.quickSuggestionsDelay");
	o.suggestMinChars = qMax(1, Settings::intValue("editor.quickSuggestionsMinChars"));
	o.triggerCharacters = autocomplete && Settings::boolValue("editor.suggestOnTriggerCharacters");
	o.acceptOnEnter = Settings::boolValue("editor.acceptSuggestionOnEnter");
	o.suggestIcons = Settings::boolValue("editor.suggest.showIcons");
	o.snippetSuggestions = Settings::stringValue("editor.snippetSuggestions");
	o.wordBased = Settings::boolValue("editor.wordBasedSuggestions");
	o.parameterHints = Settings::boolValue("editor.parameterHints.enabled");
	o.hover = Settings::boolValue("editor.hover.enabled");
	o.ctrlClickDefinition = Settings::boolValue("editor.gotoDefinitionWithCtrlClick");
	o.minimap = Settings::boolValue("editor.minimap.enabled");
	o.wheelSensitivity = Settings::doubleValue("editor.mouseWheelScrollSensitivity");
	o.fastScroll = Settings::doubleValue("editor.fastScrollSensitivity");
	o.wheelZoom = Settings::boolValue("editor.mouseWheelZoom");
	o.debugHover = Settings::boolValue("debug.hoverEvaluation");
	o.emmet = Settings::boolValue("emmet.triggerExpansionOnTab", lang);
	o.colorDecorators = Settings::boolValue("editor.colorDecorators", lang);
	o.trailingWhitespace = Settings::boolValue("editor.renderTrailingWhitespace", lang);
	o.highlightTodo = Settings::boolValue("editor.highlightTodo", lang);
	o.rainbowGuides = Settings::boolValue("editor.guides.rainbow");
	o.typewriter = Settings::boolValue("editor.typewriterScrolling");
	o.autoCloseTags = Settings::boolValue("html.autoClosingTags", lang);
	o.linkedEditing = Settings::boolValue("editor.linkedEditing", lang);
	m_stickyEnabled = Settings::boolValue("editor.stickyScroll.enabled", lang);
	m_stickyMax = qMax(1, Settings::intValue("editor.stickyScroll.maxLineCount"));
	m_highlighter->setMaxLineLength(qMax(0, Settings::intValue("editor.maxTokenizationLineLength")));
	m_highlighter->setBracketPairColors(Settings::boolValue("editor.bracketPairColorization.enabled", lang));
	m_highlighter->setColorSwatches(o.colorDecorators && Settings::boolValue("editor.colorSwatches", lang), QFontMetricsF(font()).height() * 0.72 + 8);
	scheduleLspDecorations();

	m_tabSize = o.tabSize;
	m_insertSpaces = o.insertSpaces;
	m_autoClose = o.autoCloseBrackets != QLatin1String("never") || o.autoCloseQuotes != QLatin1String("never");
	m_indentGuides = o.indentGuides;
	m_wordHighlight = o.occurrences;

	QTextOption textOption = document()->defaultTextOption();
	QTextOption::Flags flags = textOption.flags();
	flags.setFlag(QTextOption::ShowTabsAndSpaces, o.whitespace);
	flags.setFlag(QTextOption::ShowLineAndParagraphSeparators, o.controlChars);
	// Setting the option re-lays out the whole document, even when nothing changed.
	if (flags != textOption.flags()) {
		textOption.setFlags(flags);
		document()->setDefaultTextOption(textOption);
	}

	setLineWrapMode(o.wordWrap == QLatin1String("off") ? QPlainTextEdit::NoWrap : QPlainTextEdit::WidgetWidth);
	setCenterOnScroll(Settings::boolValue("editor.scrollBeyondLastLine"));
	const auto policy = [](const QString &v) {
		return v == QLatin1String("visible") ? Qt::ScrollBarAlwaysOn : v == QLatin1String("hidden") ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded;
	};
	setHorizontalScrollBarPolicy(policy(Settings::stringValue("editor.horizontalScrollbar")));
	setVerticalScrollBarPolicy(policy(Settings::stringValue("editor.verticalScrollbar")));

	m_blinkTimer.setInterval(qMax(100, o.blinkInterval));
	m_hoverTimer.setInterval(qMax(0, Settings::intValue("editor.hover.delay")));
	m_suggestTimer.setInterval(qMax(0, o.suggestDelay));
	const qreal tabStop = QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize;
	if (!qFuzzyCompare(tabStopDistance(), tabStop)) {
		setTabStopDistance(tabStop);
	}
	setMinimapVisible(o.minimap);
	m_minimap->scheduleRender();
	updateStickyScroll();
	restartBlink();
	updateExtraSelections();
	m_gutter->update();
	viewport()->update();
}

int CodeEditor::wrapMargin() const
{
	if (m_opt.wordWrap != QLatin1String("wordWrapColumn") && m_opt.wordWrap != QLatin1String("bounded")) {
		return 0;
	}
	// Narrow the text area so lines wrap at the configured column.
	const int columnWidth = int(QFontMetricsF(font()).horizontalAdvance(QLatin1Char('M')) * m_opt.wrapColumn + document()->documentMargin() * 2);
	const int available = contentsRect().width() - gutterWidth() - (m_minimapEnabled ? m_minimap->width() : 0);
	return qMax(0, available - columnWidth);
}

void CodeEditor::setMinimapVisible(bool visible)
{
	m_minimapEnabled = visible;
	m_minimap->setFixedWidth(Settings::intValue("editor.minimap.width"));
	m_minimap->setVisible(visible);
	updateGutterWidth();
}

void CodeEditor::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	// A font change re-lays out the whole document; most theme edits leave it alone.
	const QFont editorFont = RYTE_THEME.editorFont();
	if (font() != editorFont) {
		setFont(editorFont);
		setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
	}

	QPalette pal = palette();
	pal.setColor(QPalette::Base, Qt::transparent);
	pal.setColor(QPalette::Text, t.color("editorText"));
	pal.setColor(QPalette::Highlight, Qt::transparent);
	pal.setColor(QPalette::HighlightedText, QColor());
	setPalette(pal);
	// Background, border and selection color come from the application style sheet
	// (QPlainTextEdit#CodeEditor): a style sheet per editor made every theme change repolish each one.

	setCursorWidth(0); // the caret is painted by RYTE (shape, width, animation)
	const int firstLine = firstVisibleBlock().blockNumber();
	const int lastLine = cursorForPosition(QPoint(0, viewport()->height())).blockNumber();
	m_highlighter->reloadTheme(firstLine, lastLine);
	scheduleLspDecorations(); // semantic colors come from the theme
	updateGutterWidth();
	updateExtraSelections();
	moveCaret(false);
	viewport()->update();
}

// ---------------------------------------------------------------------------
// Gutter
// ---------------------------------------------------------------------------

int CodeEditor::gutterWidth() const
{
	const int left = m_opt.glyphMargin ? kLeftZone : 6;
	const int fold = (m_opt.folding && m_opt.foldControls != QLatin1String("never")) ? kFoldZone : 8;
	if (m_opt.lineNumbers == QLatin1String("off")) {
		return left + fold;
	}
	const int digits = qMax(3, int(QString::number(qMax(1, blockCount())).size()));
	return left + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + fold;
}

void CodeEditor::updateGutterWidth()
{
	const int minimapWidth = m_minimapEnabled ? Settings::intValue("editor.minimap.width") : 0;
	setViewportMargins(gutterWidth(), m_opt.paddingTop, minimapWidth + wrapMargin(), 0);
	const QRect cr = contentsRect();
	const QRect vp = viewport()->geometry();
	m_gutter->setGeometry(QRect(cr.left(), vp.top(), gutterWidth(), vp.height()));
	m_minimap->setGeometry(QRect(cr.right() + 1 - minimapWidth - (verticalScrollBar()->isVisible() ? 0 : 0), vp.top(), minimapWidth, vp.height()));
}

void CodeEditor::updateGutter(const QRect &rect, int dy)
{
	if (!dy && m_sticky->isVisible()) {
		m_sticky->update(); // text edits may change the pinned lines
	}
	if (dy) {
		m_gutter->scroll(0, dy);
	} else {
		m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
	}
	if (rect.contains(viewport()->rect())) {
		updateGutterWidth();
	}
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
	QPlainTextEdit::resizeEvent(event);
	updateGutterWidth();
	moveCaret(false);
	updateStickyScroll();
}

// ---------------------------------------------------------------------------
// Sticky scroll
// ---------------------------------------------------------------------------

QList<QTextBlock> CodeEditor::stickyHeaders(int y) const
{
	// The line at y (just below the pinned lines) and the scopes that contain it,
	// found by walking up through lines that are indented less.
	const QTextBlock line = cursorForPosition(QPoint(0, y + 1)).block();
	QList<QTextBlock> headers;
	if (!line.isValid()) {
		return headers;
	}
	int limit = indentWidth(line.text(), m_tabSize);
	if (line.text().trimmed().isEmpty()) {
		limit = INT_MAX;
	}
	int steps = 0;
	for (QTextBlock b = line.previous(); b.isValid() && limit > 0 && steps < 4000; b = b.previous(), ++steps) {
		const QString text = b.text();
		if (text.trimmed().isEmpty()) {
			continue;
		}
		const int indent = indentWidth(text, m_tabSize);
		if (indent >= limit) {
			continue;
		}
		const QTextBlock end = foldEnd(b);
		if (end.isValid() && end.blockNumber() >= line.blockNumber()) {
			// With the brace on its own line, show the line that names the scope.
			QTextBlock header = b;
			if (text.trimmed().startsWith(QLatin1Char('{')) && b.previous().isValid() && !b.previous().text().trimmed().isEmpty()) {
				header = b.previous();
				b = header;
			}
			headers.prepend(header);
			limit = indent;
		}
	}
	while (headers.size() > m_stickyMax) {
		headers.removeFirst();
	}
	return headers;
}

void CodeEditor::updateStickyScroll()
{
	if (!m_sticky) {
		return;
	}
	QList<QTextBlock> blocks;
	if (m_stickyEnabled && verticalScrollBar()->value() > 0) {
		// Pinning lines covers the top lines, so look again below them.
		const int lineHeight = fontMetrics().height();
		blocks = stickyHeaders(0);
		const QList<QTextBlock> below = stickyHeaders(int(blocks.size()) * lineHeight);
		if (below.size() > blocks.size()) {
			blocks = stickyHeaders(int(below.size()) * lineHeight);
		} else {
			blocks = below;
		}
	}
	m_stickyBlocks = blocks;
	if (blocks.isEmpty()) {
		m_sticky->hide();
		return;
	}
	const QRect vp = viewport()->geometry();
	const int height = int(blocks.size()) * fontMetrics().height() + 1;
	m_sticky->setGeometry(QRect(contentsRect().left(), vp.top(), gutterWidth() + vp.width(), height));
	m_sticky->show();
	m_sticky->raise();
	m_sticky->update();
}

void CodeEditor::paintStickyScroll(QWidget *widget, QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(widget);
	const int lineHeight = fontMetrics().height();
	const int gutter = gutterWidth();
	const int foldZone = (m_opt.folding && m_opt.foldControls != QLatin1String("never")) ? kFoldZone : 8;
	QColor background = t.color("editorBackground");
	if (background.alpha() < 255) {
		background = t.color("surface");
	}
	background.setAlpha(255);
	p.fillRect(widget->rect(), background);
	p.setFont(font());
	p.setClipRect(QRect(gutter, 0, widget->width() - gutter, widget->height()));
	const qreal x = gutter + contentOffset().x() + document()->documentMargin();
	for (int i = 0; i < m_stickyBlocks.size(); ++i) {
		const QTextBlock block = m_stickyBlocks[i];
		QTextLayout *layout = block.layout();
		if (!layout || layout->lineCount() == 0) {
			continue;
		}
		// Only the first visual line of a wrapped line; colors come from the highlighter.
		p.save();
		p.setClipRect(QRect(gutter, i * lineHeight, widget->width() - gutter, lineHeight));
		layout->draw(&p, QPointF(x, i * lineHeight - layout->lineAt(0).y()));
		p.restore();
	}
	p.setClipping(false);
	if (m_opt.lineNumbers != QLatin1String("off")) {
		p.setPen(t.color("editorLineNumber"));
		for (int i = 0; i < m_stickyBlocks.size(); ++i) {
			p.drawText(QRectF(0, i * lineHeight, gutter - foldZone, lineHeight), Qt::AlignRight | Qt::AlignVCenter,
				QString::number(m_stickyBlocks[i].blockNumber() + 1));
		}
	}
	// A soft line under the pinned lines separates them from the scrolling text.
	QColor shadow = t.color("border");
	p.fillRect(QRect(0, widget->height() - 1, widget->width(), 1), shadow);
}

void CodeEditor::stickyScrollClicked(int y)
{
	const int index = y / qMax(1, fontMetrics().height());
	if (index < 0 || index >= m_stickyBlocks.size()) {
		return;
	}
	const QTextBlock block = m_stickyBlocks[index];
	// A click goes to the end of that block; Ctrl+click to its first line (the declaration).
	if (!(QApplication::keyboardModifiers() & Qt::ControlModifier)) {
		QTextCursor end(document());
		end.setPosition(stickyBlockEnd(block));
		setTextCursor(end);
		centerCursor();
		setFocus();
		return;
	}
	setTextCursor(QTextCursor(block));
	// Scroll so the clicked line sits just below the lines that stay pinned above it.
	verticalScrollBar()->setValue(qMax(0, block.firstLineNumber() - index));
	setFocus();
}

void CodeEditor::paintGutter(QPaintEvent *event)
{
	const QSet<int> bookmarks = bookmarkLineSet();
	const Theme &t = RYTE_THEME.theme();
	QPainter p(m_gutter);
	p.setRenderHint(QPainter::Antialiasing);
	p.setFont(font());

	QHash<int, int> lineSeverity;
	for (const LspDiagnostic &d : m_diagnostics) {
		lineSeverity[d.line] = qMin(lineSeverity.value(d.line, 99), d.severity);
	}

	const int currentLine = textCursor().blockNumber();
	QTextBlock block = firstVisibleBlock();
	qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
	const int lineHeight = fontMetrics().height();
	const int w = m_gutter->width();
	const bool hovered = m_gutter->underMouse();
	const int foldZone = (m_opt.folding && m_opt.foldControls != QLatin1String("never")) ? kFoldZone : 8;

	while (block.isValid() && top <= event->rect().bottom()) {
		const qreal height = blockBoundingRect(block).height();
		if (block.isVisible() && top + height >= event->rect().top()) {
			const int number = block.blockNumber();
			const bool active = number == currentLine;
			if (active && (m_opt.lineHighlight == QLatin1String("gutter") || m_opt.lineHighlight == QLatin1String("all"))) {
				p.fillRect(QRectF(0, top, w, height), t.color("editorLineHighlight"));
			}
			if (m_opt.lineNumbers != QLatin1String("off")) {
				QString label = QString::number(number + 1);
				if (m_opt.lineNumbers == QLatin1String("relative") && !active) {
					label = QString::number(qAbs(number - currentLine));
				} else if (m_opt.lineNumbers == QLatin1String("interval") && !active && (number + 1) % 10 != 0) {
					label.clear();
				}
				p.setPen(active ? t.color("editorLineNumberActive") : t.color("editorLineNumber"));
				p.drawText(QRectF(0, top, w - foldZone, lineHeight), Qt::AlignRight | Qt::AlignVCenter, label);
			}

			// Lines changed since the file was opened (this session), left of the git bar.
			if (m_opt.glyphMargin && Settings::boolValue("editor.sessionEditMarks") && isSessionEdited(block)) {
				QColor edited = t.color("accent");
				edited.setAlpha(150);
				p.fillRect(QRectF(0, top + 2, 1.5, height - 4), edited);
			}
			// Git change bar.
			if (m_opt.gitDecorations && m_opt.glyphMargin && m_lineChanges.contains(number)) {
				const QChar kind = m_lineChanges.value(number);
				const QColor c = kind == QLatin1Char('A') ? t.color("gitAdded") : kind == QLatin1Char('D') ? t.color("gitDeleted") : t.color("gitModified");
				p.setPen(Qt::NoPen);
				p.setBrush(c);
				if (kind == QLatin1Char('D')) {
					QPainterPath tri;
					tri.moveTo(2, top + lineHeight - 3);
					tri.lineTo(8, top + lineHeight);
					tri.lineTo(2, top + lineHeight + 3);
					p.drawPath(tri);
				} else {
					p.drawRoundedRect(QRectF(2, top + 1, 3, height - 2), 1.5, 1.5);
				}
			}
			// Breakpoint / execution arrow.
			const auto *data = dynamic_cast<FoldData *>(block.userData());
			if (data && data->breakpoint && m_opt.glyphMargin) {
				const QPointF center(10.5, top + lineHeight / 2.0);
				const QColor red = t.color("debugBreakpoint");
				switch (m_breakpointStyles.value(number, BreakpointStyle::Normal)) {
				case BreakpointStyle::Normal:
					p.setPen(Qt::NoPen);
					p.setBrush(red);
					p.drawEllipse(center, 4.6, 4.6);
					break;
				case BreakpointStyle::Conditional:
					// A dot with an "=" cut out, like VS Code.
					p.setPen(Qt::NoPen);
					p.setBrush(red);
					p.drawEllipse(center, 4.6, 4.6);
					p.setPen(QPen(t.color("editorBackground"), 1.2));
					p.drawLine(QPointF(center.x() - 2.4, center.y() - 1.2), QPointF(center.x() + 2.4, center.y() - 1.2));
					p.drawLine(QPointF(center.x() - 2.4, center.y() + 1.2), QPointF(center.x() + 2.4, center.y() + 1.2));
					break;
				case BreakpointStyle::Logpoint: {
					QPainterPath diamond;
					diamond.moveTo(center.x(), center.y() - 5);
					diamond.lineTo(center.x() + 5, center.y());
					diamond.lineTo(center.x(), center.y() + 5);
					diamond.lineTo(center.x() - 5, center.y());
					diamond.closeSubpath();
					p.setPen(Qt::NoPen);
					p.setBrush(red);
					p.drawPath(diamond);
					break;
				}
				case BreakpointStyle::Disabled:
					p.setPen(QPen(t.color("editorLineNumber"), 1.3));
					p.setBrush(Qt::NoBrush);
					p.drawEllipse(center, 4.0, 4.0);
					break;
				}
			} else if (m_opt.diagGutter && m_opt.glyphMargin && lineSeverity.contains(number)) {
				p.setPen(Qt::NoPen);
				p.setBrush(severityColor(lineSeverity.value(number)));
				p.drawEllipse(QPointF(11.5, top + lineHeight / 2.0), 3.0, 3.0);
			}
			if (bookmarks.contains(number) && !(data && data->breakpoint) && m_opt.glyphMargin) {
				// Bookmark ribbon.
				QPainterPath ribbon;
				const qreal cy = top + lineHeight / 2.0;
				ribbon.moveTo(7, cy - 5.5);
				ribbon.lineTo(15, cy - 5.5);
				ribbon.lineTo(15, cy + 5.5);
				ribbon.lineTo(11, cy + 2.5);
				ribbon.lineTo(7, cy + 5.5);
				ribbon.closeSubpath();
				p.setPen(Qt::NoPen);
				p.setBrush(t.color("accent"));
				p.drawPath(ribbon);
			}
			if (number == m_executionLine) {
				QPainterPath arrow;
				const qreal cy = top + lineHeight / 2.0;
				arrow.moveTo(4, cy - 5);
				arrow.lineTo(12, cy - 5);
				arrow.lineTo(17, cy);
				arrow.lineTo(12, cy + 5);
				arrow.lineTo(4, cy + 5);
				arrow.closeSubpath();
				QColor c = t.color("debugCurrentLine");
				c.setAlpha(255);
				p.setPen(Qt::NoPen);
				p.setBrush(c);
				p.drawPath(arrow);
			}
			// Folding chevron.
			const bool folded = isFolded(block);
			const bool showControls = m_opt.folding && m_opt.foldControls != QLatin1String("never")
				&& (m_opt.foldControls == QLatin1String("always") || hovered || active);
			if (m_opt.folding && (folded || (showControls && isFoldable(block)))) {
				const QString icon = folded ? QStringLiteral("chevron-right") : QStringLiteral("chevron-down");
				const QColor c = folded ? t.color("accent") : t.color("editorLineNumber").lighter(160);
				const int size = qMin(14, lineHeight);
				p.drawPixmap(QRectF(w - foldZone + 4, top + (lineHeight - size) / 2.0, size, size).toRect(), RYTE_THEME.pixmap(icon, size, c));
			}
		}
		block = block.next();
		top += height;
	}
}

void CodeEditor::gutterClicked(const QPoint &pos)
{
	QTextCursor c = cursorForPosition(QPoint(0, pos.y()));
	const QTextBlock block = c.block();
	// The thin git bar at the very left: what changed there (revert it, see it).
	if (m_opt.gitDecorations && m_opt.glyphMargin && pos.x() < 7 && m_lineChanges.contains(block.blockNumber())) {
		emit gitChangeClicked(block.blockNumber(), m_gutter->mapToGlobal(pos));
		return;
	}
	if (m_opt.glyphMargin && pos.x() < kLeftZone) {
		FoldData *data = blockData(block, true);
		data->breakpoint = !data->breakpoint;
		m_gutter->update();
		const QList<int> lines = breakpointLines();
		m_breakpointCount = int(lines.size());
		emit breakpointsEdited(lines);
		return;
	}
	if (m_opt.folding && pos.x() >= m_gutter->width() - kFoldZone) {
		if (isFolded(block) || isFoldable(block)) {
			toggleFold(block);
		}
		return;
	}
	// Clicking a line number selects the line.
	c.movePosition(QTextCursor::StartOfBlock);
	c.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

// ---------------------------------------------------------------------------
// Folding
// ---------------------------------------------------------------------------

bool CodeEditor::isFolded(const QTextBlock &block) const
{
	const auto *data = dynamic_cast<FoldData *>(block.userData());
	return data && data->folded;
}

void CodeEditor::setFolded(const QTextBlock &block, bool folded)
{
	QTextBlock b = block;
	auto *data = dynamic_cast<FoldData *>(b.userData());
	if (!data) {
		data = new FoldData;
		b.setUserData(data);
	}
	data->folded = folded;
}

QTextBlock CodeEditor::foldEnd(const QTextBlock &block) const
{
	const QString text = block.text();
	if (text.trimmed().isEmpty()) {
		return {};
	}
	// Syntax-defined regions (braces, tags, #region, …) from the language definition.
	if (!m_opt.folding) {
		return {};
	}
	if (!m_lang->indentationFolding && !m_opt.foldByIndentation && m_highlighter->startsFoldingRegion(block)) {
		const QTextBlock end = m_highlighter->findFoldingRegionEnd(block);
		if (end.isValid() && end.blockNumber() > block.blockNumber() + 1) {
			// Keep the closing line (e.g. "}") visible.
			const QString closing = end.text().trimmed();
			const bool closerOnly = closing.size() <= 3 || closing.startsWith(QLatin1Char('}')) || closing.startsWith(QLatin1String("</"));
			return closerOnly ? end.previous() : end;
		}
		if (end.isValid() && end.blockNumber() == block.blockNumber() + 1) {
			return end;
		}
		return {};
	}
	const bool useIndentation = m_opt.foldByIndentation || m_lang->indentationFolding || !m_highlighter->definition().foldingEnabled();
	if (!useIndentation) {
		return {};
	}
	// Indentation based.
	const int base = indentWidth(text, m_tabSize);
	QTextBlock last = block;
	for (QTextBlock b = block.next(); b.isValid(); b = b.next()) {
		if (b.text().trimmed().isEmpty()) {
			continue;
		}
		if (indentWidth(b.text(), m_tabSize) <= base) {
			break;
		}
		last = b;
	}
	return last.blockNumber() > block.blockNumber() ? last : QTextBlock();
}

bool CodeEditor::isFoldable(const QTextBlock &block) const
{
	// Cheap check for syntax regions; only indentation folding needs a scan.
	if (!m_lang->indentationFolding && m_highlighter->startsFoldingRegion(block)) {
		return true;
	}
	return foldEnd(block).isValid();
}

void CodeEditor::relayoutAfterFold(const QTextBlock &from)
{
	const QTextBlock end = foldEnd(from);
	const int start = from.position();
	const int stop = end.isValid() ? end.position() + end.length() : start + from.length();
	document()->markContentsDirty(start, stop - start);
	viewport()->update();
	m_gutter->update();
	m_minimap->scheduleRender();
	moveCaret(false);
}

void CodeEditor::toggleFold(const QTextBlock &block)
{
	const QTextBlock end = foldEnd(block);
	if (!end.isValid()) {
		return;
	}
	const bool fold = !isFolded(block);
	setFolded(block, fold);
	for (QTextBlock b = block.next(); b.isValid() && b.blockNumber() <= end.blockNumber(); b = b.next()) {
		b.setVisible(!fold);
		if (!fold && isFolded(b)) {
			// Keep nested folds collapsed.
			const QTextBlock innerEnd = foldEnd(b);
			if (innerEnd.isValid()) {
				b = innerEnd;
			}
		}
	}
	if (fold) {
		const int cursorBlock = textCursor().blockNumber();
		if (cursorBlock > block.blockNumber() && cursorBlock <= end.blockNumber()) {
			QTextCursor c(block);
			c.movePosition(QTextCursor::EndOfBlock);
			setTextCursor(c);
		}
	}
	relayoutAfterFold(block);
}

void CodeEditor::foldAtCursor(bool fold)
{
	QTextBlock b = textCursor().block();
	// Walk up to the nearest enclosing foldable block.
	for (int guard = 0; b.isValid() && guard < 5000; b = b.previous(), ++guard) {
		const QTextBlock end = foldEnd(b);
		if (end.isValid() && end.blockNumber() >= textCursor().blockNumber() && isFolded(b) != fold) {
			toggleFold(b);
			return;
		}
		if (end.isValid() && isFolded(b) == fold && b == textCursor().block()) {
			return;
		}
	}
}

void CodeEditor::foldAll()
{
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		if (b.isVisible() && !isFolded(b) && indentWidth(b.text(), m_tabSize) == 0 && isFoldable(b)) {
			toggleFold(b);
		}
	}
}

void CodeEditor::unfoldAll()
{
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		if (isFolded(b)) {
			setFolded(b, false);
		}
		b.setVisible(true);
	}
	document()->markContentsDirty(0, document()->characterCount());
	viewport()->update();
	m_gutter->update();
	m_minimap->scheduleRender();
}

// ---------------------------------------------------------------------------
// Selections, brackets, diagnostics
// ---------------------------------------------------------------------------

void CodeEditor::onCursorMoved()
{
	if (m_opt.typewriter && !textCursor().hasSelection() && m_extraCursors.isEmpty()) {
		centerCursor();
	}
	if (!m_inKeyPress && !m_ghostAccepting) {
		if (m_ghost.position >= 0 && m_ghost.position != textCursor().position()) {
			clearGhost();
		}
		if (isSuggestOpen() && !m_snippetChoice) {
			refilterSuggest();
		}
	}
	if (!m_annotations.isEmpty()) {
		viewport()->update();
	}
	scheduleServerHighlights();
	updateExtraSelections();
	keepSurroundingLines();
	if (m_focusMode) {
		viewport()->update(); // the dimmed part follows the cursor's block
	}
	moveCaret(true);
	restartBlink();
	const QTextCursor c = textCursor();
	emit cursorInfoChanged(c.blockNumber() + 1, c.positionInBlock() + 1, int(c.selectedText().size()), cursorCount());
	m_gutter->update();
}

QString CodeEditor::wordUnderCursor(QTextCursor *range) const
{
	QTextCursor c = textCursor();
	const QString text = c.block().text();
	int start = c.positionInBlock();
	int end = start;
	while (start > 0 && isWordChar(text[start - 1])) {
		--start;
	}
	while (end < text.size() && isWordChar(text[end])) {
		++end;
	}
	if (range) {
		*range = QTextCursor(c.block());
		range->setPosition(c.block().position() + start);
		range->setPosition(c.block().position() + end, QTextCursor::KeepAnchor);
	}
	return text.mid(start, end - start);
}

void CodeEditor::updateExtraSelections()
{
	const Theme &t = RYTE_THEME.theme();
	QList<QTextEdit::ExtraSelection> selections;

	if (m_opt.lineHighlight == QLatin1String("line") || m_opt.lineHighlight == QLatin1String("all")) {
		QTextEdit::ExtraSelection currentLine;
		currentLine.format.setBackground(t.color("editorLineHighlight"));
		currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
		currentLine.cursor = textCursor();
		currentLine.cursor.clearSelection();
		selections << currentLine;
	}

	// Other occurrences of a single-line selection (visible area only).
	const QString selectedText = textCursor().selectedText();
	if (m_opt.selectionHighlight && selectedText.size() >= 2 && !selectedText.contains(QChar::ParagraphSeparator) && selectedText.trimmed().size() > 0) {
		QColor bg = t.color("selection");
		bg.setAlpha(qMax(24, bg.alpha() / 2));
		QTextBlock block = firstVisibleBlock();
		const int bottom = viewport()->height();
		int count = 0;
		while (block.isValid() && blockBoundingGeometry(block).translated(contentOffset()).top() < bottom && count < 400) {
			int from = 0;
			const QString text = block.text();
			while (block.isVisible() && (from = int(text.indexOf(selectedText, from))) >= 0 && count < 400) {
				const int start = block.position() + from;
				if (start != textCursor().selectionStart()) {
					QTextEdit::ExtraSelection sel;
					sel.format.setBackground(bg);
					sel.cursor = QTextCursor(block);
					sel.cursor.setPosition(start);
					sel.cursor.setPosition(start + int(selectedText.size()), QTextCursor::KeepAnchor);
					selections << sel;
					++count;
				}
				from += int(selectedText.size());
			}
			block = block.next();
		}
	}

	// Occurrences of the symbol from the language server, reads and writes told apart.
	if (m_wordHighlight && hasServerHighlights()) {
		QColor read = t.color("selection");
		read.setAlpha(qMax(24, read.alpha() / 2));
		QColor write = t.color("selection");
		write.setAlpha(qMin(255, qMax(48, int(write.alpha() * 0.9))));
		for (const ServerHighlight &h : std::as_const(m_serverHighlights)) {
			QTextEdit::ExtraSelection sel;
			sel.format.setBackground(h.write ? write : read);
			if (h.write) {
				sel.format.setFontUnderline(true);
				sel.format.setUnderlineColor(t.color("accent"));
			}
			sel.cursor = h.range;
			selections << sel;
		}
	}
	// Occurrences of the word under the cursor (visible area only), when no server answers that.
	if (m_wordHighlight && !hasServerHighlights() && !(m_lsp && m_lsp->hasCapability(QStringLiteral("documentHighlightProvider")))
		&& !textCursor().hasSelection() && m_extraCursors.isEmpty()) {
		const QString word = wordUnderCursor();
		if (word.size() >= 2 && (word.at(0).isLetter() || word.at(0) == QLatin1Char('_'))) {
			const QRegularExpression re(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)));
			QColor bg = t.color("selection");
			bg.setAlpha(qMax(24, bg.alpha() / 2));
			QTextBlock block = firstVisibleBlock();
			const int bottom = viewport()->height();
			int count = 0;
			while (block.isValid() && blockBoundingGeometry(block).translated(contentOffset()).top() < bottom && count < 400) {
				if (block.isVisible()) {
					auto it = re.globalMatch(block.text());
					while (it.hasNext()) {
						const QRegularExpressionMatch m = it.next();
						QTextEdit::ExtraSelection sel;
						sel.format.setBackground(bg);
						sel.cursor = QTextCursor(block);
						sel.cursor.setPosition(block.position() + m.capturedStart());
						sel.cursor.setPosition(block.position() + m.capturedEnd(), QTextCursor::KeepAnchor);
						selections << sel;
						++count;
					}
				}
				block = block.next();
			}
		}
	}

	if (m_executionLine >= 0 && m_executionLine < blockCount()) {
		QTextEdit::ExtraSelection exec;
		exec.format.setBackground(t.color("debugCurrentLine"));
		exec.format.setProperty(QTextFormat::FullWidthSelection, true);
		exec.cursor = QTextCursor(document()->findBlockByNumber(m_executionLine));
		selections << exec;
	}

	selections << m_findSelections;

	// Extra cursors' selections.
	for (const QTextCursor &c : m_extraCursors) {
		if (c.hasSelection()) {
			QTextEdit::ExtraSelection sel;
			sel.format.setBackground(t.color("editorSelection"));
			sel.cursor = c;
			selections << sel;
		}
	}

	// Bracket matching.
	const QTextBlock cursorBlock = textCursor().block();
	const int posInBlock = textCursor().positionInBlock();
	auto matchAt = [&](int at) -> bool {
		const QString text = cursorBlock.text();
		if (at < 0 || at >= text.size()) {
			return false;
		}
		const QChar c = text[at];
		static const QString opens = QStringLiteral("([{");
		static const QString closes = QStringLiteral(")]}");
		int dir = 0;
		QChar open, close;
		if (opens.contains(c)) {
			dir = 1;
			open = c;
			close = closes[opens.indexOf(c)];
		} else if (closes.contains(c)) {
			dir = -1;
			close = c;
			open = opens[closes.indexOf(c)];
		} else {
			return false;
		}
		int depth = 0;
		int steps = 0;
		QTextBlock b = cursorBlock;
		int i = at;
		while (b.isValid() && steps < 50000) {
			const QString bt = b.text();
			for (; i >= 0 && i < bt.size() && steps < 50000; i += dir, ++steps) { // a minified line can be megabytes
				if (bt[i] == open) {
					depth += dir;
				} else if (bt[i] == close) {
					depth -= dir;
				}
				if (depth == 0) {
					for (int p : { cursorBlock.position() + at, b.position() + i }) {
						QTextEdit::ExtraSelection sel;
						sel.format.setBackground(t.color("editorBracketMatch"));
						sel.format.setFontWeight(QFont::Bold);
						sel.cursor = textCursor();
						sel.cursor.setPosition(p);
						sel.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
						selections << sel;
					}
					return true;
				}
			}
			b = dir > 0 ? b.next() : b.previous();
			if (b.isValid()) {
				i = dir > 0 ? 0 : int(b.text().size()) - 1;
			}
		}
		return false;
	};
	if (m_opt.matchBrackets && !matchAt(posInBlock)) {
		matchAt(posInBlock - 1);
	}

	for (const LspDiagnostic &d : m_opt.diagUnderline ? m_diagnostics : QList<LspDiagnostic>()) {
		QTextEdit::ExtraSelection sel;
		sel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
		sel.format.setUnderlineColor(severityColor(d.severity));
		sel.cursor = QTextCursor(document());
		const int start = positionFor(d.line, d.character);
		int end = positionFor(d.endLine, d.endCharacter);
		if (end <= start) {
			end = qMin(start + 1, document()->characterCount() - 1);
		}
		sel.cursor.setPosition(start);
		sel.cursor.setPosition(end, QTextCursor::KeepAnchor);
		selections << sel;
	}

	// Unused code (LSP "unnecessary" tag): fade it to muted text, like VS Code.
	for (const LspDiagnostic &d : m_diagnostics) {
		if (!d.unnecessary)
			continue;
		QTextEdit::ExtraSelection sel;
		sel.format.setForeground(RYTE_THEME.theme().color("textMuted"));
		sel.cursor = QTextCursor(document());
		const int start = positionFor(d.line, d.character);
		int end = positionFor(d.endLine, d.endCharacter);
		if (end <= start)
			end = qMin(start + 1, document()->characterCount() - 1);
		sel.cursor.setPosition(start);
		sel.cursor.setPosition(end, QTextCursor::KeepAnchor);
		selections << sel;
	}

	appendExtensionSelections(selections);
	appendSnippetSelections(selections);
	addConvenienceSelections(selections);
	// Keep Qt's text formatting, and paint background shapes beneath it ourselves.
	for (auto &selection : selections) {
		const QBrush background = selection.format.background();
		if (background.style() != Qt::NoBrush && background.color().alpha() > 0) {
			selection.format.setProperty(kRoundedBackground, background);
			selection.format.setBackground(Qt::transparent);
		}
	}
	setExtraSelections(selections);
}

void CodeEditor::setExtensionDecorations(const QString &type, const QJsonObject &style, const QList<ExtensionDecoration> &ranges)
{
	if (ranges.isEmpty()) {
		m_extensionDecorations.remove(type);
	} else {
		m_extensionDecorations.insert(type, ExtensionDecorationSet { style, ranges });
	}
	updateExtraSelections();
	viewport()->update();
}

void CodeEditor::removeExtensionDecorations(const QString &type)
{
	bool changed = false;
	for (auto it = m_extensionDecorations.begin(); it != m_extensionDecorations.end();) {
		if (it.key() == type || (type.endsWith(QLatin1Char('#')) && it.key().startsWith(type))) {
			it = m_extensionDecorations.erase(it);
			changed = true;
		} else {
			++it;
		}
	}
	if (changed) {
		updateExtraSelections();
		viewport()->update();
	}
}

void CodeEditor::appendExtensionSelections(QList<QTextEdit::ExtraSelection> &selections) const
{
	for (const ExtensionDecorationSet &set : m_extensionDecorations) {
		const QJsonObject &s = set.style;
		QTextCharFormat format;
		const QColor bg = Theme::parseColor(s.value(QStringLiteral("backgroundColor")).toString());
		const QColor fg = Theme::parseColor(s.value(QStringLiteral("color")).toString());
		if (bg.isValid()) {
			format.setBackground(bg);
		}
		if (fg.isValid()) {
			format.setForeground(fg);
		}
		const QString weight = s.value(QStringLiteral("fontWeight")).toString();
		if (weight == QLatin1String("bold") || weight.toInt() >= 600) {
			format.setFontWeight(QFont::Bold);
		}
		if (s.value(QStringLiteral("fontStyle")).toString() == QLatin1String("italic")) {
			format.setFontItalic(true);
		}
		const QString decoration = s.value(QStringLiteral("textDecoration")).toString();
		if (decoration.contains(QLatin1String("line-through"))) {
			format.setFontStrikeOut(true);
		}
		const QColor border = Theme::parseColor(s.value(QStringLiteral("borderColor")).toString());
		if (decoration.contains(QLatin1String("underline")) || !s.value(QStringLiteral("border")).toString().isEmpty() || border.isValid()) {
			format.setUnderlineStyle(decoration.contains(QLatin1String("wavy")) ? QTextCharFormat::WaveUnderline : QTextCharFormat::SingleUnderline);
			format.setUnderlineColor(border.isValid() ? border : fg);
		}
		const bool wholeLine = s.value(QStringLiteral("isWholeLine")).toBool();
		if (wholeLine) {
			format.setProperty(QTextFormat::FullWidthSelection, true);
		}
		for (const ExtensionDecoration &d : set.ranges) {
			QTextEdit::ExtraSelection sel;
			sel.format = format;
			sel.cursor = d.range;
			if (wholeLine) {
				sel.cursor.clearSelection();
			}
			selections << sel;
		}
	}
}

void CodeEditor::paintExtensionDecorations(QPainter &p)
{
	if (m_extensionDecorations.isEmpty()) {
		return;
	}
	const QRect area = viewport()->rect();
	QFont font = this->font();
	font.setItalic(true);
	p.setFont(font);
	for (const ExtensionDecorationSet &set : std::as_const(m_extensionDecorations)) {
		const QColor styleColor = Theme::parseColor(set.style.value(QStringLiteral("afterColor")).toString());
		const QColor color = styleColor.isValid() ? styleColor : RYTE_THEME.theme().color("textMuted");
		const QString styleAfter = set.style.value(QStringLiteral("after")).toString();
		for (const ExtensionDecoration &d : set.ranges) {
			const QString text = d.after.isEmpty() ? styleAfter : d.after;
			if (text.isEmpty()) {
				continue;
			}
			QTextCursor end(document());
			end.setPosition(d.range.selectionEnd());
			const QRect r = cursorRect(end);
			if (r.bottom() < area.top() || r.top() > area.bottom()) {
				continue;
			}
			p.setPen(color);
			p.drawText(QRect(r.right() + 6, r.top(), area.width(), r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
		}
	}
}

int CodeEditor::positionFor(int line, int character) const
{
	const QTextBlock block = document()->findBlockByNumber(qBound(0, line, qMax(0, blockCount() - 1)));
	return block.position() + qBound(0, character, qMax(0, block.length() - 1));
}

void CodeEditor::setFindHighlights(const QString &term, bool caseSensitive, bool regex)
{
	m_findSelections.clear();
	if (!term.isEmpty()) {
		QTextDocument::FindFlags flags;
		if (caseSensitive) {
			flags |= QTextDocument::FindCaseSensitively;
		}
		QTextCursor c(document());
		int guard = 0;
		while (guard++ < 5000) {
			c = regex ? document()->find(QRegularExpression(term, caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption), c, flags)
					  : document()->find(term, c, flags);
			if (c.isNull() || !c.hasSelection()) {
				break;
			}
			QTextEdit::ExtraSelection sel;
			sel.format.setBackground(RYTE_THEME.theme().color("editorFindMatch"));
			sel.cursor = c;
			m_findSelections << sel;
		}
	}
	updateExtraSelections();
}

// ---------------------------------------------------------------------------
// Painting: indent guides, fold markers, carets
// ---------------------------------------------------------------------------

void CodeEditor::setLineAnnotations(const QHash<int, QString> &annotations)
{
	m_annotations = annotations;
	viewport()->update();
}

void CodeEditor::setDecorations(const QHash<int, QColor> &lines, const QList<RangeMark> &ranges)
{
	m_lineMarks = lines;
	m_rangeMarks = ranges;
	viewport()->update();
}

void CodeEditor::paintEvent(QPaintEvent *event)
{
	if (!m_lineMarks.isEmpty() || !m_rangeMarks.isEmpty() || !m_conflicts.isEmpty()) {
		// Under the text: the base class paints the text over these.
		QPainter bg(viewport());
		const QRect area = event->rect();
		if (!m_conflicts.isEmpty()) {
			paintConflictBackgrounds(bg, area);
		}
		QTextBlock block = firstVisibleBlock();
		qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
		while (block.isValid() && top <= area.bottom()) {
			const qreal height = blockBoundingRect(block).height();
			if (block.isVisible() && m_lineMarks.contains(block.blockNumber())) {
				bg.fillRect(QRectF(0, top, viewport()->width(), height), m_lineMarks.value(block.blockNumber()));
			}
			block = block.next();
			top += height;
		}
		for (const RangeMark &r : std::as_const(m_rangeMarks)) {
			QTextCursor c(document());
			c.setPosition(qMin(r.position, document()->characterCount() - 1));
			const QRect a = cursorRect(c);
			c.setPosition(qMin(r.position + r.length, document()->characterCount() - 1));
			const QRect b = cursorRect(c);
			if (a.bottom() < area.top() || a.top() > area.bottom() || a.top() != b.top()) {
				continue;
			}
			bg.fillRect(QRect(QPoint(a.left(), a.top()), QPoint(qMax(b.left(), a.left() + 2), a.bottom())), r.color);
		}
	}
	{
		QPainter under(viewport());
		paintTextDecorations(under, event->rect(), true);
		under.setRenderHint(QPainter::Antialiasing);
		under.setPen(Qt::NoPen);
		const auto paintSelection = [&](const QTextCursor &cursor, const QBrush &background, bool fullWidth) {
			if (!cursor.hasSelection() && !fullWidth) {
				return;
			}
			under.setBrush(background);
			QTextBlock block = firstVisibleBlock();
			while (block.isValid()) {
				const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
				if (geometry.top() > event->rect().bottom()) {
					break;
				}
				const int start = cursor.selectionStart() - block.position();
				const int end = cursor.selectionEnd() - block.position();
				if (block.isVisible() && end >= 0 && start < block.length() && geometry.bottom() >= event->rect().top()) {
					QTextLayout *layout = block.layout();
					const QString text = block.text();
					const bool bidi = std::any_of(text.cbegin(), text.cend(), [](QChar ch) {
						return ch.direction() == QChar::DirR || ch.direction() == QChar::DirAL
							|| ch.direction() == QChar::DirRLE || ch.direction() == QChar::DirRLO || ch.direction() == QChar::DirRLI;
					});
					if (bidi && !fullWidth) {
						// Qt resolves disjoint visual runs; endpoint rectangles cannot represent mixed-direction selections.
						QTextLayout::FormatRange range;
						range.start = qMax(0, start);
						range.length = qMin(end, int(text.size())) - range.start;
						if (range.length > 0) {
							// Render only native selection backgrounds here; the editor paints glyphs once below.
							QTextCharFormat invisible;
							invisible.setForeground(Qt::transparent);
							invisible.setBackground(Qt::transparent);
							invisible.setTextOutline(Qt::NoPen);
							invisible.setUnderlineStyle(QTextCharFormat::NoUnderline);
							invisible.setFontStrikeOut(false);
							invisible.setFontOverline(false);
							range.format = invisible;
							range.format.setBackground(background);
							QList<QTextLayout::FormatRange> backgrounds;
							if (range.start > 0) {
								backgrounds.append({ 0, range.start, invisible });
							}
							backgrounds.append(range);
							const int after = range.start + range.length;
							if (after < text.size()) {
								backgrounds.append({ after, int(text.size()) - after, invisible });
							}
							layout->draw(&under, geometry.topLeft(), backgrounds, event->rect());
						}
						block = block.next();
						continue;
					}
					for (int n = 0; n < layout->lineCount(); ++n) {
						const QTextLine line = layout->lineAt(n);
						const int from = qMax(start, line.textStart());
						const int to = qMin(end, line.textStart() + line.textLength());
						QRectF rect;
						if (fullWidth && (from < to || (!cursor.hasSelection() && cursor.block() == block && layout->lineForTextPosition(cursor.positionInBlock()).lineNumber() == n))) {
							rect = QRectF(2, geometry.top() + line.y(), viewport()->width() - 4, line.height());
						} else if (from < to) {
							const qreal a = line.cursorToX(from);
							const qreal b = line.cursorToX(to);
							rect = QRectF(geometry.left() + qMin(a, b), geometry.top() + line.y(), qAbs(b - a), line.height());
						} else if (start <= line.textStart() && end > line.textStart() && line.textLength() == 0) {
							rect = QRectF(geometry.left(), geometry.top() + line.y(), fontMetrics().horizontalAdvance(QLatin1Char(' ')), line.height());
						}
						if (!rect.isEmpty()) {
							const qreal radius = qMin<qreal>(RYTE_THEME.theme().radiusSmall, qMin(rect.width(), rect.height()) / 2);
							under.drawRoundedRect(rect, radius, radius);
						}
					}
				}
				block = block.next();
			}
		};
		for (const auto &selection : extraSelections()) {
			const QVariant background = selection.format.property(kRoundedBackground);
			if (background.isValid()) {
				paintSelection(selection.cursor, qvariant_cast<QBrush>(background), selection.format.boolProperty(QTextFormat::FullWidthSelection));
			}
		}
		paintSelection(textCursor(), RYTE_THEME.theme().color("editorSelection"), false);
	}
	QPlainTextEdit::paintEvent(event);

	const Theme &t = RYTE_THEME.theme();
	QPainter p(viewport());
	paintTextDecorations(p, event->rect(), false);
	paintConflictActions(p);
	paintLspDecorations(p);
	paintExtensionDecorations(p);
	paintGhost(p);
	// Git blame of the cursor line, muted, after its text. Edits shift lines, so only while saved.
	if (!m_annotations.isEmpty() && !document()->isModified() && m_conflicts.isEmpty()) {
		const QTextCursor caret = textCursor();
		const auto annotation = m_annotations.constFind(caret.blockNumber());
		if (annotation != m_annotations.constEnd()) {
			QTextCursor end(caret.block());
			end.movePosition(QTextCursor::EndOfBlock);
			const QRect r = cursorRect(end);
			QColor muted = t.color("textMuted");
			muted.setAlpha(170);
			p.setPen(muted);
			QFont f = font();
			f.setItalic(true);
			p.setFont(f);
			p.drawText(QRect(r.right() + 40, r.top(), viewport()->width(), r.height()), Qt::AlignVCenter | Qt::AlignLeft, annotation.value());
			p.setFont(font());
		}
	}
	// Secrets covered with dots, except on the cursor's line and the line under the mouse.
	if (!m_masked.isEmpty()) {
		const int cursorLine = textCursor().blockNumber();
		const QColor cover = t.color("editorBackground").alpha() > 0 ? t.color("editorBackground") : QColor(Qt::black);
		QColor dots = t.color("textMuted");
		for (const QTextCursor &range : std::as_const(m_masked)) {
			QTextCursor start(document());
			start.setPosition(range.selectionStart());
			QTextCursor end(document());
			end.setPosition(range.selectionEnd());
			const int line = start.blockNumber();
			if (!range.hasSelection() || line != end.blockNumber() || line == cursorLine || line == m_maskHoverLine) {
				continue;
			}
			const QRect a = cursorRect(start);
			const QRect b = cursorRect(end);
			if (a.bottom() < event->rect().top() || a.top() > event->rect().bottom()) {
				continue;
			}
			const QRect area(QPoint(a.left(), a.top()), QPoint(b.left(), a.bottom()));
			p.fillRect(area, cover);
			p.setPen(dots);
			const QFontMetrics fm(font());
			const QString bullets = QString(qMax(1, area.width() / qMax(1, fm.horizontalAdvance(QChar(0x2022)))), QChar(0x2022));
			p.drawText(area, Qt::AlignLeft | Qt::AlignVCenter, bullets);
		}
	}
	paintMosaics(p, event->rect());
	// Debugger inline values, muted after the end of each line.
	if (!m_inlineValues.isEmpty()) {
		QFont f = font();
		f.setItalic(true);
		p.setFont(f);
		const QFontMetricsF fm(f);
		QColor fg = t.color("accent");
		fg.setAlpha(200);
		QColor bg = t.color("accent");
		bg.setAlpha(28);
		for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
			const QRectF box = blockBoundingGeometry(b).translated(contentOffset());
			if (box.top() > event->rect().bottom()) {
				break;
			}
			const auto value = m_inlineValues.constFind(b.blockNumber());
			if (!b.isVisible() || value == m_inlineValues.constEnd()) {
				continue;
			}
			QTextCursor end(b);
			end.movePosition(QTextCursor::EndOfBlock);
			const QRect r = cursorRect(end);
			const QString text = fm.elidedText(value.value(), Qt::ElideRight, qMax(60.0, viewport()->width() - r.right() - 40.0));
			const QRectF pill(r.right() + 24, r.top() + 1, fm.horizontalAdvance(text) + 10, r.height() - 2);
			p.setPen(Qt::NoPen);
			p.setBrush(bg);
			p.drawRoundedRect(pill, 3, 3);
			p.setPen(fg);
			p.drawText(pill, Qt::AlignCenter, text);
		}
		p.setFont(font());
	}
	const qreal space = QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' '));
	const qreal left = contentOffset().x() + document()->documentMargin();

	// Rulers.
	if (!m_opt.rulers.isEmpty()) {
		QColor ruler = t.color("editorLineNumber");
		ruler.setAlpha(qMin(ruler.alpha(), 110));
		p.setPen(QPen(ruler, 1));
		for (int col : m_opt.rulers) {
			const qreal x = qRound(left + col * space) + 0.5;
			p.drawLine(QPointF(x, event->rect().top()), QPointF(x, event->rect().bottom()));
		}
	}

	QTextBlock block = firstVisibleBlock();
	qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
	int lastIndent = 0;
	QColor guide = t.color("editorLineNumber");
	guide.setAlpha(qMin(guide.alpha(), 90));
	QColor activeGuide = t.color("editorLineNumberActive");
	activeGuide.setAlpha(qMin(activeGuide.alpha(), 150));
	// The guide of the block the cursor is in: one level left of the cursor line's indentation.
	int activeLevel = -1;
	if (m_opt.activeGuide) {
		const QString cursorText = textCursor().block().text();
		const int cursorIndent = cursorText.trimmed().isEmpty() ? 0 : indentWidth(cursorText, m_tabSize);
		activeLevel = cursorIndent > 0 ? cursorIndent : -1;
	}
	while (block.isValid() && top <= event->rect().bottom()) {
		const qreal height = blockBoundingRect(block).height();
		if (block.isVisible()) {
			const QString text = block.text();
			if (m_indentGuides) {
				const bool blank = text.trimmed().isEmpty();
				const int indent = blank ? lastIndent : indentWidth(text, m_tabSize);
				p.setPen(QPen(guide, 1));
				for (int level = m_tabSize; level <= indent - (blank ? 0 : 1) && level < 400; level += m_tabSize) {
					const qreal x = qRound(left + (level - m_tabSize) * space) + 0.5;
					p.setPen(QPen(level == activeLevel ? activeGuide : guideColor(level / qMax(1, m_tabSize) - 1, guide), 1));
					p.drawLine(QPointF(x, top), QPointF(x, top + height));
				}
				if (!blank) {
					lastIndent = indent;
				}
			}
			if (isFolded(block)) {
				// "…" pill after the folded line.
				const QFontMetricsF fm(font());
				const qreal x = left + fm.horizontalAdvance(text) + space * 1.5;
				const QRectF pill(x, top + 2, fm.horizontalAdvance(QStringLiteral(" ⋯ ")) + 6, fm.height() - 4);
				p.setRenderHint(QPainter::Antialiasing);
				QColor bg = t.color("accent");
				bg.setAlpha(40);
				p.setPen(Qt::NoPen);
				p.setBrush(bg);
				p.drawRoundedRect(pill, 4, 4);
				p.setPen(t.color("accent"));
				p.drawText(pill, Qt::AlignCenter, QStringLiteral("⋯"));
			}
		}
		block = block.next();
		top += height;
	}

	// The text an input method is composing: a light box with an underline, the same on
	// Windows and macOS (outside the caret block so it does not blink).
	const QRectF composing = composingRect();
	if (!composing.isNull()) {
		QColor box = t.color("editorSelection");
		box.setAlphaF(box.alphaF() * 0.6);
		p.fillRect(composing, box);
		p.fillRect(QRectF(composing.left(), composing.bottom() - 2, composing.width(), 2), t.color("editorCursor"));
	}

	if (hasFocus() && !isReadOnly() && m_caretOpacity > 0.01) {
		QColor c = t.color("editorCursor");
		c.setAlphaF(c.alphaF() * m_caretOpacity);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(c);
		const QFontMetricsF metrics(font());
		const qreal mWidth = metrics.horizontalAdvance(QLatin1Char('M'));
		// Block and underline carets cover the character after them; Hangul and other wide
		// characters are wider than 'M'.
		const auto widthAt = [&](const QTextCursor &cursor) {
			const QString text = cursor.block().text();
			const int col = cursor.positionInBlock();
			const QChar ch = col < text.size() ? text.at(col) : QChar();
			return ch.isPrint() && !ch.isSpace() && !ch.isSurrogate() ? qMax(mWidth, metrics.horizontalAdvance(ch)) : mWidth;
		};
		qreal charWidth = composing.isNull() ? widthAt(textCursor()) : mWidth;
		const auto caretShape = [&](const QRectF &r) {
			if (m_opt.cursorStyle == QLatin1String("block")) {
				QColor block = c;
				block.setAlphaF(block.alphaF() * 0.55);
				p.setBrush(block);
				p.drawRoundedRect(QRectF(r.left(), r.top(), charWidth, r.height()), 1.5, 1.5);
				p.setBrush(c);
			} else if (m_opt.cursorStyle == QLatin1String("underline")) {
				p.drawRect(QRectF(r.left(), r.bottom() - 2, charWidth, 2));
			} else {
				const qreal width = m_opt.cursorStyle == QLatin1String("line-thin") ? 1.0 : qMax(1, m_opt.cursorWidth);
				p.drawRoundedRect(QRectF(r.left(), r.top(), width, r.height()), 1.0, 1.0);
			}
		};
		caretShape(m_caretRect);
		for (const QTextCursor &extra : m_extraCursors) {
			charWidth = widthAt(extra);
			caretShape(QRectF(cursorRect(extra)));
		}
	}
	// The syllable being composed appears faintly at the other cursors, where it will land.
	if (!m_preeditText.isEmpty() && !m_extraCursors.isEmpty() && isComposing()) {
		QPainter p(viewport());
		QColor faint = RYTE_THEME.theme().color("editorText");
		faint.setAlphaF(0.45);
		p.setPen(faint);
		p.setFont(font());
		const QFontMetricsF fm(font());
		for (const QTextCursor &extra : m_extraCursors) {
			const QRect r = cursorRect(extra);
			p.drawText(QPointF(r.left() + 1, r.top() + (r.height() - fm.height()) / 2 + fm.ascent()), m_preeditText);
			p.drawLine(QPointF(r.left() + 1, r.bottom()), QPointF(r.left() + 1 + fm.horizontalAdvance(m_preeditText), r.bottom()));
		}
	}
	if (m_focusMode) {
		QPainter p(viewport());
		paintFocusDim(p);
	}
}

void CodeEditor::moveCaret(bool animate)
{
	const QRect r = cursorRect();
	const QRectF target(r.left(), r.top(), 2.2, r.height());
	const Theme &t = RYTE_THEME.theme();
	const int ms = t.smoothCaret ? RYTE_THEME.duration(90) : 0;
	if (!animate || ms <= 0 || m_caretRect.isNull() || qAbs(target.top() - m_caretRect.top()) > height()) {
		m_caretAnimation->stop();
		const QRectF old = m_caretRect;
		m_caretRect = target;
		viewport()->update(old.united(target).toAlignedRect().adjusted(-4, -4, int(QFontMetricsF(font()).horizontalAdvance(QLatin1Char('M'))) + 4, 4));
		return;
	}
	m_caretAnimation->stop();
	m_caretAnimation->setStartValue(m_caretRect);
	m_caretAnimation->setEndValue(target);
	m_caretAnimation->setDuration(ms);
	m_caretAnimation->setEasingCurve(QEasingCurve::OutCubic);
	m_caretAnimation->start();
}

void CodeEditor::restartBlink()
{
	m_caretOn = true;
	m_caretFade->stop();
	m_caretOpacity = 1.0;
	if (hasFocus() && m_opt.blinking != QLatin1String("solid")) {
		m_blinkTimer.start();
	} else {
		m_blinkTimer.stop();
	}
	viewport()->update();
}

bool CodeEditor::isComposing() const
{
	const QTextLayout *layout = textCursor().block().layout();
	return layout && !layout->preeditAreaText().isEmpty();
}

void CodeEditor::commitComposition()
{
	if (isComposing()) {
		QGuiApplication::inputMethod()->commit();
	}
}

QRectF CodeEditor::composingRect() const
{
	const QTextBlock block = textCursor().block();
	const QTextLayout *layout = block.layout();
	if (!layout || layout->preeditAreaText().isEmpty()) {
		return QRectF();
	}
	const int start = layout->preeditAreaPosition();
	const int end = start + int(layout->preeditAreaText().size());
	const QTextLine line = layout->lineForTextPosition(start);
	if (!line.isValid()) {
		return QRectF();
	}
	const QPointF origin = blockBoundingGeometry(block).translated(contentOffset()).topLeft();
	const qreal x1 = line.cursorToX(start);
	const qreal x2 = line.cursorToX(end);
	return QRectF(origin.x() + x1, origin.y() + line.y(), x2 - x1, line.height());
}

bool CodeEditor::event(QEvent *event)
{
	// Ctrl+S / Ctrl+Z while a syllable is being composed: finish it first, so it is saved
	// (or undone) too instead of being lost or landing after the command.
	if (event->type() == QEvent::ShortcutOverride && isComposing() && Settings::boolValue("editor.commitCompositionOnShortcut")) {
		const auto *key = static_cast<QKeyEvent *>(event);
		if (key->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) {
			commitComposition();
		}
	}
	return QPlainTextEdit::event(event);
}

void CodeEditor::inputMethodEvent(QInputMethodEvent *event)
{
	const QString commit = event->commitString();
	m_preeditText = event->preeditString();
	recordMacroText(commit);
	// Suggestions and ghost text would sit on top of the syllable being composed, and the
	// Enter that ends a Korean syllable would pick the suggestion instead of a new line.
	if (!event->preeditString().isEmpty() || !commit.isEmpty()) {
		clearGhost();
		dismissSuggest();
	}
	QPlainTextEdit::inputMethodEvent(event);
	// Multiple cursors get the committed text too, like typed text.
	if (!commit.isEmpty() && event->replacementLength() == 0 && !m_extraCursors.isEmpty() && !isReadOnly()) {
		for (QTextCursor &c : m_extraCursors) {
			c.insertText(commit);
		}
		updateExtraSelections();
	}
	// Korean words in the suggestions: typing Hangul opens them like typing Latin letters does.
	if (!commit.isEmpty() && Hangul::hasHangul(commit) && m_opt.quickSuggestions && Settings::boolValue("editor.suggest.hangulWords")
		&& m_extraCursors.isEmpty() && wordPrefix().size() >= qMax(2, m_opt.suggestMinChars)) {
		m_suggestTimer.start();
	}
	// Composing changes what is shown without moving the text cursor, so cursorPositionChanged
	// never comes: put the caret after the composed text and keep it lit while typing.
	moveCaret(false);
	restartBlink();
	viewport()->update();
}

void CodeEditor::focusInEvent(QFocusEvent *event)
{
	QPlainTextEdit::focusInEvent(event);
	moveCaret(false);
	restartBlink();
}

void CodeEditor::focusOutEvent(QFocusEvent *event)
{
	QPlainTextEdit::focusOutEvent(event);
	QTimer::singleShot(0, this, [this] {
		if (!hasFocus() && !(m_suggest && m_suggest->underMouse())) {
			dismissSuggest();
			clearGhost();
		}
	});
	m_blinkTimer.stop();
	viewport()->update();
}

void CodeEditor::wheelEvent(QWheelEvent *event)
{
	if (event->modifiers() & Qt::ControlModifier) {
		if (m_opt.wheelZoom) {
			const int current = RYTE_THEME.theme().editorFontSize;
			Settings::setValue(QStringLiteral("editor.fontSize"), qBound(8, current + (event->angleDelta().y() > 0 ? 1 : -1), 72));
		}
		return;
	}
	const double factor = (event->modifiers() & Qt::AltModifier) ? m_opt.fastScroll : m_opt.wheelSensitivity;
	int deltaY = event->angleDelta().y();
	if ((event->modifiers() & Qt::AltModifier) && deltaY == 0) {
		deltaY = event->angleDelta().x(); // Qt turns Alt+wheel into horizontal scrolling
	}
	const bool smooth = RYTE_THEME.theme().smoothScroll && RYTE_THEME.animationsEnabled();
	if (!event->pixelDelta().isNull() || deltaY == 0) {
		QPlainTextEdit::wheelEvent(event);
		return;
	}
	QScrollBar *bar = verticalScrollBar();
	const int lines = qRound(-deltaY * QApplication::wheelScrollLines() / 120.0 * factor);
	if (!smooth) {
		bar->setValue(qBound(bar->minimum(), bar->value() + (lines == 0 ? (deltaY > 0 ? -1 : 1) : lines), bar->maximum()));
		event->accept();
		return;
	}
	const int base = m_scrollAnimation->state() == QAbstractAnimation::Running ? m_scrollTarget : bar->value();
	m_scrollTarget = qBound(bar->minimum(), base + lines, bar->maximum());
	m_scrollAnimation->stop();
	m_scrollAnimation->setStartValue(bar->value());
	m_scrollAnimation->setEndValue(m_scrollTarget);
	m_scrollAnimation->setDuration(RYTE_THEME.duration(180));
	m_scrollAnimation->setEasingCurve(QEasingCurve::OutCubic);
	m_scrollAnimation->start();
	event->accept();
}

// ---------------------------------------------------------------------------
// Multi-cursor
// ---------------------------------------------------------------------------

void CodeEditor::clearExtraCursors()
{
	if (m_extraCursors.isEmpty()) {
		return;
	}
	m_extraCursors.clear();
	updateExtraSelections();
	viewport()->update();
	onCursorMoved();
}

void CodeEditor::addCursorVertical(int direction)
{
	QTextCursor from = textCursor();
	for (const QTextCursor &c : m_extraCursors) {
		if ((direction < 0 && c.blockNumber() < from.blockNumber()) || (direction > 0 && c.blockNumber() > from.blockNumber())) {
			from = c;
		}
	}
	const QTextBlock target = direction < 0 ? from.block().previous() : from.block().next();
	if (!target.isValid()) {
		return;
	}
	QTextCursor added(target);
	added.setPosition(target.position() + qMin(from.positionInBlock(), target.length() - 1));
	m_extraCursors << added;
	updateExtraSelections();
	viewport()->update();
	emit cursorInfoChanged(textCursor().blockNumber() + 1, textCursor().positionInBlock() + 1, 0, cursorCount());
}

// Pad with spaces so every cursor sits in the same column — tidy multi-cursor edits into a block.
void CodeEditor::alignCursors()
{
	if (isReadOnly() || cursorCount() < 2)
		return;
	QList<QTextCursor> all = m_extraCursors;
	all << textCursor();
	int maxCol = 0;
	for (const QTextCursor &c : all)
		maxCol = qMax(maxCol, c.positionInBlock());
	// Insert at the furthest position first, so earlier insertions don't shift the ones still to come.
	std::sort(all.begin(), all.end(), [](const QTextCursor &a, const QTextCursor &b) { return a.position() > b.position(); });
	QTextCursor edit(document());
	edit.beginEditBlock();
	for (const QTextCursor &c : all) {
		const int pad = maxCol - c.positionInBlock(); // shortcut: column by character count, not tab-expanded width
		if (pad > 0) {
			edit.setPosition(c.position());
			edit.insertText(QString(pad, QLatin1Char(' ')));
		}
	}
	edit.endEditBlock();
	updateExtraSelections();
	viewport()->update();
}

void CodeEditor::addNextOccurrence()
{
	QTextCursor primary = textCursor();
	if (!primary.hasSelection()) {
		QTextCursor range;
		if (wordUnderCursor(&range).isEmpty()) {
			return;
		}
		setTextCursor(range);
		return;
	}
	const QString term = primary.selectedText();
	int from = primary.selectionEnd();
	for (const QTextCursor &c : m_extraCursors) {
		from = qMax(from, c.selectionEnd());
	}
	QTextCursor start(document());
	start.setPosition(from);
	QTextCursor found = document()->find(term, start, QTextDocument::FindCaseSensitively);
	if (found.isNull()) {
		found = document()->find(term, QTextCursor(document()), QTextDocument::FindCaseSensitively);
	}
	if (found.isNull()) {
		return;
	}
	auto same = [&](const QTextCursor &c) { return c.selectionStart() == found.selectionStart(); };
	if (same(primary) || std::any_of(m_extraCursors.begin(), m_extraCursors.end(), same)) {
		emit statusMessage(tr("All occurrences are selected"));
		return;
	}
	m_extraCursors << primary;
	setTextCursor(found);
	ensureCursorVisible();
}

void CodeEditor::selectAllOccurrences()
{
	QTextCursor primary = textCursor();
	if (!primary.hasSelection()) {
		QTextCursor range;
		if (wordUnderCursor(&range).isEmpty()) {
			return;
		}
		primary = range;
	}
	const QString term = primary.selectedText();
	m_extraCursors.clear();
	QTextCursor c(document());
	while (m_extraCursors.size() < 5000) {
		c = document()->find(term, c, QTextDocument::FindCaseSensitively);
		if (c.isNull()) {
			break;
		}
		if (c.selectionStart() != primary.selectionStart()) {
			m_extraCursors << c;
		}
	}
	setTextCursor(primary);
	updateExtraSelections();
	emit statusMessage(tr("%n cursor(s)", nullptr, cursorCount()));
}

bool CodeEditor::handleMultiCursorKey(QKeyEvent *event)
{
	const Qt::KeyboardModifiers mods = event->modifiers();
	if (event->key() == Qt::Key_Escape) {
		clearExtraCursors();
		return true;
	}
	const bool shift = mods & Qt::ShiftModifier;
	const QTextCursor::MoveMode mode = shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
	QList<QTextCursor> all = m_extraCursors;
	all << textCursor();

	auto move = [&](QTextCursor::MoveOperation op) {
		for (QTextCursor &c : all) {
			c.movePosition(op, mode);
		}
	};
	// Copy and paste with several cursors: one line per cursor, like VS Code.
	if (event->matches(QKeySequence::Paste)) {
		return pasteIntoCursors();
	}
	if (event->matches(QKeySequence::Copy)) {
		QList<QTextCursor> ordered = all;
		std::sort(ordered.begin(), ordered.end(), [](const QTextCursor &a, const QTextCursor &b) { return a.position() < b.position(); });
		QStringList parts;
		for (const QTextCursor &c : std::as_const(ordered)) {
			parts << (c.hasSelection() ? c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')) : c.block().text());
		}
		QApplication::clipboard()->setText(parts.join(QLatin1Char('\n')));
		return true;
	}
	QTextCursor group(document());
	bool handled = true;
	const QString text = event->text();
	const bool plainTyping = !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));

	switch (event->key()) {
	case Qt::Key_Left: move(QTextCursor::Left); break;
	case Qt::Key_Right: move(QTextCursor::Right); break;
	case Qt::Key_Up: move(QTextCursor::Up); break;
	case Qt::Key_Down: move(QTextCursor::Down); break;
	case Qt::Key_Home: move(QTextCursor::StartOfBlock); break;
	case Qt::Key_End: move(QTextCursor::EndOfBlock); break;
	case Qt::Key_Backspace:
	case Qt::Key_Delete:
		group.beginEditBlock();
		for (QTextCursor &c : all) {
			if (c.hasSelection()) {
				c.removeSelectedText();
			} else if (event->key() == Qt::Key_Backspace) {
				c.deletePreviousChar();
			} else {
				c.deleteChar();
			}
		}
		group.endEditBlock();
		break;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		group.beginEditBlock();
		for (QTextCursor &c : all) {
			c.insertText(QLatin1Char('\n') + lineIndent(c.block()));
		}
		group.endEditBlock();
		break;
	case Qt::Key_Tab:
		group.beginEditBlock();
		for (QTextCursor &c : all) {
			c.insertText(indentUnit());
		}
		group.endEditBlock();
		break;
	default:
		if (plainTyping && !text.isEmpty() && text.at(0).isPrint()) {
			group.beginEditBlock();
			for (QTextCursor &c : all) {
				c.insertText(text);
			}
			group.endEditBlock();
		} else {
			handled = false;
		}
		break;
	}
	if (!handled) {
		return false;
	}
	// Merge cursors that collapsed onto the same position.
	QList<QTextCursor> unique;
	for (const QTextCursor &c : all) {
		const bool dup = m_opt.mergeCursors && std::any_of(unique.begin(), unique.end(), [&](const QTextCursor &u) { return u.position() == c.position(); });
		if (!dup) {
			unique << c;
		}
	}
	const QTextCursor primary = unique.takeLast();
	m_extraCursors = unique;
	setTextCursor(primary);
	updateExtraSelections();
	viewport()->update();
	return true;
}

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------

QString CodeEditor::indentUnit() const
{
	return m_insertSpaces ? QString(m_tabSize, QLatin1Char(' ')) : QStringLiteral("\t");
}

QString CodeEditor::lineIndent(const QTextBlock &block) const
{
	const QString text = block.text();
	int i = 0;
	while (i < text.size() && (text[i] == QLatin1Char(' ') || text[i] == QLatin1Char('\t'))) {
		++i;
	}
	return text.left(i);
}

bool CodeEditor::handleNewline()
{
	QTextCursor c = textCursor();
	if (!m_opt.autoIndent) {
		c.insertText(QStringLiteral("\n"));
		setTextCursor(c);
		return true;
	}
	const QString indent = lineIndent(c.block());
	const QString before = c.block().text().left(c.positionInBlock()).trimmed();
	const QString after = c.block().text().mid(c.positionInBlock());
	const QChar last = before.isEmpty() ? QChar() : before.back();
	const QChar next = after.isEmpty() ? QChar() : after.front();

	bool extra = last == QLatin1Char('{') || last == QLatin1Char('(') || last == QLatin1Char('[')
		|| std::any_of(m_lang->indentAfter.begin(), m_lang->indentAfter.end(), [&](const QString &s) { return before.endsWith(s); });
	if (m_lang->markup && last == QLatin1Char('>') && !before.endsWith(QLatin1String("/>")) && !before.contains(QLatin1String("</"))) {
		extra = true;
	}

	c.beginEditBlock();
	if (c.hasSelection()) {
		c.removeSelectedText();
	}
	const bool between = extra && ((last == QLatin1Char('{') && next == QLatin1Char('}'))
		|| (last == QLatin1Char('(') && next == QLatin1Char(')')) || (last == QLatin1Char('[') && next == QLatin1Char(']')));
	if (between) {
		c.insertText(QLatin1Char('\n') + indent + indentUnit());
		const int keep = c.position();
		c.insertText(QLatin1Char('\n') + indent);
		c.setPosition(keep);
	} else {
		c.insertText(QLatin1Char('\n') + indent + (extra ? indentUnit() : QString()));
	}
	c.endEditBlock();
	setTextCursor(c);
	return true;
}

bool CodeEditor::handleAutoClose(QKeyEvent *event)
{
	if (!m_autoClose || event->text().size() != 1) {
		return false;
	}
	const QChar ch = event->text().at(0);
	QTextCursor c = textCursor();
	const QString text = c.block().text();
	const int col = c.positionInBlock();
	const QChar next = col < text.size() ? text[col] : QChar();
	const QChar prev = col > 0 ? text[col - 1] : QChar();

	bool isCloser = false;
	for (const QString &pair : m_lang->autoClosePairs) {
		isCloser |= pair.size() == 2 && pair.at(1) == ch;
	}
	if (m_opt.overtype && !c.hasSelection() && next == ch && isCloser) {
		m_autoClosed.removeIf([&](const QTextCursor &closer) { return closer.selectionStart() == c.position(); });
		c.movePosition(QTextCursor::NextCharacter);
		setTextCursor(c);
		return true;
	}

	const QChar close = m_lang->closingFor(ch);
	if (close.isNull()) {
		return false;
	}
	const bool quote = ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`');
	const QString mode = quote ? m_opt.autoCloseQuotes : m_opt.autoCloseBrackets;
	if (c.hasSelection()) {
		if (!m_opt.surround) {
			return false;
		}
		const QString selected = c.selectedText();
		c.beginEditBlock();
		c.insertText(ch + selected + close);
		c.endEditBlock();
		setTextCursor(c);
		return true;
	}
	if (mode == QLatin1String("never")) {
		return false;
	}
	if (mode == QLatin1String("beforeWhitespace") && !next.isNull() && !next.isSpace()) {
		return false;
	}
	if (quote && (isWordChar(prev) || isWordChar(next))) {
		return false;
	}
	if (!next.isNull() && !next.isSpace() && !QStringLiteral(")]};,").contains(next)) {
		return false;
	}
	c.beginEditBlock();
	c.insertText(QString(ch) + close);
	c.movePosition(QTextCursor::PreviousCharacter);
	c.endEditBlock();
	setTextCursor(c);
	rememberAutoClosed(c.position());
	return true;
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
	// A key the input method did not take while a syllable is still being composed: finish the
	// syllable first, so the key acts after it instead of around text that is not there yet.
	const int pressed = event->key();
	if (pressed != Qt::Key_Shift && pressed != Qt::Key_Control && pressed != Qt::Key_Alt && pressed != Qt::Key_Meta) {
		commitComposition();
	}
	recordMacroKey(event);
	// A built-in editor key the user removed in Keyboard Shortcuts does nothing special.
	if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
		const QKeySequence pressed(QKeyCombination(event->modifiers() & ~Qt::KeypadModifier, Qt::Key(event->key())));
		if (Keybindings::isEditorKeySuppressed(pressed)) {
			QPlainTextEdit::keyPressEvent(event);
			return;
		}
	}
	// After the key: keep the ghost text in step with what was typed.
	struct KeyScope
	{
		CodeEditor *editor;
		int revision;
		QString typed;
		~KeyScope()
		{
			editor->m_inKeyPress = false;
			if (editor->document()->revision() != revision) {
				editor->ghostAfterTyping(typed);
			} else if (editor->m_ghost.position >= 0 && editor->m_ghost.position != editor->textCursor().position()) {
				editor->clearGhost();
			}
		}
	} keyScope { this, document()->revision(), event->text() };
	m_inKeyPress = true;
	if (handleGhostKey(event) || handleSuggestKey(event)) {
		return;
	}
	// Ctrl+← / Ctrl+→ (⌥ on macOS) stop between a Korean word and its particle.
	if (m_extraCursors.isEmpty() && Settings::boolValue("editor.hangulWordStops")) {
		if ((event->matches(QKeySequence::MoveToNextWord) && hangulWordMove(true, false)) || (event->matches(QKeySequence::MoveToPreviousWord) && hangulWordMove(false, false))
			|| (event->matches(QKeySequence::SelectNextWord) && hangulWordMove(true, true)) || (event->matches(QKeySequence::SelectPreviousWord) && hangulWordMove(false, true))) {
			return;
		}
	}
	if (markdownPunctuation(event)) {
		return;
	}
	htmlBeforeKey(event);
	if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && event->modifiers() == Qt::ShiftModifier
		&& !isSuggestOpen() && m_lang && m_lang->id == QLatin1String("python")) {
		emit replRequested();
		return;
	}
	if (m_opt.emptySelectionClipboard && !textCursor().hasSelection() && (event->matches(QKeySequence::Copy) || event->matches(QKeySequence::Cut))) {
		// No selection: copy / cut the whole line.
		QTextCursor line = textCursor();
		line.movePosition(QTextCursor::StartOfBlock);
		line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		auto *data = new QMimeData;
		data->setText(line.selectedText() + QLatin1Char('\n'));
		data->setData(QStringLiteral("application/x-ryte-code"), QByteArray("1"));
		if (Settings::boolValue("editor.copyWithSyntaxHighlighting")) {
			data->setHtml(htmlForRange(line.selectionStart(), line.selectionEnd()));
		}
		QApplication::clipboard()->setMimeData(data);
		if (event->matches(QKeySequence::Copy)) {
			flashRange(line.selectionStart(), line.selectionEnd()); // shows what went to the clipboard
		}
		if (event->matches(QKeySequence::Cut) && !isReadOnly()) {
			deleteLines();
		}
		return;
	}

	const Qt::KeyboardModifiers mods = event->modifiers();
	const bool ctrl = mods & Qt::ControlModifier;
	const bool shift = mods & Qt::ShiftModifier;
	const bool alt = mods & Qt::AltModifier;
	const int key = event->key();

	// Snippet placeholders: Tab / Shift+Tab move between them, Escape leaves the snippet.
	if (inSnippet() && !isSuggestOpen()) {
		if (key == Qt::Key_Tab && !ctrl && !alt && snippetJump(1)) {
			return;
		}
		if (key == Qt::Key_Backtab && !ctrl && !alt && snippetJump(-1)) {
			return;
		}
		if (key == Qt::Key_Escape) {
			endSnippet();
			clearExtraCursors();
			return;
		}
	}

	if (ctrl && alt && (key == Qt::Key_Up || key == Qt::Key_Down)) {
		addCursorVertical(key == Qt::Key_Up ? -1 : 1);
		return;
	}
	if (ctrl && !shift && key == Qt::Key_D) {
		addNextOccurrence();
		return;
	}
	if (ctrl && shift && key == Qt::Key_L) {
		selectAllOccurrences();
		return;
	}
	if (!m_extraCursors.isEmpty() && !isReadOnly() && handleMultiCursorKey(event)) {
		return;
	}
	if (!m_extraCursors.isEmpty() && key != Qt::Key_Control && key != Qt::Key_Shift && key != Qt::Key_Alt) {
		m_extraCursors.clear();
		updateExtraSelections();
	}
#ifdef Q_OS_MACOS
	// ⌘⌫ / ⌘⌦ delete to the start / end of the line (at the edge: join with the next line), like other
	// Mac editors. Qt has no binding for them, so they did nothing.
	if (ctrl && !alt && !shift && !(mods & Qt::MetaModifier) && (key == Qt::Key_Backspace || key == Qt::Key_Delete) && !isReadOnly()) {
		QTextCursor c = textCursor();
		if (!c.hasSelection()) {
			if (key == Qt::Key_Backspace) {
				c.movePosition(c.atBlockStart() ? QTextCursor::PreviousCharacter : QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
			} else {
				c.movePosition(c.atBlockEnd() ? QTextCursor::NextCharacter : QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
			}
		}
		c.removeSelectedText();
		setTextCursor(c);
		return;
	}
#endif
	// Parts of camelCase and snake_case words: Ctrl+Alt+← / → (⌃⌥ on macOS), Shift selects,
	// Ctrl+Alt+Backspace / Delete deletes.
#ifdef Q_OS_MACOS
	const bool subwordKeys = (mods & Qt::MetaModifier) && alt && !ctrl;
#else
	const bool subwordKeys = ctrl && alt && !(mods & Qt::MetaModifier);
#endif
	if (subwordKeys && (key == Qt::Key_Left || key == Qt::Key_Right)) {
		moveSubword(key == Qt::Key_Right, shift);
		return;
	}
	if (subwordKeys && !shift && (key == Qt::Key_Backspace || key == Qt::Key_Delete)) {
		deleteSubword(key == Qt::Key_Delete);
		return;
	}
	// The view one line up or down, the cursor stays: Ctrl+↑ / Ctrl+↓ (⌃PageUp / ⌃PageDown on macOS).
#ifdef Q_OS_MACOS
	if ((mods & Qt::MetaModifier) && !alt && !ctrl && !shift && (key == Qt::Key_PageUp || key == Qt::Key_PageDown)) {
		scrollByLines(key == Qt::Key_PageUp ? -1 : 1);
		return;
	}
#else
	if (ctrl && !alt && !shift && (key == Qt::Key_Up || key == Qt::Key_Down)) {
		scrollByLines(key == Qt::Key_Up ? -1 : 1);
		return;
	}
#endif
	if (key == Qt::Key_Escape) {
		QToolTip::hideText();
		hideProblemPeek();
		// Escape twice in a row clears find and other highlights.
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (now - m_lastEscape < 600) {
			setFindHighlights(QString(), false, false);
			m_lastEscape = 0;
		} else {
			m_lastEscape = now;
		}
	}

	if (ctrl && !shift && !alt && key == Qt::Key_L) {
		selectLine();
		return;
	}
	if (ctrl && !alt && (key == Qt::Key_Return || key == Qt::Key_Enter) && !isSuggestOpen()) {
		insertLine(shift);
		return;
	}
	if (shift && alt && !ctrl && (key == Qt::Key_Right || key == Qt::Key_Left)) {
		key == Qt::Key_Right ? expandSelection() : shrinkSelection();
		return;
	}
	if (ctrl && shift && (key == Qt::Key_Backslash || key == Qt::Key_Bar)) {
		jumpToBracket(false);
		return;
	}
	if (ctrl && !shift && !alt && (key == Qt::Key_BracketRight || key == Qt::Key_BracketLeft)) {
		indentSelection(key == Qt::Key_BracketLeft);
		return;
	}
	if (ctrl && key == Qt::Key_Space) {
		shift ? requestSignatureHelp() : triggerCompletion(true);
		return;
	}
	if (ctrl && key == Qt::Key_Slash) {
		toggleLineComment();
		return;
	}
	if (shift && alt && key == Qt::Key_A) {
		toggleBlockComment();
		return;
	}
	if (ctrl && shift && key == Qt::Key_D) {
		duplicateLines();
		return;
	}
	if (shift && alt && !ctrl && (key == Qt::Key_Down || key == Qt::Key_Up)) {
		copyLines(key == Qt::Key_Up);
		return;
	}
	if (ctrl && shift && key == Qt::Key_K) {
		deleteLines();
		return;
	}
	if (alt && !shift && (key == Qt::Key_Up || key == Qt::Key_Down)) {
		moveLines(key == Qt::Key_Up ? -1 : 1);
		return;
	}
	if (ctrl && shift && (key == Qt::Key_BracketLeft || key == Qt::Key_BraceLeft)) {
		foldAtCursor(true);
		return;
	}
	if (ctrl && shift && (key == Qt::Key_BracketRight || key == Qt::Key_BraceRight)) {
		foldAtCursor(false);
		return;
	}
	if (key == Qt::Key_F12) {
		alt ? peekDefinition() : shift ? findReferences() : goToDefinition();
		return;
	}
	if (key == Qt::Key_Escape && m_peek) {
		closePeek();
		return;
	}
	if (key == Qt::Key_F2) {
		renameSymbol();
		return;
	}
	if (ctrl && key == Qt::Key_Period) {
		showCodeActions();
		return;
	}
	if (key == Qt::Key_Tab && !ctrl) {
		if (textCursor().hasSelection() && textCursor().selectedText().contains(QChar::ParagraphSeparator)) {
			indentSelection(false);
		} else {
			// Snippet expansion when the word before the caret is a snippet prefix.
			const QString prefix = wordPrefix();
			if (m_opt.snippets && !prefix.isEmpty() && !textCursor().hasSelection()) {
				for (const Snippet &s : Snippets::forLanguage(m_lang->id)) {
					if (s.prefix == prefix) {
						insertSnippet(s.body, int(prefix.size()));
						return;
					}
				}
			}
			if (m_opt.emmet && !textCursor().hasSelection() && expandEmmet()) {
				return;
			}
			if (tabComplete()) {
				return;
			}
			const int col = textCursor().positionInBlock();
			insertPlainText(m_insertSpaces ? QString(m_tabSize - (col % m_tabSize), QLatin1Char(' ')) : QStringLiteral("\t"));
		}
		return;
	}
	if (key == Qt::Key_Backtab) {
		indentSelection(true);
		return;
	}
	if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !shift && !isReadOnly()) {
		applyAutoCorrect();
		if (!handleSmartNewline()) {
			handleNewline();
		}
		return;
	}
	if (key == Qt::Key_Backspace && !textCursor().hasSelection() && !isReadOnly()) {
		QTextCursor c = textCursor();
		const QString text = c.block().text();
		const int col = c.positionInBlock();
		if (col > 0 && col < text.size() && m_lang->closingFor(text[col - 1]) == text[col] && m_opt.deletePairs) {
			c.beginEditBlock();
			c.deletePreviousChar();
			c.deleteChar();
			c.endEditBlock();
			return;
		}
		if (m_opt.smartBackspace && m_insertSpaces && col > 0 && text.left(col).trimmed().isEmpty() && col % m_tabSize == 0) {
			c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, m_tabSize);
			c.removeSelectedText();
			return;
		}
	}
	// A word just ended: fix a known typo in it first (teh → the).
	if (!ctrl && !isReadOnly() && event->text().size() == 1 && !isWordChar(event->text().at(0)) && event->text().at(0).isPrint()) {
		applyAutoCorrect();
	}
	if (!ctrl && !isReadOnly() && handleAutoClose(event)) {
		const QChar typed = event->text().isEmpty() ? QChar() : event->text().at(0);
		if (typed == QLatin1Char('(') && m_opt.parameterHints) {
			requestSignatureHelp();
		}
		return;
	}

	// editor.undoGrouping: start a new undo step at word ends or after a pause.
	const bool breakUndo = !ctrl && !isReadOnly() && breaksUndoGroup(event);
	QTextCursor undoGroup(document());
	if (breakUndo) {
		undoGroup.beginEditBlock();
	}
	// Up / Down keep the horizontal scroll while the cursor stays in view (no jumping left).
	const bool vertical = (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown) && !ctrl && !alt;
	const int hscroll = horizontalScrollBar()->value();
	QPlainTextEdit::keyPressEvent(event);
	if (vertical && horizontalScrollBar()->value() != hscroll) {
		const int moved = horizontalScrollBar()->value();
		horizontalScrollBar()->setValue(hscroll);
		const QRect caret = cursorRect();
		if (caret.left() < 0 || caret.right() > viewport()->width()) {
			horizontalScrollBar()->setValue(moved);
		}
	}
	if (breakUndo) {
		undoGroup.endEditBlock();
	}

	// Closing brace on an otherwise blank line: outdent.
	if (m_opt.outdentBrace && event->text() == QLatin1String("}")) {
		QTextCursor c = textCursor();
		const QString line = c.block().text();
		if (line.trimmed() == QLatin1String("}") && c.block().previous().isValid()) {
			QString indent = lineIndent(c.block());
			const QString unit = indentUnit();
			if (indent.endsWith(unit)) {
				indent.chop(unit.size());
				c.beginEditBlock();
				c.movePosition(QTextCursor::StartOfBlock);
				c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
				c.insertText(indent + QLatin1Char('}'));
				c.endEditBlock();
				setTextCursor(c);
			}
		}
	}

	const QString typed = event->text();
	if (!typed.isEmpty() && !ctrl && !isReadOnly()) {
		const QChar ch = typed.back();
		if (m_opt.parameterHints && (ch == QLatin1Char(',') || ch == QLatin1Char('('))) {
			requestSignatureHelp();
		} else if (ch == QLatin1Char(')')) {
			QToolTip::hideText();
		}
		htmlAfterKey(typed);
		suggestAfterTyping(typed);
	} else if (key == Qt::Key_Backspace && isSuggestOpen()) {
		refilterSuggest();
	}
}

void CodeEditor::indentSelection(bool unindent)
{
	QTextCursor c = textCursor();
	const int start = c.selectionStart();
	const int end = c.selectionEnd();
	QTextBlock block = document()->findBlock(start);
	const QTextBlock last = document()->findBlock(end > start && document()->findBlock(end).position() == end ? end - 1 : end);
	c.beginEditBlock();
	while (block.isValid()) {
		QTextCursor lc(block);
		if (unindent) {
			const QString text = block.text();
			int remove = 0;
			if (text.startsWith(QLatin1Char('\t'))) {
				remove = 1;
			} else {
				while (remove < m_tabSize && remove < text.size() && text[remove] == QLatin1Char(' ')) {
					++remove;
				}
			}
			lc.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, remove);
			lc.removeSelectedText();
		} else if (!block.text().isEmpty()) {
			lc.insertText(indentUnit());
		}
		if (block == last) {
			break;
		}
		block = block.next();
	}
	c.endEditBlock();
}

void CodeEditor::toggleLineComment()
{
	QString token = m_lang->lineComments.value(0);
	if (token.isEmpty()) {
		toggleBlockComment();
		return;
	}
	token = token.trimmed();
	QTextCursor c = textCursor();
	QTextBlock block = document()->findBlock(c.selectionStart());
	const QTextBlock last = document()->findBlock(c.selectionEnd());

	bool allCommented = true;
	for (QTextBlock b = block; b.isValid(); b = b.next()) {
		if (!b.text().trimmed().isEmpty() && !b.text().trimmed().startsWith(token)) {
			allCommented = false;
		}
		if (b == last) {
			break;
		}
	}

	c.beginEditBlock();
	for (QTextBlock b = block; b.isValid(); b = b.next()) {
		const QString text = b.text();
		const int indent = int(lineIndent(b).size());
		QTextCursor lc(b);
		if (allCommented) {
			const int at = int(text.indexOf(token));
			if (at >= 0) {
				lc.setPosition(b.position() + at);
				int len = int(token.size());
				if (at + len < text.size() && text[at + len] == QLatin1Char(' ')) {
					++len;
				}
				lc.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, len);
				lc.removeSelectedText();
			}
		} else if (!text.trimmed().isEmpty()) {
			lc.setPosition(b.position() + indent);
			lc.insertText(m_opt.commentSpace ? token + QLatin1Char(' ') : token);
		}
		if (b == last) {
			break;
		}
	}
	c.endEditBlock();
	// Without a selection, Ctrl+/ again and again comments the following lines too.
	if (!c.hasSelection() && m_extraCursors.isEmpty() && Settings::boolValue("editor.commentMovesDown") && last.next().isValid()) {
		QTextCursor down = textCursor();
		down.movePosition(QTextCursor::NextBlock);
		setTextCursor(down);
	}
}

void CodeEditor::toggleBlockComment()
{
	const QString open = m_lang->blockCommentStart;
	const QString close = m_lang->blockCommentEnd;
	if (open.isEmpty()) {
		return;
	}
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		QTextCursor range;
		wordUnderCursor(&range);
		c = range;
	}
	const QString text = c.selectedText();
	c.beginEditBlock();
	if (text.startsWith(open) && text.endsWith(close)) {
		c.insertText(text.mid(open.size(), text.size() - open.size() - close.size()).trimmed());
	} else {
		c.insertText(open + QLatin1Char(' ') + text + QLatin1Char(' ') + close);
	}
	c.endEditBlock();
}

void CodeEditor::duplicateLines()
{
	QTextCursor c = textCursor();
	QTextCursor sel(document());
	sel.setPosition(document()->findBlock(c.selectionStart()).position());
	const QTextBlock lastBlock = document()->findBlock(c.selectionEnd());
	sel.setPosition(lastBlock.position() + lastBlock.length() - 1, QTextCursor::KeepAnchor);
	const QString text = sel.selectedText();
	c.beginEditBlock();
	sel.setPosition(sel.selectionEnd());
	sel.insertText(QLatin1Char('\n') + text);
	c.endEditBlock();
}

void CodeEditor::deleteLines()
{
	QTextCursor c = textCursor();
	const QTextBlock first = document()->findBlock(c.selectionStart());
	const QTextBlock last = document()->findBlock(c.selectionEnd());
	QTextCursor sel(document());
	sel.setPosition(first.position());
	if (last.next().isValid()) {
		sel.setPosition(last.next().position(), QTextCursor::KeepAnchor);
	} else {
		sel.setPosition(qMax(0, first.position() - 1));
		sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	}
	sel.removeSelectedText();
}

void CodeEditor::moveLines(int direction)
{
	QTextCursor c = textCursor();
	QTextBlock first = document()->findBlock(c.selectionStart());
	QTextBlock last = document()->findBlock(c.selectionEnd());
	if ((direction < 0 && !first.previous().isValid()) || (direction > 0 && !last.next().isValid())) {
		return;
	}
	const int anchorOffset = c.anchor() - first.position();
	const int posOffset = c.position() - first.position();

	QTextCursor sel(document());
	sel.setPosition(first.position());
	sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	const QString moving = sel.selectedText();

	c.beginEditBlock();
	int newStart;
	if (direction < 0) {
		const QTextBlock prev = first.previous();
		const QString prevText = prev.text();
		sel.setPosition(prev.position());
		sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
		sel.insertText(moving + QLatin1Char('\n') + prevText);
		newStart = prev.position();
	} else {
		const QTextBlock next = last.next();
		const QString nextText = next.text();
		const int start = first.position();
		sel.setPosition(start);
		sel.setPosition(next.position() + next.length() - 1, QTextCursor::KeepAnchor);
		sel.insertText(nextText + QLatin1Char('\n') + moving);
		newStart = start + int(nextText.size()) + 1;
	}
	c.endEditBlock();
	QTextCursor nc(document());
	nc.setPosition(newStart + anchorOffset);
	nc.setPosition(newStart + posOffset, QTextCursor::KeepAnchor);
	setTextCursor(nc);
}

void CodeEditor::goToLine(int line, int column)
{
	QTextBlock target = document()->findBlockByNumber(qBound(0, line, blockCount() - 1));
	// Reveal folded regions that hide the target line.
	for (int guard = 0; !target.isVisible() && guard < 64; ++guard) {
		for (QTextBlock b = target.previous(); b.isValid(); b = b.previous()) {
			if (isFolded(b)) {
				const QTextBlock end = foldEnd(b);
				if (end.isValid() && end.blockNumber() >= target.blockNumber()) {
					toggleFold(b);
					break;
				}
			}
		}
	}
	QTextCursor c(target);
	c.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, qMax(0, qMin(column, c.block().length() - 1)));
	setTextCursor(c);
	centerCursor();
	setFocus();
}

void CodeEditor::applyEdits(QList<LspTextEdit> edits)
{
	if (edits.isEmpty()) {
		return;
	}
	std::sort(edits.begin(), edits.end(), [](const LspTextEdit &a, const LspTextEdit &b) {
		return a.startLine != b.startLine ? a.startLine > b.startLine : a.startCharacter > b.startCharacter;
	});
	QTextCursor c(document());
	c.beginEditBlock();
	for (const LspTextEdit &e : edits) {
		c.setPosition(positionFor(e.startLine, e.startCharacter));
		c.setPosition(positionFor(e.endLine, e.endCharacter), QTextCursor::KeepAnchor);
		c.insertText(e.newText);
	}
	c.endEditBlock();
}

// ---------------------------------------------------------------------------
// Completion, snippets, signature help, hover
// ---------------------------------------------------------------------------

QString CodeEditor::wordPrefix() const
{
	const QTextCursor c = textCursor();
	const QString text = c.block().text();
	int i = c.positionInBlock();
	const int end = i;
	while (i > 0 && (isWordChar(text[i - 1]) || (text[i - 1] == QLatin1Char('#') && i - 1 == 0))) {
		--i;
	}
	return text.mid(i, end - i);
}

void CodeEditor::requestSignatureHelp()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		return;
	}
	if (m_changeTimer.isActive()) {
		m_changeTimer.stop();
		syncLsp();
	}
	const QTextCursor c = textCursor();
	QPointer<CodeEditor> self(this);
	m_lsp->requestSignatureHelp(m_filePath, c.blockNumber(), c.positionInBlock(), [self](QList<LspSignature> signatures, int active) {
		if (!self || signatures.isEmpty() || !self->hasFocus()) {
			return;
		}
		const LspSignature sig = signatures.value(active, signatures.first());
		const Theme &t = RYTE_THEME.theme();
		QString label = sig.label.toHtmlEscaped();
		if (sig.activeStart >= 0 && sig.activeEnd > sig.activeStart) {
			label = sig.label.left(sig.activeStart).toHtmlEscaped()
				+ QStringLiteral("<b style='color:%1'>").arg(t.color("accent").name()) + sig.label.mid(sig.activeStart, sig.activeEnd - sig.activeStart).toHtmlEscaped()
				+ QStringLiteral("</b>") + sig.label.mid(sig.activeEnd).toHtmlEscaped();
		}
		QString html = QStringLiteral("<code>%1</code>").arg(label);
		if (signatures.size() > 1) {
			html += QStringLiteral("  <span style='color:%1'>(%2/%3)</span>").arg(t.color("textMuted").name()).arg(active + 1).arg(signatures.size());
		}
		if (!sig.documentation.isEmpty()) {
			html += QStringLiteral("<br><span style='color:%1'>%2</span>").arg(t.color("textMuted").name(), sig.documentation.left(400).toHtmlEscaped());
		}
		const QRect r = self->cursorRect();
		const QPoint pos = self->viewport()->mapToGlobal(QPoint(r.left(), r.top() - self->fontMetrics().height() * 2 - 12));
		QToolTip::showText(pos, html, self, QRect(), 60000);
	});
}

void CodeEditor::mouseMoveEvent(QMouseEvent *event)
{
	QPlainTextEdit::mouseMoveEvent(event);
	m_hoverPos = event->position().toPoint();
	if (!m_masked.isEmpty()) {
		const int line = cursorForPosition(m_hoverPos).blockNumber();
		if (line != m_maskHoverLine) {
			m_maskHoverLine = line; // reveal the secret under the mouse
			viewport()->update();
		}
	}
	if (!m_colorSwatches.isEmpty() && event->buttons() == Qt::NoButton) {
		viewport()->setCursor(colorSwatchAt(m_hoverPos) >= 0 ? Qt::PointingHandCursor : Qt::IBeamCursor);
	}
	if (!m_lensRects.isEmpty()) {
		viewport()->setCursor(lspDecorationHovered(m_hoverPos) ? Qt::PointingHandCursor : Qt::IBeamCursor);
		viewport()->update();
	}
	if (!m_conflictLinks.isEmpty()) {
		bool overLink = false;
		for (const ConflictLink &link : std::as_const(m_conflictLinks)) {
			overLink = overLink || link.rect.contains(m_hoverPos);
		}
		viewport()->setCursor(overLink ? Qt::PointingHandCursor : Qt::IBeamCursor);
		viewport()->update();
	}
	if (m_columnSelecting && (event->buttons() & Qt::LeftButton)) {
		updateColumnSelection(m_hoverPos);
		return;
	}
	if (event->buttons() == Qt::NoButton && m_opt.hover) {
		// With Ctrl held the hover (definition preview) shows at once.
		m_hoverTimer.start((event->modifiers() & Qt::ControlModifier) ? 0 : m_hoverTimer.interval());
	}
	const Qt::KeyboardModifier gotoModifier = m_opt.cursorModifierAlt ? Qt::ControlModifier : Qt::AltModifier;
	viewport()->setCursor((m_opt.ctrlClickDefinition && (event->modifiers() & gotoModifier)) ? Qt::PointingHandCursor : Qt::IBeamCursor);
}

void CodeEditor::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_columnSelecting) {
		m_columnSelecting = false;
		return;
	}
	QPlainTextEdit::mouseReleaseEvent(event);
}

void CodeEditor::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (!m_opt.doubleClickWord) {
		setTextCursor(cursorForPosition(event->position().toPoint()));
		return;
	}
	QPlainTextEdit::mouseDoubleClickEvent(event);
	if (Settings::boolValue("editor.hangulDoubleClickWithoutParticle")) {
		trimParticleFromSelection();
	}
}

void CodeEditor::updateColumnSelection(const QPoint &pos)
{
	// Rectangular selection: one cursor per line between the anchor and the mouse.
	const QTextCursor here = cursorForPosition(pos);
	const int line = here.blockNumber();
	const int x0 = qMin(m_columnAnchorX, pos.x());
	const int x1 = qMax(m_columnAnchorX, pos.x());
	const int first = qMin(m_columnAnchorLine, line);
	const int last = qMax(m_columnAnchorLine, line);
	QList<QTextCursor> cursors;
	for (int l = first; l <= last; ++l) {
		const QTextBlock block = document()->findBlockByNumber(l);
		if (!block.isValid() || !block.isVisible()) {
			continue;
		}
		const qreal y = blockBoundingGeometry(block).translated(contentOffset()).top() + 2;
		const QTextCursor a = cursorForPosition(QPoint(x0, int(y)));
		const QTextCursor b = cursorForPosition(QPoint(x1, int(y)));
		QTextCursor c(document());
		c.setPosition(a.blockNumber() == l ? a.position() : block.position());
		c.setPosition(b.blockNumber() == l ? b.position() : block.position() + block.length() - 1, QTextCursor::KeepAnchor);
		cursors << c;
	}
	if (cursors.isEmpty()) {
		return;
	}
	if (line < m_columnAnchorLine) {
		std::reverse(cursors.begin(), cursors.end());
	}
	const QTextCursor primary = cursors.takeLast();
	m_extraCursors = cursors;
	setTextCursor(primary);
	updateExtraSelections();
	viewport()->update();
}

void CodeEditor::keepSurroundingLines()
{
	if (m_opt.surroundingLines <= 0) {
		return;
	}
	const int lineHeight = qMax(1, fontMetrics().height());
	const int visible = viewport()->height() / lineHeight;
	const int margin = qMin(m_opt.surroundingLines, qMax(0, visible / 2 - 1));
	QScrollBar *bar = verticalScrollBar();
	const int cursorLine = textCursor().block().firstLineNumber();
	if (cursorLine - bar->value() < margin) {
		bar->setValue(qMax(0, cursorLine - margin));
	} else if (bar->value() + visible - 1 - cursorLine < margin) {
		bar->setValue(qMin(bar->maximum(), cursorLine - visible + 1 + margin));
	}
}

void CodeEditor::mousePressEvent(QMouseEvent *event)
{
	commitComposition(); // the shortcuts below move the cursor without QPlainTextEdit's own commit
	if (event->button() == Qt::LeftButton && !m_conflictLinks.isEmpty() && conflictLinkClicked(event->position().toPoint())) {
		return;
	}
	if (event->button() == Qt::LeftButton && !m_lensRects.isEmpty() && lspDecorationClicked(event->position().toPoint())) {
		return;
	}
	if (event->button() == Qt::LeftButton && !m_colorSwatches.isEmpty()) {
		const int swatch = colorSwatchAt(event->position().toPoint());
		if (swatch >= 0) {
			const ColorSwatch s = m_colorSwatches.at(swatch);
			editColorCode(s.start, s.length);
			return;
		}
	}
	if (m_opt.columnSelection && (event->modifiers() & Qt::AltModifier) && (event->modifiers() & Qt::ShiftModifier) && event->button() == Qt::LeftButton) {
		m_columnSelecting = true;
		const QTextCursor anchor = cursorForPosition(event->position().toPoint());
		m_columnAnchorLine = anchor.blockNumber();
		m_columnAnchorX = int(event->position().x());
		m_extraCursors.clear();
		setTextCursor(anchor);
		return;
	}
	const Qt::KeyboardModifier cursorModifier = m_opt.cursorModifierAlt ? Qt::AltModifier : Qt::ControlModifier;
	const Qt::KeyboardModifier gotoModifier = m_opt.cursorModifierAlt ? Qt::ControlModifier : Qt::AltModifier;
	if ((event->modifiers() & cursorModifier) && event->button() == Qt::LeftButton) {
		m_extraCursors << textCursor();
		setTextCursor(cursorForPosition(event->position().toPoint()));
		updateExtraSelections();
		viewport()->update();
		return;
	}
	if (m_opt.ctrlClickDefinition && (event->modifiers() & gotoModifier) && event->button() == Qt::LeftButton) {
		setTextCursor(cursorForPosition(event->position().toPoint()));
		goToDefinition();
		return;
	}
	if (!m_extraCursors.isEmpty() && event->button() == Qt::LeftButton) {
		m_extraCursors.clear();
	}
	QPlainTextEdit::mousePressEvent(event);
}

namespace {

bool isMarkdownFile(const CodeEditor *editor)
{
	return !editor->filePath().isEmpty() && editor->language().id == QLatin1String("markdown");
}

} // namespace

bool CodeEditor::insertImageLinks(const QStringList &images)
{
	if (!isMarkdownFile(this) || images.isEmpty() || isReadOnly()) {
		return false;
	}
	QString error;
	const QString links = MarkdownAssets::linksForFiles(m_filePath, images, &error);
	if (links.isEmpty()) {
		emit statusMessage(error);
		return false;
	}
	textCursor().insertText(links);
	return true;
}

void CodeEditor::contextMenuEvent(QContextMenuEvent *event)
{
	if (!textCursor().hasSelection()) {
		setTextCursor(cursorForPosition(event->pos()));
	}
	QMenu menu(this);
	const bool lsp = m_lsp && m_lsp->isReady();
	menu.addAction(tr("Go to Definition\tF12"), this, &CodeEditor::goToDefinition)->setEnabled(lsp);
	menu.addAction(tr("Find All References\tShift+F12"), this, &CodeEditor::findReferences)->setEnabled(lsp);
	menu.addAction(tr("Rename Symbol\tF2"), this, &CodeEditor::renameSymbol)->setEnabled(!isReadOnly());
	menu.addAction(tr("Quick Fix…\tCtrl+."), this, &CodeEditor::showCodeActions)->setEnabled(lsp);
	menu.addSeparator();
	const QString selected = textCursor().selectedText().replace(QChar::ParagraphSeparator, QLatin1Char(' ')).trimmed();
	if (!selected.isEmpty() && selected.size() < 300) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("globe")), tr("Search on the Web"), this, [this, selected] { emit searchWebRequested(selected); });
		menu.addSeparator();
	}
	if (textCursor().hasSelection()) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("live")), tr("Debate with AI"), this, [this] { emit debateSelectionRequested(); });
		menu.addSeparator();
	}
	menu.addAction(tr("Cut"), this, &QPlainTextEdit::cut)->setEnabled(!isReadOnly() && textCursor().hasSelection());
	menu.addAction(tr("Copy"), this, &QPlainTextEdit::copy)->setEnabled(textCursor().hasSelection());
	menu.addAction(tr("Paste"), this, &QPlainTextEdit::paste)->setEnabled(!isReadOnly());
	menu.addSeparator();
	if (textCursor().hasSelection() || hasMosaicAt(textCursor().position())) {
		menu.addAction(RYTE_THEME.icon(QStringLiteral("eye-off")), hasMosaicAt(textCursor().selectionStart()) ? tr("Remove Mosaic") : tr("Mosaic Selection"), this, &CodeEditor::toggleMosaic);
	}
	if (!m_mosaics.isEmpty()) {
		menu.addAction(tr("Remove All Mosaics"), this, &CodeEditor::clearMosaics);
	}
	menu.addAction(RYTE_THEME.icon(QStringLiteral("camera")), tr("Code Screenshot…"), this, [this] {
		CodeScreenshot::Dialog dialog(this, window());
		dialog.exec();
	});
	menu.addSeparator();
	menu.addAction(tr("Change All Occurrences\tCtrl+Shift+L"), this, &CodeEditor::selectAllOccurrences);
	menu.addAction(tr("Format Document\tShift+Alt+F"), this, [this] { formatDocument(); })->setEnabled(lsp && !isReadOnly());
	menu.addAction(tr("Toggle Line Comment\tCtrl+/"), this, &CodeEditor::toggleLineComment)->setEnabled(!isReadOnly());
	menu.addSeparator();
	menu.addAction(tr("Fold All"), this, &CodeEditor::foldAll);
	menu.addAction(tr("Unfold All"), this, &CodeEditor::unfoldAll);
	const QString suffix = QFileInfo(m_filePath).suffix().toLower();
	if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
		menu.addSeparator();
		menu.addAction(RYTE_THEME.icon(QStringLiteral("image")), tr("Open as Image"), this, [this] { emit openAsImageRequested(m_filePath); });
	}
	if (contextMenuHook) {
		contextMenuHook(this, &menu);
	}
	menu.exec(event->globalPos());
}

void CodeEditor::showHover()
{
	if (!underMouse() && !viewport()->underMouse()) {
		return;
	}
	const QTextCursor c = cursorForPosition(m_hoverPos);
	const int line = c.blockNumber();
	const int ch = c.positionInBlock();
	const QPoint global = viewport()->mapToGlobal(m_hoverPos);

	// Problems at the spot: shown together with the type and documentation, errors first.
	auto content = std::make_shared<HoverCard::Content>();
	if (Settings::boolValue("editor.hover.problems")) {
		for (const LspDiagnostic &d : m_diagnostics) {
			const bool inside = (line > d.line || (line == d.line && ch >= d.character))
				&& (line < d.endLine || (line == d.endLine && ch <= qMax(d.endCharacter, d.character + 1)));
			if (inside) {
				content->problems << HoverCard::Problem { d.severity, d.message, d.source, QString() };
			}
		}
		std::stable_sort(content->problems.begin(), content->problems.end(), [](const HoverCard::Problem &a, const HoverCard::Problem &b) { return a.severity < b.severity; });
		content->quickFixHint = !content->problems.isEmpty();
	}
	if (m_opt.debugHover && DebugManager::instance().state() == DebugManager::State::Stopped) {
		const QString text = c.block().text();
		int start = c.positionInBlock();
		int end = start;
		while (start > 0 && (isWordChar(text[start - 1]) || text[start - 1] == QLatin1Char('.'))) {
			--start;
		}
		while (end < text.size() && isWordChar(text[end])) {
			++end;
		}
		const QString expression = text.mid(start, end - start);
		if (!expression.isEmpty() && (expression.at(0).isLetter() || expression.at(0) == QLatin1Char('_'))) {
			QPointer<CodeEditor> self(this);
			DebugManager::instance().evaluate(expression, QStringLiteral("hover"), [self, global, expression](QString result, int, bool ok) {
				if (self && ok) {
					QToolTip::showText(global, QStringLiteral("%1 = %2").arg(expression, result.left(2000)), self);
				}
			});
			return;
		}
	}
	// Hover messages of extension decorations.
	const int hoverPosition = c.position();
	for (const ExtensionDecorationSet &set : std::as_const(m_extensionDecorations)) {
		for (const ExtensionDecoration &d : set.ranges) {
			if (!d.hover.isEmpty() && hoverPosition >= d.range.selectionStart() && hoverPosition <= d.range.selectionEnd()) {
				content->extras << d.hover;
			}
		}
	}
	// A number literal: its value in hex, binary, octal and as a character.
	if (Settings::boolValue("editor.hover.numbers")) {
		const QString number = numberInfo(c);
		if (!number.isEmpty()) {
			content->extras.prepend(number);
		}
	}
	auto &extensions = ExtensionManager::instance();
	const bool extensionHover = !m_filePath.isEmpty() && extensions.hasProviders(QStringLiteral("hover"), m_lang->id);
	const bool serverHover = m_lsp && m_lsp->isReady() && !m_filePath.isEmpty();
	// Without a language server, the offline engine's declaration and doc comment of the word.
	if (!serverHover) {
		localHoverInfo(c, &content->signature, &content->documentation);
		content->signatureLang = m_lang->id;
	}
	QPointer<CodeEditor> self(this);
	const QPoint pos = m_hoverPos;
	const auto show = [self, pos, global, content] {
		if (!self || HoverCard::isEmpty(*content) || (self->m_hoverPos - pos).manhattanLength() > 6) {
			return;
		}
		QToolTip::showText(global, HoverCard::html(*content, Settings::boolValue("editor.hover.summary"), qMax(80, Settings::intValue("editor.hover.maxDocumentation"))),
			self);
	};
	if (!serverHover && !extensionHover) {
		show();
		return;
	}
	// Collects the server's and the extensions' answers, then shows one card.
	auto remaining = std::make_shared<int>((serverHover ? 1 : 0) + (extensionHover ? 1 : 0));
	const auto add = [content, remaining, show](bool fromServer, QString text) {
		text = text.trimmed();
		if (!text.isEmpty()) {
			QString signature;
			QString documentation;
			HoverCard::splitMarkdown(text, &signature, &documentation);
			if (fromServer && !signature.isEmpty()) {
				content->signature = signature;
			} else if (!signature.isEmpty()) {
				documentation = QStringLiteral("```\n%1\n```\n\n%2").arg(signature, documentation);
			}
			if (!documentation.isEmpty()) {
				content->documentation += (content->documentation.isEmpty() ? QString() : QStringLiteral("\n\n")) + documentation;
			}
		}
		if (--*remaining == 0) {
			show();
		}
	};
	if (serverHover) {
		m_lsp->requestHover(m_filePath, line, ch, [add](QString text) { add(true, text); });
	}
	if (extensionHover) {
		extensions.hover(m_filePath, m_lang->id, line, ch, [add](QString text) { add(false, text); });
	}
}

// ---------------------------------------------------------------------------
// Language server navigation and refactoring
// ---------------------------------------------------------------------------

void CodeEditor::goTo(Navigation kind)
{
	if (kind == Navigation::Definition) {
		goToDefinition();
		return;
	}
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("This needs a running language server"));
		return;
	}
	syncLsp();
	const QString method = kind == Navigation::Declaration ? QStringLiteral("textDocument/declaration")
		: kind == Navigation::TypeDefinition			   ? QStringLiteral("textDocument/typeDefinition")
														   : QStringLiteral("textDocument/implementation");
	const QTextCursor c = textCursor();
	const QString symbol = wordUnderCursor();
	QPointer<CodeEditor> self(this);
	m_lsp->requestDefinition(m_filePath, c.blockNumber(), c.positionInBlock(), [self, symbol](QList<LspLocation> locations) {
		if (!self) {
			return;
		}
		if (locations.isEmpty()) {
			emit self->statusMessage(tr("No results"));
		} else if (locations.size() == 1) {
			emit self->definitionRequested(locations.first().path, locations.first().line, locations.first().character);
		} else {
			// Several implementations: list them like references.
			emit self->referencesFound(symbol, locations);
		}
	}, method);
}

void CodeEditor::goToDefinition()
{
	const QTextCursor c = textCursor();
	auto &extensions = ExtensionManager::instance();
	const bool extensionDefinitions = !m_filePath.isEmpty() && extensions.hasProviders(QStringLiteral("definition"), m_lang->id);
	QPointer<CodeEditor> self(this);
	const int line = c.blockNumber();
	const int column = c.positionInBlock();
	const auto askExtensions = [self, line, column] {
		if (!self) {
			return;
		}
		ExtensionManager::instance().definitions(self->m_filePath, self->m_lang->id, line, column, [self](QList<LspLocation> locations) {
			if (!self) {
				return;
			}
			if (locations.isEmpty()) {
				emit self->statusMessage(tr("No definition found"));
				return;
			}
			emit self->definitionRequested(locations.first().path, locations.first().line, locations.first().character);
		});
	};
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		if (extensionDefinitions) {
			askExtensions();
			return;
		}
		emit statusMessage(tr("Go to definition needs a running language server"));
		return;
	}
	syncLsp();
	m_lsp->requestDefinition(m_filePath, line, column, [self, extensionDefinitions, askExtensions](QList<LspLocation> locations) {
		if (!self) {
			return;
		}
		if (locations.isEmpty()) {
			if (extensionDefinitions) {
				askExtensions();
				return;
			}
			emit self->statusMessage(tr("No definition found"));
			return;
		}
		const LspLocation &loc = locations.first();
		emit self->definitionRequested(loc.path, loc.line, loc.character);
	});
}

void CodeEditor::findReferences()
{
	const QString word = wordUnderCursor();
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		// Fallback: occurrences in this file.
		QList<LspLocation> out;
		if (word.isEmpty()) {
			return;
		}
		const QRegularExpression re(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)));
		for (QTextBlock b = document()->begin(); b.isValid() && out.size() < 5000; b = b.next()) {
			auto it = re.globalMatch(b.text());
			while (it.hasNext()) {
				const auto m = it.next();
				out << LspLocation { m_filePath, b.blockNumber(), int(m.capturedStart()), b.blockNumber(), int(m.capturedEnd()) };
			}
		}
		emit referencesFound(word, out);
		return;
	}
	syncLsp();
	const QTextCursor c = textCursor();
	QPointer<CodeEditor> self(this);
	m_lsp->requestReferences(m_filePath, c.blockNumber(), c.positionInBlock(), [self, word](QList<LspLocation> locations) {
		if (self) {
			emit self->referencesFound(word, locations);
		}
	});
}

void CodeEditor::renameSymbol()
{
	QTextCursor range;
	const QString word = wordUnderCursor(&range);
	if (word.isEmpty() || isReadOnly()) {
		return;
	}
	bool ok = false;
	const QString newName = QInputDialog::getText(this, tr("Rename Symbol"), tr("New name for “%1”").arg(word), QLineEdit::Normal, word, &ok).trimmed();
	if (!ok || newName.isEmpty() || newName == word) {
		return;
	}
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
		syncLsp();
		QPointer<CodeEditor> self(this);
		m_lsp->requestRename(m_filePath, range.blockNumber(), range.selectionStart() - range.block().position(), newName,
			[self](LspWorkspaceEdit edit, QString error) {
				if (!self) {
					return;
				}
				if (!error.isEmpty() || edit.isEmpty()) {
					emit self->statusMessage(error.isEmpty() ? tr("Nothing to rename") : error);
					return;
				}
				emit self->workspaceEditReady(edit);
			});
		return;
	}
	// Fallback: whole-word rename in this document.
	const QRegularExpression re(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)));
	QList<LspTextEdit> edits;
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		auto it = re.globalMatch(b.text());
		while (it.hasNext()) {
			const auto m = it.next();
			edits << LspTextEdit { b.blockNumber(), int(m.capturedStart()), b.blockNumber(), int(m.capturedEnd()), newName };
		}
	}
	applyEdits(edits);
	emit statusMessage(tr("Renamed %n occurrence(s)", nullptr, int(edits.size())));
}

void CodeEditor::showCodeActions()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Quick fixes need a running language server"));
		return;
	}
	syncLsp();
	const QTextCursor c = textCursor();
	const QTextBlock startBlock = document()->findBlock(c.selectionStart());
	const QTextBlock endBlock = document()->findBlock(c.selectionEnd());
	QList<LspDiagnostic> here;
	for (const LspDiagnostic &d : m_diagnostics) {
		if (d.line <= endBlock.blockNumber() && d.endLine >= startBlock.blockNumber()) {
			here << d;
		}
	}
	QPointer<CodeEditor> self(this);
	m_lsp->requestCodeActions(m_filePath, startBlock.blockNumber(), c.selectionStart() - startBlock.position(),
		endBlock.blockNumber(), c.selectionEnd() - endBlock.position(), here, [self](QList<LspCodeAction> actions) {
			if (!self) {
				return;
			}
			if (actions.isEmpty()) {
				emit self->statusMessage(tr("No code actions available"));
				return;
			}
			std::stable_sort(actions.begin(), actions.end(), [](const LspCodeAction &a, const LspCodeAction &b) { return a.preferred && !b.preferred; });
			QMenu menu(self);
			for (const LspCodeAction &a : actions) {
				QAction *act = menu.addAction(RYTE_THEME.icon(a.kind.startsWith(QLatin1String("quickfix")) ? QStringLiteral("check") : QStringLiteral("build")), a.title);
				if (a.preferred) {
					QFont f = act->font();
					f.setBold(true);
					act->setFont(f);
				}
				QObject::connect(act, &QAction::triggered, self, [self, a] {
					if (!a.edit.isEmpty()) {
						emit self->workspaceEditReady(a.edit);
					}
					if (!a.command.isEmpty() && self->m_lsp) {
						self->m_lsp->executeCommand(a.command);
					}
				});
			}
			const QRect r = self->cursorRect();
			menu.exec(self->viewport()->mapToGlobal(r.bottomLeft() + QPoint(0, 4)));
		});
}

void CodeEditor::formatDocument()
{
	formatDocument({});
}

void CodeEditor::formatDocument(std::function<void()> done)
{
	auto &extensions = ExtensionManager::instance();
	if ((!m_lsp || !m_lsp->isReady()) && !m_filePath.isEmpty() && extensions.hasProviders(QStringLiteral("formatting"), m_lang->id)) {
		QPointer<CodeEditor> self(this);
		extensions.formatting(m_filePath, m_lang->id, m_tabSize, m_insertSpaces, [self, done](QList<LspTextEdit> edits) {
			if (self && !edits.isEmpty()) {
				const int keepLine = self->textCursor().blockNumber();
				const int keepCol = self->textCursor().positionInBlock();
				self->applyEdits(edits);
				self->goToLine(keepLine, keepCol);
				if (!done) {
					emit self->statusMessage(tr("Document formatted"));
				}
			}
			if (done) {
				done();
			}
		});
		return;
	}
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		if (done) {
			done();
		} else {
			emit statusMessage(tr("Formatting needs a running language server"));
		}
		return;
	}
	QPointer<CodeEditor> self(this);
	syncLsp();
	auto finished = std::make_shared<bool>(false);
	m_lsp->requestFormatting(m_filePath, m_tabSize, m_insertSpaces, [self, done, finished](QList<LspTextEdit> edits) {
		if (*finished) {
			return; // timed out; the file was already saved
		}
		*finished = true;
		if (self && !edits.isEmpty()) {
			// Keep the cursor on the same code: count the non-space characters before it,
			// which formatting doesn't change, and find that spot again afterwards.
			const QString before = self->toPlainText();
			const int position = self->textCursor().position();
			int solid = 0;
			for (int i = 0; i < position && i < before.size(); ++i) {
				solid += before[i].isSpace() ? 0 : 1;
			}
			const int scroll = self->verticalScrollBar()->value() - self->textCursor().blockNumber();
			self->applyEdits(edits);
			const QString after = self->toPlainText();
			int target = 0;
			for (int seen = 0; target < after.size() && seen < solid; ++target) {
				seen += after[target].isSpace() ? 0 : 1;
			}
			QTextCursor keep = self->textCursor();
			keep.setPosition(qMin(target, int(self->document()->characterCount()) - 1));
			self->setTextCursor(keep);
			self->verticalScrollBar()->setValue(keep.blockNumber() + scroll);
			if (!done) {
				emit self->statusMessage(tr("Document formatted"));
			}
		}
		if (done) {
			done();
		}
	});
	if (done) {
		QTimer::singleShot(qMax(200, Settings::intValue("editor.formatOnSaveTimeout")), this, [done, finished] {
			if (!*finished) {
				*finished = true;
				done();
			}
		});
	}
}

// ---------------------------------------------------------------------------
// Debugging
// ---------------------------------------------------------------------------

QList<int> CodeEditor::breakpointLines() const
{
	QList<int> lines;
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		const auto *data = dynamic_cast<FoldData *>(b.userData());
		if (data && data->breakpoint) {
			lines << b.blockNumber();
		}
	}
	return lines;
}

void CodeEditor::setBreakpointLines(const QList<int> &lines)
{
	for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
		const bool want = lines.contains(b.blockNumber());
		FoldData *data = blockData(b, want);
		if (data) {
			data->breakpoint = want;
		}
	}
	m_breakpointCount = int(lines.size());
	m_gutter->update();
}

void CodeEditor::toggleBreakpointAtCursor()
{
	FoldData *data = blockData(textCursor().block(), true);
	data->breakpoint = !data->breakpoint;
	m_gutter->update();
	const QList<int> lines = breakpointLines();
	m_breakpointCount = int(lines.size());
	emit breakpointsEdited(lines);
}

void CodeEditor::setBreakpointStyles(const QHash<int, BreakpointStyle> &styles)
{
	m_breakpointStyles = styles;
	m_gutter->update();
}

void CodeEditor::setMaskedRanges(const QList<QPair<int, int>> &ranges)
{
	m_masked.clear();
	for (const auto &r : ranges) {
		QTextCursor c(document());
		c.setPosition(qBound(0, r.first, document()->characterCount() - 1));
		c.setPosition(qBound(0, r.first + r.second, document()->characterCount() - 1), QTextCursor::KeepAnchor);
		if (c.hasSelection()) {
			m_masked << c;
		}
	}
	viewport()->update();
}

void CodeEditor::setInlineValues(const QHash<int, QString> &byLine)
{
	if (m_inlineValues != byLine) {
		m_inlineValues = byLine;
		viewport()->update();
	}
}

void CodeEditor::gutterMenu(const QPoint &pos)
{
	const QTextBlock block = cursorForPosition(QPoint(0, pos.y())).block();
	if (m_opt.glyphMargin && pos.x() < kLeftZone && block.isValid()) {
		emit breakpointMenuRequested(block.blockNumber(), m_gutter->mapToGlobal(pos));
		return;
	}
	gutterClicked(pos);
}

void CodeEditor::setExecutionLine(int line)
{
	m_executionLine = line;
	updateExtraSelections();
	m_gutter->update();
	if (line >= 0) {
		goToLine(line);
	}
}
