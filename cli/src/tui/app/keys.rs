//! Key handling for each part of the window.

use super::*;

impl App {
    pub fn selected_node(&self) -> Option<&Node> {
        self.nodes.get(self.node_sel)
    }

    pub fn target_dir(&self) -> PathBuf {
        match self.selected_node() {
            Some(n) if n.dir => n.path.clone(),
            Some(n) => n.path.parent().map(Path::to_path_buf).unwrap_or_else(|| self.root.clone()),
            None => self.root.clone(),
        }
    }

    pub fn reveal(&mut self, path: &Path) {
        let mut p = path.parent();
        while let Some(dir) = p {
            if !dir.starts_with(&self.root) {
                break;
            }
            self.expanded.insert(dir.to_path_buf());
            p = dir.parent();
        }
        self.refresh_tree();
        if let Some(i) = self.nodes.iter().position(|n| n.path == path) {
            self.node_sel = i;
        }
    }

    // ---------------------------------------------------------------- keys

    /// Keys handled while the panel's terminal has focus. Only keys a shell never needs are taken.
    pub(super) fn terminal_takes(k: &KeyEvent) -> bool {
        let m = k.modifiers;
        let shift_ctrl = m.contains(KeyModifiers::CONTROL) && m.contains(KeyModifiers::SHIFT);
        matches!(k.code, KeyCode::F(_)) || shift_ctrl || (m.contains(KeyModifiers::CONTROL) && matches!(k.code, KeyCode::Char('j') | KeyCode::Char('`') | KeyCode::Char(' ') | KeyCode::PageUp | KeyCode::PageDown | KeyCode::Null))
            || (m.contains(KeyModifiers::ALT) && matches!(k.code, KeyCode::Char('0'..='4') | KeyCode::Char('t') | KeyCode::Char('v')))
            || (m.contains(KeyModifiers::CONTROL) && m.contains(KeyModifiers::ALT) && matches!(k.code, KeyCode::Up | KeyCode::Down))
    }

    pub fn key(&mut self, k: KeyEvent) {
        if self.overlay.is_some() {
            self.overlay_key(k);
            return;
        }
        // Scrollback in the terminal.
        if self.focus == Focus::Panel && k.modifiers.contains(KeyModifiers::SHIFT) && matches!(k.code, KeyCode::PageUp | KeyCode::PageDown) {
            let h = self.panel_area.1 as isize;
            if let Some(t) = self.terminals.get_mut(self.term) {
                t.scroll_by(if k.code == KeyCode::PageUp { h } else { -h });
            }
            return;
        }
        if self.focus == Focus::Panel && !self.terminals.is_empty() && !Self::terminal_takes(&k) {
            if let Some(t) = self.terminals.get_mut(self.term) {
                if t.exited.is_some() && k.code == KeyCode::Enter {
                    self.run("terminal.kill");
                    return;
                }
                t.key(k);
            }
            return;
        }
        // Keys the find bar and side bar use themselves come before commands.
        if self.focus == Focus::Editor && self.find.is_some() && self.find_key(k) {
            return;
        }
        if self.focus == Focus::Sidebar && self.side == SideView::Search && self.search.field < 2 && self.search_key(k) {
            return;
        }
        if let Some(id) = commands::command_for(&k) {
            // In the side bar, Ctrl+C copies the path rather than editor text.
            if !(self.focus == Focus::Sidebar && matches!(id, "edit.copy" | "edit.paste" | "edit.cut")) {
                self.run(id);
                return;
            }
        }
        if k.modifiers.contains(KeyModifiers::ALT) && !k.modifiers.contains(KeyModifiers::CONTROL) {
            if let KeyCode::Char(c) = k.code {
                // Alt+letter opens the menu that starts with it.
                if let Some(i) = MENUS.iter().position(|m| tr(m).to_lowercase().starts_with(c.to_ascii_lowercase()) || m.to_lowercase().starts_with(c.to_ascii_lowercase())) {
                    self.overlay = Some(Overlay::Menu { menu: i, item: 0 });
                    return;
                }
            }
        }
        match self.focus {
            Focus::Sidebar => self.sidebar_key(k),
            Focus::Editor => self.editor_key(k),
            Focus::Panel => {
                if k.code == KeyCode::Esc {
                    self.focus = Focus::Editor;
                }
            }
        }
    }

    pub(super) fn find_key(&mut self, k: KeyEvent) -> bool {
        let alt = k.modifiers.contains(KeyModifiers::ALT);
        let shift = k.modifiers.contains(KeyModifiers::SHIFT);
        let ctrl = k.modifiers.contains(KeyModifiers::CONTROL);
        let f = self.find.as_mut().unwrap();
        match k.code {
            KeyCode::Esc => {
                self.find = None;
                return true;
            }
            // Ctrl+Alt+Enter as in VS Code; most terminals can only send Alt+Enter.
            KeyCode::Enter if alt => {
                if f.replace_on {
                    let n = f.matches.len();
                    self.overlay = Some(Overlay::Confirm { message: trf("Replace all %1 matches?", &[&n.to_string()]), kind: ConfirmKind::ReplaceAll, save_option: false });
                }
                return true;
            }
            KeyCode::Enter if f.on_replace => {
                self.replace_one();
                return true;
            }
            KeyCode::Enter => {
                self.find_step(if shift { -1 } else { 1 });
                return true;
            }
            KeyCode::Tab | KeyCode::BackTab if f.replace_on => {
                f.on_replace = !f.on_replace;
                return true;
            }
            KeyCode::Char('c') if alt => f.case = !f.case,
            KeyCode::Char('r') if alt => f.regex = !f.regex,
            KeyCode::Char('w') if alt => f.word = !f.word,
            _ => {
                let field = if f.on_replace { &mut f.replace } else { &mut f.query };
                if !(ctrl && matches!(k.code, KeyCode::Char(_))) && field.key(k) {
                    if !f.on_replace {
                        f.version = u64::MAX;
                        self.update_find();
                        // Jump to the first match at or after the cursor while typing.
                        let target = self.find.as_ref().and_then(|f| f.matches.get(f.current).copied());
                        if let (Some((a, b)), Some(t)) = (target, self.text()) {
                            t.anchor = Some(a);
                            t.cursor = b;
                        }
                    }
                    return true;
                }
                return false;
            }
        }
        f.version = u64::MAX;
        self.update_find();
        true
    }

    pub(super) fn search_key(&mut self, k: KeyEvent) -> bool {
        let alt = k.modifiers.contains(KeyModifiers::ALT);
        let s = &mut self.search;
        match k.code {
            KeyCode::Enter if alt && !s.replace.text.is_empty() || (k.modifiers.contains(KeyModifiers::CONTROL) && alt && k.code == KeyCode::Enter) => {
                self.replace_in_files();
            }
            KeyCode::Enter => self.run_search(),
            KeyCode::Tab => s.field = (s.field + 1) % 3,
            KeyCode::BackTab => s.field = (s.field + 2) % 3,
            KeyCode::Down if !s.results.is_empty() => s.field = 2,
            KeyCode::Esc => self.focus = Focus::Editor,
            KeyCode::Char('c') if alt => s.case = !s.case,
            KeyCode::Char('r') if alt => s.regex = !s.regex,
            KeyCode::Char('w') if alt => s.word = !s.word,
            _ => {
                let field = if s.field == 0 { &mut s.query } else { &mut s.replace };
                if k.modifiers.contains(KeyModifiers::CONTROL) && matches!(k.code, KeyCode::Char(_)) {
                    return false;
                }
                return field.key(k);
            }
        }
        true
    }

    pub(super) fn replace_in_files(&mut self) {
        let s = &self.search;
        let Ok(re) = tools::files::build_regex(&s.query.text, s.regex, !s.case, s.word) else { return };
        let rep = if s.regex { s.replace.text.clone() } else { s.replace.text.replace('$', "$$") };
        let files: std::collections::BTreeSet<PathBuf> = s.results.iter().map(|m| m.path.clone()).collect();
        let mut n = 0;
        for f in &files {
            // Open documents are changed in the editor (undoable); others on disk.
            let open = self.groups.iter().flat_map(|g| g.tabs.iter()).find_map(|t| match t {
                Tab::Text(t) if t.doc.borrow().path.as_deref() == Some(f.as_path()) => Some(t.doc.clone()),
                _ => None,
            });
            match open {
                Some(doc) => {
                    let text = doc.borrow().rope.to_string();
                    let new = re.replace_all(&text, rep.as_str()).into_owned();
                    if new != text {
                        let len = doc.borrow().rope.len_chars();
                        doc.borrow_mut().replace(0, len, &new, 0, 0);
                        n += 1;
                    }
                }
                None => {
                    if let Ok(text) = std::fs::read_to_string(f) {
                        let new = re.replace_all(&text, rep.as_str());
                        if new != text && std::fs::write(f, new.as_bytes()).is_ok() {
                            n += 1;
                        }
                    }
                }
            }
        }
        self.say(&trf("Replaced in %1 file(s)", &[&n.to_string()]), false);
        self.run_search();
    }

    pub(super) fn sidebar_key(&mut self, k: KeyEvent) {
        let page = self.term_size.1.saturating_sub(6) as usize;
        match self.side {
            SideView::Explorer => {
                let n = self.nodes.len();
                match k.code {
                    KeyCode::Up | KeyCode::Char('k') => self.node_sel = self.node_sel.saturating_sub(1),
                    KeyCode::Down | KeyCode::Char('j') => self.node_sel = (self.node_sel + 1).min(n.saturating_sub(1)),
                    KeyCode::PageUp => self.node_sel = self.node_sel.saturating_sub(page),
                    KeyCode::PageDown => self.node_sel = (self.node_sel + page).min(n.saturating_sub(1)),
                    KeyCode::Home | KeyCode::Char('g') => self.node_sel = 0,
                    KeyCode::End | KeyCode::Char('G') => self.node_sel = n.saturating_sub(1),
                    KeyCode::Left | KeyCode::Char('h') => {
                        if let Some(node) = self.selected_node() {
                            let p = node.path.clone();
                            if node.dir && self.expanded.contains(&p) {
                                self.expanded.remove(&p);
                                self.refresh_tree();
                            } else if let Some(parent) = p.parent() {
                                if let Some(i) = self.nodes.iter().position(|x| x.path == parent) {
                                    self.node_sel = i;
                                }
                            }
                        }
                    }
                    KeyCode::Right | KeyCode::Char('l') | KeyCode::Enter | KeyCode::Char(' ') => {
                        if let Some(node) = self.selected_node() {
                            let p = node.path.clone();
                            if node.dir {
                                if k.code == KeyCode::Enter && self.expanded.contains(&p) {
                                    self.expanded.remove(&p);
                                } else {
                                    self.expanded.insert(p);
                                }
                                self.refresh_tree();
                            } else {
                                self.open(&p);
                                if k.code == KeyCode::Char(' ') {
                                    self.focus = Focus::Sidebar; // preview without leaving the tree
                                }
                            }
                        }
                    }
                    KeyCode::Char('n') => {
                        let d = self.target_dir();
                        self.overlay = Some(Overlay::Prompt { title: trf("New file in %1", &[&file_name(&d)]), input: LineInput::default(), kind: PromptKind::NewFile(d) });
                    }
                    KeyCode::Char('N') => {
                        let d = self.target_dir();
                        self.overlay = Some(Overlay::Prompt { title: trf("New folder in %1", &[&file_name(&d)]), input: LineInput::default(), kind: PromptKind::NewFolder(d) });
                    }
                    KeyCode::Char('r') | KeyCode::F(2) => {
                        if let Some(node) = self.selected_node() {
                            let p = node.path.clone();
                            self.overlay = Some(Overlay::Prompt { title: tr("Rename (a name, or a path to move)").into(), input: LineInput::with(&file_name(&p)), kind: PromptKind::Rename(p) });
                        }
                    }
                    KeyCode::Char('d') | KeyCode::Delete => {
                        if let Some(node) = self.selected_node() {
                            let p = node.path.clone();
                            self.overlay = Some(Overlay::Confirm { message: trf("Move %1 to the trash?", &[&file_name(&p)]), kind: ConfirmKind::Delete(p), save_option: false });
                        }
                    }
                    KeyCode::Char('c') | KeyCode::Char('y') => {
                        if let Some(p) = self.selected_node().map(|n| n.path.display().to_string()) {
                            self.copy_text(p.clone());
                            self.say(&trf("Copied %1", &[&p]), false);
                        }
                    }
                    KeyCode::Char('.') => {
                        let v = !self.settings.bool("explorer.showHiddenFiles");
                        self.write_setting("explorer.showHiddenFiles", serde_json::Value::Bool(v));
                    }
                    KeyCode::Char('R') => self.refresh_tree(),
                    KeyCode::Char('o') => {
                        if let Some(p) = self.selected_node().map(|n| n.path.display().to_string()) {
                            let _ = tools::run::launch_gui(&[p], false, false);
                        }
                    }
                    KeyCode::Esc => self.focus = Focus::Editor,
                    _ => {}
                }
            }
            SideView::Search => {
                let n = self.search.results.len();
                match k.code {
                    KeyCode::Up if self.search.selected == 0 => self.search.field = 0,
                    KeyCode::Up | KeyCode::Char('k') => self.search.selected = self.search.selected.saturating_sub(1),
                    KeyCode::Down | KeyCode::Char('j') => self.search.selected = (self.search.selected + 1).min(n.saturating_sub(1)),
                    KeyCode::PageUp => self.search.selected = self.search.selected.saturating_sub(page),
                    KeyCode::PageDown => self.search.selected = (self.search.selected + page).min(n.saturating_sub(1)),
                    KeyCode::Tab => self.search.field = 0,
                    KeyCode::Enter | KeyCode::Char(' ') => {
                        if let Some(m) = self.search.results.get(self.search.selected) {
                            let (p, l, c) = (m.path.clone(), m.line, m.column);
                            let back = k.code == KeyCode::Char(' ');
                            self.open(&p);
                            if let Some(t) = self.text() {
                                let pos = t.doc.borrow().lc_to_pos(l - 1, c - 1);
                                t.cursor = pos;
                                t.anchor = None;
                                t.top = (l - 1).saturating_sub(t.view_h / 2);
                            }
                            if back {
                                self.focus = Focus::Sidebar;
                            }
                        }
                    }
                    KeyCode::Esc => self.focus = Focus::Editor,
                    _ => {}
                }
            }
            SideView::Git => {
                let n = self.git_entries.len();
                let sel = self.git_entries.get(self.git_sel).map(|e| (e.path.clone(), e.index));
                match k.code {
                    KeyCode::Up | KeyCode::Char('k') => self.git_sel = self.git_sel.saturating_sub(1),
                    KeyCode::Down | KeyCode::Char('j') => self.git_sel = (self.git_sel + 1).min(n.saturating_sub(1)),
                    KeyCode::Char('s') => {
                        if let Some((p, _)) = sel {
                            let r = tools::vcs::git_output(&["add", "--", &p], Some(&self.root));
                            self.git_result(r);
                        }
                    }
                    KeyCode::Char('u') => {
                        if let Some((p, _)) = sel {
                            let r = tools::vcs::git_output(&["restore", "--staged", "--", &p], Some(&self.root));
                            self.git_result(r);
                        }
                    }
                    KeyCode::Char('a') => self.run("git.stageAll"),
                    KeyCode::Char('c') => self.run("git.commit"),
                    KeyCode::Char('p') => self.run("git.push"),
                    KeyCode::Char('P') => self.run("git.pull"),
                    KeyCode::Char('b') => self.run("git.checkout"),
                    KeyCode::Char('l') => self.run("git.log"),
                    KeyCode::Char('r') | KeyCode::Char('R') => self.refresh_git(),
                    KeyCode::Enter => {
                        if let Some((p, _)) = sel {
                            let path = self.root.join(&p);
                            self.git_diff_tab(&path);
                        }
                    }
                    KeyCode::Char('o') => {
                        if let Some((p, _)) = sel {
                            let path = self.root.join(&p);
                            self.open(&path);
                        }
                    }
                    KeyCode::Esc => self.focus = Focus::Editor,
                    _ => {}
                }
            }
            SideView::Outline => {
                let n = self.outline.len();
                match k.code {
                    KeyCode::Up | KeyCode::Char('k') => self.outline_sel = self.outline_sel.saturating_sub(1),
                    KeyCode::Down | KeyCode::Char('j') => self.outline_sel = (self.outline_sel + 1).min(n.saturating_sub(1)),
                    KeyCode::Char('r') => self.refresh_outline(),
                    KeyCode::Enter => {
                        if let Some(&(line, _)) = self.outline.get(self.outline_sel) {
                            self.focus = Focus::Editor;
                            if let Some(t) = self.text() {
                                t.cursor = t.doc.borrow().lc_to_pos(line, 0);
                                t.anchor = None;
                                t.top = line.saturating_sub(t.view_h / 3);
                            }
                        }
                    }
                    KeyCode::Esc => self.focus = Focus::Editor,
                    _ => {}
                }
            }
        }
    }

    pub(super) fn editor_key(&mut self, k: KeyEvent) {
        let ctrl = k.modifiers.contains(KeyModifiers::CONTROL);
        let shift = k.modifiers.contains(KeyModifiers::SHIFT);
        let alt = k.modifiers.contains(KeyModifiers::ALT);
        // Views without text: scrolling and their own keys.
        match self.tab_mut() {
            Some(Tab::Hex(h)) => {
                let w = 16;
                let len = h.data.len().max(1);
                h.cursor = match k.code {
                    KeyCode::Left => h.cursor.saturating_sub(1),
                    KeyCode::Right => (h.cursor + 1).min(len - 1),
                    KeyCode::Up => h.cursor.saturating_sub(w),
                    KeyCode::Down => (h.cursor + w).min(len - 1),
                    KeyCode::PageUp => h.cursor.saturating_sub(w * h.view_h),
                    KeyCode::PageDown => (h.cursor + w * h.view_h).min(len - 1),
                    KeyCode::Home => if ctrl { 0 } else { h.cursor - h.cursor % w },
                    KeyCode::End => if ctrl { len - 1 } else { (h.cursor - h.cursor % w + w - 1).min(len - 1) },
                    _ => h.cursor,
                };
                return;
            }
            Some(Tab::Image(_)) => {
                if matches!(k.code, KeyCode::Char('d') | KeyCode::Enter) {
                    self.run("view.imageDescription");
                }
                return;
            }
            Some(Tab::Page(p)) => {
                match k.code {
                    KeyCode::Left | KeyCode::Char('h') => p.left = p.left.saturating_sub(8),
                    KeyCode::Right | KeyCode::Char('l') => p.left += 8,
                    _ => p.top = scroll(p.top, p.lines.len(), p.view_h, k.code),
                }
                return;
            }
            Some(Tab::Diff(d)) => {
                d.top = scroll(d.top, d.rows.len(), d.view_h, k.code);
                if let KeyCode::Char('n') | KeyCode::Char('N') = k.code {
                    // Next / previous change.
                    let forward = k.code == KeyCode::Char('n');
                    let range: Box<dyn Iterator<Item = usize>> = if forward { Box::new(d.top + 1..d.rows.len()) } else { Box::new((0..d.top).rev()) };
                    let mut prev_equal = true;
                    for i in range {
                        let changed = d.rows[i].tag != similar::ChangeTag::Equal;
                        if changed && (forward && i > 0 && d.rows[i - 1].tag == similar::ChangeTag::Equal || !forward && prev_equal) {
                            d.top = i.saturating_sub(3);
                            break;
                        }
                        prev_equal = !changed;
                    }
                }
                return;
            }
            None => {
                if k.code == KeyCode::Enter {
                    self.run("file.quickOpen");
                }
                return;
            }
            Some(Tab::Text(_)) => {}
        }
        let readonly_blocked = |app: &mut App| {
            let ro = app.text().is_some_and(|t| t.doc.borrow().readonly);
            if ro {
                app.say(tr("This file is read-only"), true);
            }
            ro
        };
        let Some(t) = self.text() else { return };
        let (cursor, len) = (t.cursor, t.doc.borrow().rope.len_chars());
        let view_h = t.view_h.max(1) as isize;
        match k.code {
            KeyCode::Left if t.anchor.is_some_and(|a| a != cursor) && !shift && !ctrl => {
                let a = t.anchor.unwrap().min(cursor);
                self.move_to(a, false, false);
            }
            KeyCode::Right if t.anchor.is_some_and(|a| a != cursor) && !shift && !ctrl => {
                let b = t.anchor.unwrap().max(cursor);
                self.move_to(b, false, false);
            }
            KeyCode::Left => {
                let p = if ctrl { t.doc.borrow().word_left(cursor) } else { cursor.saturating_sub(1) };
                self.move_to(p, shift, false);
            }
            KeyCode::Right => {
                let p = if ctrl { t.doc.borrow().word_right(cursor) } else { (cursor + 1).min(len) };
                self.move_to(p, shift, false);
            }
            KeyCode::Up if ctrl => t.top = t.top.saturating_sub(1),
            KeyCode::Down if ctrl => t.top = (t.top + 1).min(t.doc.borrow().line_count().saturating_sub(1)),
            KeyCode::Up => self.vertical(-1, shift),
            KeyCode::Down => self.vertical(1, shift),
            KeyCode::PageUp => {
                t.top = t.top.saturating_sub(view_h as usize);
                self.vertical(-view_h, shift);
            }
            KeyCode::PageDown => {
                t.top += view_h as usize;
                self.vertical(view_h, shift);
            }
            KeyCode::Home if ctrl => self.move_to(0, shift, false),
            KeyCode::End if ctrl => self.move_to(len, shift, false),
            KeyCode::Home => {
                // First non-blank, then column 0.
                let d = t.doc.borrow();
                let (l, c) = d.pos_to_lc(cursor);
                let first = d.line(l).chars().take_while(|c| c.is_whitespace()).count();
                let p = d.lc_to_pos(l, if c == first { 0 } else { first });
                drop(d);
                self.move_to(p, shift, false);
            }
            KeyCode::End => {
                let d = t.doc.borrow();
                let (l, _) = d.pos_to_lc(cursor);
                let p = d.lc_to_pos(l, usize::MAX);
                drop(d);
                self.move_to(p, shift, false);
            }
            KeyCode::Esc => {
                t.anchor = None;
            }
            _ if readonly_blocked(self) => {}
            KeyCode::Enter => self.newline(),
            KeyCode::Tab => self.indent(shift),
            KeyCode::BackTab => self.indent(true),
            KeyCode::Backspace => self.backspace(ctrl || alt),
            KeyCode::Delete => self.delete(ctrl),
            KeyCode::Char(c) if !ctrl && !alt => {
                // Typing a closing bracket over the same one just steps over it.
                let next = self.text().and_then(|t| t.doc.borrow().char_at(t.cursor));
                if matches!(c, ')' | ']' | '}' | '"' | '\'') && next == Some(c) && self.text().is_some_and(|t| t.anchor.is_none()) {
                    let p = cursor + 1;
                    self.move_to(p, false, false);
                    return;
                }
                let pair = match c {
                    '(' => Some(')'),
                    '[' => Some(']'),
                    '{' => Some('}'),
                    _ => None,
                };
                let at_end = next.is_none_or(|n| n.is_whitespace() || ")]};,".contains(n));
                if let (Some(close), true) = (pair, at_end && self.text().is_some_and(|t| t.anchor.is_none())) {
                    self.insert(&format!("{c}{close}"));
                    if let Some(t) = self.text() {
                        t.cursor -= 1;
                    }
                } else {
                    self.insert(&c.to_string());
                }
            }
            _ => {}
        }
    }

    pub fn paste_event(&mut self, text: String) {
        if let Some(o) = self.overlay.as_mut() {
            match o {
                Overlay::Picker(p, _) => {
                    p.input.insert(&text.replace('\n', " "));
                    p.filter();
                }
                Overlay::Prompt { input, .. } => input.insert(&text.replace('\n', " ")),
                _ => {}
            }
            return;
        }
        match self.focus {
            Focus::Panel => {
                if let Some(t) = self.terminals.get_mut(self.term) {
                    t.paste(&text);
                }
            }
            Focus::Editor if self.find.is_some() => {
                if let Some(f) = self.find.as_mut() {
                    if f.on_replace { &mut f.replace } else { &mut f.query }.insert(&text.replace('\n', " "));
                }
                self.update_find();
            }
            Focus::Editor => self.insert(&text.replace("\r\n", "\n")),
            Focus::Sidebar => {
                if self.side == SideView::Search && self.search.field < 2 {
                    let field = if self.search.field == 0 { &mut self.search.query } else { &mut self.search.replace };
                    field.insert(&text.replace('\n', " "));
                }
            }
        }
    }

    pub(super) fn overlay_key(&mut self, k: KeyEvent) {
        let Some(overlay) = self.overlay.take() else { return };
        match overlay {
            Overlay::Picker(mut p, kind) => match k.code {
                KeyCode::Esc => {}
                KeyCode::Enter => {
                    let value = p.current().map(|i| i.value.clone());
                    let typed = p.input.text.clone();
                    match (value, p.free_text) {
                        (Some(v), _) => self.accept_pick(kind, v, typed),
                        (None, true) if !typed.is_empty() => self.accept_pick(kind, String::new(), typed),
                        _ => {}
                    }
                }
                KeyCode::Up => {
                    p.move_by(-1);
                    self.overlay = Some(Overlay::Picker(p, kind));
                }
                KeyCode::Down | KeyCode::Tab => {
                    p.move_by(1);
                    self.overlay = Some(Overlay::Picker(p, kind));
                }
                KeyCode::PageUp => {
                    p.move_by(-10);
                    self.overlay = Some(Overlay::Picker(p, kind));
                }
                KeyCode::PageDown => {
                    p.move_by(10);
                    self.overlay = Some(Overlay::Picker(p, kind));
                }
                _ => {
                    // Quick open: ":42" goes to a line in the current file.
                    if matches!(kind, PickKind::File) && k.code == KeyCode::Char(':') && p.input.text.is_empty() {
                        self.overlay = Some(Overlay::Prompt { title: tr("Go to line (line or line:column)").into(), input: LineInput::default(), kind: PromptKind::GotoLine });
                        return;
                    }
                    if matches!(kind, PickKind::File) && k.code == KeyCode::Char('>') && p.input.text.is_empty() {
                        self.open_picker(PickKind::Command);
                        return;
                    }
                    if p.input.key(k) {
                        p.filter();
                    }
                    self.overlay = Some(Overlay::Picker(p, kind));
                }
            },
            Overlay::Prompt { title, mut input, kind } => match k.code {
                KeyCode::Esc => {}
                KeyCode::Enter => self.accept_prompt(kind, input.text),
                KeyCode::Tab if matches!(kind, PromptKind::Open | PromptKind::OpenFolder | PromptKind::SaveAs | PromptKind::Rename(_)) => {
                    complete_path(&mut input, &self.root);
                    self.overlay = Some(Overlay::Prompt { title, input, kind });
                }
                _ => {
                    input.key(k);
                    self.overlay = Some(Overlay::Prompt { title, input, kind });
                }
            },
            Overlay::Confirm { message, kind, save_option } => {
                let c = match k.code {
                    KeyCode::Char(c) => c.to_ascii_lowercase(),
                    KeyCode::Enter => 'y',
                    KeyCode::Esc => 'c',
                    _ => ' ',
                };
                match (c, save_option) {
                    ('y' | 's', true) => self.accept_confirm(kind, true),
                    ('n' | 'd', true) => self.accept_confirm(kind, false),
                    ('y', false) => self.accept_confirm(kind, false),
                    ('n' | 'c', _) => {}
                    _ => self.overlay = Some(Overlay::Confirm { message, kind, save_option }),
                }
            }
            Overlay::Menu { mut menu, mut item } => {
                let items: Vec<&commands::Command> = COMMANDS.iter().filter(|c| c.menu == MENUS[menu]).collect();
                match k.code {
                    KeyCode::Esc | KeyCode::F(10) => return,
                    KeyCode::Left => {
                        menu = (menu + MENUS.len() - 1) % MENUS.len();
                        item = 0;
                    }
                    KeyCode::Right => {
                        menu = (menu + 1) % MENUS.len();
                        item = 0;
                    }
                    KeyCode::Up => item = (item + items.len() - 1) % items.len(),
                    KeyCode::Down => item = (item + 1) % items.len(),
                    KeyCode::Home => item = 0,
                    KeyCode::End => item = items.len() - 1,
                    KeyCode::Enter => {
                        let id = items[item].id;
                        self.run(id);
                        return;
                    }
                    KeyCode::Char(c) => {
                        // First letter jumps to the item.
                        let start = item + 1;
                        if let Some(i) = (0..items.len()).map(|o| (start + o) % items.len()).find(|&i| tr(items[i].title).to_lowercase().starts_with(c.to_ascii_lowercase())) {
                            item = i;
                        }
                    }
                    _ => {}
                }
                self.overlay = Some(Overlay::Menu { menu, item });
            }
        }
    }
}
