#include "editor/DiffView.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton *barButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setIcon(RYTE_THEME.icon(icon));
	b->setIconSize(QSize(16, 16));
	b->setToolTip(tip);
	b->setAutoRaise(true);
	return b;
}

QColor withAlpha(QColor c, int alpha)
{
	c.setAlpha(alpha);
	return c;
}

} // namespace

DiffView::DiffView(const QString &title, const Side &left, const Side &right, const QString &languagePath, CodeEditor *liveRight, QWidget *parent)
	: EditorTab(parent)
	, m_title(title)
	, m_languagePath(languagePath)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *bar = new QWidget(this);
	auto *barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(10, 4, 8, 4);
	auto *leftLabel = new QLabel(left.label, bar);
	leftLabel->setObjectName(QStringLiteral("Muted"));
	auto *arrow = new QLabel(QStringLiteral("↔"), bar);
	arrow->setObjectName(QStringLiteral("Muted"));
	auto *rightLabel = new QLabel(right.label, bar);
	m_stats = new QLabel(bar);
	m_stats->setObjectName(QStringLiteral("Muted"));
	auto *prev = barButton(QStringLiteral("chevron-up"), tr("Previous Change (Shift+F7)"), bar);
	auto *next = barButton(QStringLiteral("chevron-down"), tr("Next Change (F7)"), bar);
	auto *open = barButton(QStringLiteral("file-code"), tr("Open File"), bar);
	auto *revert = barButton(QStringLiteral("undo"), tr("Revert This Change"), bar);
	revert->setVisible(liveRight);
	// Hide changes that are only spaces (indentation, line ends).
	auto *whitespace = new QToolButton(bar);
	whitespace->setText(QStringLiteral("␣"));
	whitespace->setCheckable(true);
	whitespace->setAutoRaise(true);
	whitespace->setChecked(Settings::boolValue("diffEditor.ignoreTrimWhitespace"));
	whitespace->setToolTip(tr("Ignore Whitespace Changes"));
	connect(whitespace, &QToolButton::toggled, this, [](bool on) { Settings::setValue(QStringLiteral("diffEditor.ignoreTrimWhitespace"), on); });
	connect(Settings::notifier(), &Settings::Notifier::changed, whitespace, [whitespace](const QString &key) {
		if (key == QLatin1String("diffEditor.ignoreTrimWhitespace")) {
			const QSignalBlocker block(whitespace);
			whitespace->setChecked(Settings::boolValue("diffEditor.ignoreTrimWhitespace"));
		}
	});
	open->setVisible(QFileInfo::exists(languagePath));
	barLayout->addWidget(leftLabel);
	barLayout->addWidget(arrow);
	barLayout->addWidget(rightLabel);
	barLayout->addStretch();
	barLayout->addWidget(m_stats);
	barLayout->addSpacing(8);
	barLayout->addWidget(whitespace);
	barLayout->addWidget(prev);
	barLayout->addWidget(next);
	barLayout->addWidget(revert);
	barLayout->addWidget(open);
	layout->addWidget(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_left = new CodeEditor(split);
	m_right = new CodeEditor(split);
	const LanguageDef &language = Languages::forFile(languagePath);
	m_left->setLanguage(language);
	m_left->setPlainText(left.text);
	m_left->setReadOnly(true);
	if (liveRight) {
		m_right->shareDocumentWith(liveRight);
	} else {
		m_right->setLanguage(language);
		m_right->setPlainText(right.text);
		m_right->setReadOnly(true);
	}
	for (CodeEditor *e : { m_left, m_right }) {
		e->applyTheme();
		e->applySettings();
		e->setMinimapVisible(false);
		split->addWidget(e);
	}
	split->setSizes({ 1, 1 });
	layout->addWidget(split, 1);

	m_recompute.setSingleShot(true);
	m_recompute.setInterval(250);
	connect(&m_recompute, &QTimer::timeout, this, &DiffView::recompute);
	connect(m_right->document(), &QTextDocument::contentsChanged, &m_recompute, qOverload<>(&QTimer::start));
	connect(m_left->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { syncScroll(true); });
	connect(m_right->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { syncScroll(false); });
	connect(m_left->horizontalScrollBar(), &QScrollBar::valueChanged, m_right->horizontalScrollBar(), &QScrollBar::setValue);
	connect(prev, &QToolButton::clicked, this, &DiffView::previousChange);
	connect(next, &QToolButton::clicked, this, &DiffView::nextChange);
	connect(open, &QToolButton::clicked, this, [this] { emit openFileRequested(m_languagePath); });
	connect(revert, &QToolButton::clicked, this, &DiffView::revertChange);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, [this] {
		m_left->applyTheme();
		m_right->applyTheme();
		recompute();
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("editor.")) || key.startsWith(QLatin1String("diffEditor."))) {
			m_left->applySettings();
			m_right->applySettings();
			m_left->setMinimapVisible(false);
			m_right->setMinimapVisible(false);
			recompute();
		}
	});

	auto *nextKey = new QShortcut(QKeySequence(Qt::Key_F7), this);
	nextKey->setContext(Qt::WidgetWithChildrenShortcut);
	connect(nextKey, &QShortcut::activated, this, &DiffView::nextChange);
	auto *prevKey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F7), this);
	prevKey->setContext(Qt::WidgetWithChildrenShortcut);
	connect(prevKey, &QShortcut::activated, this, &DiffView::previousChange);

	recompute();
	if (!m_hunks.isEmpty()) {
		QTimer::singleShot(0, this, [this] { showChange(0); });
	}
}

void DiffView::recompute()
{
	const QStringList a = m_left->toPlainText().split(QLatin1Char('\n'));
	const QStringList b = m_right->toPlainText().split(QLatin1Char('\n'));
	m_hunks = Diff::lines(a, b, Settings::boolValue("diffEditor.ignoreTrimWhitespace"));

	const Theme &t = RYTE_THEME.theme();
	const QColor removedLine = withAlpha(t.color("gitDeleted"), 45);
	const QColor addedLine = withAlpha(t.color("gitAdded"), 45);
	const QColor removedText = withAlpha(t.color("gitDeleted"), 110);
	const QColor addedText = withAlpha(t.color("gitAdded"), 110);
	QHash<int, QColor> leftLines;
	QHash<int, QColor> rightLines;
	QList<CodeEditor::RangeMark> leftRanges;
	QList<CodeEditor::RangeMark> rightRanges;
	int added = 0;
	int removed = 0;
	for (const Diff::Hunk &h : std::as_const(m_hunks)) {
		for (int i = 0; i < h.leftCount; ++i) {
			leftLines.insert(h.leftStart + i, removedLine);
		}
		for (int i = 0; i < h.rightCount; ++i) {
			rightLines.insert(h.rightStart + i, addedLine);
		}
		added += h.rightCount;
		removed += h.leftCount;
		// Lines changed in place: mark the characters that differ.
		for (int i = 0; i < qMin(h.leftCount, h.rightCount); ++i) {
			const QTextBlock lb = m_left->document()->findBlockByNumber(h.leftStart + i);
			const QTextBlock rb = m_right->document()->findBlockByNumber(h.rightStart + i);
			int start = 0;
			int leftEnd = 0;
			int rightEnd = 0;
			Diff::changedSpan(lb.text(), rb.text(), &start, &leftEnd, &rightEnd);
			if (leftEnd > start) {
				leftRanges << CodeEditor::RangeMark { lb.position() + start, leftEnd - start, removedText };
			}
			if (rightEnd > start) {
				rightRanges << CodeEditor::RangeMark { rb.position() + start, rightEnd - start, addedText };
			}
		}
	}
	m_left->setDecorations(leftLines, leftRanges);
	m_right->setDecorations(rightLines, rightRanges);
	m_stats->setText(m_hunks.isEmpty() ? tr("No changes") : tr("%1 change(s)  +%2 −%3").arg(m_hunks.size()).arg(added).arg(removed));
}

void DiffView::syncScroll(bool fromLeft)
{
	if (m_syncing) {
		return;
	}
	m_syncing = true;
	// Keep the matching lines of both sides at the top.
	CodeEditor *source = fromLeft ? m_left : m_right;
	CodeEditor *target = fromLeft ? m_right : m_left;
	const int top = source->cursorForPosition(QPoint(0, 1)).blockNumber();
	const int line = Diff::mapLine(m_hunks, top, fromLeft);
	const QTextBlock block = target->document()->findBlockByNumber(qMax(0, line));
	if (block.isValid()) {
		target->verticalScrollBar()->setValue(block.firstLineNumber());
	}
	m_syncing = false;
}

void DiffView::showChange(int index)
{
	if (m_hunks.isEmpty()) {
		return;
	}
	m_current = (index % int(m_hunks.size()) + int(m_hunks.size())) % int(m_hunks.size());
	const Diff::Hunk &h = m_hunks[m_current];
	m_right->goToLine(h.rightCount > 0 ? h.rightStart : qMax(0, h.rightStart - 1));
	m_right->centerCursor();
	syncScroll(false);
	m_right->setFocus();
}

void DiffView::nextChange()
{
	// The first change below the cursor, wrapping around.
	const int line = m_right->textCursor().blockNumber();
	for (int i = 0; i < m_hunks.size(); ++i) {
		if (m_hunks[i].rightStart > line || (i > m_current && m_hunks[i].rightStart == line && i != m_current)) {
			showChange(i);
			return;
		}
	}
	showChange(0);
}

void DiffView::previousChange()
{
	const int line = m_right->textCursor().blockNumber();
	for (int i = int(m_hunks.size()) - 1; i >= 0; --i) {
		if (m_hunks[i].rightStart < line) {
			showChange(i);
			return;
		}
	}
	showChange(int(m_hunks.size()) - 1);
}

void DiffView::revertChange()
{
	if (m_right->isReadOnly()) {
		return;
	}
	recompute();
	// The change at the cursor, else the one last shown.
	const int line = m_right->textCursor().blockNumber();
	int index = -1;
	for (int i = 0; i < m_hunks.size(); ++i) {
		const Diff::Hunk &h = m_hunks[i];
		if ((h.rightCount > 0 && line >= h.rightStart && line < h.rightStart + h.rightCount) || (h.rightCount == 0 && line == h.rightStart)) {
			index = i;
			break;
		}
	}
	if (index < 0) {
		index = m_current;
	}
	if (index < 0 || index >= m_hunks.size()) {
		return;
	}
	const Diff::Edit edit = Diff::revert(m_left->toPlainText(), m_right->toPlainText(), m_hunks[index]);
	QTextCursor c(m_right->document());
	c.beginEditBlock();
	c.setPosition(edit.from);
	c.setPosition(edit.to, QTextCursor::KeepAnchor);
	c.insertText(edit.text);
	c.endEditBlock();
	recompute();
}
