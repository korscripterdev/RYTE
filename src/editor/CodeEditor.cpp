#include "editor/CodeEditor.h"

#include "editor/Minimap.h"
#include "editor/Snippets.h"
#include "debug/DebugManager.h"
#include "editor/CodeHighlighter.h"
#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QInputDialog>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QStandardItemModel>
#include <QTextBlock>
#include <QToolTip>
#include <QVariantAnimation>

#include <algorithm>

namespace {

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
	void mousePressEvent(QMouseEvent *event) override { m_editor->gutterClicked(event->position().toPoint()); }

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
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { moveCaret(false); updateExtraSelections(); });
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { moveCaret(false); });

	m_changeTimer.setSingleShot(true);
	m_changeTimer.setInterval(250);
	connect(&m_changeTimer, &QTimer::timeout, this, &CodeEditor::syncLsp);
	connect(document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
		if (removed || added) {
			m_changeTimer.start();
		}
	});

	// Completion popup.
	m_completionModel = new QStandardItemModel(this);
	m_completer = new QCompleter(m_completionModel, this);
	m_completer->setWidget(this);
	m_completer->setCompletionMode(QCompleter::PopupCompletion);
	m_completer->setCaseSensitivity(Qt::CaseInsensitive);
	m_completer->setFilterMode(Qt::MatchStartsWith);
	m_completer->setCompletionRole(FilterRole);
	m_completer->setMaxVisibleItems(12);
	m_completer->popup()->setObjectName(QStringLiteral("CompletionPopup"));
	connect(m_completer, qOverload<const QModelIndex &>(&QCompleter::activated), this, &CodeEditor::insertCompletion);

	// Smooth caret.
	m_caretAnimation = new QVariantAnimation(this);
	connect(m_caretAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		const QRectF old = m_caretRect;
		m_caretRect = v.toRectF();
		viewport()->update(old.united(m_caretRect).toAlignedRect().adjusted(-4, -4, 4, 4));
	});
	m_caretFade = new QVariantAnimation(this);
	connect(m_caretFade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
		m_caretOpacity = v.toReal();
		if (m_extraCursors.isEmpty()) {
			viewport()->update(m_caretRect.toAlignedRect().adjusted(-4, -4, 4, 4));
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

	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &CodeEditor::applyTheme);

	applySettings();
	applyTheme();
	updateGutterWidth();
	onCursorMoved();
}

CodeEditor::~CodeEditor()
{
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
	connect(doc, &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
		if (removed || added) {
			m_changeTimer.start();
		}
	});
	delete m_minimap;
	m_minimap = new Minimap(this);
	m_minimap->setVisible(m_minimapEnabled);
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
}

void CodeEditor::setLspClient(LspClient *client, bool announce)
{
	if (m_lsp == client) {
		return;
	}
	m_lsp = client;
	setProperty("ryteAnnounced", false);
	if (m_lsp && !m_filePath.isEmpty() && announce) {
		m_lsp->openDocument(m_filePath, m_lang->id, toPlainText());
		setProperty("ryteAnnounced", true);
	}
}

void CodeEditor::syncLsp()
{
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty() && property("ryteAnnounced").toBool()) {
		m_lsp->changeDocument(m_filePath, toPlainText());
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

void CodeEditor::applySettings()
{
	QSettings s;
	m_tabSize = qBound(1, s.value(QStringLiteral("editor/tabSize"), 4).toInt(), 16);
	m_insertSpaces = s.value(QStringLiteral("editor/insertSpaces"), true).toBool();
	m_autoClose = s.value(QStringLiteral("editor/autoClose"), true).toBool();
	m_indentGuides = s.value(QStringLiteral("editor/indentGuides"), true).toBool();
	m_wordHighlight = s.value(QStringLiteral("editor/wordHighlight"), true).toBool();
	setMinimapVisible(s.value(QStringLiteral("editor/minimap"), true).toBool());
	setLineWrapMode(s.value(QStringLiteral("editor/wordWrap"), false).toBool() ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
	setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
}

void CodeEditor::setMinimapVisible(bool visible)
{
	m_minimapEnabled = visible;
	m_minimap->setVisible(visible);
	updateGutterWidth();
}

void CodeEditor::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	setFont(RYTE_THEME.editorFont());
	setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize);

	QPalette pal = palette();
	pal.setColor(QPalette::Base, Qt::transparent);
	pal.setColor(QPalette::Text, t.color("editorText"));
	pal.setColor(QPalette::Highlight, t.color("editorSelection"));
	pal.setColor(QPalette::HighlightedText, QColor());
	setPalette(pal);
	const QColor sel = t.color("editorSelection");
	setStyleSheet(QStringLiteral("QPlainTextEdit#CodeEditor { background: transparent; border: none; selection-background-color: rgba(%1,%2,%3,%4); }")
		.arg(sel.red()).arg(sel.green()).arg(sel.blue()).arg(sel.alpha()));

	setCursorWidth(t.smoothCaret ? 0 : 2);
	m_highlighter->reloadTheme();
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
	const int digits = qMax(3, int(QString::number(qMax(1, blockCount())).size()));
	return kLeftZone + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + kFoldZone;
}

void CodeEditor::updateGutterWidth()
{
	setViewportMargins(gutterWidth(), 0, m_minimapEnabled ? Minimap::kWidth : 0, 0);
	const QRect cr = contentsRect();
	m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
	const QRect vp = viewport()->geometry();
	m_minimap->setGeometry(QRect(vp.right() + 1, vp.top(), Minimap::kWidth, vp.height()));
}

void CodeEditor::updateGutter(const QRect &rect, int dy)
{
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
}

void CodeEditor::paintGutter(QPaintEvent *event)
{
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

	while (block.isValid() && top <= event->rect().bottom()) {
		const qreal height = blockBoundingRect(block).height();
		if (block.isVisible() && top + height >= event->rect().top()) {
			const int number = block.blockNumber();
			const bool active = number == currentLine;
			p.setPen(active ? t.color("editorLineNumberActive") : t.color("editorLineNumber"));
			p.drawText(QRectF(0, top, w - kFoldZone, lineHeight), Qt::AlignRight | Qt::AlignVCenter, QString::number(number + 1));

			// Git change bar.
			if (m_lineChanges.contains(number)) {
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
			if (data && data->breakpoint) {
				p.setPen(Qt::NoPen);
				p.setBrush(t.color("debugBreakpoint"));
				p.drawEllipse(QPointF(10.5, top + lineHeight / 2.0), 4.6, 4.6);
			} else if (lineSeverity.contains(number)) {
				p.setPen(Qt::NoPen);
				p.setBrush(severityColor(lineSeverity.value(number)));
				p.drawEllipse(QPointF(11.5, top + lineHeight / 2.0), 3.0, 3.0);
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
			if (folded || ((hovered || active) && isFoldable(block))) {
				const QString icon = folded ? QStringLiteral("chevron-right") : QStringLiteral("chevron-down");
				const QColor c = folded ? t.color("accent") : t.color("editorLineNumber").lighter(160);
				const int size = qMin(14, lineHeight);
				p.drawPixmap(QRectF(w - kFoldZone + 4, top + (lineHeight - size) / 2.0, size, size).toRect(), RYTE_THEME.pixmap(icon, size, c));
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
	if (pos.x() < kLeftZone) {
		FoldData *data = blockData(block, true);
		data->breakpoint = !data->breakpoint;
		m_gutter->update();
		const QList<int> lines = breakpointLines();
		m_breakpointCount = int(lines.size());
		emit breakpointsEdited(lines);
		return;
	}
	if (pos.x() >= m_gutter->width() - kFoldZone) {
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
	if (!m_lang->indentationFolding && m_highlighter->startsFoldingRegion(block)) {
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
	const bool useIndentation = m_lang->indentationFolding || !m_highlighter->definition().foldingEnabled();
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
	updateExtraSelections();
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

	QTextEdit::ExtraSelection currentLine;
	currentLine.format.setBackground(t.color("editorLineHighlight"));
	currentLine.format.setProperty(QTextFormat::FullWidthSelection, true);
	currentLine.cursor = textCursor();
	currentLine.cursor.clearSelection();
	selections << currentLine;

	// Occurrences of the word under the cursor (visible area only).
	if (m_wordHighlight && !textCursor().hasSelection() && m_extraCursors.isEmpty()) {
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
			for (; i >= 0 && i < bt.size(); i += dir, ++steps) {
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
	if (!matchAt(posInBlock)) {
		matchAt(posInBlock - 1);
	}

	for (const LspDiagnostic &d : m_diagnostics) {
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

	setExtraSelections(selections);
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

void CodeEditor::paintEvent(QPaintEvent *event)
{
	QPlainTextEdit::paintEvent(event);

	const Theme &t = RYTE_THEME.theme();
	QPainter p(viewport());
	const qreal space = QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' '));
	const qreal left = contentOffset().x() + document()->documentMargin();

	QTextBlock block = firstVisibleBlock();
	qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
	int lastIndent = 0;
	QColor guide = t.color("editorLineNumber");
	guide.setAlpha(qMin(guide.alpha(), 90));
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

	if (hasFocus() && !isReadOnly() && m_caretOpacity > 0.01) {
		QColor c = t.color("editorCursor");
		c.setAlphaF(c.alphaF() * m_caretOpacity);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(c);
		if (t.smoothCaret) {
			p.drawRoundedRect(m_caretRect, 1.0, 1.0);
		}
		for (const QTextCursor &extra : m_extraCursors) {
			const QRect r = cursorRect(extra);
			p.drawRoundedRect(QRectF(r.left(), r.top(), 2.2, r.height()), 1.0, 1.0);
		}
	}
}

void CodeEditor::moveCaret(bool animate)
{
	const QRect r = cursorRect();
	const QRectF target(r.left(), r.top(), 2.2, r.height());
	const Theme &t = RYTE_THEME.theme();
	if (!t.smoothCaret) {
		return;
	}
	const int ms = RYTE_THEME.duration(90);
	if (!animate || ms <= 0 || m_caretRect.isNull() || qAbs(target.top() - m_caretRect.top()) > height()) {
		m_caretAnimation->stop();
		const QRectF old = m_caretRect;
		m_caretRect = target;
		viewport()->update(old.united(target).toAlignedRect().adjusted(-4, -4, 4, 4));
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
	if (hasFocus()) {
		m_blinkTimer.start();
	}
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
	m_blinkTimer.stop();
	viewport()->update();
}

void CodeEditor::wheelEvent(QWheelEvent *event)
{
	if (event->modifiers() & Qt::ControlModifier) {
		Theme t = RYTE_THEME.theme();
		t.editorFontSize = qBound(8, t.editorFontSize + (event->angleDelta().y() > 0 ? 1 : -1), 48);
		RYTE_THEME.setTheme(t, false);
		return;
	}
	const bool smooth = RYTE_THEME.theme().smoothScroll && RYTE_THEME.animationsEnabled();
	if (!smooth || !event->pixelDelta().isNull() || event->angleDelta().y() == 0) {
		QPlainTextEdit::wheelEvent(event);
		return;
	}
	QScrollBar *bar = verticalScrollBar();
	const int base = m_scrollAnimation->state() == QAbstractAnimation::Running ? m_scrollTarget : bar->value();
	const int lines = -event->angleDelta().y() * QApplication::wheelScrollLines() / 120;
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
		const bool dup = std::any_of(unique.begin(), unique.end(), [&](const QTextCursor &u) { return u.position() == c.position(); });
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
	if (!c.hasSelection() && next == ch && isCloser) {
		c.movePosition(QTextCursor::NextCharacter);
		setTextCursor(c);
		return true;
	}

	const QChar close = m_lang->closingFor(ch);
	if (close.isNull()) {
		return false;
	}
	const bool quote = ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`');
	if (c.hasSelection()) {
		const QString selected = c.selectedText();
		c.beginEditBlock();
		c.insertText(ch + selected + close);
		c.endEditBlock();
		setTextCursor(c);
		return true;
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
	return true;
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
	QAbstractItemView *popup = m_completer->popup();
	if (popup->isVisible()) {
		switch (event->key()) {
		case Qt::Key_Enter:
		case Qt::Key_Return:
		case Qt::Key_Escape:
		case Qt::Key_Tab:
		case Qt::Key_Backtab:
			event->ignore();
			return;
		default:
			break;
		}
	}

	const Qt::KeyboardModifiers mods = event->modifiers();
	const bool ctrl = mods & Qt::ControlModifier;
	const bool shift = mods & Qt::ShiftModifier;
	const bool alt = mods & Qt::AltModifier;
	const int key = event->key();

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
	if (key == Qt::Key_Escape) {
		QToolTip::hideText();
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
	if ((ctrl && shift && key == Qt::Key_D) || (shift && alt && (key == Qt::Key_Down || key == Qt::Key_Up))) {
		duplicateLines();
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
		shift ? findReferences() : goToDefinition();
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
			if (!prefix.isEmpty() && !textCursor().hasSelection()) {
				for (const Snippet &s : Snippets::forLanguage(m_lang->id)) {
					if (s.prefix == prefix) {
						insertSnippet(s.body, int(prefix.size()));
						return;
					}
				}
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
		handleNewline();
		return;
	}
	if (key == Qt::Key_Backspace && !textCursor().hasSelection() && !isReadOnly()) {
		QTextCursor c = textCursor();
		const QString text = c.block().text();
		const int col = c.positionInBlock();
		if (col > 0 && col < text.size() && m_lang->closingFor(text[col - 1]) == text[col] && m_autoClose) {
			c.beginEditBlock();
			c.deletePreviousChar();
			c.deleteChar();
			c.endEditBlock();
			return;
		}
		if (m_insertSpaces && col > 0 && text.left(col).trimmed().isEmpty() && col % m_tabSize == 0) {
			c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, m_tabSize);
			c.removeSelectedText();
			return;
		}
	}
	if (!ctrl && !isReadOnly() && handleAutoClose(event)) {
		const QChar typed = event->text().isEmpty() ? QChar() : event->text().at(0);
		if (typed == QLatin1Char('(')) {
			requestSignatureHelp();
		}
		return;
	}

	QPlainTextEdit::keyPressEvent(event);

	// Closing brace on an otherwise blank line: outdent.
	if (event->text() == QLatin1String("}")) {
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
		const QString before = textCursor().block().text().left(textCursor().positionInBlock());
		const bool trigger = ch == QLatin1Char('.') || before.endsWith(QLatin1String("->")) || before.endsWith(QLatin1String("::"));
		if (ch == QLatin1Char(',') || ch == QLatin1Char('(')) {
			requestSignatureHelp();
		} else if (ch == QLatin1Char(')')) {
			QToolTip::hideText();
		}
		if (trigger) {
			triggerCompletion(false);
		} else if (isWordChar(ch) && wordPrefix().size() >= 2) {
			triggerCompletion(false);
		} else if (popup->isVisible() && !isWordChar(ch)) {
			popup->hide();
		} else if (popup->isVisible()) {
			m_completer->setCompletionPrefix(wordPrefix());
		}
	} else if (key == Qt::Key_Backspace && popup->isVisible()) {
		const QString prefix = wordPrefix();
		if (prefix.isEmpty()) {
			popup->hide();
		} else {
			m_completer->setCompletionPrefix(prefix);
		}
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
			lc.insertText(token + QLatin1Char(' '));
		}
		if (b == last) {
			break;
		}
	}
	c.endEditBlock();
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

void CodeEditor::transformSelection(int mode)
{
	QTextCursor c = textCursor();
	if (!c.hasSelection()) {
		wordUnderCursor(&c);
	}
	QString text = c.selectedText();
	if (mode == 0) {
		text = text.toUpper();
	} else if (mode == 1) {
		text = text.toLower();
	} else {
		bool start = true;
		for (QChar &ch : text) {
			ch = start ? ch.toUpper() : ch.toLower();
			start = !ch.isLetterOrNumber();
		}
	}
	const int a = c.anchor();
	const int p = c.position();
	c.insertText(text);
	c.setPosition(a);
	c.setPosition(p, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

void CodeEditor::sortLines()
{
	QTextCursor c = textCursor();
	const QTextBlock first = document()->findBlock(c.selectionStart());
	const QTextBlock last = document()->findBlock(c.selectionEnd());
	if (first == last) {
		return;
	}
	QTextCursor sel(document());
	sel.setPosition(first.position());
	sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	QStringList lines = sel.selectedText().split(QChar::ParagraphSeparator);
	std::sort(lines.begin(), lines.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
	sel.insertText(lines.join(QLatin1Char('\n')));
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

void CodeEditor::triggerCompletion(bool explicitRequest)
{
	const QString prefix = wordPrefix();
	const int requestId = ++m_completionRequest;
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
		if (m_changeTimer.isActive()) {
			m_changeTimer.stop();
			syncLsp();
		}
		const QTextCursor c = textCursor();
		QPointer<CodeEditor> self(this);
		m_lsp->requestCompletion(m_filePath, c.blockNumber(), c.positionInBlock(), [self, requestId, explicitRequest](QList<LspCompletionItem> items) {
			if (!self || requestId != self->m_completionRequest) {
				return;
			}
			self->showCompletions(items, self->wordPrefix(), explicitRequest);
		});
		return;
	}

	QSet<QString> seen;
	QList<LspCompletionItem> items;
	auto add = [&](const QString &w, int kind) {
		if (w.size() < 2 || seen.contains(w) || w == prefix) {
			return;
		}
		seen.insert(w);
		LspCompletionItem item;
		item.label = item.insertText = item.filterText = w;
		item.kind = kind;
		items << item;
	};
	for (const QString &k : Languages::keywords(*m_lang)) {
		add(k, 14);
	}
	static const QRegularExpression wordRe(QStringLiteral("[A-Za-z_][A-Za-z0-9_]{2,}"));
	auto it = wordRe.globalMatch(toPlainText());
	while (it.hasNext() && items.size() < 3000) {
		add(it.next().captured(), 1);
	}
	showCompletions(items, prefix, explicitRequest);
}

void CodeEditor::showCompletions(const QList<LspCompletionItem> &items, const QString &prefix, bool explicitRequest)
{
	m_completionModel->clear();
	const Theme &t = RYTE_THEME.theme();
	auto dot = [](const QColor &color, bool square) {
		QPixmap pm(12, 12);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing);
		p.setBrush(color);
		p.setPen(Qt::NoPen);
		square ? p.drawRoundedRect(QRectF(1.5, 1.5, 9, 9), 2.5, 2.5) : p.drawEllipse(QRectF(2, 2, 8, 8));
		return QIcon(pm);
	};
	for (const Snippet &s : Snippets::forLanguage(m_lang->id)) {
		auto *row = new QStandardItem(s.prefix + QStringLiteral("  — ") + s.description);
		row->setData(s.body, InsertTextRole);
		row->setData(s.prefix, FilterRole);
		row->setData(true, SnippetRole);
		row->setIcon(dot(t.color("syntaxString"), false));
		row->setToolTip(QString(s.body).replace(QStringLiteral("\t"), QStringLiteral("    ")));
		m_completionModel->appendRow(row);
	}
	for (const LspCompletionItem &item : items) {
		auto *row = new QStandardItem(item.label);
		row->setData(item.insertText, InsertTextRole);
		row->setData(item.filterText.isEmpty() ? item.label : item.filterText, FilterRole);
		row->setData(item.detail, DetailRole);
		row->setData(item.isSnippet, SnippetRole);
		if (!item.detail.isEmpty()) {
			row->setToolTip(item.detail);
		}
		QColor kindColor = t.color("syntaxFunction");
		if (item.kind == 14) {
			kindColor = t.color("syntaxKeyword");
		} else if (item.kind == 7 || item.kind == 22 || item.kind == 8 || item.kind == 13) {
			kindColor = t.color("syntaxType");
		} else if (item.kind == 6 || item.kind == 5 || item.kind == 10) {
			kindColor = t.color("syntaxConstant");
		} else if (item.kind == 1) {
			kindColor = t.color("textMuted");
		}
		row->setIcon(dot(kindColor, true));
		m_completionModel->appendRow(row);
	}
	m_completer->setCompletionPrefix(prefix);
	if (m_completer->completionCount() == 0 || (!explicitRequest && prefix.isEmpty() && items.isEmpty())) {
		m_completer->popup()->hide();
		return;
	}
	QRect cr = cursorRect();
	cr.translate(viewportMargins().left(), 4);
	cr.setWidth(qMin(560, qMax(280, m_completer->popup()->sizeHintForColumn(0) + 40)));
	m_completer->complete(cr);
	m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
}

void CodeEditor::insertSnippet(const QString &body, int prefixLength)
{
	QTextCursor c = textCursor();
	const QString indent = lineIndent(c.block());
	QString normalized = body;
	normalized.replace(QLatin1Char('\t'), indentUnit());
	int caret = 0;
	int select = 0;
	const QString text = Snippets::expand(normalized, indent, &caret, &select);
	c.beginEditBlock();
	c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, prefixLength);
	const int start = c.selectionStart();
	c.insertText(text);
	c.endEditBlock();
	c.setPosition(start + caret);
	c.setPosition(start + caret + select, QTextCursor::KeepAnchor);
	setTextCursor(c);
}

void CodeEditor::insertCompletion(const QModelIndex &index)
{
	QString insert = index.data(InsertTextRole).toString();
	if (insert.isEmpty()) {
		insert = index.data(Qt::DisplayRole).toString();
	}
	const int prefixLength = int(wordPrefix().size());
	if (index.data(SnippetRole).toBool() || insert.contains(QLatin1String("${")) || insert.contains(QLatin1String("$0"))) {
		insertSnippet(insert, prefixLength);
		return;
	}
	QTextCursor c = textCursor();
	c.beginEditBlock();
	c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, prefixLength);
	c.insertText(insert);
	c.endEditBlock();
	setTextCursor(c);
	if (insert.endsWith(QLatin1Char('('))) {
		requestSignatureHelp();
	}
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
	if (event->buttons() == Qt::NoButton) {
		m_hoverTimer.start();
	}
	viewport()->setCursor((event->modifiers() & Qt::ControlModifier) ? Qt::PointingHandCursor : Qt::IBeamCursor);
}

void CodeEditor::mousePressEvent(QMouseEvent *event)
{
	if ((event->modifiers() & Qt::AltModifier) && event->button() == Qt::LeftButton) {
		m_extraCursors << textCursor();
		setTextCursor(cursorForPosition(event->position().toPoint()));
		updateExtraSelections();
		viewport()->update();
		return;
	}
	if ((event->modifiers() & Qt::ControlModifier) && event->button() == Qt::LeftButton) {
		setTextCursor(cursorForPosition(event->position().toPoint()));
		goToDefinition();
		return;
	}
	if (!m_extraCursors.isEmpty() && event->button() == Qt::LeftButton) {
		m_extraCursors.clear();
	}
	QPlainTextEdit::mousePressEvent(event);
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
	menu.addAction(tr("Cut"), this, &QPlainTextEdit::cut)->setEnabled(!isReadOnly() && textCursor().hasSelection());
	menu.addAction(tr("Copy"), this, &QPlainTextEdit::copy)->setEnabled(textCursor().hasSelection());
	menu.addAction(tr("Paste"), this, &QPlainTextEdit::paste)->setEnabled(!isReadOnly());
	menu.addSeparator();
	menu.addAction(tr("Change All Occurrences\tCtrl+Shift+L"), this, &CodeEditor::selectAllOccurrences);
	menu.addAction(tr("Format Document\tShift+Alt+F"), this, &CodeEditor::formatDocument)->setEnabled(lsp && !isReadOnly());
	menu.addAction(tr("Toggle Line Comment\tCtrl+/"), this, &CodeEditor::toggleLineComment)->setEnabled(!isReadOnly());
	menu.addSeparator();
	menu.addAction(tr("Fold All"), this, &CodeEditor::foldAll);
	menu.addAction(tr("Unfold All"), this, &CodeEditor::unfoldAll);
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

	for (const LspDiagnostic &d : m_diagnostics) {
		const bool inside = (line > d.line || (line == d.line && ch >= d.character))
			&& (line < d.endLine || (line == d.endLine && ch <= qMax(d.endCharacter, d.character + 1)));
		if (inside) {
			const QString source = d.source.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(d.source);
			QToolTip::showText(global, d.message + source + tr("\n\nCtrl+. for quick fixes"), this);
			return;
		}
	}
	if (DebugManager::instance().state() == DebugManager::State::Stopped) {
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
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
		QPointer<CodeEditor> self(this);
		const QPoint pos = m_hoverPos;
		m_lsp->requestHover(m_filePath, line, ch, [self, pos, global](QString text) {
			if (!self || text.isEmpty() || (self->m_hoverPos - pos).manhattanLength() > 6) {
				return;
			}
			text.replace(QStringLiteral("```"), QString());
			if (text.size() > 1500) {
				text = text.left(1500) + QStringLiteral("…");
			}
			QToolTip::showText(global, text.trimmed(), self);
		});
	}
}

// ---------------------------------------------------------------------------
// Language server navigation and refactoring
// ---------------------------------------------------------------------------

void CodeEditor::goToDefinition()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Go to definition needs a running language server"));
		return;
	}
	syncLsp();
	const QTextCursor c = textCursor();
	QPointer<CodeEditor> self(this);
	m_lsp->requestDefinition(m_filePath, c.blockNumber(), c.positionInBlock(), [self](QList<LspLocation> locations) {
		if (!self) {
			return;
		}
		if (locations.isEmpty()) {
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
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Formatting needs a running language server"));
		return;
	}
	QPointer<CodeEditor> self(this);
	syncLsp();
	m_lsp->requestFormatting(m_filePath, m_tabSize, m_insertSpaces, [self](QList<LspTextEdit> edits) {
		if (!self || edits.isEmpty()) {
			return;
		}
		const int keepLine = self->textCursor().blockNumber();
		const int keepCol = self->textCursor().positionInBlock();
		self->applyEdits(edits);
		self->goToLine(keepLine, keepCol);
		emit self->statusMessage(tr("Document formatted"));
	});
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

void CodeEditor::setExecutionLine(int line)
{
	m_executionLine = line;
	updateExtraSelections();
	m_gutter->update();
	if (line >= 0) {
		goToLine(line);
	}
}
