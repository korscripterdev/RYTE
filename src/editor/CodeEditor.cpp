#include "editor/CodeEditor.h"

#include "editor/SyntaxHighlighter.h"
#include "theme/ThemeManager.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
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
	}
	QSize sizeHint() const override { return QSize(m_editor->gutterWidth(), 0); }

protected:
	void paintEvent(QPaintEvent *event) override { m_editor->paintGutter(event); }
	void mousePressEvent(QMouseEvent *event) override
	{
		// Clicking a line number selects the line.
		QTextCursor c = m_editor->cursorForPosition(QPoint(0, event->position().toPoint().y()));
		c.movePosition(QTextCursor::StartOfBlock);
		c.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
		m_editor->setTextCursor(c);
	}

private:
	CodeEditor *m_editor;
};

enum CompletionRoles {
	InsertTextRole = Qt::UserRole + 1,
	FilterRole,
	DetailRole,
};

const QString kPairs = QStringLiteral("()[]{}\"\"''``");

QChar closingFor(QChar open)
{
	const int idx = kPairs.indexOf(open);
	return idx >= 0 && idx % 2 == 0 ? kPairs[idx + 1] : QChar();
}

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
	m_highlighter = new SyntaxHighlighter(document(), *m_lang);

	connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateGutterWidth);
	connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateGutter);
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::onCursorMoved);
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { moveCaret(false); });
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { moveCaret(false); });

	m_changeTimer.setSingleShot(true);
	m_changeTimer.setInterval(250);
	connect(&m_changeTimer, &QTimer::timeout, this, [this] {
		if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
			m_lsp->changeDocument(m_filePath, toPlainText());
		}
	});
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
		viewport()->update(m_caretRect.toAlignedRect().adjusted(-4, -4, 4, 4));
	});
	m_blinkTimer.setInterval(530);
	connect(&m_blinkTimer, &QTimer::timeout, this, [this] {
		m_caretOn = !m_caretOn;
		const qreal target = m_caretOn ? 1.0 : 0.0;
		const int ms = RYTE_THEME.theme().caretFade ? RYTE_THEME.duration(160) : 0;
		m_caretFade->stop();
		if (ms <= 0) {
			m_caretOpacity = target;
			viewport()->update(m_caretRect.toAlignedRect().adjusted(-4, -4, 4, 4));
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
	if (m_lsp && !m_filePath.isEmpty()) {
		m_lsp->closeDocument(m_filePath);
	}
}

void CodeEditor::setLanguage(const LanguageDef &language)
{
	m_lang = &language;
	m_highlighter->setLanguage(language);
}

void CodeEditor::setLspClient(LspClient *client)
{
	if (m_lsp == client) {
		return;
	}
	m_lsp = client;
	if (m_lsp && !m_filePath.isEmpty()) {
		m_lsp->openDocument(m_filePath, m_lang->id, toPlainText());
	}
}

void CodeEditor::setDiagnostics(const QList<LspDiagnostic> &diagnostics)
{
	m_diagnostics = diagnostics;
	updateExtraSelections();
	m_gutter->update();
}

void CodeEditor::applySettings()
{
	QSettings s;
	m_tabSize = qBound(1, s.value(QStringLiteral("editor/tabSize"), 4).toInt(), 16);
	m_insertSpaces = s.value(QStringLiteral("editor/insertSpaces"), true).toBool();
	m_autoClose = s.value(QStringLiteral("editor/autoClose"), true).toBool();
	m_indentGuides = s.value(QStringLiteral("editor/indentGuides"), true).toBool();
	setLineWrapMode(s.value(QStringLiteral("editor/wordWrap"), false).toBool() ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
	setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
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
	setStyleSheet(QStringLiteral("QPlainTextEdit#CodeEditor { background: transparent; border: none; selection-background-color: rgba(%1,%2,%3,%4); }")
		.arg(t.color("editorSelection").red()).arg(t.color("editorSelection").green())
		.arg(t.color("editorSelection").blue()).arg(t.color("editorSelection").alpha()));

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
	const int digits = qMax(3, QString::number(qMax(1, blockCount())).size());
	return 22 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + 14;
}

void CodeEditor::updateGutterWidth()
{
	setViewportMargins(gutterWidth(), 0, 0, 0);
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
	const QRect cr = contentsRect();
	m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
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
		const int current = lineSeverity.value(d.line, 99);
		lineSeverity[d.line] = qMin(current, d.severity);
	}

	const int currentLine = textCursor().blockNumber();
	QTextBlock block = firstVisibleBlock();
	int blockNumber = block.blockNumber();
	qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
	qreal bottom = top + blockBoundingRect(block).height();
	const int lineHeight = fontMetrics().height();

	while (block.isValid() && top <= event->rect().bottom()) {
		if (block.isVisible() && bottom >= event->rect().top()) {
			const bool active = blockNumber == currentLine;
			p.setPen(active ? t.color("editorLineNumberActive") : t.color("editorLineNumber"));
			p.drawText(QRectF(0, top, m_gutter->width() - 14, lineHeight), Qt::AlignRight | Qt::AlignVCenter, QString::number(blockNumber + 1));
			if (lineSeverity.contains(blockNumber)) {
				p.setPen(Qt::NoPen);
				p.setBrush(severityColor(lineSeverity.value(blockNumber)));
				p.drawEllipse(QPointF(9, top + lineHeight / 2.0), 3.2, 3.2);
			}
			if (active) {
				p.setPen(Qt::NoPen);
				QColor accent = t.color("accent");
				accent.setAlpha(200);
				p.setBrush(accent);
				p.drawRoundedRect(QRectF(m_gutter->width() - 5, top + 2, 2.5, lineHeight - 4), 1.25, 1.25);
			}
		}
		block = block.next();
		top = bottom;
		bottom = top + blockBoundingRect(block).height();
		++blockNumber;
	}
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
	emit cursorInfoChanged(c.blockNumber() + 1, c.positionInBlock() + 1);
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

	selections << m_findSelections;

	// Bracket matching.
	const QString text = toPlainText();
	const int pos = textCursor().position();
	auto matchAt = [&](int at) -> bool {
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
		const int limit = 20000;
		for (int i = at, steps = 0; i >= 0 && i < text.size() && steps < limit; i += dir, ++steps) {
			if (text[i] == open) {
				depth += dir;
			} else if (text[i] == close) {
				depth -= dir;
			}
			if (depth == 0) {
				for (int p : { at, i }) {
					QTextEdit::ExtraSelection sel;
					sel.format.setBackground(t.color("editorBracketMatch"));
					sel.cursor = textCursor();
					sel.cursor.setPosition(p);
					sel.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
					selections << sel;
				}
				return true;
			}
		}
		return false;
	};
	if (!matchAt(pos)) {
		matchAt(pos - 1);
	}

	for (const LspDiagnostic &d : m_diagnostics) {
		QTextEdit::ExtraSelection sel;
		sel.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
		sel.format.setUnderlineColor(severityColor(d.severity));
		sel.format.setToolTip(d.message);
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
// Painting: indent guides and the animated caret
// ---------------------------------------------------------------------------

void CodeEditor::paintEvent(QPaintEvent *event)
{
	QPlainTextEdit::paintEvent(event);

	const Theme &t = RYTE_THEME.theme();
	QPainter p(viewport());

	if (m_indentGuides) {
		const qreal space = QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' '));
		const qreal left = contentOffset().x() + document()->documentMargin();
		QColor guide = t.color("editorLineNumber");
		guide.setAlpha(qMin(guide.alpha(), 90));
		p.setPen(QPen(guide, 1));
		QTextBlock block = firstVisibleBlock();
		qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
		int lastIndent = 0;
		while (block.isValid() && top <= event->rect().bottom()) {
			const qreal height = blockBoundingRect(block).height();
			const QString text = block.text();
			int columns = 0;
			int i = 0;
			for (; i < text.size(); ++i) {
				if (text[i] == QLatin1Char(' ')) {
					++columns;
				} else if (text[i] == QLatin1Char('\t')) {
					columns += m_tabSize - (columns % m_tabSize);
				} else {
					break;
				}
			}
			const bool blank = i == text.size();
			const int indent = blank ? lastIndent : columns;
			for (int level = m_tabSize; level <= indent - (blank ? 0 : 1) && level < 400; level += m_tabSize) {
				const qreal x = qRound(left + (level - m_tabSize) * space) + 0.5;
				p.drawLine(QPointF(x, top), QPointF(x, top + height));
			}
			if (!blank) {
				lastIndent = columns;
			}
			block = block.next();
			top += height;
		}
	}

	if (t.smoothCaret && hasFocus() && !isReadOnly() && m_caretOpacity > 0.01) {
		QColor c = t.color("editorCursor");
		c.setAlphaF(c.alphaF() * m_caretOpacity);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(c);
		p.drawRoundedRect(m_caretRect, 1.0, 1.0);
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
	viewport()->update(m_caretRect.toAlignedRect().adjusted(-4, -4, 4, 4));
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
		|| (m_lang->indentAfterColon && last == QLatin1Char(':'));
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

	// Type over an existing closing character.
	if (!c.hasSelection() && next == ch && QStringLiteral(")]}\"'`").contains(ch)) {
		c.movePosition(QTextCursor::NextCharacter);
		setTextCursor(c);
		return true;
	}

	const QChar close = closingFor(ch);
	if (close.isNull()) {
		return false;
	}
	const bool quote = ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`');
	if (ch == QLatin1Char('\'') && !m_lang->singleQuoteStrings) {
		return false;
	}
	if (ch == QLatin1Char('`') && !m_lang->backtickStrings) {
		return false;
	}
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

	if (ctrl && event->key() == Qt::Key_Space) {
		triggerCompletion(true);
		return;
	}
	if (ctrl && event->key() == Qt::Key_Slash) {
		toggleLineComment();
		return;
	}
	if (ctrl && (mods & Qt::ShiftModifier) && event->key() == Qt::Key_D) {
		duplicateLines();
		return;
	}
	if ((mods & Qt::AltModifier) && (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)) {
		moveLines(event->key() == Qt::Key_Up ? -1 : 1);
		return;
	}
	if (event->key() == Qt::Key_F12) {
		goToDefinition();
		return;
	}
	if (event->key() == Qt::Key_Tab && !ctrl) {
		if (textCursor().hasSelection() && textCursor().selectedText().contains(QChar::ParagraphSeparator)) {
			indentSelection(false);
		} else {
			const int col = textCursor().positionInBlock();
			insertPlainText(m_insertSpaces ? QString(m_tabSize - (col % m_tabSize), QLatin1Char(' ')) : QStringLiteral("\t"));
		}
		return;
	}
	if (event->key() == Qt::Key_Backtab) {
		indentSelection(true);
		return;
	}
	if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && !(mods & Qt::ShiftModifier) && !isReadOnly()) {
		handleNewline();
		return;
	}
	if (event->key() == Qt::Key_Backspace && !textCursor().hasSelection() && !isReadOnly()) {
		QTextCursor c = textCursor();
		const QString text = c.block().text();
		const int col = c.positionInBlock();
		if (col > 0 && col < text.size() && closingFor(text[col - 1]) == text[col] && m_autoClose) {
			c.beginEditBlock();
			c.deletePreviousChar();
			c.deleteChar();
			c.endEditBlock();
			return;
		}
		// Remove a whole indent unit when inside leading whitespace.
		if (m_insertSpaces && col > 0 && text.left(col).trimmed().isEmpty() && col % m_tabSize == 0) {
			c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, m_tabSize);
			c.removeSelectedText();
			return;
		}
	}
	if (!ctrl && !isReadOnly() && handleAutoClose(event)) {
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
		if (trigger) {
			triggerCompletion(false);
		} else if (isWordChar(ch) && wordPrefix().size() >= 2) {
			triggerCompletion(false);
		} else if (popup->isVisible() && !isWordChar(ch)) {
			popup->hide();
		} else if (popup->isVisible()) {
			m_completer->setCompletionPrefix(wordPrefix());
		}
	} else if (event->key() == Qt::Key_Backspace && popup->isVisible()) {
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
		const int indent = lineIndent(b).size();
		QTextCursor lc(b);
		if (allCommented) {
			const int at = text.indexOf(token);
			if (at >= 0) {
				lc.setPosition(b.position() + at);
				int len = token.size();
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
		newStart = start + nextText.size() + 1;
	}
	c.endEditBlock();
	QTextCursor nc(document());
	nc.setPosition(newStart + anchorOffset);
	nc.setPosition(newStart + posOffset, QTextCursor::KeepAnchor);
	setTextCursor(nc);
}

void CodeEditor::goToLine(int line, int column)
{
	QTextCursor c(document()->findBlockByNumber(qBound(0, line, blockCount() - 1)));
	c.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, qMax(0, qMin(column, c.block().length() - 1)));
	setTextCursor(c);
	centerCursor();
	setFocus();
}

// ---------------------------------------------------------------------------
// Completion, hover, navigation, formatting
// ---------------------------------------------------------------------------

QString CodeEditor::wordPrefix() const
{
	const QTextCursor c = textCursor();
	const QString text = c.block().text();
	int i = c.positionInBlock();
	const int end = i;
	while (i > 0 && isWordChar(text[i - 1])) {
		--i;
	}
	return text.mid(i, end - i);
}

void CodeEditor::triggerCompletion(bool explicitRequest)
{
	const QString prefix = wordPrefix();
	const int requestId = ++m_completionRequest;
	if (m_lsp && m_lsp->isReady() && !m_filePath.isEmpty()) {
		// Make sure the server sees the latest text before asking.
		if (m_changeTimer.isActive()) {
			m_changeTimer.stop();
			m_lsp->changeDocument(m_filePath, toPlainText());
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

	// Fallback: keywords + identifiers already in the document.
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
	for (const QString &k : m_lang->keywords) {
		add(k, 14);
	}
	for (const QString &k : m_lang->types) {
		add(k, 7);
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
	for (const LspCompletionItem &item : items) {
		auto *row = new QStandardItem(item.label);
		row->setData(item.insertText, InsertTextRole);
		row->setData(item.filterText.isEmpty() ? item.label : item.filterText, FilterRole);
		row->setData(item.detail, DetailRole);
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
		QPixmap dot(10, 10);
		dot.fill(Qt::transparent);
		{
			QPainter p(&dot);
			p.setRenderHint(QPainter::Antialiasing);
			p.setBrush(kindColor);
			p.setPen(Qt::NoPen);
			p.drawRoundedRect(QRectF(1, 1, 8, 8), 2.5, 2.5);
		}
		row->setIcon(QIcon(dot));
		m_completionModel->appendRow(row);
	}
	m_completer->setCompletionPrefix(prefix);
	if (m_completer->completionCount() == 0 || (!explicitRequest && prefix.isEmpty() && items.isEmpty())) {
		m_completer->popup()->hide();
		return;
	}
	QRect cr = cursorRect();
	cr.translate(viewportMargins().left(), 4);
	cr.setWidth(qMin(520, qMax(260, m_completer->popup()->sizeHintForColumn(0) + 40)));
	m_completer->complete(cr);
	m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
}

void CodeEditor::insertCompletion(const QModelIndex &index)
{
	QString insert = index.data(InsertTextRole).toString();
	if (insert.isEmpty()) {
		insert = index.data(Qt::DisplayRole).toString();
	}
	QTextCursor c = textCursor();
	c.beginEditBlock();
	c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, wordPrefix().size());
	c.insertText(insert);
	c.endEditBlock();
	setTextCursor(c);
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
	if ((event->modifiers() & Qt::ControlModifier) && event->button() == Qt::LeftButton) {
		setTextCursor(cursorForPosition(event->position().toPoint()));
		goToDefinition();
		return;
	}
	QPlainTextEdit::mousePressEvent(event);
}

void CodeEditor::showHover()
{
	if (!underMouse()) {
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
			QString source = d.source.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(d.source);
			QToolTip::showText(global, d.message + source, this);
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

void CodeEditor::goToDefinition()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Go to definition needs a running language server"));
		return;
	}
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

void CodeEditor::formatDocument()
{
	if (!m_lsp || !m_lsp->isReady() || m_filePath.isEmpty()) {
		emit statusMessage(tr("Formatting needs a running language server"));
		return;
	}
	QPointer<CodeEditor> self(this);
	if (m_changeTimer.isActive()) {
		m_changeTimer.stop();
		m_lsp->changeDocument(m_filePath, toPlainText());
	}
	m_lsp->requestFormatting(m_filePath, m_tabSize, m_insertSpaces, [self](QList<LspTextEdit> edits) {
		if (!self || edits.isEmpty()) {
			return;
		}
		std::sort(edits.begin(), edits.end(), [](const LspTextEdit &a, const LspTextEdit &b) {
			return a.startLine != b.startLine ? a.startLine > b.startLine : a.startCharacter > b.startCharacter;
		});
		const int keepLine = self->textCursor().blockNumber();
		const int keepCol = self->textCursor().positionInBlock();
		QTextCursor c(self->document());
		c.beginEditBlock();
		for (const LspTextEdit &e : edits) {
			c.setPosition(self->positionFor(e.startLine, e.startCharacter));
			c.setPosition(self->positionFor(e.endLine, e.endCharacter), QTextCursor::KeepAnchor);
			c.insertText(e.newText);
		}
		c.endEditBlock();
		self->goToLine(keepLine, keepCol);
		emit self->statusMessage(tr("Document formatted"));
	});
}
