#include "terminal/TerminalView.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QCheckBox>
#include <QMessageBox>
#include <QPushButton>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBoundaryFinder>

#include <cmath>

namespace {

// VS Code's default terminal colors.
const char *const kDarkPalette[16] = { "#000000", "#cd3131", "#0dbc79", "#e5e510", "#2472c8", "#bc3fbc", "#11a8cd", "#e5e5e5",
	"#666666", "#f14c4c", "#23d18b", "#f5f543", "#3b8eea", "#d670d6", "#29b8db", "#e5e5e5" };
const char *const kLightPalette[16] = { "#000000", "#cd3131", "#00bc00", "#949800", "#0451a5", "#bc05bc", "#0598bc", "#555555",
	"#666666", "#cd3131", "#14ce14", "#b5ba00", "#0451a5", "#bc05bc", "#0598bc", "#a5a5a5" };

#ifdef Q_OS_MACOS
constexpr Qt::KeyboardModifier kCtrl = Qt::MetaModifier;    // the physical Control key
constexpr Qt::KeyboardModifier kCommand = Qt::ControlModifier; // ⌘
#else
constexpr Qt::KeyboardModifier kCtrl = Qt::ControlModifier;
constexpr Qt::KeyboardModifier kCommand = Qt::NoModifier;
#endif

bool isWordChar(QChar c)
{
	return c.isLetterOrNumber() || QStringLiteral("_-.~/\\:@+%#").contains(c);
}

} // namespace

TerminalView::TerminalView(QWidget *parent)
	: QAbstractScrollArea(parent)
	, m_screen(80, 24)
{
	setFrameShape(QFrame::NoFrame);
	// Cells draw only their own colors; the panel shows through instead of the palette's input gray.
	viewport()->setAutoFillBackground(false);
	setStyleSheet(QStringLiteral("QAbstractScrollArea { background: transparent; }"));
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_InputMethodEnabled);
	setAttribute(Qt::WA_KeyCompression, false);
	viewport()->setCursor(Qt::IBeamCursor);
	viewport()->setMouseTracking(true);
	setAcceptDrops(true);
	viewport()->setAcceptDrops(true);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

	m_repaint.setSingleShot(true);
	m_repaint.setInterval(8);
	connect(&m_repaint, &QTimer::timeout, viewport(), qOverload<>(&QWidget::update));

	m_screen.onReply = [this](const QByteArray &bytes) { emit input(bytes); };
	m_screen.onTitleChanged = [this] { emit titleChanged(m_screen.title()); };
	m_screen.onWorkingDirectory = [this](const QString &dir) {
		m_cwd = dir;
		emit workingDirectoryChanged(dir);
	};
	m_screen.onShellMark = [this](char kind, const QString &data) {
		const qint64 here = m_screen.droppedLines() + m_screen.scrollbackSize() + m_screen.cursorY();
		switch (kind) {
		case 'A':
			// A prompt right after an unfinished one (Ctrl+C at the prompt) replaces it.
			if (!m_marks.isEmpty() && m_marks.last().output < 0) {
				m_marks.last().prompt = here;
				m_marks.last().command.clear();
			} else {
				m_marks << CommandMark { here };
			}
			while (m_marks.size() > 1000) {
				m_marks.removeFirst();
			}
			break;
		case 'E':
			if (!m_marks.isEmpty()) {
				m_marks.last().command = data;
			}
			break;
		case 'C':
			if (m_marks.isEmpty()) {
				m_marks << CommandMark { here };
			}
			m_marks.last().output = here;
			m_commandTimer.start();
			break;
		case 'D':
			if (!m_marks.isEmpty() && m_marks.last().output >= 0 && m_marks.last().end < 0) {
				m_marks.last().end = here;
				m_marks.last().exitCode = data.toInt();
				m_marks.last().ms = m_commandTimer.isValid() ? m_commandTimer.elapsed() : -1;
			}
			break;
		default:
			break;
		}
		emit commandMarksChanged();
		emit shellMark(kind, data);
	};
	m_screen.onBell = [this] {
		if (Settings::boolValue("terminal.integrated.enableBell")) {
			QApplication::beep();
		}
	};
	m_screen.onColorQuery = [this](int which) {
		const QColor c = which == 10 ? m_fg : (m_bg.alpha() == 0 ? RYTE_THEME.theme().color("editorBackground") : m_bg);
		return QStringLiteral("rgb:%1/%2/%3").arg(c.red() * 257, 4, 16, QLatin1Char('0')).arg(c.green() * 257, 4, 16, QLatin1Char('0')).arg(c.blue() * 257, 4, 16, QLatin1Char('0'));
	};
	m_screen.onLinesScrolledOff = [this](int count) {
		// Keep the text the user is reading in place while output arrives.
		if (!m_follow) {
			verticalScrollBar()->setMaximum(m_screen.scrollbackSize());
			verticalScrollBar()->setValue(verticalScrollBar()->value() + count);
		}
	};
	m_screen.setScrollbackLimit(Settings::intValue("terminal.integrated.scrollback"));
	m_flashTimer.setSingleShot(true);
	m_flashTimer.setInterval(1600);
	connect(&m_flashTimer, &QTimer::timeout, this, [this] {
		m_flashLine = -1;
		viewport()->update();
	});
	applyTheme();
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &TerminalView::applyTheme);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("terminal.integrated.")) || key.startsWith(QLatin1String("editor.font")) || key == QLatin1String("editor.hangulFontFamily")) {
			m_screen.setScrollbackLimit(Settings::intValue("terminal.integrated.scrollback"));
			applyTheme();
		}
	});
}

void TerminalView::applyTheme()
{
	const Theme &t = RYTE_THEME.theme();
	m_font = RYTE_THEME.editorFont();
	const QString family = Settings::stringValue("terminal.integrated.fontFamily");
	if (!family.isEmpty()) {
		QStringList families = m_font.families();
		families.prepend(family);
		m_font.setFamilies(families);
	}
	const int size = Settings::intValue("terminal.integrated.fontSize");
	m_font.setPixelSize(size > 0 ? size : qMax(10, t.editorFontSize - 1));
	m_font.setKerning(false);
	m_font.setStyleHint(QFont::Monospace);
	m_font.setFeature(QFont::Tag("liga"), 0);
	m_font.setFeature(QFont::Tag("calt"), 0);
	m_boldFont = m_font;
	m_boldFont.setBold(true);
	const QFontMetricsF fm(m_font);
	m_cellWidth = qMax(1.0, fm.horizontalAdvance(QLatin1Char('W')));
	const double lineHeight = qBound(0.8, Settings::doubleValue("terminal.integrated.lineHeight"), 3.0);
	m_cellHeight = qMax(4, int(std::ceil(fm.height() * lineHeight)));
	m_ascent = int(std::round(fm.ascent() + (m_cellHeight - fm.height()) / 2.0));

	const bool light = !t.dark;
	for (int i = 0; i < 16; ++i) {
		m_palette[i] = QColor(QLatin1String(light ? kLightPalette[i] : kDarkPalette[i]));
	}
	m_fg = t.color("editorText");
	m_bg = Qt::transparent;
	m_cursorColor = t.color("editorCursor").isValid() ? t.color("editorCursor") : m_fg;
	m_selectionColor = t.color("editorSelection");
	m_boldBright = Settings::boolValue("terminal.integrated.drawBoldTextInBrightColors");
	m_cursorStyle = Settings::stringValue("terminal.integrated.cursorStyle");
	updateSize();
	viewport()->update();
}

QColor TerminalView::color(quint32 c, bool foreground, bool bold) const
{
	if (c == VtAttr::kDefault) {
		return foreground ? m_fg : m_bg;
	}
	if (c & VtAttr::kRgbFlag && c != VtAttr::kDefault && c > 255) {
		return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
	}
	if (c < 16) {
		const int index = (bold && foreground && m_boldBright && c < 8) ? int(c) + 8 : int(c);
		return m_palette[index];
	}
	if (c < 232) {
		const int v = int(c) - 16;
		static const int steps[6] = { 0, 95, 135, 175, 215, 255 };
		return QColor(steps[(v / 36) % 6], steps[(v / 6) % 6], steps[v % 6]);
	}
	const int gray = 8 + (int(c) - 232) * 10;
	return QColor(gray, gray, gray);
}

void TerminalView::updateSize()
{
	const int cols = qMax(2, int(viewport()->width() / m_cellWidth));
	const int rows = qMax(1, viewport()->height() / m_cellHeight);
	if (cols != m_screen.columns() || rows != m_screen.rows()) {
		m_screen.resize(cols, rows);
		emit sizeChanged(cols, rows);
	}
	updateScrollBar(m_follow);
}

void TerminalView::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	updateSize();
}

int TerminalView::firstVisibleLine() const
{
	return verticalScrollBar()->value();
}

void TerminalView::updateScrollBar(bool follow)
{
	QScrollBar *bar = verticalScrollBar();
	const QSignalBlocker block(bar);
	bar->setRange(0, m_screen.scrollbackSize());
	bar->setPageStep(m_screen.rows());
	bar->setSingleStep(1);
	if (follow) {
		bar->setValue(bar->maximum());
	}
}

void TerminalView::scrollContentsBy(int, int)
{
	m_follow = verticalScrollBar()->value() >= verticalScrollBar()->maximum();
	viewport()->update();
	emit commandMarksChanged();
}

void TerminalView::scheduleUpdate()
{
	if (!m_repaint.isActive()) {
		m_repaint.start();
	}
}

void TerminalView::feed(const QByteArray &data)
{
	m_screen.feed(data);
	updateScrollBar(m_follow);
	scheduleUpdate();
}

void TerminalView::clearAll()
{
	m_marks.clear();
	emit commandMarksChanged();
	m_screen.clearScrollback();
	// Keep the cursor line (usually the prompt) at the top, like VS Code's Clear.
	m_screen.feed(QByteArrayLiteral("\x1b[H\x1b[2J"));
	m_selStart = m_selEnd = Pos();
	m_follow = true;
	updateScrollBar(true);
	viewport()->update();
}

void TerminalView::clearScrollback()
{
	m_screen.clearScrollback();
	updateScrollBar(true);
	viewport()->update();
}

void TerminalView::scrollToBottom()
{
	m_follow = true;
	updateScrollBar(true);
	viewport()->update();
}

void TerminalView::setReadOnlyMessage(const QString &message)
{
	m_endMessage = message;
	viewport()->update();
}

QString TerminalView::allText() const
{
	const int last = m_screen.lineCount() - 1;
	return m_screen.text(0, 0, last, m_screen.columns());
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void TerminalView::paintEvent(QPaintEvent *)
{
	QPainter p(viewport());
	p.setRenderHint(QPainter::TextAntialiasing);
	const int first = firstVisibleLine();
	const int cols = m_screen.columns();
	Pos selA = m_selStart, selB = m_selEnd;
	if (selB < selA) {
		std::swap(selA, selB);
	}
	const bool hasSel = selA != selB;
	const int cursorLine = m_screen.scrollbackSize() + m_screen.cursorY();

	for (int row = 0; row < m_screen.rows(); ++row) {
		const int lineIndex = first + row;
		if (lineIndex >= m_screen.lineCount()) {
			break;
		}
		const VtLine &line = m_screen.line(lineIndex);
		const int y = row * m_cellHeight;
		if (lineIndex == m_flashLine) {
			QColor flash = RYTE_THEME.theme().color("accent");
			flash.setAlpha(60);
			p.fillRect(QRectF(0, y, viewport()->width(), m_cellHeight), flash);
		}
		// Backgrounds and selection.
		for (int x = 0; x < cols && x < line.cells.size(); ++x) {
			const VtCell &cell = line.cells.at(x);
			const bool inverse = cell.attr.flags & VtAttr::Inverse;
			QColor bg = color(inverse ? cell.attr.fg : cell.attr.bg, inverse, false);
			if (inverse && cell.attr.fg == VtAttr::kDefault) {
				bg = m_fg;
			}
			bool selected = false;
			if (hasSel) {
				const Pos here { lineIndex, x };
				if (m_blockSelection) {
					selected = lineIndex >= selA.line && lineIndex <= selB.line && x >= qMin(selA.col, selB.col) && x < qMax(selA.col, selB.col);
				} else {
					selected = !(here < selA) && here < selB;
				}
			}
			const qreal left = x * m_cellWidth;
			const qreal width = (cell.width == 2 ? 2 : 1) * m_cellWidth;
			if (bg.alpha() > 0 && cell.width != 0) {
				p.fillRect(QRectF(left, y, width, m_cellHeight), bg);
			}
			if (selected && cell.width != 0) {
				p.fillRect(QRectF(left, y, width, m_cellHeight), m_selectionColor);
			}
		}
		// Find in the terminal: every match, the current one stronger.
		for (int i = 0; i < m_matches.size(); ++i) {
			const SearchMatch &m = m_matches.at(i);
			if (m.line != lineIndex) {
				continue;
			}
			QColor mark = RYTE_THEME.theme().color("editorFindMatch");
			if (i != m_searchCurrent) {
				mark.setAlphaF(mark.alphaF() * 0.45);
			}
			p.fillRect(QRectF(m.start * m_cellWidth, y, (m.end - m.start) * m_cellWidth, m_cellHeight), mark);
		}
		// Text: runs of ASCII with the same attributes, other characters one by one on the grid.
		int x = 0;
		while (x < cols && x < line.cells.size()) {
			const VtCell &cell = line.cells.at(x);
			if (cell.width == 0 || (cell.ch == U' ' && cell.combining.isEmpty() && !(cell.attr.flags & (VtAttr::Underline | VtAttr::Strike | VtAttr::Overline)))) {
				++x;
				continue;
			}
			const VtAttr attr = cell.attr;
			QString text;
			int end = x;
			if (cell.ch < 0x80 && cell.combining.isEmpty()) {
				while (end < cols && end < line.cells.size()) {
					const VtCell &c = line.cells.at(end);
					if (c.attr != attr || c.ch >= 0x80 || c.width != 1 || !c.combining.isEmpty()) {
						break;
					}
					text += QChar(char16_t(c.ch));
					++end;
				}
			} else {
				text = QString::fromUcs4(&cell.ch, 1) + cell.combining;
				end = x + qMax(1, int(cell.width));
			}
			const bool bold = attr.flags & VtAttr::Bold;
			const bool inverse = attr.flags & VtAttr::Inverse;
			QColor fg = color(inverse ? attr.bg : attr.fg, !inverse, bold);
			if (inverse && attr.bg == VtAttr::kDefault) {
				fg = RYTE_THEME.theme().color("editorBackground");
			}
			if (attr.flags & VtAttr::Dim) {
				fg.setAlphaF(fg.alphaF() * 0.6);
			}
			if (attr.flags & VtAttr::Hidden) {
				fg = Qt::transparent;
			}
			QFont font = bold ? m_boldFont : m_font;
			font.setItalic(attr.flags & VtAttr::Italic);
			font.setUnderline(attr.flags & VtAttr::Underline);
			font.setStrikeOut(attr.flags & VtAttr::Strike);
			font.setOverline(attr.flags & VtAttr::Overline);
			p.setFont(font);
			p.setPen(fg);
			const qreal left = x * m_cellWidth;
			if (end - x > 1 && cell.width == 1) {
				p.drawText(QPointF(left, y + m_ascent), text);
			} else {
				// Center a single (possibly wide) character in its cells.
				const qreal cellsWidth = (end - x) * m_cellWidth;
				const qreal advance = QFontMetricsF(font).horizontalAdvance(text);
				p.drawText(QPointF(left + qMax(0.0, (cellsWidth - advance) / 2), y + m_ascent), text);
			}
			x = end;
		}
		// Hovered link.
		if (m_hoverLink.line == lineIndex) {
			p.setPen(m_fg);
			const qreal lx = m_hoverLink.start * m_cellWidth;
			p.drawLine(QPointF(lx, y + m_cellHeight - 1.5), QPointF(m_hoverLink.end * m_cellWidth, y + m_cellHeight - 1.5));
		}
		// Cursor and IME pre-edit.
		if (lineIndex == cursorLine && m_attached && m_screen.cursorVisible() && m_endMessage.isEmpty()) {
			const int cx = m_screen.cursorX();
			const qreal left = cx * m_cellWidth;
			if (!m_preedit.isEmpty()) {
				// Laid out on the cell grid like committed text (Hangul takes two cells), so the
				// syllable does not jump when it is committed.
				p.setFont(m_font);
				const QFontMetricsF fm(m_font);
				qreal x = left;
				QList<QPair<qreal, QString>> glyphs;
				for (const char32_t c : m_preedit.toUcs4()) {
					const QString text = QString::fromUcs4(&c, 1);
					const qreal cells = qMax(1, VtScreen::charWidth(c)) * m_cellWidth;
					glyphs << qMakePair(x + qMax(0.0, (cells - fm.horizontalAdvance(text)) / 2), text);
					x += cells;
				}
				p.fillRect(QRectF(left, y, x - left, m_cellHeight), m_bg);
				p.setPen(m_fg);
				for (const auto &g : glyphs) {
					p.drawText(QPointF(g.first, y + m_ascent), g.second);
				}
				p.drawLine(QPointF(left, y + m_cellHeight - 1), QPointF(x, y + m_cellHeight - 1));
			} else {
				const VtCell &under = cx < line.cells.size() ? line.cells.at(cx) : VtCell();
				const qreal w = (under.width == 2 ? 2 : 1) * m_cellWidth;
				const int shape = m_screen.cursorShape();
				QString style = m_cursorStyle;
				if (shape == 3 || shape == 4) {
					style = QStringLiteral("underline");
				} else if (shape == 5 || shape == 6) {
					style = QStringLiteral("line");
				} else if (shape == 1 || shape == 2) {
					style = QStringLiteral("block");
				}
				if (!hasFocus()) {
					p.setPen(QPen(m_cursorColor, 1));
					p.setBrush(Qt::NoBrush);
					p.drawRect(QRectF(left + 0.5, y + 0.5, w - 1, m_cellHeight - 1));
				} else if (style == QLatin1String("line")) {
					p.fillRect(QRectF(left, y, 2, m_cellHeight), m_cursorColor);
				} else if (style == QLatin1String("underline")) {
					p.fillRect(QRectF(left, y + m_cellHeight - 2, w, 2), m_cursorColor);
				} else {
					p.fillRect(QRectF(left, y, w, m_cellHeight), m_cursorColor);
					if (under.ch != U' ' && under.width != 0) {
						p.setFont((under.attr.flags & VtAttr::Bold) ? m_boldFont : m_font);
						p.setPen(RYTE_THEME.theme().color("editorBackground"));
						const QString ch = QString::fromUcs4(&under.ch, 1) + under.combining;
						const qreal advance = QFontMetricsF(p.font()).horizontalAdvance(ch);
						p.drawText(QPointF(left + qMax(0.0, (w - advance) / 2), y + m_ascent), ch);
					}
				}
			}
		}
	}
	// How long each finished command took, at the right end of its prompt line.
	if (Settings::boolValue("terminal.integrated.showCommandDuration")) {
		QFont small = m_font;
		small.setPixelSize(qMax(8, m_font.pixelSize() - 2));
		p.setFont(small);
		QColor muted = RYTE_THEME.theme().color("textMuted");
		for (const auto &[y, index] : visibleCommandRows()) {
			const CommandMark &m = m_marks.at(index);
			if (m.ms < 0) {
				continue;
			}
			const int lineIndex = lineOf(m.prompt);
			const VtLine &line = m_screen.line(lineIndex);
			// Only where the end of the line is empty (no right prompt there).
			bool free = true;
			for (int x = qMax(0, cols - 12); x < cols && x < line.cells.size(); ++x) {
				if (line.cells.at(x).ch != U' ') {
					free = false;
					break;
				}
			}
			if (!free) {
				continue;
			}
			const qint64 ms = m.ms;
			const QString text = ms < 1000 ? QStringLiteral("%1 ms").arg(ms)
				: ms < 60000             ? QStringLiteral("%1 s").arg(ms / 1000.0, 0, 'f', 1)
										 : QStringLiteral("%1m %2s").arg(ms / 60000).arg((ms / 1000) % 60);
			muted.setAlpha(m.exitCode == 0 ? 150 : 220);
			p.setPen(m.exitCode == 0 ? muted : RYTE_THEME.theme().color("error"));
			const qreal w = QFontMetricsF(small).horizontalAdvance(text);
			p.drawText(QPointF(cols * m_cellWidth - w - 4, y + m_ascent), text);
		}
	}
	if (!m_endMessage.isEmpty()) {
		const int row = qMin(m_screen.rows() - 1, cursorLine - first + 1);
		if (row >= 0) {
			QFont f = m_font;
			f.setItalic(true);
			p.setFont(f);
			p.setPen(RYTE_THEME.theme().color("textMuted"));
			p.drawText(QPointF(4, row * m_cellHeight + m_ascent), m_endMessage);
		}
	}
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

bool TerminalView::wantsKey(QKeyEvent *event) const
{
	if (Settings::boolValue("terminal.integrated.sendKeybindingsToShell")) {
		return true;
	}
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	const int key = event->key();
#ifdef Q_OS_MACOS
	if (mods & kCommand) {
		// ⌘C / ⌘V / ⌘K / ⌘A are handled here; other ⌘ shortcuts stay the app's.
		if ((key == Qt::Key_Equal || key == Qt::Key_Plus || key == Qt::Key_Minus) && !(mods & Qt::AltModifier)) {
			return Settings::boolValue("terminal.integrated.zoomWithKeys"); // the terminal's font, not the whole window
		}
		return !(mods & (Qt::ShiftModifier | Qt::AltModifier)) && (key == Qt::Key_C || key == Qt::Key_V || key == Qt::Key_K || key == Qt::Key_A);
	}
#endif
	if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
		return m_screen.altScreen(); // full-screen programs use F keys; otherwise they run commands
	}
	if (!(mods & kCtrl)) {
		return true;
	}
	// Ctrl+key: the shell gets it unless it is one of the workbench keys.
	const bool shift = mods & Qt::ShiftModifier;
	if (shift && (key == Qt::Key_C || key == Qt::Key_V)) {
		return true; // copy / paste
	}
#ifdef Q_OS_MACOS
	Q_UNUSED(shift);
	return true; // ⌃ combinations are never app shortcuts on macOS
#else
	static const QList<int> workbench = { Qt::Key_P, Qt::Key_QuoteLeft, Qt::Key_J, Qt::Key_B, Qt::Key_Tab, Qt::Key_Backtab, Qt::Key_PageUp, Qt::Key_PageDown,
		Qt::Key_Comma, Qt::Key_Backslash, Qt::Key_N, Qt::Key_O, Qt::Key_Q, Qt::Key_Plus, Qt::Key_Equal, Qt::Key_Minus };
	if (shift) {
		return !(key == Qt::Key_P || key == Qt::Key_QuoteLeft || key == Qt::Key_AsciiTilde || key == Qt::Key_5 || key == Qt::Key_Percent || key == Qt::Key_N
			|| key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_E || key == Qt::Key_F || key == Qt::Key_G || key == Qt::Key_X || key == Qt::Key_D
			|| key == Qt::Key_B || key == Qt::Key_H || key == Qt::Key_T);
	}
	return !workbench.contains(key);
#endif
}

QByteArray TerminalView::keyBytes(QKeyEvent *event) const
{
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	const bool ctrl = mods & kCtrl;
	const bool shift = mods & Qt::ShiftModifier;
	bool alt = mods & Qt::AltModifier;
#ifdef Q_OS_MACOS
	const bool optionIsMeta = Settings::boolValue("terminal.integrated.macOptionIsMeta");
	if (!optionIsMeta) {
		alt = false; // ⌥ types special characters
	}
#endif
	const int modParam = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
	const bool app = m_screen.appCursorKeys();
	auto csi = [&](const char *plain, char final) -> QByteArray {
		if (modParam > 1) {
			return QStringLiteral("\x1b[1;%1%2").arg(modParam).arg(QLatin1Char(final)).toLatin1();
		}
		return app ? QByteArray("\x1bO") + final : QByteArray(plain);
	};
	auto tilde = [&](int code) -> QByteArray {
		if (modParam > 1) {
			return QStringLiteral("\x1b[%1;%2~").arg(code).arg(modParam).toLatin1();
		}
		return QStringLiteral("\x1b[%1~").arg(code).toLatin1();
	};
	switch (event->key()) {
	case Qt::Key_Up:
		return csi("\x1b[A", 'A');
	case Qt::Key_Down:
		return csi("\x1b[B", 'B');
	case Qt::Key_Right:
		return csi("\x1b[C", 'C');
	case Qt::Key_Left:
		return csi("\x1b[D", 'D');
	case Qt::Key_Home:
		return csi("\x1b[H", 'H');
	case Qt::Key_End:
		return csi("\x1b[F", 'F');
	case Qt::Key_Insert:
		return tilde(2);
	case Qt::Key_Delete:
		return tilde(3);
	case Qt::Key_PageUp:
		return tilde(5);
	case Qt::Key_PageDown:
		return tilde(6);
	case Qt::Key_F1:
	case Qt::Key_F2:
	case Qt::Key_F3:
	case Qt::Key_F4: {
		const char final = char('P' + (event->key() - Qt::Key_F1));
		return modParam > 1 ? QStringLiteral("\x1b[1;%1%2").arg(modParam).arg(QLatin1Char(final)).toLatin1() : QByteArray("\x1bO") + final;
	}
	case Qt::Key_F5:
		return tilde(15);
	case Qt::Key_F6:
		return tilde(17);
	case Qt::Key_F7:
		return tilde(18);
	case Qt::Key_F8:
		return tilde(19);
	case Qt::Key_F9:
		return tilde(20);
	case Qt::Key_F10:
		return tilde(21);
	case Qt::Key_F11:
		return tilde(23);
	case Qt::Key_F12:
		return tilde(24);
	case Qt::Key_Return:
	case Qt::Key_Enter:
		return alt ? QByteArrayLiteral("\x1b\r") : QByteArrayLiteral("\r");
	case Qt::Key_Backspace:
		if (ctrl) {
			return QByteArrayLiteral("\x08");
		}
		return alt ? QByteArrayLiteral("\x1b\x7f") : QByteArrayLiteral("\x7f");
	case Qt::Key_Tab:
		return QByteArrayLiteral("\t");
	case Qt::Key_Backtab:
		return QByteArrayLiteral("\x1b[Z");
	case Qt::Key_Escape:
		return QByteArrayLiteral("\x1b");
	default:
		break;
	}
	if (ctrl) {
		const int key = event->key();
		char c = 0;
		if (key >= Qt::Key_A && key <= Qt::Key_Z) {
			c = char(key - Qt::Key_A + 1);
		} else if (key == Qt::Key_Space || key == Qt::Key_At || key == Qt::Key_2) {
			c = 0;
			return QByteArray(1, '\0');
		} else if (key == Qt::Key_BracketLeft || key == Qt::Key_3) {
			c = 0x1b;
		} else if (key == Qt::Key_Backslash || key == Qt::Key_4) {
			c = 0x1c;
		} else if (key == Qt::Key_BracketRight || key == Qt::Key_5) {
			c = 0x1d;
		} else if (key == Qt::Key_AsciiCircum || key == Qt::Key_6) {
			c = 0x1e;
		} else if (key == Qt::Key_Underscore || key == Qt::Key_Minus || key == Qt::Key_Slash || key == Qt::Key_7) {
			c = 0x1f;
		} else if (key == Qt::Key_8 || key == Qt::Key_Question) {
			c = 0x7f;
		}
		if (c) {
			return alt ? QByteArray("\x1b") + c : QByteArray(1, c);
		}
	}
	const QString text = event->text();
	if (text.isEmpty()) {
		return {};
	}
	const QByteArray utf8 = text.toUtf8();
	return alt ? QByteArray("\x1b") + utf8 : utf8;
}

bool TerminalView::event(QEvent *e)
{
	if (e->type() == QEvent::ShortcutOverride) {
		auto *key = static_cast<QKeyEvent *>(e);
		if (wantsKey(key)) {
			e->accept();
			return true;
		}
	}
	// Tab must reach keyPressEvent instead of moving the focus.
	if (e->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(e);
		if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
			keyPressEvent(key);
			return true;
		}
	}
	return QAbstractScrollArea::event(e);
}

void TerminalView::keyPressEvent(QKeyEvent *event)
{
	const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
	const int key = event->key();
#ifdef Q_OS_MACOS
	// ⌘⌫ / ⌘⌦ / ⌘← / ⌘→ and ⌥⌫ edit the shell's line, like VS Code's terminal: ^U, ^K, ^A, ^E, ^W.
	{
		const bool optionIsMeta = Settings::boolValue("terminal.integrated.macOptionIsMeta");
		QByteArray line;
		if ((mods & ~Qt::ShiftModifier) == kCommand) {
			line = key == Qt::Key_Backspace ? "\x15" : key == Qt::Key_Delete ? "\x0b" : key == Qt::Key_Left ? "\x01" : key == Qt::Key_Right ? "\x05" : "";
		} else if (mods == Qt::AltModifier && !optionIsMeta && key == Qt::Key_Backspace) {
			line = "\x17";
		}
		if (!line.isEmpty() && m_attached) {
			scrollToBottom();
			emit input(line);
			return;
		}
	}
	if (mods & kCommand) {
		if (key == Qt::Key_C) {
			copySelection();
		} else if (key == Qt::Key_V) {
			paste(QApplication::clipboard()->text());
		} else if (key == Qt::Key_K) {
			clearAll();
		} else if (key == Qt::Key_A) {
			selectAll();
		} else if ((key == Qt::Key_Equal || key == Qt::Key_Plus || key == Qt::Key_Minus) && Settings::boolValue("terminal.integrated.zoomWithKeys")) {
			zoom(key == Qt::Key_Minus ? -1 : 1);
		}
		return;
	}
#endif
	if ((mods & kCtrl) && (mods & Qt::ShiftModifier) && key == Qt::Key_C) {
		copySelection();
		return;
	}
	if ((mods & kCtrl) && (mods & Qt::ShiftModifier) && key == Qt::Key_V) {
		paste(QApplication::clipboard()->text());
		return;
	}
#ifdef Q_OS_WIN
	// Windows Terminal style: Ctrl+C copies when there is a selection, Ctrl+V pastes.
	if (mods == Qt::ControlModifier && key == Qt::Key_C && hasSelection()) {
		copySelection();
		m_selStart = m_selEnd = Pos();
		viewport()->update();
		return;
	}
	if (mods == Qt::ControlModifier && key == Qt::Key_V) {
		paste(QApplication::clipboard()->text());
		return;
	}
#endif
	if ((mods & Qt::ShiftModifier) && (key == Qt::Key_PageUp || key == Qt::Key_PageDown) && !m_screen.altScreen()) {
		QScrollBar *bar = verticalScrollBar();
		bar->setValue(bar->value() + (key == Qt::Key_PageUp ? -1 : 1) * qMax(1, m_screen.rows() - 1));
		return;
	}
	if (!m_attached) {
		emit keyPressedWhenIdle();
		return;
	}
	if ((key == Qt::Key_Return || key == Qt::Key_Enter) && mods == Qt::NoModifier && beforeEnter && !beforeEnter()) {
		return;
	}
	const QByteArray bytes = keyBytes(event);
	if (bytes.isEmpty() && !event->text().isEmpty()) {
		return;
	}
	if (!bytes.isEmpty()) {
		if (m_selStart != m_selEnd && !(mods & (Qt::ShiftModifier | kCtrl))) {
			m_selStart = m_selEnd = Pos();
		}
		if (Settings::boolValue("terminal.integrated.scrollOnInput")) {
			scrollToBottom();
		}
		emit input(bytes);
	}
}

void TerminalView::inputMethodEvent(QInputMethodEvent *event)
{
	if (!event->commitString().isEmpty() && m_attached) {
		emit input(event->commitString().toUtf8());
		scrollToBottom();
	}
	m_preedit = event->preeditString();
	viewport()->update();
	event->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
	const int row = m_screen.scrollbackSize() + m_screen.cursorY() - firstVisibleLine();
	const QRect cursor(int(m_screen.cursorX() * m_cellWidth), row * m_cellHeight, int(m_cellWidth), m_cellHeight);
	switch (query) {
	case Qt::ImCursorRectangle:
	case Qt::ImAnchorRectangle:
		return cursor;
	case Qt::ImFont:
		return m_font;
	case Qt::ImEnabled:
		return true;
	case Qt::ImCursorPosition:
	case Qt::ImAnchorPosition:
		return 0;
	case Qt::ImSurroundingText:
	case Qt::ImCurrentSelection:
		return QString();
	default:
		return QAbstractScrollArea::inputMethodQuery(query);
	}
}

void TerminalView::paste(const QString &text)
{
	if (text.isEmpty() || !m_attached) {
		return;
	}
	QString normalized = text;
	// Several lines run as several commands in most shells: ask first.
	const QString trimmed = text.trimmed();
	const qsizetype lines = trimmed.count(QLatin1Char('\n')) + 1;
	if (lines > 1 && Settings::boolValue("terminal.integrated.confirmMultilinePaste") && !m_screen.altScreen()) {
		QMessageBox box(QMessageBox::Question, tr("Paste Lines"), tr("Paste %n line(s) into the terminal?", nullptr, int(lines)), QMessageBox::NoButton, this);
		QString preview = trimmed.left(600);
		if (trimmed.size() > 600) {
			preview += QStringLiteral("\n…");
		}
		box.setInformativeText(tr("Each line may run as a command."));
		box.setDetailedText(preview);
		QPushButton *paste = box.addButton(tr("Paste"), QMessageBox::AcceptRole);
		QPushButton *oneLine = box.addButton(tr("Paste as One Line"), QMessageBox::ActionRole);
		box.addButton(QMessageBox::Cancel);
		QCheckBox dontAsk(tr("Don't ask again"));
		box.setCheckBox(&dontAsk);
		box.exec();
		if (dontAsk.isChecked() && box.clickedButton() != box.button(QMessageBox::Cancel)) {
			Settings::setValue(QStringLiteral("terminal.integrated.confirmMultilinePaste"), false);
		}
		if (box.clickedButton() == oneLine) {
			normalized = trimmed;
			normalized.replace(QLatin1String("\r\n"), QLatin1String(" ")).replace(QLatin1Char('\n'), QLatin1Char(' '));
		} else if (box.clickedButton() != paste) {
			return;
		}
		setFocus();
	}
	normalized.replace(QLatin1String("\r\n"), QLatin1String("\r")).replace(QLatin1Char('\n'), QLatin1Char('\r'));
	QByteArray bytes = normalized.toUtf8();
	if (m_screen.bracketedPaste()) {
		bytes.replace("\x1b[201~", "");
		bytes = QByteArrayLiteral("\x1b[200~") + bytes + QByteArrayLiteral("\x1b[201~");
	}
	scrollToBottom();
	emit input(bytes);
}

namespace {

QStringList droppedPaths(const QMimeData *data)
{
	QStringList paths;
	if (!data || !data->hasUrls()) {
		return paths;
	}
	for (const QUrl &url : data->urls()) {
		if (!url.isLocalFile()) {
			return {};
		}
		paths << QDir::toNativeSeparators(url.toLocalFile());
	}
	return paths;
}


} // namespace

void TerminalView::dragEnterEvent(QDragEnterEvent *event)
{
	if (!droppedPaths(event->mimeData()).isEmpty()) {
		event->setDropAction(Qt::CopyAction);
		event->accept();
	}
}

void TerminalView::dragMoveEvent(QDragMoveEvent *event)
{
	if (!droppedPaths(event->mimeData()).isEmpty()) {
		event->setDropAction(Qt::CopyAction);
		event->accept();
	}
}

void TerminalView::dropEvent(QDropEvent *event)
{
	const QStringList paths = droppedPaths(event->mimeData());
	if (paths.isEmpty()) {
		return;
	}
	event->setDropAction(Qt::CopyAction);
	event->accept();
	QStringList quoted;
	for (const QString &path : paths) {
		quoted << quotePath(path);
	}
	if (!m_attached) {
		emit keyPressedWhenIdle(); // start a shell to type into
	}
	paste(quoted.join(QLatin1Char(' ')) + QLatin1Char(' '));
	setFocus();
}

// ---------------------------------------------------------------------------
// Mouse, selection and links
// ---------------------------------------------------------------------------

TerminalView::Pos TerminalView::posAt(const QPoint &p) const
{
	Pos pos;
	pos.line = qBound(0, firstVisibleLine() + p.y() / m_cellHeight, qMax(0, m_screen.lineCount() - 1));
	pos.col = qBound(0, int(std::round(p.x() / m_cellWidth)), m_screen.columns());
	return pos;
}

QString TerminalView::selectedText() const
{
	Pos a = m_selStart, b = m_selEnd;
	if (b < a) {
		std::swap(a, b);
	}
	if (a == b) {
		return {};
	}
	if (m_blockSelection) {
		QStringList lines;
		for (int l = a.line; l <= b.line; ++l) {
			QString t = m_screen.line(l).text(qMin(a.col, b.col), qMax(a.col, b.col));
			while (t.endsWith(QLatin1Char(' '))) {
				t.chop(1);
			}
			lines << t;
		}
		return lines.join(QLatin1Char('\n'));
	}
	return m_screen.text(a.line, a.col, b.line, b.col);
}

void TerminalView::copySelection()
{
	const QString text = selectedText();
	if (!text.isEmpty()) {
		QApplication::clipboard()->setText(text);
	}
}

void TerminalView::selectAll()
{
	m_selStart = Pos { 0, 0 };
	m_selEnd = Pos { m_screen.lineCount() - 1, m_screen.columns() };
	m_blockSelection = false;
	viewport()->update();
}

void TerminalView::selectWordAt(const Pos &p)
{
	const VtLine &line = m_screen.line(p.line);
	const QString text = line.text();
	// Map the column to a text index (wide characters take two columns).
	auto colToIndex = [&](int col) {
		int index = 0;
		for (int x = 0; x < col && x < line.cells.size(); ++x) {
			if (line.cells.at(x).width != 0) {
				index += QString::fromUcs4(&line.cells.at(x).ch, 1).size() + int(line.cells.at(x).combining.size());
			}
		}
		return index;
	};
	auto indexToCol = [&](int index) {
		int i = 0;
		for (int x = 0; x < line.cells.size(); ++x) {
			if (line.cells.at(x).width == 0) {
				continue;
			}
			if (i >= index) {
				return x;
			}
			i += QString::fromUcs4(&line.cells.at(x).ch, 1).size() + int(line.cells.at(x).combining.size());
		}
		return int(line.cells.size());
	};
	int start = colToIndex(qMin(p.col, int(line.cells.size()) - 1));
	if (start >= text.size() || !isWordChar(text.at(start))) {
		m_selStart = m_selEnd = p;
		return;
	}
	int end = start;
	while (start > 0 && isWordChar(text.at(start - 1))) {
		--start;
	}
	while (end < text.size() && isWordChar(text.at(end))) {
		++end;
	}
	m_selStart = Pos { p.line, indexToCol(start) };
	m_selEnd = Pos { p.line, indexToCol(end) };
}

bool TerminalView::sendMouse(QMouseEvent *event, int button, bool press, bool motion)
{
	if (m_screen.mouseMode() == VtScreen::MouseOff || (event->modifiers() & Qt::ShiftModifier) || !m_attached) {
		return false;
	}
	if (motion && m_screen.mouseMode() == VtScreen::MouseClick) {
		return true;
	}
	if (motion && m_screen.mouseMode() == VtScreen::MouseDrag && m_mouseButtonDown < 0) {
		return true;
	}
	const int col = qBound(0, int(event->position().x() / m_cellWidth), m_screen.columns() - 1) + 1;
	const int row = qBound(0, int(event->position().y() / m_cellHeight), m_screen.rows() - 1) + 1;
	int code = button;
	if (motion) {
		code += 32;
	}
	if (event->modifiers() & Qt::AltModifier) {
		code += 8;
	}
	if (event->modifiers() & kCtrl) {
		code += 16;
	}
	QByteArray bytes;
	if (m_screen.mouseSgr()) {
		bytes = QStringLiteral("\x1b[<%1;%2;%3%4").arg(code).arg(col).arg(row).arg(press ? QLatin1Char('M') : QLatin1Char('m')).toLatin1();
	} else {
		if (!press) {
			code = 3 + (code & ~3);
		}
		if (col > 223 || row > 223) {
			return true;
		}
		bytes = QByteArray("\x1b[M") + char(32 + code) + char(32 + col) + char(32 + row);
	}
	emit input(bytes);
	return true;
}

TerminalView::Link TerminalView::linkAt(const QPoint &point) const
{
	Link link;
	const Pos pos = posAt(point);
	const int col = qBound(0, int(point.x() / m_cellWidth), m_screen.columns() - 1);
	const VtLine &line = m_screen.line(pos.line);
	// Work on the text with one QChar per column so match offsets are columns.
	QString text;
	for (const VtCell &c : line.cells) {
		if (c.width == 0) {
			text += QLatin1Char(' ');
		} else if (c.ch > 0xFFFF) {
			text += QChar(0xFFFD);
		} else {
			text += QChar(char16_t(c.ch));
		}
	}
	static const QRegularExpression url(QStringLiteral("(https?|file)://[^\\s\"'<>`]+[^\\s\"'<>`.,;:)\\]]"));
	auto it = url.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (col >= m.capturedStart() && col < m.capturedEnd()) {
			link.line = pos.line;
			link.start = int(m.capturedStart());
			link.end = int(m.capturedEnd());
			link.target = m.captured();
			link.isUrl = true;
			return link;
		}
	}
	// path, path:line, path:line:col, path(line,col), "path", line N
	static const QRegularExpression path(QStringLiteral(
		"((?:[A-Za-z]:)?[\\w.~\\-/\\\\@+]*[\\w~\\-@+]\\.[A-Za-z0-9]+|(?:[A-Za-z]:)?(?:[\\w.~\\-@+]*[/\\\\])+[\\w.~\\-@+]+)(?::(\\d+)(?::(\\d+))?|\\((\\d+)(?:,\\s*(\\d+))?\\)|\", line (\\d+))?"));
	it = path.globalMatch(text);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		if (col < m.capturedStart() || col >= m.capturedEnd()) {
			continue;
		}
		QString file = m.captured(1);
		QString resolved = file;
		if (file.startsWith(QLatin1String("~/"))) {
			resolved = QDir::homePath() + file.mid(1);
		} else if (QFileInfo(file).isRelative()) {
			resolved = QDir(m_cwd.isEmpty() ? QDir::currentPath() : m_cwd).absoluteFilePath(file);
		}
		if (!QFileInfo::exists(resolved)) {
			continue;
		}
		link.line = pos.line;
		link.start = int(m.capturedStart());
		link.end = int(m.capturedEnd());
		link.target = QDir::cleanPath(resolved);
		const QString lineText = !m.captured(2).isEmpty() ? m.captured(2) : !m.captured(4).isEmpty() ? m.captured(4) : m.captured(6);
		const QString colText = !m.captured(3).isEmpty() ? m.captured(3) : m.captured(5);
		link.fileLine = lineText.toInt();
		link.fileColumn = colText.toInt();
		return link;
	}
	return link;
}

void TerminalView::mousePressEvent(QMouseEvent *event)
{
	setFocus(Qt::MouseFocusReason);
	const int button = event->button() == Qt::LeftButton ? 0 : event->button() == Qt::MiddleButton ? 1 : event->button() == Qt::RightButton ? 2 : -1;
	if (button >= 0 && sendMouse(event, button, true, false)) {
		m_mouseButtonDown = button;
		return;
	}
	if (event->button() == Qt::LeftButton) {
		const bool linkModifier = event->modifiers() & (kCommand != Qt::NoModifier ? kCommand : Qt::ControlModifier);
		if (linkModifier || Settings::boolValue("terminal.integrated.openLinksWithoutModifier")) {
			const Link link = linkAt(event->position().toPoint());
			if (link.line >= 0) {
				if (link.isUrl) {
					emit openUrlRequested(link.target);
				} else {
					emit openFileRequested(link.target, link.fileLine, link.fileColumn);
				}
				return;
			}
		}
		const Pos p = posAt(event->position().toPoint());
		if (m_lastClick.isValid() && m_lastClick.elapsed() < QApplication::doubleClickInterval() && m_clickCount >= 2) {
			// Triple click: the whole line.
			m_clickCount = 3;
			m_selStart = Pos { p.line, 0 };
			m_selEnd = Pos { p.line, m_screen.columns() };
			viewport()->update();
			return;
		}
		m_clickCount = 1;
		m_lastClick.restart();
		if (event->modifiers() & Qt::ShiftModifier && m_selStart != m_selEnd) {
			m_selEnd = p;
		} else {
			m_selStart = m_selEnd = p;
		}
		m_blockSelection = event->modifiers() & Qt::AltModifier;
		m_selecting = true;
		viewport()->update();
	} else if (event->button() == Qt::MiddleButton) {
		paste(QApplication::clipboard()->text(QClipboard::Selection).isEmpty() ? QApplication::clipboard()->text() : QApplication::clipboard()->text(QClipboard::Selection));
	} else if (event->button() == Qt::RightButton) {
		if (Settings::stringValue("terminal.integrated.rightClickBehavior") == QLatin1String("copyPaste")) {
			if (hasSelection()) {
				copySelection();
				m_selStart = m_selEnd = Pos();
				viewport()->update();
			} else {
				paste(QApplication::clipboard()->text());
			}
		} else {
			emit contextMenuRequested(event->globalPosition().toPoint());
		}
	}
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (m_screen.mouseMode() != VtScreen::MouseOff && !(event->modifiers() & Qt::ShiftModifier)) {
		mousePressEvent(event);
		return;
	}
	if (event->button() == Qt::LeftButton) {
		selectWordAt(posAt(QPoint(int(event->position().x() - m_cellWidth / 2), int(event->position().y()))));
		m_clickCount = 2;
		m_lastClick.restart();
		m_selecting = false;
		if (Settings::boolValue("terminal.integrated.copyOnSelection")) {
			copySelection();
		}
		viewport()->update();
	}
}

void TerminalView::mouseMoveEvent(QMouseEvent *event)
{
	if (m_mouseButtonDown >= 0 || (m_screen.mouseMode() == VtScreen::MouseAny && !(event->modifiers() & Qt::ShiftModifier))) {
		if (sendMouse(event, m_mouseButtonDown >= 0 ? m_mouseButtonDown : 3, true, true)) {
			return;
		}
	}
	if (m_selecting && (event->buttons() & Qt::LeftButton)) {
		m_selEnd = posAt(event->position().toPoint());
		// Auto-scroll while dragging past the edges.
		if (event->position().y() < 0) {
			verticalScrollBar()->setValue(verticalScrollBar()->value() - 1);
		} else if (event->position().y() > viewport()->height()) {
			verticalScrollBar()->setValue(verticalScrollBar()->value() + 1);
		}
		viewport()->update();
		return;
	}
	const bool modifier = event->modifiers() & (kCommand != Qt::NoModifier ? kCommand : Qt::ControlModifier);
	const Link link = (modifier || Settings::boolValue("terminal.integrated.openLinksWithoutModifier")) ? linkAt(event->position().toPoint()) : Link();
	if (link.line != m_hoverLink.line || link.start != m_hoverLink.start) {
		m_hoverLink = link;
		viewport()->setCursor(link.line >= 0 ? Qt::PointingHandCursor : Qt::IBeamCursor);
		viewport()->update();
	}
}

void TerminalView::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_mouseButtonDown >= 0) {
		sendMouse(event, m_mouseButtonDown, false, false);
		m_mouseButtonDown = -1;
		return;
	}
	if (event->button() == Qt::LeftButton && m_selecting) {
		m_selecting = false;
		if (m_selStart != m_selEnd && Settings::boolValue("terminal.integrated.copyOnSelection")) {
			copySelection();
		}
		viewport()->update();
	}
}

void TerminalView::wheelEvent(QWheelEvent *event)
{
	const int delta = event->angleDelta().y();
	if (delta == 0) {
		return;
	}
	if ((event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) && Settings::boolValue("terminal.integrated.mouseWheelZoom")) {
		m_zoomDelta += delta;
		if (qAbs(m_zoomDelta) >= 120) {
			zoom(m_zoomDelta > 0 ? 1 : -1);
			m_zoomDelta = 0;
		}
		event->accept();
		return;
	}
	if (m_screen.mouseMode() != VtScreen::MouseOff && m_attached && !(event->modifiers() & Qt::ShiftModifier)) {
		const int col = qBound(0, int(event->position().x() / m_cellWidth), m_screen.columns() - 1) + 1;
		const int row = qBound(0, int(event->position().y() / m_cellHeight), m_screen.rows() - 1) + 1;
		const int code = delta > 0 ? 64 : 65;
		const int steps = qMax(1, qAbs(delta) / 120);
		for (int i = 0; i < steps; ++i) {
			emit input(m_screen.mouseSgr() ? QStringLiteral("\x1b[<%1;%2;%3M").arg(code).arg(col).arg(row).toLatin1()
											: QByteArray("\x1b[M") + char(32 + code) + char(32 + col) + char(32 + row));
		}
		return;
	}
	if (m_screen.altScreen() && m_attached) {
		// Full-screen programs without mouse support (less, man): arrow keys.
		const int steps = qMax(1, qAbs(delta) / 40);
		const QByteArray key = delta > 0 ? (m_screen.appCursorKeys() ? "\x1bOA" : "\x1b[A") : (m_screen.appCursorKeys() ? "\x1bOB" : "\x1b[B");
		emit input(key.repeated(steps));
		return;
	}
	const double sensitivity = Settings::doubleValue("terminal.integrated.mouseWheelScrollSensitivity");
	const int lines = int(std::round(-delta / 120.0 * QApplication::wheelScrollLines() * (sensitivity > 0 ? sensitivity : 1.0)));
	verticalScrollBar()->setValue(verticalScrollBar()->value() + (lines == 0 ? (delta > 0 ? -1 : 1) : lines));
	event->accept();
}

void TerminalView::focusInEvent(QFocusEvent *event)
{
	QAbstractScrollArea::focusInEvent(event);
	if (m_screen.focusEvents() && m_attached) {
		emit input(QByteArrayLiteral("\x1b[I"));
	}
	viewport()->update();
}

void TerminalView::focusOutEvent(QFocusEvent *event)
{
	QAbstractScrollArea::focusOutEvent(event);
	if (m_screen.focusEvents() && m_attached) {
		emit input(QByteArrayLiteral("\x1b[O"));
	}
	m_hoverLink = Link();
	viewport()->update();
}

// ---------------------------------------------------------------------------
// Commands (shell integration marks), zoom and quoting
// ---------------------------------------------------------------------------

int TerminalView::lineOf(qint64 absolute) const
{
	if (absolute < 0) {
		return -1;
	}
	const qint64 line = absolute - m_screen.droppedLines();
	return line >= 0 && line < m_screen.lineCount() ? int(line) : -1;
}

QString TerminalView::commandOutput(int index) const
{
	if (index < 0 || index >= m_marks.size()) {
		return QString();
	}
	const CommandMark &m = m_marks.at(index);
	int from = lineOf(m.output);
	if (from < 0) {
		from = m.output >= 0 ? 0 : -1; // the start scrolled away: what is left
	}
	if (from < 0) {
		return QString();
	}
	int to = m.end >= 0 ? lineOf(m.end) : m_screen.lineCount() - 1;
	if (to < 0) {
		to = m_screen.lineCount() - 1;
	}
	if (m.end >= 0) {
		to = qMax(from, to - 1); // the line of the next prompt is not output
	}
	QString text = m_screen.text(from, 0, to, m_screen.columns());
	while (text.endsWith(QLatin1Char('\n'))) {
		text.chop(1);
	}
	return text;
}

QString TerminalView::commandLine(int index) const
{
	if (index < 0 || index >= m_marks.size()) {
		return QString();
	}
	const CommandMark &m = m_marks.at(index);
	if (!m.command.isEmpty()) {
		return m.command;
	}
	const int line = lineOf(m.prompt);
	return line < 0 ? QString() : m_screen.text(line, 0, line, m_screen.columns()).trimmed();
}

bool TerminalView::scrollToCommand(int direction)
{
	const int top = firstVisibleLine();
	int target = -1;
	if (direction < 0) {
		for (int i = int(m_marks.size()) - 1; i >= 0; --i) {
			const int line = lineOf(m_marks.at(i).prompt);
			if (line >= 0 && line < top) {
				target = line;
				break;
			}
		}
	} else {
		for (const CommandMark &m : std::as_const(m_marks)) {
			const int line = lineOf(m.prompt);
			if (line > top) {
				target = line;
				break;
			}
		}
	}
	if (target < 0) {
		return false;
	}
	scrollToLine(target, true);
	return true;
}

void TerminalView::scrollToLine(int line, bool flash, int flashMs)
{
	if (line < 0 || line >= m_screen.lineCount()) {
		return;
	}
	m_follow = false;
	updateScrollBar(false);
	verticalScrollBar()->setValue(qMin(line, m_screen.scrollbackSize()));
	m_follow = verticalScrollBar()->value() >= verticalScrollBar()->maximum();
	if (flash) {
		m_flashLine = line;
		m_flashTimer.start(flashMs);
	}
	viewport()->update();
}

int TerminalView::setSearch(const QString &term, bool caseSensitive)
{
	m_searchTerm = term;
	m_searchCase = caseSensitive;
	m_matches.clear();
	m_searchCurrent = -1;
	if (!term.isEmpty()) {
		const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
		for (int line = 0; line < m_screen.lineCount() && m_matches.size() < 10000; ++line) {
			// The line's text with the cell each character sits in (wide characters take two).
			const VtLine &l = m_screen.line(line);
			QString text;
			QList<int> cells;
			for (int x = 0; x < l.cells.size(); ++x) {
				const VtCell &cell = l.cells.at(x);
				if (cell.width == 0) {
					continue;
				}
				const QString ch = QString::fromUcs4(&cell.ch, 1) + cell.combining;
				for (int k = 0; k < ch.size(); ++k) {
					text += ch.at(k);
					cells << x;
				}
			}
			for (qsizetype at = text.indexOf(term, 0, cs); at >= 0; at = text.indexOf(term, at + term.size(), cs)) {
				const int startCell = cells.at(at);
				const int lastCell = cells.at(at + term.size() - 1);
				const int width = l.cells.at(lastCell).width == 2 ? 2 : 1;
				m_matches << SearchMatch { line, startCell, lastCell + width };
			}
		}
		// The current match: the last one above the bottom of the view (output is read upward).
		const int bottom = firstVisibleLine() + m_screen.rows();
		for (int i = int(m_matches.size()) - 1; i >= 0; --i) {
			if (m_matches.at(i).line < bottom) {
				m_searchCurrent = i;
				break;
			}
		}
		if (m_searchCurrent < 0 && !m_matches.isEmpty()) {
			m_searchCurrent = int(m_matches.size()) - 1;
		}
		revealMatch();
	}
	viewport()->update();
	return int(m_matches.size());
}

void TerminalView::findNext(int direction)
{
	// The output may have moved on since the search: search again, then step.
	const int previous = m_searchCurrent;
	const int before = int(m_matches.size());
	setSearch(m_searchTerm, m_searchCase);
	if (m_matches.isEmpty()) {
		return;
	}
	if (previous >= 0 && before == m_matches.size()) {
		m_searchCurrent = previous;
	}
	m_searchCurrent = (m_searchCurrent + direction + int(m_matches.size())) % int(m_matches.size());
	revealMatch();
	viewport()->update();
}

void TerminalView::revealMatch()
{
	if (m_searchCurrent < 0 || m_searchCurrent >= m_matches.size()) {
		return;
	}
	const int line = m_matches.at(m_searchCurrent).line;
	const int first = firstVisibleLine();
	if (line < first || line >= first + m_screen.rows()) {
		scrollToLine(qMax(0, line - m_screen.rows() / 2), false);
	}
}

int TerminalView::findLastLine(const QStringList &needles) const
{
	for (int line = m_screen.lineCount() - 1; line >= 0; --line) {
		const QString text = m_screen.text(line, 0, line, m_screen.columns());
		for (const QString &needle : needles) {
			if (!needle.isEmpty() && text.contains(needle, Qt::CaseInsensitive)) {
				return line;
			}
		}
	}
	return -1;
}

QList<QPair<int, int>> TerminalView::visibleCommandRows() const
{
	QList<QPair<int, int>> rows;
	const int first = firstVisibleLine();
	for (int i = 0; i < m_marks.size(); ++i) {
		const int line = lineOf(m_marks.at(i).prompt);
		if (line >= first && line < first + m_screen.rows()) {
			rows << qMakePair((line - first) * m_cellHeight, i);
		}
	}
	return rows;
}

QString TerminalView::currentInputLine() const
{
	const int cursor = m_screen.scrollbackSize() + m_screen.cursorY();
	int from = cursor;
	if (!m_marks.isEmpty() && m_marks.last().output < 0) {
		const int prompt = lineOf(m_marks.last().prompt);
		if (prompt >= 0 && prompt <= cursor && cursor - prompt < 20) {
			from = prompt;
		}
	}
	return m_screen.text(from, 0, cursor, m_screen.columns()).simplified();
}

QString TerminalView::quotePath(const QString &path)
{
	// macOS hands out names in decomposed form (ㅎ + ㅏ + ㄴ); shells and programs show them broken.
	const QString nfc = path.normalized(QString::NormalizationForm_C);
#ifdef Q_OS_WIN
	return QLatin1Char('"') + nfc + QLatin1Char('"');
#else
	QString quoted = nfc;
	quoted.replace(QLatin1Char('\''), QLatin1String("'\\''"));
	return QLatin1Char('\'') + quoted + QLatin1Char('\'');
#endif
}

void TerminalView::zoom(int steps)
{
	const Theme &t = RYTE_THEME.theme();
	const int current = Settings::intValue("terminal.integrated.fontSize");
	const int base = current > 0 ? current : qMax(10, t.editorFontSize - 1);
	Settings::setValue(QStringLiteral("terminal.integrated.fontSize"), qBound(6, base + steps, 48));
}
