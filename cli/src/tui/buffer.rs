//! A text document: rope storage, undo / redo, and the cursor operations of one view.

use ropey::Rope;
use std::path::PathBuf;
use std::time::Instant;
use unicode_segmentation::UnicodeSegmentation;

#[derive(Clone, Debug)]
struct Edit {
    at: usize, // char index
    removed: String,
    inserted: String,
    cursor_before: usize,
    cursor_after: usize,
}

pub struct Doc {
    pub rope: Rope,
    pub path: Option<PathBuf>,
    pub crlf: bool,
    pub bom: bool,
    pub readonly: bool,
    undo: Vec<Vec<Edit>>,
    redo: Vec<Vec<Edit>>,
    saved_at: usize, // undo depth when last saved
    last_edit: Option<Instant>,
    group_open: bool,
    pub version: u64,
    /// First line changed since the highlighter last looked (None: nothing changed).
    pub dirty_from: Option<usize>,
}

impl Doc {
    pub fn new(text: &str, path: Option<PathBuf>) -> Doc {
        let bom = text.starts_with('\u{feff}');
        let body = text.trim_start_matches('\u{feff}');
        let crlf = body.contains("\r\n");
        Doc {
            rope: Rope::from_str(&if crlf { body.replace("\r\n", "\n") } else { body.to_string() }),
            path,
            crlf,
            bom,
            readonly: false,
            undo: Vec::new(),
            redo: Vec::new(),
            saved_at: 0,
            last_edit: None,
            group_open: false,
            version: 0,
            dirty_from: None,
        }
    }

    pub fn open(path: PathBuf) -> std::io::Result<Doc> {
        let bytes = match std::fs::read(&path) {
            Ok(b) => b,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => Vec::new(), // a new file
            Err(e) => return Err(e),
        };
        let text = String::from_utf8(bytes).unwrap_or_else(|e| String::from_utf8_lossy(e.as_bytes()).into_owned());
        Ok(Doc::new(&text, Some(path)))
    }

    pub fn modified(&self) -> bool {
        self.undo.len() != self.saved_at
    }

    pub fn text(&self) -> String {
        let s = self.rope.to_string();
        let mut out = if self.crlf { s.replace('\n', "\r\n") } else { s };
        if self.bom {
            out.insert(0, '\u{feff}');
        }
        out
    }

    pub fn save(&mut self, trim: bool, final_newline: bool) -> std::io::Result<()> {
        let path = self.path.clone().ok_or_else(|| std::io::Error::other("no file name"))?;
        if trim || final_newline {
            let mut s: String = self.rope.to_string();
            if trim {
                s = s.lines().map(str::trim_end).collect::<Vec<_>>().join("\n") + if s.ends_with('\n') { "\n" } else { "" };
            }
            if final_newline && !s.ends_with('\n') && !s.is_empty() {
                s.push('\n');
            }
            if s != self.rope.to_string() {
                let len = self.rope.len_chars();
                self.replace(0, len, &s, 0, 0);
                self.close_group();
            }
        }
        if let Some(dir) = path.parent().filter(|d| !d.as_os_str().is_empty()) {
            std::fs::create_dir_all(dir)?;
        }
        std::fs::write(&path, self.text())?;
        self.saved_at = self.undo.len();
        Ok(())
    }

    pub fn line_count(&self) -> usize {
        self.rope.len_lines()
    }

    /// The line's text without its newline.
    pub fn line(&self, i: usize) -> String {
        if i >= self.rope.len_lines() {
            return String::new();
        }
        let l = self.rope.line(i).to_string();
        l.trim_end_matches(['\n', '\r']).to_string()
    }

    pub fn line_len(&self, i: usize) -> usize {
        self.line(i).chars().count()
    }

    pub fn pos_to_lc(&self, pos: usize) -> (usize, usize) {
        let pos = pos.min(self.rope.len_chars());
        let line = self.rope.char_to_line(pos);
        (line, pos - self.rope.line_to_char(line))
    }

    pub fn lc_to_pos(&self, line: usize, col: usize) -> usize {
        let line = line.min(self.rope.len_lines().saturating_sub(1));
        self.rope.line_to_char(line) + col.min(self.line_len(line))
    }

    pub fn slice(&self, a: usize, b: usize) -> String {
        let (a, b) = (a.min(b), a.max(b));
        self.rope.slice(a.min(self.rope.len_chars())..b.min(self.rope.len_chars())).to_string()
    }

    /// Replace chars a..b with text. Typing in quick succession is undone as one step.
    pub fn replace(&mut self, a: usize, b: usize, text: &str, cursor_before: usize, cursor_after: usize) {
        if self.readonly {
            return;
        }
        let (a, b) = (a.min(b).min(self.rope.len_chars()), a.max(b).min(self.rope.len_chars()));
        let removed = self.rope.slice(a..b).to_string();
        if removed.is_empty() && text.is_empty() {
            return;
        }
        self.rope.remove(a..b);
        self.rope.insert(a, text);
        let edit = Edit { at: a, removed, inserted: text.to_string(), cursor_before, cursor_after };
        let now = Instant::now();
        let typing = text.chars().count() == 1 && edit.removed.is_empty() && !text.contains(char::is_whitespace);
        let join = self.group_open && typing && self.last_edit.is_some_and(|t| now.duration_since(t).as_millis() < 800) && self.undo.len() > self.saved_at;
        if join {
            self.undo.last_mut().unwrap().push(edit);
        } else {
            self.undo.push(vec![edit]);
        }
        self.group_open = typing;
        self.last_edit = Some(now);
        self.redo.clear();
        self.touched(self.rope.char_to_line(a));
    }

    pub fn close_group(&mut self) {
        self.group_open = false;
    }

    fn touched(&mut self, line: usize) {
        self.version += 1;
        self.dirty_from = Some(self.dirty_from.map_or(line, |d| d.min(line)));
    }

    /// Returns the cursor position to restore.
    pub fn undo(&mut self) -> Option<usize> {
        let group = self.undo.pop()?;
        let mut cursor = 0;
        for e in group.iter().rev() {
            let end = e.at + e.inserted.chars().count();
            self.rope.remove(e.at..end);
            self.rope.insert(e.at, &e.removed);
            cursor = e.cursor_before;
            self.touched(self.rope.char_to_line(e.at.min(self.rope.len_chars())));
        }
        self.redo.push(group);
        self.group_open = false;
        Some(cursor)
    }

    pub fn redo(&mut self) -> Option<usize> {
        let group = self.redo.pop()?;
        let mut cursor = 0;
        for e in &group {
            let end = e.at + e.removed.chars().count();
            self.rope.remove(e.at..end);
            self.rope.insert(e.at, &e.inserted);
            cursor = e.cursor_after;
            self.touched(self.rope.char_to_line(e.at.min(self.rope.len_chars())));
        }
        self.undo.push(group);
        self.group_open = false;
        Some(cursor)
    }

    pub fn char_at(&self, pos: usize) -> Option<char> {
        (pos < self.rope.len_chars()).then(|| self.rope.char(pos))
    }

    /// Start of the word left of pos (Ctrl+Left).
    pub fn word_left(&self, pos: usize) -> usize {
        let mut p = pos;
        while p > 0 && self.char_at(p - 1).is_some_and(char::is_whitespace) {
            p -= 1;
        }
        let word = p > 0 && self.char_at(p - 1).is_some_and(is_word);
        while p > 0 && self.char_at(p - 1).is_some_and(|c| !c.is_whitespace() && is_word(c) == word) {
            p -= 1;
        }
        p
    }

    pub fn word_right(&self, pos: usize) -> usize {
        let len = self.rope.len_chars();
        let mut p = pos;
        while p < len && self.char_at(p).is_some_and(char::is_whitespace) {
            p += 1;
        }
        let word = self.char_at(p).is_some_and(is_word);
        while p < len && self.char_at(p).is_some_and(|c| !c.is_whitespace() && is_word(c) == word) {
            p += 1;
        }
        p
    }

    pub fn word_at(&self, pos: usize) -> (usize, usize) {
        let mut a = pos;
        let mut b = pos;
        while a > 0 && self.char_at(a - 1).is_some_and(is_word) {
            a -= 1;
        }
        while self.char_at(b).is_some_and(is_word) {
            b += 1;
        }
        (a, b)
    }

    /// Position of the bracket matching the one at (or just before) pos.
    pub fn matching_bracket(&self, pos: usize) -> Option<(usize, usize)> {
        let pairs = [('(', ')'), ('[', ']'), ('{', '}')];
        for at in [pos, pos.wrapping_sub(1)] {
            let Some(c) = self.char_at(at) else { continue };
            for (open, close) in pairs {
                let (forward, me, other) = if c == open {
                    (true, open, close)
                } else if c == close {
                    (false, close, open)
                } else {
                    continue;
                };
                let mut depth = 0i32;
                let mut p = at;
                for _ in 0..50_000 {
                    let ch = self.char_at(p)?;
                    if ch == me {
                        depth += 1;
                    } else if ch == other {
                        depth -= 1;
                        if depth == 0 {
                            return Some((at, p));
                        }
                    }
                    if forward {
                        p += 1;
                    } else if p == 0 {
                        return None;
                    } else {
                        p -= 1;
                    }
                }
                return None;
            }
        }
        None
    }
}

pub fn is_word(c: char) -> bool {
    c.is_alphanumeric() || c == '_'
}

/// Display width of text with tabs expanded, starting at display column `start`.
pub fn display_width(s: &str, tab: usize, start: usize) -> usize {
    let mut col = start;
    for g in s.graphemes(true) {
        if g == "\t" {
            col += tab - col % tab;
        } else {
            col += unicode_width::UnicodeWidthStr::width(g).max(if g.chars().all(|c| c.is_control()) { 0 } else { 1 });
        }
    }
    col - start
}

/// The char column in `line` at display column `target` (for moving up and down).
pub fn col_for_display(line: &str, target: usize, tab: usize) -> usize {
    let mut col = 0;
    for (i, c) in line.chars().enumerate() {
        let w = if c == '\t' { tab - col % tab } else { unicode_width::UnicodeWidthChar::width(c).unwrap_or(0) };
        if col + w > target {
            return i;
        }
        col += w;
    }
    line.chars().count()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn edits_undo_redo() {
        let mut d = Doc::new("hello\r\nworld\r\n", None);
        assert!(d.crlf);
        assert_eq!(d.line(1), "world");
        d.replace(5, 5, "!", 5, 6);
        assert_eq!(d.line(0), "hello!");
        assert!(d.modified());
        d.close_group();
        d.replace(0, 5, "bye", 0, 3);
        assert_eq!(d.undo(), Some(0));
        assert_eq!(d.line(0), "hello!");
        assert_eq!(d.undo(), Some(5));
        assert!(!d.modified());
        assert_eq!(d.redo(), Some(6));
        assert_eq!(d.text(), "hello!\r\nworld\r\n");
    }

    #[test]
    fn typing_groups_and_words() {
        let mut d = Doc::new("", None);
        for (i, c) in "abc".chars().enumerate() {
            d.replace(i, i, &c.to_string(), i, i + 1);
        }
        d.undo();
        assert_eq!(d.rope.to_string(), "");
        let d = Doc::new("foo_bar  baz(qux)", None);
        assert_eq!(d.word_right(0), 7);
        assert_eq!(d.word_left(12), 9);
        assert_eq!(d.word_at(10), (9, 12));
        assert_eq!(d.matching_bracket(12), Some((12, 16)));
        assert_eq!(display_width("a\tb한", 4, 0), 7);
        assert_eq!(col_for_display("한글a", 3, 4), 1);
    }
}
