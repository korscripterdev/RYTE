// Finding your way in a file: match and problem marks on the scroll bar, a code preview
// when hovering the scroll bar, lines edited in this session, the next use of a word,
// the problem message under its line (F8) and the end of a sticky-scroll block.
#include "editor/CodeEditor.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStyleOptionSlider>
#include <QTextBlock>
#include <QToolTip>
#include <QVBoxLayout>

namespace {

// Drawn over the vertical scroll bar: find matches and problems, like VS Code's overview ruler.
class ScrollMarks : public QWidget
{
public:
	ScrollMarks(CodeEditor *editor, QScrollBar *bar)
		: QWidget(bar)
		, m_editor(editor)
		, m_bar(bar)
	{
		setAttribute(Qt::WA_TransparentForMouseEvents);
		bar->installEventFilter(this);
		bar->setMouseTracking(true);
		resize(bar->size());
	}

	std::function<void(QPainter &, const QRect &)> paint;
	std::function<void(const QPoint &, const QPoint &)> hover;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		QStyleOptionSlider opt;
		opt.initFrom(m_bar);
		opt.orientation = Qt::Vertical;
		opt.minimum = m_bar->minimum();
		opt.maximum = m_bar->maximum();
		const QRect groove = m_bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarGroove, m_bar);
		if (paint) {
			paint(p, groove.isValid() && groove.height() > 0 ? groove : rect());
		}
	}

	bool eventFilter(QObject *, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::Resize:
			resize(m_bar->size());
			break;
		case QEvent::MouseMove: {
			auto *move = static_cast<QMouseEvent *>(event);
			if (hover && move->buttons() == Qt::NoButton) {
				hover(move->position().toPoint(), move->globalPosition().toPoint());
			}
			break;
		}
		case QEvent::Leave:
			QToolTip::hideText();
			break;
		default:
			break;
		}
		return false;
	}

private:
	CodeEditor *m_editor;
	QScrollBar *m_bar;
};

} // namespace

void CodeEditor::setupNavigation()
{
	auto *marks = new ScrollMarks(this, verticalScrollBar());
	marks->paint = [this](QPainter &p, const QRect &area) { paintScrollMarks(p, area); };
	marks->hover = [this](const QPoint &pos, const QPoint &global) { showScrollPreview(pos, global); };
	m_scrollMarks = marks;
	m_revisionBaseline = document()->revision();
	marks->show();
	connect(document(), &QTextDocument::contentsChanged, marks, qOverload<>(&QWidget::update));
}

void CodeEditor::paintScrollMarks(QPainter &p, const QRect &area)
{
	const int lines = qMax(1, blockCount());
	const Theme &t = RYTE_THEME.theme();
	const auto yFor = [&](int line) { return area.top() + int(double(line) / lines * area.height()); };
	// Find matches on the right half, problems on the left.
	QColor find = t.color("editorFindMatch");
	find.setAlpha(230);
	int last = -100;
	for (const QTextEdit::ExtraSelection &s : std::as_const(m_findSelections)) {
		const int y = yFor(s.cursor.blockNumber());
		if (y - last >= 2) {
			p.fillRect(QRect(area.right() - area.width() / 2, y, area.width() / 2, 2), find);
			last = y;
		}
	}
	for (const LspDiagnostic &d : std::as_const(m_diagnostics)) {
		if (d.severity > 2) {
			continue;
		}
		p.fillRect(QRect(area.left(), yFor(d.line), qMax(2, area.width() / 2), 2), d.severity == 1 ? t.color("error") : t.color("warning"));
	}
	// The cursor line.
	QColor cursor = t.color("editorText");
	cursor.setAlpha(140);
	p.fillRect(QRect(area.left(), yFor(textCursor().blockNumber()), area.width(), 1), cursor);
}

// Hovering the scroll bar shows the code at that height, without scrolling.
void CodeEditor::showScrollPreview(const QPoint &scrollbarPos, const QPoint &globalPos)
{
	if (!Settings::boolValue("editor.scrollbarPreview") || blockCount() < 2) {
		return;
	}
	const QScrollBar *bar = verticalScrollBar();
	const int line = qBound(0, int(double(scrollbarPos.y()) / qMax(1, bar->height()) * blockCount()), blockCount() - 1);
	QStringList rows;
	const int first = qMax(0, line - 3);
	for (QTextBlock b = document()->findBlockByNumber(first); b.isValid() && b.blockNumber() <= line + 4; b = b.next()) {
		QString text = b.text();
		text.replace(QLatin1Char('\t'), QStringLiteral("    "));
		if (text.size() > 80) {
			text = text.left(79) + QStringLiteral("…");
		}
		const QString number = QStringLiteral("%1").arg(b.blockNumber() + 1, 5);
		rows << (b.blockNumber() == line ? QStringLiteral("<b>%1  %2</b>") : QStringLiteral("%1  %2")).arg(number.toHtmlEscaped(), text.toHtmlEscaped());
	}
	QToolTip::showText(globalPos - QPoint(560, 0),
		QStringLiteral("<pre style='font-family:\"%1\",monospace; font-size:11px'>%2</pre>").arg(font().family(), rows.join(QLatin1Char('\n'))), this);
}

void CodeEditor::markSessionStart()
{
	m_revisionBaseline = document()->revision();
}

bool CodeEditor::isSessionEdited(const QTextBlock &block) const
{
	return m_revisionBaseline >= 0 && block.revision() > m_revisionBaseline;
}

void CodeEditor::goToWordOccurrence(int direction)
{
	QTextCursor range;
	const QString word = wordUnderCursor(&range);
	if (word.isEmpty()) {
		return;
	}
	const QRegularExpression re(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)));
	QTextDocument::FindFlags flags = QTextDocument::FindCaseSensitively;
	if (direction < 0) {
		flags |= QTextDocument::FindBackward;
	}
	QTextCursor from = textCursor();
	from.setPosition(direction < 0 ? range.selectionStart() : range.selectionEnd());
	QTextCursor found = document()->find(re, from, flags);
	if (found.isNull()) {
		QTextCursor wrap(document());
		if (direction < 0) {
			wrap.movePosition(QTextCursor::End);
		}
		found = document()->find(re, wrap, flags);
	}
	if (!found.isNull()) {
		setTextCursor(found);
		ensureCursorVisible();
	}
}

void CodeEditor::showProblemPeek(const LspDiagnostic &d)
{
	hideProblemPeek();
	const Theme &t = RYTE_THEME.theme();
	auto *box = new QLabel(viewport());
	box->setObjectName(QStringLiteral("ProblemPeek"));
	box->setWordWrap(true);
	box->setTextFormat(Qt::RichText);
	const QString kind = d.severity == 1 ? tr("Error") : d.severity == 2 ? tr("Warning") : tr("Info");
	QString html = QStringLiteral("%1: %2%3").arg(kind, d.message.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")),
		d.source.isEmpty() ? QString() : QStringLiteral("  (%1)").arg(d.source.toHtmlEscaped()));
	if (Settings::boolValue("problems.showSearchLink")) {
		html += QStringLiteral("&nbsp;&nbsp;<a href=\"search\">%1</a>").arg(tr("Search the web").toHtmlEscaped());
	}
	box->setText(html);
	box->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
	const QString message = d.message;
	connect(box, &QLabel::linkActivated, this, [this, message] { emit searchErrorRequested(message); });
	const QColor accent = d.severity == 1 ? t.color("error") : d.severity == 2 ? t.color("warning") : t.color("info");
	box->setStyleSheet(QStringLiteral("QLabel { background: %1; color: %2; border-left: 3px solid %3; border-radius: 4px; padding: 6px 10px; }")
						   .arg(t.color("elevated").name(), t.color("text").name(), accent.name()));
	const QTextBlock block = document()->findBlockByNumber(d.line);
	const QRectF r = blockBoundingGeometry(block).translated(contentOffset());
	box->setFixedWidth(qMax(200, viewport()->width() - 40));
	box->adjustSize();
	box->move(20, int(r.bottom()) + 2);
	box->show();
	m_problemPeek = box;
	// Leaves with the next edit, click or cursor move off the line (and with Escape).
	const int line = d.line;
	connect(this, &QPlainTextEdit::cursorPositionChanged, box, [this, line] {
		if (textCursor().blockNumber() != line) {
			hideProblemPeek();
		}
	});
	connect(document(), &QTextDocument::contentsChanged, box, [this] { hideProblemPeek(); });
	connect(verticalScrollBar(), &QScrollBar::valueChanged, box, [this, line] {
		if (m_problemPeek) {
			const QRectF rr = blockBoundingGeometry(document()->findBlockByNumber(line)).translated(contentOffset());
			m_problemPeek->move(20, int(rr.bottom()) + 2);
		}
	});
}

void CodeEditor::hideProblemPeek()
{
	if (m_problemPeek) {
		m_problemPeek->hide();
		m_problemPeek->deleteLater();
	}
	m_problemPeek = nullptr;
}

// Where the block a sticky-scroll header opens ends: the matching closing bracket, or the last
// line indented deeper (Python, YAML).
int CodeEditor::stickyBlockEnd(const QTextBlock &header) const
{
	const QString text = header.text();
	const int open = int(text.lastIndexOf(QLatin1Char('{')));
	if (open >= 0) {
		int depth = 0;
		for (QTextBlock b = header; b.isValid(); b = b.next()) {
			const QString t = b.text();
			for (int i = b == header ? open : 0; i < t.size(); ++i) {
				if (t[i] == QLatin1Char('{')) {
					++depth;
				} else if (t[i] == QLatin1Char('}') && --depth == 0) {
					return b.position() + i;
				}
			}
		}
	}
	const int indent = int(lineIndent(header).size());
	QTextBlock last = header;
	for (QTextBlock b = header.next(); b.isValid(); b = b.next()) {
		if (b.text().trimmed().isEmpty()) {
			continue;
		}
		if (int(lineIndent(b).size()) <= indent) {
			break;
		}
		last = b;
	}
	return last.position() + last.length() - 1;
}
