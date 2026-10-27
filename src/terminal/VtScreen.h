#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVector>
#include <functional>

// Colors: kDefault, an index 0-255, or 0x01RRGGBB for 24-bit color.
struct VtAttr {
	static constexpr quint32 kDefault = 0xFFFFFFFF;
	static constexpr quint32 kRgbFlag = 0x01000000;
	enum Flag : quint16 {
		Bold = 1,
		Dim = 2,
		Italic = 4,
		Underline = 8,
		Blink = 16,
		Inverse = 32,
		Hidden = 64,
		Strike = 128,
		Overline = 256,
	};
	quint32 fg = kDefault;
	quint32 bg = kDefault;
	quint16 flags = 0;
	bool operator==(const VtAttr &o) const { return fg == o.fg && bg == o.bg && flags == o.flags; }
	bool operator!=(const VtAttr &o) const { return !(*this == o); }
};

struct VtCell {
	char32_t ch = U' ';
	quint8 width = 1; // 2: first half of a wide character, 0: its second half
	VtAttr attr;
	QString combining; // combining marks after ch (rare)
};

struct VtLine {
	QVector<VtCell> cells;
	bool wrapped = false; // continues on the next line (soft wrap)
	QString text(int from = 0, int to = -1) const;
};

// A VT100 / xterm compatible terminal screen: parses output from a pseudo
// terminal and keeps the grid, scrollback, modes and shell integration marks.
class VtScreen
{
public:
	VtScreen(int columns, int rows);

	void feed(const QByteArray &bytes);
	void resize(int columns, int rows);
	void reset();
	void clearScrollback();
	void setScrollbackLimit(int lines);

	int columns() const { return m_cols; }
	int rows() const { return m_rows; }
	// Lines are addressed as scrollback first, then the screen: 0 .. lineCount()-1.
	int lineCount() const { return int(m_scrollback.size()) + m_rows; }
	int scrollbackSize() const { return int(m_scrollback.size()); }
	// Lines dropped from the top of the scrollback so far (to keep line marks in place).
	qint64 droppedLines() const { return m_dropped; }
	const VtLine &line(int index) const;
	int cursorX() const { return qMin(m_x, m_cols - 1); }
	int cursorY() const { return m_y; }
	bool cursorVisible() const { return m_cursorVisible; }
	int cursorShape() const { return m_cursorShape; } // DECSCUSR: 0/1/2 block, 3/4 underline, 5/6 bar
	bool altScreen() const { return m_alt; }

	// Modes programs turn on.
	bool appCursorKeys() const { return m_appCursor; }
	bool appKeypad() const { return m_appKeypad; }
	bool bracketedPaste() const { return m_bracketedPaste; }
	bool focusEvents() const { return m_focusEvents; }
	enum MouseMode { MouseOff, MouseClick = 1000, MouseDrag = 1002, MouseAny = 1003 };
	int mouseMode() const { return m_mouseMode; }
	bool mouseSgr() const { return m_mouseSgr; }

	QString title() const { return m_title; }
	QString workingDirectory() const { return m_cwd; }

	// Text of lines [fromLine, toLine] with soft-wrapped lines joined.
	QString text(int fromLine, int fromCol, int toLine, int toCol) const;

	// Callbacks.
	std::function<void(const QByteArray &)> onReply;   // answers to queries (cursor position, device attributes)
	std::function<void()> onBell;
	std::function<void()> onTitleChanged;
	std::function<void(const QString &)> onWorkingDirectory;
	// Shell integration (OSC 133 / 633): 'A' prompt, 'B' input, 'C' running, 'D' finished (exit code), 'E' command line.
	std::function<void(char, const QString &)> onShellMark;
	std::function<void(int)> onLinesScrolledOff; // lines moved into scrollback (for keeping the view still)
	std::function<QString(int which)> onColorQuery; // OSC 10 (fg) / 11 (bg): "rgb:rrrr/gggg/bbbb"

	static int charWidth(char32_t c);

private:
	void print(char32_t c);
	void execute(char c);
	void escDispatch(char final);
	void csiDispatch(char final);
	void oscDispatch();
	void sgr();
	void setMode(bool on);
	void lineFeed();
	void reverseIndex();
	void carriageReturn() { m_x = 0; m_wrapPending = false; }
	void scrollUp(int top, int bottom, int count);
	void scrollDown(int top, int bottom, int count);
	void eraseCells(VtLine &line, int from, int to);
	void eraseDisplay(int mode);
	void eraseLine(int mode);
	void insertChars(int count);
	void deleteChars(int count);
	void insertLines(int count);
	void deleteLines(int count);
	void setCursor(int x, int y);
	void switchScreen(bool alt, bool saveCursor);
	void saveCursor();
	void restoreCursor();
	VtLine blankLine() const;
	VtLine &screenLine(int y) { return m_screen[y]; }
	int param(int index, int fallback) const;

	int m_cols;
	int m_rows;
	QList<VtLine> m_screen;
	QList<VtLine> m_otherScreen; // the inactive one of normal / alternate
	QList<VtLine> m_scrollback;
	int m_scrollbackLimit = 10000;
	qint64 m_dropped = 0;
	int m_x = 0;
	int m_y = 0;
	bool m_wrapPending = false;
	VtAttr m_attr;
	int m_top = 0;
	int m_bottom = 0;
	bool m_autoWrap = true;
	bool m_originMode = false;
	bool m_insertMode = false;
	bool m_newLineMode = false;
	bool m_cursorVisible = true;
	int m_cursorShape = 0;
	bool m_alt = false;
	bool m_appCursor = false;
	bool m_appKeypad = false;
	bool m_bracketedPaste = false;
	bool m_focusEvents = false;
	int m_mouseMode = MouseOff;
	bool m_mouseSgr = false;
	QVector<bool> m_tabs;
	bool m_lineDrawing[2] = { false, false }; // G0, G1 use the DEC special graphics set
	int m_charset = 0;
	char32_t m_lastPrinted = 0;

	struct Saved {
		int x = 0, y = 0;
		VtAttr attr;
		bool originMode = false;
		bool autoWrap = true;
		bool lineDrawing[2] = { false, false };
		int charset = 0;
	};
	Saved m_saved;
	Saved m_savedAlt;

	// Parser
	enum State { Ground, Escape, EscapeIntermediate, Csi, Osc, OscEscape, IgnoreString, IgnoreStringEscape, Charset };
	State m_state = Ground;
	QVector<int> m_params;
	QString m_paramText;
	QByteArray m_intermediates;
	char m_privateMarker = 0;
	QByteArray m_osc;
	int m_charsetTarget = 0;
	// UTF-8 decoder
	char32_t m_codepoint = 0;
	int m_utf8Remaining = 0;

	QString m_title;
	QString m_cwd;
	VtLine m_emptyLine;
};
