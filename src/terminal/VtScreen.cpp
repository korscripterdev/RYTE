#include "terminal/VtScreen.h"

#include <QUrl>

namespace {

struct Range {
	char32_t from;
	char32_t to;
};

constexpr Range kZeroWidth[] = {
	{ 0x0300, 0x036F }, { 0x0483, 0x0489 }, { 0x0591, 0x05BD }, { 0x05BF, 0x05BF }, { 0x05C1, 0x05C2 }, { 0x05C4, 0x05C5 }, { 0x05C7, 0x05C7 },
	{ 0x0610, 0x061A }, { 0x064B, 0x065F }, { 0x0670, 0x0670 }, { 0x06D6, 0x06DC }, { 0x06DF, 0x06E4 }, { 0x06E7, 0x06E8 }, { 0x06EA, 0x06ED },
	{ 0x0E31, 0x0E31 }, { 0x0E34, 0x0E3A }, { 0x0E47, 0x0E4E }, { 0x1160, 0x11FF }, { 0x1AB0, 0x1AFF }, { 0x1DC0, 0x1DFF }, { 0x200B, 0x200F },
	{ 0x202A, 0x202E }, { 0x2060, 0x2064 }, { 0x20D0, 0x20FF }, { 0x302A, 0x302F }, { 0x3099, 0x309A }, { 0xD7B0, 0xD7FF }, { 0xFE00, 0xFE0F },
	{ 0xFE20, 0xFE2F }, { 0xFEFF, 0xFEFF }, { 0x1F3FB, 0x1F3FF }, { 0xE0001, 0xE007F }, { 0xE0100, 0xE01EF },
};

constexpr Range kWide[] = {
	{ 0x1100, 0x115F }, { 0x231A, 0x231B }, { 0x2329, 0x232A }, { 0x23E9, 0x23EC }, { 0x23F0, 0x23F0 }, { 0x23F3, 0x23F3 }, { 0x25FD, 0x25FE },
	{ 0x2614, 0x2615 }, { 0x2648, 0x2653 }, { 0x267F, 0x267F }, { 0x2693, 0x2693 }, { 0x26A1, 0x26A1 }, { 0x26AA, 0x26AB }, { 0x26BD, 0x26BE },
	{ 0x26C4, 0x26C5 }, { 0x26CE, 0x26CE }, { 0x26D4, 0x26D4 }, { 0x26EA, 0x26EA }, { 0x26F2, 0x26F3 }, { 0x26F5, 0x26F5 }, { 0x26FA, 0x26FA },
	{ 0x26FD, 0x26FD }, { 0x2705, 0x2705 }, { 0x270A, 0x270B }, { 0x2728, 0x2728 }, { 0x274C, 0x274C }, { 0x274E, 0x274E }, { 0x2753, 0x2755 },
	{ 0x2757, 0x2757 }, { 0x2795, 0x2797 }, { 0x27B0, 0x27B0 }, { 0x27BF, 0x27BF }, { 0x2B1B, 0x2B1C }, { 0x2B50, 0x2B50 }, { 0x2B55, 0x2B55 },
	{ 0x2E80, 0x303E }, { 0x3041, 0x33FF }, { 0x3400, 0x4DBF }, { 0x4E00, 0x9FFF }, { 0xA000, 0xA4CF }, { 0xA960, 0xA97F }, { 0xAC00, 0xD7A3 },
	{ 0xF900, 0xFAFF }, { 0xFE10, 0xFE19 }, { 0xFE30, 0xFE6F }, { 0xFF00, 0xFF60 }, { 0xFFE0, 0xFFE6 }, { 0x16FE0, 0x16FE4 }, { 0x17000, 0x18AFF },
	{ 0x1B000, 0x1B16F }, { 0x1F004, 0x1F004 }, { 0x1F0CF, 0x1F0CF }, { 0x1F18E, 0x1F18E }, { 0x1F191, 0x1F19A }, { 0x1F200, 0x1F251 },
	{ 0x1F300, 0x1F320 }, { 0x1F32D, 0x1F335 }, { 0x1F337, 0x1F37C }, { 0x1F37E, 0x1F393 }, { 0x1F3A0, 0x1F3CA }, { 0x1F3CF, 0x1F3D3 },
	{ 0x1F3E0, 0x1F3F0 }, { 0x1F3F4, 0x1F3F4 }, { 0x1F3F8, 0x1F43E }, { 0x1F440, 0x1F440 }, { 0x1F442, 0x1F4FC }, { 0x1F4FF, 0x1F53D },
	{ 0x1F54B, 0x1F54E }, { 0x1F550, 0x1F567 }, { 0x1F57A, 0x1F57A }, { 0x1F595, 0x1F596 }, { 0x1F5A4, 0x1F5A4 }, { 0x1F5FB, 0x1F64F },
	{ 0x1F680, 0x1F6C5 }, { 0x1F6CC, 0x1F6CC }, { 0x1F6D0, 0x1F6D2 }, { 0x1F6D5, 0x1F6D7 }, { 0x1F6EB, 0x1F6EC }, { 0x1F6F4, 0x1F6FC },
	{ 0x1F7E0, 0x1F7EB }, { 0x1F90C, 0x1F93A }, { 0x1F93C, 0x1F945 }, { 0x1F947, 0x1F9FF }, { 0x1FA70, 0x1FAFF }, { 0x20000, 0x2FFFD },
	{ 0x30000, 0x3FFFD },
};

template<size_t N>
bool inRanges(const Range (&ranges)[N], char32_t c)
{
	size_t lo = 0, hi = N;
	while (lo < hi) {
		const size_t mid = (lo + hi) / 2;
		if (c > ranges[mid].to) {
			lo = mid + 1;
		} else if (c < ranges[mid].from) {
			hi = mid;
		} else {
			return true;
		}
	}
	return false;
}

char32_t decLineDrawing(char32_t c)
{
	static const char16_t table[] = u" ◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·";
	if (c >= 0x5F && c <= 0x7E) {
		return table[c - 0x5F];
	}
	return c;
}

} // namespace

QString VtLine::text(int from, int to) const
{
	if (to < 0 || to > cells.size()) {
		to = int(cells.size());
	}
	QString out;
	for (int i = qMax(0, from); i < to; ++i) {
		const VtCell &c = cells.at(i);
		if (c.width == 0) {
			continue;
		}
		out += QString::fromUcs4(&c.ch, 1);
		out += c.combining;
	}
	return out;
}

int VtScreen::charWidth(char32_t c)
{
	if (c < 0x300) {
		return 1;
	}
	if (inRanges(kZeroWidth, c)) {
		return 0;
	}
	return inRanges(kWide, c) ? 2 : 1;
}

VtScreen::VtScreen(int columns, int rows)
	: m_cols(qMax(2, columns))
	, m_rows(qMax(1, rows))
{
	reset();
}

VtLine VtScreen::blankLine() const
{
	VtLine line;
	VtCell blank;
	blank.attr.bg = m_attr.bg; // erased cells take the current background (BCE)
	line.cells.fill(blank, m_cols);
	return line;
}

void VtScreen::reset()
{
	m_attr = VtAttr();
	m_screen.clear();
	m_otherScreen.clear();
	for (int i = 0; i < m_rows; ++i) {
		m_screen << blankLine();
	}
	m_x = m_y = 0;
	m_wrapPending = false;
	m_top = 0;
	m_bottom = m_rows - 1;
	m_autoWrap = true;
	m_originMode = m_insertMode = m_newLineMode = false;
	m_cursorVisible = true;
	m_cursorShape = 0;
	m_alt = false;
	m_appCursor = m_appKeypad = m_bracketedPaste = m_focusEvents = false;
	m_mouseMode = MouseOff;
	m_mouseSgr = false;
	m_tabs.fill(false, m_cols);
	for (int i = 0; i < m_cols; i += 8) {
		m_tabs[i] = true;
	}
	m_lineDrawing[0] = m_lineDrawing[1] = false;
	m_charset = 0;
	m_saved = Saved();
	m_savedAlt = Saved();
	m_state = Ground;
}

void VtScreen::clearScrollback()
{
	m_dropped += m_scrollback.size();
	m_scrollback.clear();
}

void VtScreen::setScrollbackLimit(int lines)
{
	m_scrollbackLimit = qMax(100, lines);
	while (m_scrollback.size() > m_scrollbackLimit) {
		m_scrollback.removeFirst();
		++m_dropped;
	}
}

const VtLine &VtScreen::line(int index) const
{
	if (index < 0) {
		return m_emptyLine;
	}
	if (index < m_scrollback.size()) {
		return m_scrollback.at(index);
	}
	index -= int(m_scrollback.size());
	return index < m_screen.size() ? m_screen.at(index) : m_emptyLine;
}

QString VtScreen::text(int fromLine, int fromCol, int toLine, int toCol) const
{
	QString out;
	for (int l = fromLine; l <= toLine && l < lineCount(); ++l) {
		const VtLine &ln = line(l);
		const int from = l == fromLine ? fromCol : 0;
		const int to = l == toLine ? toCol : int(ln.cells.size());
		QString part = ln.text(from, to);
		if (!(ln.wrapped && l != toLine)) {
			while (part.endsWith(QLatin1Char(' '))) {
				part.chop(1);
			}
		}
		out += part;
		if (l != toLine && !ln.wrapped) {
			out += QLatin1Char('\n');
		}
	}
	return out;
}

void VtScreen::resize(int columns, int rows)
{
	columns = qMax(2, columns);
	rows = qMax(1, rows);
	if (columns == m_cols && rows == m_rows) {
		return;
	}
	auto fit = [columns](VtLine &line) {
		if (line.cells.size() > columns) {
			line.cells.resize(columns);
			if (!line.cells.isEmpty() && line.cells.last().width == 2) {
				line.cells.last() = VtCell(); // half of a wide character
			}
		} else if (line.cells.size() < columns) {
			line.cells.resize(columns);
		}
	};
	m_cols = columns;
	for (VtLine &l : m_screen) {
		fit(l);
	}
	for (VtLine &l : m_otherScreen) {
		fit(l);
	}
	// Fewer rows: lines above the cursor go to the scrollback; more rows: take them back.
	while (m_screen.size() > rows) {
		if (m_y > 0 && !m_alt) {
			m_scrollback << m_screen.takeFirst();
			--m_y;
		} else if (m_y < m_screen.size() - 1) {
			m_screen.removeLast();
		} else {
			m_screen.removeFirst();
			--m_y;
		}
	}
	while (m_screen.size() < rows) {
		if (!m_alt && !m_scrollback.isEmpty()) {
			VtLine l = m_scrollback.takeLast();
			fit(l);
			m_screen.prepend(l);
			++m_y;
		} else {
			m_screen << blankLine();
		}
	}
	while (m_otherScreen.size() > rows) {
		m_otherScreen.removeLast();
	}
	while (!m_otherScreen.isEmpty() && m_otherScreen.size() < rows) {
		m_otherScreen << blankLine();
	}
	m_rows = rows;
	m_top = 0;
	m_bottom = rows - 1;
	m_y = qBound(0, m_y, rows - 1);
	m_x = qBound(0, m_x, columns - 1);
	m_wrapPending = false;
	m_tabs.resize(columns);
	for (int i = 0; i < columns; i += 8) {
		m_tabs[i] = true;
	}
	while (m_scrollback.size() > m_scrollbackLimit) {
		m_scrollback.removeFirst();
		++m_dropped;
	}
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void VtScreen::feed(const QByteArray &bytes)
{
	for (const char byte : bytes) {
		const auto b = static_cast<unsigned char>(byte);
		// UTF-8 decoding (only in states that take text).
		char32_t c;
		if (m_utf8Remaining > 0) {
			if ((b & 0xC0) == 0x80) {
				m_codepoint = (m_codepoint << 6) | (b & 0x3F);
				if (--m_utf8Remaining > 0) {
					continue;
				}
				c = m_codepoint;
			} else {
				m_utf8Remaining = 0;
				c = 0xFFFD;
				// fall through with this byte handled below as a new sequence
				if (m_state == Ground) {
					print(c);
				}
				goto start;
			}
		} else {
		start:
			if (b < 0x80) {
				c = b;
			} else if ((b & 0xE0) == 0xC0) {
				m_codepoint = b & 0x1F;
				m_utf8Remaining = 1;
				continue;
			} else if ((b & 0xF0) == 0xE0) {
				m_codepoint = b & 0x0F;
				m_utf8Remaining = 2;
				continue;
			} else if ((b & 0xF8) == 0xF0) {
				m_codepoint = b & 0x07;
				m_utf8Remaining = 3;
				continue;
			} else {
				c = 0xFFFD;
			}
		}

		// C0 controls act in most states.
		if (c < 0x20 && m_state != Osc && m_state != IgnoreString && c != 0x1B) {
			if (c == 0x18 || c == 0x1A) { // CAN, SUB
				m_state = Ground;
				continue;
			}
			execute(char(c));
			continue;
		}

		switch (m_state) {
		case Ground:
			if (c == 0x1B) {
				m_state = Escape;
				m_intermediates.clear();
			} else if (c == 0x7F) {
				// DEL is ignored
			} else {
				print(c);
			}
			break;
		case Escape:
			if (c == '[') {
				m_state = Csi;
				m_params.clear();
				m_paramText.clear();
				m_intermediates.clear();
				m_privateMarker = 0;
			} else if (c == ']') {
				m_state = Osc;
				m_osc.clear();
			} else if (c == 'P' || c == 'X' || c == '^' || c == '_') {
				m_state = IgnoreString;
			} else if (c == '(' || c == ')') {
				m_charsetTarget = c == '(' ? 0 : 1;
				m_state = Charset;
			} else if (c == '*' || c == '+' || c == '-' || c == '.' || c == '/') {
				m_charsetTarget = 2; // G2 / G3: read and ignore
				m_state = Charset;
			} else if (c >= 0x20 && c <= 0x2F) {
				m_intermediates.append(char(c));
				m_state = EscapeIntermediate;
			} else if (c == 0x1B) {
				// stay
			} else {
				m_state = Ground;
				escDispatch(char(c));
			}
			break;
		case EscapeIntermediate:
			if (c >= 0x20 && c <= 0x2F) {
				m_intermediates.append(char(c));
			} else {
				m_state = Ground;
				escDispatch(char(c));
			}
			break;
		case Charset:
			if (m_charsetTarget < 2) {
				m_lineDrawing[m_charsetTarget] = c == '0';
			}
			m_state = Ground;
			break;
		case Csi:
			if (c >= '0' && c <= '9') {
				m_paramText += QChar(char16_t(c));
			} else if (c == ';' || c == ':') {
				m_paramText += QChar(char16_t(c));
			} else if (c >= '<' && c <= '?') {
				if (m_paramText.isEmpty()) {
					m_privateMarker = char(c);
				}
			} else if (c >= 0x20 && c <= 0x2F) {
				m_intermediates.append(char(c));
			} else if (c >= 0x40 && c <= 0x7E) {
				m_params.clear();
				// Sub-parameters (38:2:r:g:b) are flattened like ';'. -1 marks an empty parameter.
				int value = -1;
				for (const QChar ch : std::as_const(m_paramText)) {
					if (ch == QLatin1Char(';') || ch == QLatin1Char(':')) {
						m_params << value;
						value = -1;
					} else {
						value = qMin((value < 0 ? 0 : value) * 10 + (ch.unicode() - '0'), 65535);
					}
				}
				m_params << value;
				m_state = Ground;
				csiDispatch(char(c));
			} else if (c == 0x1B) {
				m_state = Escape;
			} else {
				m_state = Ground;
			}
			break;
		case Osc:
			if (c == 0x07) {
				oscDispatch();
				m_state = Ground;
			} else if (c == 0x1B) {
				m_state = OscEscape;
			} else if (m_osc.size() < 65536) {
				const QString s = QString::fromUcs4(&c, 1);
				m_osc += s.toUtf8();
			}
			break;
		case OscEscape:
			if (c == '\\') {
				oscDispatch();
				m_state = Ground;
			} else {
				oscDispatch();
				m_state = Escape;
				// re-handle as escape
				if (c == '[') {
					m_state = Csi;
					m_params.clear();
					m_paramText.clear();
					m_intermediates.clear();
					m_privateMarker = 0;
				} else {
					m_state = Ground;
				}
			}
			break;
		case IgnoreString:
			if (c == 0x1B) {
				m_state = IgnoreStringEscape;
			} else if (c == 0x07) {
				m_state = Ground;
			}
			break;
		case IgnoreStringEscape:
			m_state = c == '\\' ? Ground : IgnoreString;
			break;
		}
	}
}

void VtScreen::print(char32_t c)
{
	if (m_lineDrawing[m_charset]) {
		c = decLineDrawing(c);
	}
	const int width = charWidth(c);
	if (width == 0) {
		// Combining mark: attach to the previous cell.
		int x = m_wrapPending ? m_x : m_x - 1;
		VtLine &line = screenLine(m_y);
		if (x >= 0 && x < line.cells.size()) {
			if (line.cells[x].width == 0 && x > 0) {
				--x;
			}
			line.cells[x].combining += QString::fromUcs4(&c, 1);
		}
		return;
	}
	if (m_wrapPending) {
		if (m_autoWrap) {
			screenLine(m_y).wrapped = true;
			m_x = 0;
			lineFeed();
		}
		m_wrapPending = false;
	}
	if (width == 2 && m_x >= m_cols - 1) {
		// A wide character does not fit at the last column: wrap first.
		if (m_autoWrap) {
			eraseCells(screenLine(m_y), m_x, m_cols);
			screenLine(m_y).wrapped = true;
			m_x = 0;
			lineFeed();
		} else {
			m_x = m_cols - 2;
		}
	}
	if (m_insertMode) {
		insertChars(width);
	}
	VtLine &line = screenLine(m_y);
	// Overwriting half of a wide character clears the other half.
	auto clearWide = [&](int x) {
		if (x < 0 || x >= m_cols) {
			return;
		}
		if (line.cells[x].width == 0 && x > 0) {
			line.cells[x - 1] = VtCell();
			line.cells[x - 1].attr.bg = m_attr.bg;
		} else if (line.cells[x].width == 2 && x + 1 < m_cols) {
			line.cells[x + 1] = VtCell();
			line.cells[x + 1].attr.bg = m_attr.bg;
		}
	};
	clearWide(m_x);
	if (width == 2) {
		clearWide(m_x + 1);
	}
	VtCell &cell = line.cells[m_x];
	cell.ch = c;
	cell.width = quint8(width);
	cell.attr = m_attr;
	cell.combining.clear();
	if (width == 2) {
		VtCell &second = line.cells[m_x + 1];
		second.ch = U' ';
		second.width = 0;
		second.attr = m_attr;
		second.combining.clear();
	}
	m_lastPrinted = c;
	m_x += width;
	if (m_x >= m_cols) {
		m_x = m_cols - 1;
		m_wrapPending = true;
	}
}

void VtScreen::execute(char c)
{
	switch (c) {
	case 0x07:
		if (onBell) {
			onBell();
		}
		break;
	case 0x08: // BS
		if (m_wrapPending) {
			m_wrapPending = false;
		} else if (m_x > 0) {
			--m_x;
		}
		break;
	case 0x09: { // HT
		int x = m_x + 1;
		while (x < m_cols - 1 && !m_tabs.value(x)) {
			++x;
		}
		m_x = qMin(x, m_cols - 1);
		m_wrapPending = false;
		break;
	}
	case 0x0A:
	case 0x0B:
	case 0x0C:
		lineFeed();
		if (m_newLineMode) {
			carriageReturn();
		}
		break;
	case 0x0D:
		carriageReturn();
		break;
	case 0x0E: // SO
		m_charset = 1;
		break;
	case 0x0F: // SI
		m_charset = 0;
		break;
	default:
		break;
	}
}

void VtScreen::lineFeed()
{
	m_wrapPending = false;
	if (m_y == m_bottom) {
		scrollUp(m_top, m_bottom, 1);
	} else if (m_y < m_rows - 1) {
		++m_y;
	}
}

void VtScreen::reverseIndex()
{
	m_wrapPending = false;
	if (m_y == m_top) {
		scrollDown(m_top, m_bottom, 1);
	} else if (m_y > 0) {
		--m_y;
	}
}

void VtScreen::scrollUp(int top, int bottom, int count)
{
	count = qMin(count, bottom - top + 1);
	for (int i = 0; i < count; ++i) {
		VtLine removed = m_screen.takeAt(top);
		// Only full-screen scrolls of the normal screen feed the scrollback.
		if (top == 0 && !m_alt) {
			m_scrollback << removed;
			if (m_scrollback.size() > m_scrollbackLimit) {
				m_scrollback.removeFirst();
				++m_dropped;
			} else if (onLinesScrolledOff) {
				onLinesScrolledOff(1);
			}
		}
		m_screen.insert(bottom, blankLine());
	}
}

void VtScreen::scrollDown(int top, int bottom, int count)
{
	count = qMin(count, bottom - top + 1);
	for (int i = 0; i < count; ++i) {
		m_screen.removeAt(bottom);
		m_screen.insert(top, blankLine());
	}
}

void VtScreen::eraseCells(VtLine &line, int from, int to)
{
	from = qBound(0, from, m_cols);
	to = qBound(0, to, m_cols);
	VtCell blank;
	blank.attr.bg = m_attr.bg;
	for (int i = from; i < to; ++i) {
		line.cells[i] = blank;
	}
	// Do not leave half of a wide character behind.
	if (from > 0 && from < m_cols && line.cells[from - 1].width == 2) {
		line.cells[from - 1] = blank;
	}
	if (to < m_cols && line.cells[to].width == 0) {
		line.cells[to] = blank;
	}
}

void VtScreen::eraseDisplay(int mode)
{
	switch (mode) {
	case 0:
		eraseLine(0);
		for (int y = m_y + 1; y < m_rows; ++y) {
			m_screen[y] = blankLine();
		}
		break;
	case 1:
		eraseLine(1);
		for (int y = 0; y < m_y; ++y) {
			m_screen[y] = blankLine();
		}
		break;
	case 2:
		for (int y = 0; y < m_rows; ++y) {
			m_screen[y] = blankLine();
		}
		break;
	case 3:
		m_scrollback.clear();
		break;
	default:
		break;
	}
}

void VtScreen::eraseLine(int mode)
{
	VtLine &line = screenLine(m_y);
	switch (mode) {
	case 0:
		eraseCells(line, m_x, m_cols);
		line.wrapped = false;
		break;
	case 1:
		eraseCells(line, 0, m_x + 1);
		break;
	case 2:
		eraseCells(line, 0, m_cols);
		line.wrapped = false;
		break;
	default:
		break;
	}
	m_wrapPending = false;
}

void VtScreen::insertChars(int count)
{
	VtLine &line = screenLine(m_y);
	count = qBound(1, count, m_cols - m_x);
	VtCell blank;
	blank.attr.bg = m_attr.bg;
	for (int i = 0; i < count; ++i) {
		line.cells.insert(m_x, blank);
		line.cells.removeLast();
	}
}

void VtScreen::deleteChars(int count)
{
	VtLine &line = screenLine(m_y);
	count = qBound(1, count, m_cols - m_x);
	VtCell blank;
	blank.attr.bg = m_attr.bg;
	for (int i = 0; i < count; ++i) {
		line.cells.removeAt(m_x);
		line.cells.append(blank);
	}
	m_wrapPending = false;
}

void VtScreen::insertLines(int count)
{
	if (m_y < m_top || m_y > m_bottom) {
		return;
	}
	scrollDown(m_y, m_bottom, count);
	m_x = 0;
	m_wrapPending = false;
}

void VtScreen::deleteLines(int count)
{
	if (m_y < m_top || m_y > m_bottom) {
		return;
	}
	count = qMin(count, m_bottom - m_y + 1);
	for (int i = 0; i < count; ++i) {
		m_screen.removeAt(m_y);
		m_screen.insert(m_bottom, blankLine());
	}
	m_x = 0;
	m_wrapPending = false;
}

void VtScreen::setCursor(int x, int y)
{
	const int top = m_originMode ? m_top : 0;
	const int bottom = m_originMode ? m_bottom : m_rows - 1;
	m_x = qBound(0, x, m_cols - 1);
	m_y = qBound(top, y + top, bottom);
	m_wrapPending = false;
}

void VtScreen::saveCursor()
{
	Saved &s = m_alt ? m_savedAlt : m_saved;
	s.x = m_x;
	s.y = m_y;
	s.attr = m_attr;
	s.originMode = m_originMode;
	s.autoWrap = m_autoWrap;
	s.lineDrawing[0] = m_lineDrawing[0];
	s.lineDrawing[1] = m_lineDrawing[1];
	s.charset = m_charset;
}

void VtScreen::restoreCursor()
{
	const Saved &s = m_alt ? m_savedAlt : m_saved;
	m_x = qBound(0, s.x, m_cols - 1);
	m_y = qBound(0, s.y, m_rows - 1);
	m_attr = s.attr;
	m_originMode = s.originMode;
	m_autoWrap = s.autoWrap;
	m_lineDrawing[0] = s.lineDrawing[0];
	m_lineDrawing[1] = s.lineDrawing[1];
	m_charset = s.charset;
	m_wrapPending = false;
}

void VtScreen::switchScreen(bool alt, bool save)
{
	if (alt == m_alt) {
		return;
	}
	if (alt && save) {
		saveCursor();
	}
	if (m_otherScreen.isEmpty()) {
		for (int i = 0; i < m_rows; ++i) {
			m_otherScreen << blankLine();
		}
	}
	m_screen.swap(m_otherScreen);
	m_alt = alt;
	if (alt) {
		for (int i = 0; i < m_rows; ++i) {
			m_screen[i] = blankLine();
		}
	} else if (save) {
		restoreCursor();
	}
	m_top = 0;
	m_bottom = m_rows - 1;
}

int VtScreen::param(int index, int fallback) const
{
	const int v = index < m_params.size() ? m_params.at(index) : -1;
	return v <= 0 ? fallback : v;
}

void VtScreen::escDispatch(char final)
{
	if (!m_intermediates.isEmpty()) {
		if (m_intermediates == "#" && final == '8') {
			// DECALN: fill with E
			for (VtLine &l : m_screen) {
				for (VtCell &c : l.cells) {
					c = VtCell();
					c.ch = U'E';
				}
			}
		}
		return;
	}
	switch (final) {
	case '7':
		saveCursor();
		break;
	case '8':
		restoreCursor();
		break;
	case 'D':
		lineFeed();
		break;
	case 'E':
		lineFeed();
		carriageReturn();
		break;
	case 'M':
		reverseIndex();
		break;
	case 'H':
		if (m_x < m_tabs.size()) {
			m_tabs[m_x] = true;
		}
		break;
	case 'c':
		reset();
		break;
	case '=':
		m_appKeypad = true;
		break;
	case '>':
		m_appKeypad = false;
		break;
	default:
		break;
	}
}

void VtScreen::csiDispatch(char final)
{
	if (m_privateMarker == '?' && (final == 'h' || final == 'l')) {
		setMode(final == 'h');
		return;
	}
	if (m_privateMarker == '>' && final == 'c') {
		if (onReply) {
			onReply(QByteArrayLiteral("\x1b[>0;10;1c"));
		}
		return;
	}
	if (m_privateMarker != 0 && m_privateMarker != '?') {
		return; // other private sequences (kitty keyboard, xterm modifyOtherKeys ...) are not supported
	}
	if (!m_intermediates.isEmpty()) {
		if (m_intermediates == " " && final == 'q') {
			m_cursorShape = qMax(0, m_params.value(0, 0));
		} else if (m_intermediates == "!" && final == 'p') {
			// DECSTR soft reset
			m_attr = VtAttr();
			m_insertMode = m_originMode = false;
			m_autoWrap = true;
			m_cursorVisible = true;
			m_top = 0;
			m_bottom = m_rows - 1;
			m_appCursor = m_appKeypad = false;
		}
		return;
	}
	switch (final) {
	case '@':
		insertChars(param(0, 1));
		break;
	case 'A':
		m_y = qMax(m_y >= m_top ? m_top : 0, m_y - param(0, 1));
		m_wrapPending = false;
		break;
	case 'B':
		m_y = qMin(m_y <= m_bottom ? m_bottom : m_rows - 1, m_y + param(0, 1));
		m_wrapPending = false;
		break;
	case 'C':
	case 'a':
		m_x = qMin(m_cols - 1, m_x + param(0, 1));
		m_wrapPending = false;
		break;
	case 'D':
		m_x = qMax(0, qMin(m_x, m_cols - 1) - param(0, 1));
		m_wrapPending = false;
		break;
	case 'E':
		m_y = qMin(m_bottom, m_y + param(0, 1));
		m_x = 0;
		m_wrapPending = false;
		break;
	case 'F':
		m_y = qMax(m_top, m_y - param(0, 1));
		m_x = 0;
		m_wrapPending = false;
		break;
	case 'G':
	case '`':
		m_x = qBound(0, param(0, 1) - 1, m_cols - 1);
		m_wrapPending = false;
		break;
	case 'H':
	case 'f':
		setCursor(param(1, 1) - 1, param(0, 1) - 1);
		break;
	case 'I':
		for (int i = 0; i < param(0, 1); ++i) {
			execute(0x09);
		}
		break;
	case 'J':
		eraseDisplay(qMax(0, m_params.value(0, 0)));
		break;
	case 'K':
		eraseLine(qMax(0, m_params.value(0, 0)));
		break;
	case 'L':
		insertLines(param(0, 1));
		break;
	case 'M':
		deleteLines(param(0, 1));
		break;
	case 'P':
		deleteChars(param(0, 1));
		break;
	case 'S':
		scrollUp(m_top, m_bottom, param(0, 1));
		break;
	case 'T':
		scrollDown(m_top, m_bottom, param(0, 1));
		break;
	case 'X': {
		VtLine &line = screenLine(m_y);
		eraseCells(line, m_x, m_x + param(0, 1));
		break;
	}
	case 'Z': {
		int n = param(0, 1);
		while (n-- > 0 && m_x > 0) {
			--m_x;
			while (m_x > 0 && !m_tabs.value(m_x)) {
				--m_x;
			}
		}
		break;
	}
	case 'b':
		if (m_lastPrinted) {
			for (int i = 0; i < qMin(param(0, 1), 65535); ++i) {
				print(m_lastPrinted);
			}
		}
		break;
	case 'c':
		if (onReply) {
			onReply(QByteArrayLiteral("\x1b[?62;22c"));
		}
		break;
	case 'd':
		setCursor(m_x, param(0, 1) - 1);
		break;
	case 'e':
		m_y = qMin(m_rows - 1, m_y + param(0, 1));
		m_wrapPending = false;
		break;
	case 'g':
		if (m_params.value(0, 0) <= 0) {
			if (m_x < m_tabs.size()) {
				m_tabs[m_x] = false;
			}
		} else if (m_params.value(0) == 3) {
			m_tabs.fill(false);
		}
		break;
	case 'h':
	case 'l':
		for (int p : std::as_const(m_params)) {
			if (p == 4) {
				m_insertMode = final == 'h';
			} else if (p == 20) {
				m_newLineMode = final == 'h';
			}
		}
		break;
	case 'm':
		sgr();
		break;
	case 'n':
		if (onReply) {
			if (m_params.value(0) == 5) {
				onReply(QByteArrayLiteral("\x1b[0n"));
			} else if (m_params.value(0) == 6) {
				const int row = m_originMode ? m_y - m_top : m_y;
				onReply(QStringLiteral("\x1b[%1;%2R").arg(row + 1).arg(qMin(m_x, m_cols - 1) + 1).toLatin1());
			}
		}
		break;
	case 'r': {
		const int top = param(0, 1) - 1;
		const int bottom = param(1, m_rows) - 1;
		if (top < bottom && bottom < m_rows) {
			m_top = top;
			m_bottom = bottom;
			setCursor(0, 0);
		}
		break;
	}
	case 's':
		saveCursor();
		break;
	case 'u':
		restoreCursor();
		break;
	case 't':
		// Window manipulation: report the text area size in characters (18).
		if (m_params.value(0) == 18 && onReply) {
			onReply(QStringLiteral("\x1b[8;%1;%2t").arg(m_rows).arg(m_cols).toLatin1());
		}
		break;
	default:
		break;
	}
}

void VtScreen::setMode(bool on)
{
	for (int p : std::as_const(m_params)) {
		switch (p) {
		case 1:
			m_appCursor = on;
			break;
		case 6:
			m_originMode = on;
			setCursor(0, 0);
			break;
		case 7:
			m_autoWrap = on;
			break;
		case 25:
			m_cursorVisible = on;
			break;
		case 47:
		case 1047:
			switchScreen(on, false);
			break;
		case 1048:
			on ? saveCursor() : restoreCursor();
			break;
		case 1049:
			switchScreen(on, true);
			break;
		case 1000:
		case 1002:
		case 1003:
			m_mouseMode = on ? p : MouseOff;
			break;
		case 1006:
			m_mouseSgr = on;
			break;
		case 1004:
			m_focusEvents = on;
			break;
		case 2004:
			m_bracketedPaste = on;
			break;
		default:
			break;
		}
	}
}

void VtScreen::sgr()
{
	if (m_params.isEmpty()) {
		m_params << 0;
	}
	for (int i = 0; i < m_params.size(); ++i) {
		const int p = qMax(0, m_params.at(i));
		auto extended = [&](quint32 *target) {
			const int kind = m_params.value(i + 1, -1);
			if (kind == 5) {
				*target = quint32(qBound(0, m_params.value(i + 2, 0), 255));
				i += 2;
			} else if (kind == 2) {
				// 38;2;r;g;b (a colorspace id may follow 2 with ':' syntax; accept both)
				int base = i + 2;
				if (m_params.size() - base >= 4 && m_paramText.contains(QLatin1Char(':'))) {
					++base;
				}
				const int r = qBound(0, m_params.value(base, 0), 255);
				const int g = qBound(0, m_params.value(base + 1, 0), 255);
				const int b = qBound(0, m_params.value(base + 2, 0), 255);
				*target = VtAttr::kRgbFlag | (quint32(r) << 16) | (quint32(g) << 8) | quint32(b);
				i = base + 2;
			}
		};
		switch (p) {
		case 0:
			m_attr = VtAttr();
			break;
		case 1:
			m_attr.flags |= VtAttr::Bold;
			break;
		case 2:
			m_attr.flags |= VtAttr::Dim;
			break;
		case 3:
			m_attr.flags |= VtAttr::Italic;
			break;
		case 4:
			m_attr.flags |= VtAttr::Underline;
			if (i + 1 < m_params.size() && m_paramText.contains(QStringLiteral("4:"))) {
				if (m_params.at(i + 1) == 0) {
					m_attr.flags &= ~VtAttr::Underline;
				}
				++i;
			}
			break;
		case 5:
		case 6:
			m_attr.flags |= VtAttr::Blink;
			break;
		case 7:
			m_attr.flags |= VtAttr::Inverse;
			break;
		case 8:
			m_attr.flags |= VtAttr::Hidden;
			break;
		case 9:
			m_attr.flags |= VtAttr::Strike;
			break;
		case 21:
			m_attr.flags |= VtAttr::Underline;
			break;
		case 22:
			m_attr.flags &= ~(VtAttr::Bold | VtAttr::Dim);
			break;
		case 23:
			m_attr.flags &= ~VtAttr::Italic;
			break;
		case 24:
			m_attr.flags &= ~VtAttr::Underline;
			break;
		case 25:
			m_attr.flags &= ~VtAttr::Blink;
			break;
		case 27:
			m_attr.flags &= ~VtAttr::Inverse;
			break;
		case 28:
			m_attr.flags &= ~VtAttr::Hidden;
			break;
		case 29:
			m_attr.flags &= ~VtAttr::Strike;
			break;
		case 38:
			extended(&m_attr.fg);
			break;
		case 39:
			m_attr.fg = VtAttr::kDefault;
			break;
		case 48:
			extended(&m_attr.bg);
			break;
		case 49:
			m_attr.bg = VtAttr::kDefault;
			break;
		case 53:
			m_attr.flags |= VtAttr::Overline;
			break;
		case 55:
			m_attr.flags &= ~VtAttr::Overline;
			break;
		case 58: {
			quint32 ignored = 0;
			extended(&ignored); // underline color
			break;
		}
		default:
			if (p >= 30 && p <= 37) {
				m_attr.fg = quint32(p - 30);
			} else if (p >= 40 && p <= 47) {
				m_attr.bg = quint32(p - 40);
			} else if (p >= 90 && p <= 97) {
				m_attr.fg = quint32(p - 90 + 8);
			} else if (p >= 100 && p <= 107) {
				m_attr.bg = quint32(p - 100 + 8);
			}
			break;
		}
	}
}

void VtScreen::oscDispatch()
{
	const QString osc = QString::fromUtf8(m_osc);
	m_osc.clear();
	const int semi = int(osc.indexOf(QLatin1Char(';')));
	const QString code = semi < 0 ? osc : osc.left(semi);
	const QString data = semi < 0 ? QString() : osc.mid(semi + 1);
	if (code == QLatin1String("0") || code == QLatin1String("2")) {
		m_title = data;
		if (onTitleChanged) {
			onTitleChanged();
		}
	} else if (code == QLatin1String("7")) {
		const QUrl url(data);
		const QString path = url.isLocalFile() ? url.toLocalFile() : QUrl::fromPercentEncoding(data.toUtf8());
		if (!path.isEmpty()) {
			m_cwd = path;
			if (onWorkingDirectory) {
				onWorkingDirectory(path);
			}
		}
	} else if (code == QLatin1String("133") || code == QLatin1String("633")) {
		if (data.isEmpty() || !onShellMark) {
			return;
		}
		const char kind = char(data.at(0).unicode());
		const QString rest = data.size() > 2 ? data.mid(2) : QString();
		if (kind == 'P') {
			// 633;P;Cwd=<path>
			if (rest.startsWith(QLatin1String("Cwd="))) {
				m_cwd = rest.mid(4);
				if (onWorkingDirectory) {
					onWorkingDirectory(m_cwd);
				}
			}
			return;
		}
		onShellMark(kind, rest);
	} else if ((code == QLatin1String("10") || code == QLatin1String("11")) && data == QLatin1String("?") && onReply && onColorQuery) {
		const QString value = onColorQuery(code.toInt());
		if (!value.isEmpty()) {
			onReply(QStringLiteral("\x1b]%1;%2\x1b\\").arg(code, value).toUtf8());
		}
	}
}
