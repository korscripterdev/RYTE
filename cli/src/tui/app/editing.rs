//! Editing: clipboard, typing, lines, comments, selections, cursor movement.

use super::*;

impl App {
    pub(super) fn git_result(&mut self, r: anyhow::Result<String>) {
        if let Err(e) = r {
            self.say(&e.to_string(), true);
        }
        self.refresh_git();
    }

    pub fn git_diff_tab(&mut self, path: &Path) {
        let rel = path.strip_prefix(&self.root).unwrap_or(path).display().to_string().replace('\\', "/");
        let old = tools::vcs::git_output(&["show", &format!("HEAD:{rel}")], Some(&self.root)).unwrap_or_default();
        let new = tools::vcs::read_text(path).unwrap_or_default();
        self.add_tab(Tab::Diff(diff_tab(format!("{} (HEAD ↔ {})", file_name(path), tr("working tree")), &old, &new)));
    }

    // ---------------------------------------------------------------- clipboard

    pub fn copy_text(&mut self, text: String) {
        if !crate::clipboard::copy(&text) {
            self.osc52 = Some(crate::clipboard::osc52(&text));
        }
        self.clipboard = text;
    }

    pub(super) fn copy_cut(&mut self, cut: bool) {
        let Some(t) = self.text() else {
            if let Some(Tab::Page(p)) = self.tab() {
                let all: String = p.lines.iter().map(|l| l.iter().map(|(s, _)| s.as_str()).collect::<String>()).collect::<Vec<_>>().join("\n");
                self.copy_text(all);
            }
            return;
        };
        let (a, b, whole_line) = match t.anchor.filter(|a| *a != t.cursor) {
            Some(a) => (a.min(t.cursor), a.max(t.cursor), false),
            None => {
                // No selection: the whole line, like VS Code.
                let d = t.doc.borrow();
                let (l, _) = d.pos_to_lc(t.cursor);
                let start = d.lc_to_pos(l, 0);
                let end = if l + 1 < d.line_count() { d.lc_to_pos(l + 1, 0) } else { d.rope.len_chars() };
                (start, end, true)
            }
        };
        let text = t.doc.borrow().slice(a, b);
        let text = if whole_line && !text.ends_with('\n') { text + "\n" } else { text };
        if cut {
            let c = t.cursor;
            t.doc.borrow_mut().replace(a, b, "", c, a);
            t.cursor = a;
            t.anchor = None;
        }
        self.copy_text(text);
    }

    pub(super) fn paste(&mut self) {
        let text = crate::clipboard::paste().filter(|s| !s.is_empty()).unwrap_or_else(|| self.clipboard.clone());
        self.insert(&text);
    }

    // ---------------------------------------------------------------- editing

    pub fn insert(&mut self, s: &str) {
        let Some(t) = self.text() else { return };
        let (a, b) = t.anchor.map_or((t.cursor, t.cursor), |a| (a.min(t.cursor), a.max(t.cursor)));
        let n = s.chars().count();
        let c = t.cursor;
        t.doc.borrow_mut().replace(a, b, s, c, a + n);
        t.cursor = a + n;
        t.anchor = None;
        t.want_col = None;
    }

    pub(super) fn indent_unit(&self) -> String {
        if self.insert_spaces {
            " ".repeat(self.tab_size)
        } else {
            "\t".into()
        }
    }

    pub fn newline(&mut self) {
        let Some(t) = self.text() else { return };
        let (l, col) = t.doc.borrow().pos_to_lc(t.cursor);
        let line = t.doc.borrow().line(l);
        let indent: String = line.chars().take_while(|c| *c == ' ' || *c == '\t').collect();
        let before: String = line.chars().take(col).collect();
        let opens = before.trim_end().ends_with(['{', '[', '(', ':']);
        let unit = self.indent_unit();
        let extra = if opens { unit } else { String::new() };
        self.insert(&format!("\n{indent}{extra}"));
        if let Some(t) = self.text() {
            t.doc.borrow_mut().close_group();
        }
    }

    pub fn backspace(&mut self, word: bool) {
        let unit = self.tab_size;
        let Some(t) = self.text() else { return };
        if t.anchor.is_some_and(|a| a != t.cursor) {
            self.insert("");
            return;
        }
        if t.cursor == 0 {
            return;
        }
        let d = t.doc.borrow();
        let start = if word {
            d.word_left(t.cursor)
        } else {
            // Inside leading spaces, remove back to the previous tab stop.
            let (l, col) = d.pos_to_lc(t.cursor);
            let line = d.line(l);
            let lead = line.chars().take(col).all(|c| c == ' ');
            if lead && col > 0 {
                t.cursor - ((col - 1) % unit + 1)
            } else {
                t.cursor - 1
            }
        };
        drop(d);
        let c = t.cursor;
        t.doc.borrow_mut().replace(start, c, "", c, start);
        t.cursor = start;
        t.anchor = None;
        t.want_col = None;
    }

    pub fn delete(&mut self, word: bool) {
        let Some(t) = self.text() else { return };
        if t.anchor.is_some_and(|a| a != t.cursor) {
            self.insert("");
            return;
        }
        let end = if word { t.doc.borrow().word_right(t.cursor) } else { (t.cursor + 1).min(t.doc.borrow().rope.len_chars()) };
        let c = t.cursor;
        t.doc.borrow_mut().replace(c, end, "", c, c);
        t.anchor = None;
    }

    pub(super) fn selected_lines(t: &TextTab) -> (usize, usize) {
        let d = t.doc.borrow();
        let (a, b) = t.anchor.map_or((t.cursor, t.cursor), |a| (a.min(t.cursor), a.max(t.cursor)));
        let (la, _) = d.pos_to_lc(a);
        let (mut lb, cb) = d.pos_to_lc(b);
        if lb > la && cb == 0 {
            lb -= 1; // a selection ending at a line start does not include that line
        }
        (la, lb)
    }

    pub fn indent(&mut self, out: bool) {
        let unit = self.indent_unit();
        let tab = self.tab_size;
        let Some(t) = self.text() else { return };
        if t.anchor.is_none_or(|a| a == t.cursor) && !out {
            let (_, col) = t.doc.borrow().pos_to_lc(t.cursor);
            let fill = if unit == "\t" { "\t".to_string() } else { " ".repeat(tab - col % tab) };
            self.insert(&fill);
            return;
        }
        let (la, lb) = Self::selected_lines(t);
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let start = d.lc_to_pos(la, 0);
        let end = d.lc_to_pos(lb, usize::MAX);
        let block = d.slice(start, end);
        let new: Vec<String> = block
            .split('\n')
            .map(|l| {
                if out {
                    let n = l.chars().take_while(|c| *c == ' ').count().min(tab);
                    if let Some(rest) = l.strip_prefix('\t') {
                        rest.to_string()
                    } else {
                        l[n..].to_string()
                    }
                } else if l.is_empty() {
                    l.to_string()
                } else {
                    format!("{unit}{l}")
                }
            })
            .collect();
        let joined = new.join("\n");
        let len = joined.chars().count();
        d.replace(start, end, &joined, c, start + len);
        drop(d);
        t.anchor = Some(start);
        t.cursor = start + len;
    }

    pub(super) fn comment_token(&self) -> Option<&'static str> {
        let Some(Tab::Text(t)) = self.tab() else { return None };
        let name = t.hl.borrow().syntax_name().to_string();
        let path = t.doc.borrow().path.clone();
        let ext = path.as_ref().and_then(|p| p.extension()).and_then(|e| e.to_str()).unwrap_or("").to_string();
        Some(match (name.as_str(), ext.as_str()) {
            (_, "toml" | "ini" | "cfg" | "conf" | "yaml" | "yml" | "cmake") => "#",
            ("Python" | "Ruby" | "Perl" | "Bourne Again Shell (bash)" | "Shell-Unix-Generic" | "YAML" | "Makefile" | "R" | "Ruby on Rails", _) => "#",
            ("SQL" | "Lua" | "Haskell", _) => "--",
            ("Lisp" | "Clojure", _) => ";",
            ("LaTeX" | "TeX" | "Matlab" | "Erlang", _) => "%",
            ("Batch File", _) => "REM",
            ("HTML" | "XML" | "Markdown" | "Plain Text", _) => return None,
            _ => "//",
        })
    }

    pub(super) fn toggle_comment(&mut self) {
        let Some(token) = self.comment_token() else {
            self.say(tr("This language has no line comments"), true);
            return;
        };
        let Some(t) = self.text() else { return };
        let (la, lb) = Self::selected_lines(t);
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let lines: Vec<String> = (la..=lb).map(|i| d.line(i)).collect();
        let all = lines.iter().filter(|l| !l.trim().is_empty()).all(|l| l.trim_start().starts_with(token));
        let indent = lines.iter().filter(|l| !l.trim().is_empty()).map(|l| l.chars().take_while(|c| c.is_whitespace()).count()).min().unwrap_or(0);
        let new: Vec<String> = lines
            .iter()
            .map(|l| {
                if l.trim().is_empty() {
                    l.clone()
                } else if all {
                    let i = l.find(token).unwrap();
                    let after = &l[i + token.len()..];
                    format!("{}{}", &l[..i], after.strip_prefix(' ').unwrap_or(after))
                } else {
                    let (head, tail) = l.split_at(l.char_indices().nth(indent).map(|(b, _)| b).unwrap_or(l.len()));
                    format!("{head}{token} {tail}")
                }
            })
            .collect();
        let start = d.lc_to_pos(la, 0);
        let end = d.lc_to_pos(lb, usize::MAX);
        let joined = new.join("\n");
        d.replace(start, end, &joined, c, c);
        d.close_group();
        let len = d.rope.len_chars();
        drop(d);
        if t.anchor.is_some() {
            t.anchor = Some(start);
            t.cursor = (start + joined.chars().count()).min(len);
        } else {
            let (l, col) = (la, 0);
            let _ = (l, col);
            t.cursor = c.min(len);
        }
    }

    pub(super) fn duplicate_line(&mut self, up: bool) {
        let Some(t) = self.text() else { return };
        let (la, lb) = Self::selected_lines(t);
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let start = d.lc_to_pos(la, 0);
        let end = d.lc_to_pos(lb, usize::MAX);
        let block = d.slice(start, end);
        let n = block.chars().count() + 1;
        d.replace(end, end, &format!("\n{block}"), c, c + if up { 0 } else { n });
        d.close_group();
        drop(d);
        if !up {
            t.cursor += n;
            if let Some(a) = t.anchor.as_mut() {
                *a += n;
            }
        }
    }

    pub(super) fn delete_line(&mut self) {
        let Some(t) = self.text() else { return };
        let (la, lb) = Self::selected_lines(t);
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let total = d.line_count();
        let start = if lb + 1 >= total && la > 0 { d.lc_to_pos(la - 1, usize::MAX) } else { d.lc_to_pos(la, 0) };
        let end = if lb + 1 < total { d.lc_to_pos(lb + 1, 0) } else { d.rope.len_chars() };
        d.replace(start, end, "", c, start);
        d.close_group();
        let pos = d.lc_to_pos(la.min(d.line_count().saturating_sub(1)), 0);
        drop(d);
        t.cursor = pos;
        t.anchor = None;
    }

    pub(super) fn move_line(&mut self, dir: isize) {
        let Some(t) = self.text() else { return };
        let (la, lb) = Self::selected_lines(t);
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let total = d.line_count();
        if (dir < 0 && la == 0) || (dir > 0 && lb + 1 >= total) {
            return;
        }
        let (other, block_start, block_end) = if dir < 0 { (la - 1, la - 1, lb) } else { (lb + 1, la, lb + 1) };
        let lines: Vec<String> = (block_start..=block_end).map(|i| d.line(i)).collect();
        let moved_line = d.line(other);
        let new: Vec<String> = if dir < 0 {
            lines[1..].iter().cloned().chain([moved_line]).collect()
        } else {
            [moved_line].into_iter().chain(lines[..lines.len() - 1].iter().cloned()).collect()
        };
        let start = d.lc_to_pos(block_start, 0);
        let end = d.lc_to_pos(block_end, usize::MAX);
        let shift = d.line_len(other) + 1;
        let new_cursor = if dir < 0 { c - shift } else { c + shift };
        d.replace(start, end, &new.join("\n"), c, new_cursor);
        d.close_group();
        drop(d);
        t.cursor = new_cursor;
        if let Some(a) = t.anchor.as_mut() {
            *a = if dir < 0 { *a - shift } else { *a + shift };
        }
    }

    pub(super) fn join_lines(&mut self) {
        let Some(t) = self.text() else { return };
        let (la, lb) = Self::selected_lines(t);
        let lb = if lb == la { la + 1 } else { lb };
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        if lb >= d.line_count() {
            return;
        }
        let start = d.lc_to_pos(la, 0);
        let end = d.lc_to_pos(lb, usize::MAX);
        let joined = (la..=lb).map(|i| d.line(i)).enumerate().map(|(i, l)| if i == 0 { l.trim_end().to_string() } else { l.trim().to_string() }).filter(|s| !s.is_empty()).collect::<Vec<_>>().join(" ");
        d.replace(start, end, &joined, c, c);
        drop(d);
        t.anchor = None;
    }

    pub(super) fn select_word_or_next(&mut self) {
        let Some(t) = self.text() else { return };
        match t.anchor.filter(|a| *a != t.cursor) {
            None => {
                let (a, b) = t.doc.borrow().word_at(t.cursor);
                if a < b {
                    t.anchor = Some(a);
                    t.cursor = b;
                }
            }
            Some(a) => {
                // Next occurrence of the selected text.
                let (s, e) = (a.min(t.cursor), a.max(t.cursor));
                let needle = t.doc.borrow().slice(s, e);
                let text = t.doc.borrow().rope.to_string();
                let from_byte = t.doc.borrow().rope.char_to_byte(e);
                let found = text[from_byte..].find(&needle).map(|i| from_byte + i).or_else(|| text.find(&needle));
                if let Some(byte) = found {
                    let start = t.doc.borrow().rope.byte_to_char(byte);
                    t.anchor = Some(start);
                    t.cursor = start + needle.chars().count();
                }
            }
        }
    }

    pub(super) fn transform_selection(&mut self, f: impl Fn(&str) -> String) {
        let Some(t) = self.text() else { return };
        let (a, b) = match t.anchor.filter(|a| *a != t.cursor) {
            Some(a) => (a.min(t.cursor), a.max(t.cursor)),
            None => t.doc.borrow().word_at(t.cursor),
        };
        let s = f(&t.doc.borrow().slice(a, b));
        let c = t.cursor;
        t.doc.borrow_mut().replace(a, b, &s, c, c);
        t.anchor = Some(a);
        t.cursor = a + s.chars().count();
    }

    pub(super) fn transform_lines(&mut self, f: impl Fn(Vec<String>) -> Vec<String>) {
        let Some(t) = self.text() else { return };
        let (mut la, mut lb) = Self::selected_lines(t);
        if la == lb {
            la = 0;
            lb = t.doc.borrow().line_count().saturating_sub(1);
        }
        let c = t.cursor;
        let mut d = t.doc.borrow_mut();
        let lines: Vec<String> = (la..=lb).map(|i| d.line(i)).collect();
        let start = d.lc_to_pos(la, 0);
        let end = d.lc_to_pos(lb, usize::MAX);
        d.replace(start, end, &f(lines).join("\n"), c, c);
    }

    pub(super) fn transform_doc(&mut self, f: impl Fn(&str) -> Result<String, String>) {
        let Some(t) = self.text() else { return };
        let text = t.doc.borrow().rope.to_string();
        match f(&text) {
            Ok(new) if new != text => {
                let c = t.cursor;
                let len = t.doc.borrow().rope.len_chars();
                t.doc.borrow_mut().replace(0, len, &new, c, c);
                t.cursor = c.min(t.doc.borrow().rope.len_chars());
                t.anchor = None;
            }
            Ok(_) => {}
            Err(e) => self.say(&e, true),
        }
    }

    /// Cursor movement; `select` extends the selection.
    pub fn move_to(&mut self, pos: usize, select: bool, keep_col: bool) {
        let Some(t) = self.text() else { return };
        if select {
            if t.anchor.is_none() {
                t.anchor = Some(t.cursor);
            }
        } else {
            t.anchor = None;
        }
        t.cursor = pos.min(t.doc.borrow().rope.len_chars());
        if !keep_col {
            t.want_col = None;
        }
        t.doc.borrow_mut().close_group();
    }

    pub fn vertical(&mut self, lines: isize, select: bool) {
        let tab = self.tab_size;
        let Some(t) = self.text() else { return };
        let d = t.doc.borrow();
        let (l, c) = d.pos_to_lc(t.cursor);
        let line_text = d.line(l);
        let col = t.want_col.unwrap_or_else(|| display_width(&line_text.chars().take(c).collect::<String>(), tab, 0));
        let target = (l as isize + lines).clamp(0, d.line_count() as isize - 1) as usize;
        let pos = if target == l && lines < 0 {
            0
        } else if target == l && lines > 0 {
            d.rope.len_chars()
        } else {
            d.lc_to_pos(target, col_for_display(&d.line(target), col, tab))
        };
        drop(d);
        t.want_col = Some(col);
        self.move_to(pos, select, true);
    }

    // ---------------------------------------------------------------- find
}
