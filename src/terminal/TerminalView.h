#pragma once

#include "terminal/VtScreen.h"

#include <QAbstractScrollArea>
#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QTimer>

// Draws a VtScreen and turns keys, mouse and IME input into bytes for the
// pseudo terminal. Selection, copy / paste, clickable file:line links and
// scrollback live here.
class TerminalView : public QAbstractScrollArea
{
	Q_OBJECT

public:
	explicit TerminalView(QWidget *parent = nullptr);

	VtScreen &screen() { return m_screen; }
	void feed(const QByteArray &data);
	void clearAll();       // screen and scrollback
	void clearScrollback();
	int columns() const { return m_screen.columns(); }
	int rows() const { return m_screen.rows(); }
	bool hasSelection() const { return m_selecting || m_selStart != m_selEnd; }
	QString selectedText() const;
	void copySelection();
	void paste(const QString &text);
	void selectAll();
	void scrollToBottom();
	void setWorkingDirectory(const QString &dir) { m_cwd = dir; }
	QString workingDirectory() const { return m_cwd; }
	// Plain text of everything (scrollback + screen).
	QString allText() const;
	// The absolute line the cursor is on (scrollback + row).
	int cursorLine() const { return m_screen.scrollbackSize() + m_screen.cursorY(); }
	void setReadOnlyMessage(const QString &message); // shown dimmed when the process has ended

	// Commands seen through shell integration: where their prompt and output are, the
	// command line, exit code and how long they took.
	struct CommandMark
	{
		qint64 prompt = -1; // absolute line numbers (dropped scrollback included)
		qint64 output = -1;
		qint64 end = -1;
		QString command;
		int exitCode = -1;
		qint64 ms = -1;
	};
	const QList<CommandMark> &commandMarks() const { return m_marks; }
	int lineOf(qint64 absolute) const; // -1 when it scrolled out of the scrollback
	QString commandOutput(int index) const;
	QString commandLine(int index) const; // the command (or, without one, its prompt line)
	// Scrolls to the previous (-1) or next (+1) command's prompt; false when there is none.
	bool scrollToCommand(int direction);
	void scrollToLine(int line, bool flash, int flashMs = 1600);
	// The last line (searching upward) that contains one of the texts, or -1.
	int findLastLine(const QStringList &needles) const;
	// The prompt rows on screen: (y in viewport, index in commandMarks()).
	QList<QPair<int, int>> visibleCommandRows() const;
	int cellHeight() const { return m_cellHeight; }
	// The text typed after the last prompt (for the dangerous command check).
	QString currentInputLine() const;
	// Asked before Enter goes to the program; return false to keep the line unsent.
	std::function<bool()> beforeEnter;
	// A path quoted for a shell (NFC, so Korean names from macOS stay whole).
	static QString quotePath(const QString &path);
	// Ctrl+wheel and Ctrl+= / Ctrl+-: the terminal font only.
	void zoom(int steps);
	// Find in the output (scrollback included): highlights every match and returns how many.
	int setSearch(const QString &term, bool caseSensitive);
	void findNext(int direction);
	int currentMatch() const { return m_searchCurrent; }
	int matchCount() const { return int(m_matches.size()); }

signals:
	void input(const QByteArray &data);
	void sizeChanged(int columns, int rows);
	void titleChanged(const QString &title);
	void shellMark(char kind, const QString &data);
	void workingDirectoryChanged(const QString &dir);
	void openFileRequested(const QString &path, int line, int column);
	void openUrlRequested(const QString &url);
	void keyPressedWhenIdle(); // a key arrived but nothing is attached (see TerminalWidget)
	void contextMenuRequested(const QPoint &globalPos);
	void commandMarksChanged(); // a mark was added or finished, or the view scrolled

protected:
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void inputMethodEvent(QInputMethodEvent *event) override;
	QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void focusInEvent(QFocusEvent *event) override;
	void focusOutEvent(QFocusEvent *event) override;
	void scrollContentsBy(int dx, int dy) override;
	// Files dropped on the terminal are typed as quoted paths.
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

public:
	void applyTheme();
	void setAttached(bool attached) { m_attached = attached; }

private:
	struct Pos {
		int line = 0;
		int col = 0;
		bool operator==(const Pos &o) const { return line == o.line && col == o.col; }
		bool operator!=(const Pos &o) const { return !(*this == o); }
		bool operator<(const Pos &o) const { return line < o.line || (line == o.line && col < o.col); }
	};
	struct Link {
		int line = -1;
		int start = 0;
		int end = 0;
		QString target; // URL or path
		int fileLine = 0;
		int fileColumn = 0;
		bool isUrl = false;
	};
	Pos posAt(const QPoint &p) const;
	int firstVisibleLine() const;
	void updateScrollBar(bool follow);
	void updateSize();
	QColor color(quint32 c, bool foreground, bool bold) const;
	QByteArray keyBytes(QKeyEvent *event) const;
	bool wantsKey(QKeyEvent *event) const;
	bool sendMouse(QMouseEvent *event, int button, bool press, bool motion);
	Link linkAt(const QPoint &p) const;
	void selectWordAt(const Pos &p);
	void scheduleUpdate();

	VtScreen m_screen;
	QFont m_font;
	QFont m_boldFont;
	qreal m_cellWidth = 8;
	int m_cellHeight = 16;
	int m_ascent = 12;
	QColor m_palette[16];
	QColor m_fg;
	QColor m_bg;
	QColor m_cursorColor;
	QColor m_selectionColor;
	bool m_boldBright = true;
	QString m_cursorStyle = QStringLiteral("block");

	bool m_follow = true; // stick to the bottom while output arrives
	Pos m_selStart;
	Pos m_selEnd;
	bool m_selecting = false;
	bool m_blockSelection = false;
	QElapsedTimer m_lastClick;
	int m_clickCount = 0;
	QString m_preedit;
	Link m_hoverLink;
	QString m_cwd;
	bool m_attached = true;
	QString m_endMessage;
	QTimer m_repaint;
	int m_mouseButtonDown = -1;
	QList<CommandMark> m_marks;
	QElapsedTimer m_commandTimer;
	int m_flashLine = -1;
	QTimer m_flashTimer;
	struct SearchMatch
	{
		int line;
		int start; // cells
		int end;
	};
	QList<SearchMatch> m_matches;
	int m_searchCurrent = -1;
	QString m_searchTerm;
	bool m_searchCase = false;
	void revealMatch();
	int m_zoomDelta = 0;
};
