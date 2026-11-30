//! Running a command by its id.

use super::*;

impl App {
    pub fn run(&mut self, id: &str) {
        match id {
            "file.new" => self.add_tab(text_tab(Doc::new("", None))),
            "file.open" => self.overlay = Some(Overlay::Prompt { title: tr("Open file (path, path:line)").into(), input: LineInput::with(&format!("{}/", self.root.display())), kind: PromptKind::Open }),
            "file.openFolder" => self.overlay = Some(Overlay::Prompt { title: tr("Open folder").into(), input: LineInput::with(&format!("{}/", self.root.display())), kind: PromptKind::OpenFolder }),
            "file.quickOpen" => self.open_picker(PickKind::File),
            "file.recent" => self.open_picker(PickKind::Recent),
            "file.save" => self.save_current(false),
            "file.saveAs" => self.save_current(true),
            "file.saveAll" => {
                if self.save_all() {
                    self.say(tr("Saved all files"), false);
                }
                self.refresh_git();
            }
            "file.revert" => {
                if self.tab().is_some_and(|t| t.modified()) {
                    self.overlay = Some(Overlay::Confirm { message: tr("Discard your changes and reload the file from disk?").into(), kind: ConfirmKind::Revert, save_option: false });
                }
            }
            "file.close" => {
                let (g, i) = (self.group, self.groups[self.group].active);
                self.close_tab(g, i, false);
            }
            "file.closeOthers" => {
                let g = self.group;
                let keep = self.groups[g].active;
                for i in (0..self.groups[g].tabs.len()).rev() {
                    if i != keep && !self.groups[g].tabs[i].modified() {
                        self.groups[g].tabs.remove(i);
                    }
                }
                self.groups[g].active = self.groups[g].tabs.len().saturating_sub(1).min(keep);
            }
            "file.closeAll" => {
                for g in &mut self.groups {
                    g.tabs.retain(|t| t.modified());
                    g.active = 0;
                }
                if self.groups.iter().any(|g| !g.tabs.is_empty()) {
                    self.say(tr("Files with unsaved changes stay open"), false);
                }
            }
            "file.reopen" => {
                if let Some(p) = self.closed.pop() {
                    self.open(&p);
                }
            }
            "file.openInGui" => {
                let paths: Vec<String> = self.tab().and_then(|t| t.path()).map(|p| vec![p.display().to_string()]).unwrap_or_else(|| vec![self.root.display().to_string()]);
                match tools::run::launch_gui(&paths, false, false) {
                    Ok(()) => self.say(tr("Opened in RYTE Desktop"), false),
                    Err(e) => self.say(&e.to_string(), true),
                }
            }
            "file.copyPath" => {
                if let Some(p) = self.tab().and_then(|t| t.path()) {
                    self.copy_text(p.display().to_string());
                }
            }
            "app.quit" => self.request_quit(),
            "edit.undo" | "edit.redo" => {
                if let Some(t) = self.text() {
                    let r = if id == "edit.undo" { t.doc.borrow_mut().undo() } else { t.doc.borrow_mut().redo() };
                    if let Some(c) = r {
                        t.cursor = c.min(t.doc.borrow().rope.len_chars());
                        t.anchor = None;
                    }
                }
            }
            "edit.copy" | "edit.cut" => self.copy_cut(id == "edit.cut"),
            "edit.paste" => self.paste(),
            "edit.find" | "edit.replace" => self.open_find(id == "edit.replace"),
            "edit.findNext" => self.find_step(1),
            "edit.findPrevious" => self.find_step(-1),
            "edit.toggleComment" => self.toggle_comment(),
            "edit.formatJson" => self.transform_doc(|s| {
                let v: serde_json::Value = serde_json::from_str(&crate::config::strip_jsonc(s)).map_err(|e| e.to_string())?;
                tools::text::format_json(&v, "  ").map_err(|e| e.to_string())
            }),
            "edit.trimWhitespace" => self.transform_doc(|s| Ok(s.lines().map(str::trim_end).collect::<Vec<_>>().join("\n") + if s.ends_with('\n') { "\n" } else { "" })),
            "edit.sortLines" => self.transform_lines(|mut v| {
                v.sort();
                v
            }),
            "edit.upperCase" => self.transform_selection(|s| s.to_uppercase()),
            "edit.lowerCase" => self.transform_selection(|s| s.to_lowercase()),
            "edit.insertUuid" => {
                let u = tools::misc::uuid_v4().unwrap_or_default();
                self.insert(&u);
            }
            "edit.insertDate" => {
                let secs = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
                self.insert(&tools::misc::iso_time(secs, 0));
            }
            "select.all" => {
                if let Some(t) = self.text() {
                    t.anchor = Some(0);
                    t.cursor = t.doc.borrow().rope.len_chars();
                }
            }
            "select.line" => {
                if let Some(t) = self.text() {
                    let d = t.doc.borrow();
                    let (l, _) = d.pos_to_lc(t.cursor);
                    let start = d.lc_to_pos(l, 0);
                    let end = if l + 1 < d.line_count() { d.lc_to_pos(l + 1, 0) } else { d.rope.len_chars() };
                    drop(d);
                    t.anchor = Some(t.anchor.map_or(start, |a| a.min(start)));
                    t.cursor = end;
                }
            }
            "select.word" => self.select_word_or_next(),
            "select.bracket" => {
                if let Some(t) = self.text() {
                    let m = t.doc.borrow().matching_bracket(t.cursor);
                    if let Some((a, b)) = m {
                        t.cursor = if t.cursor == a || t.cursor == a + 1 { b } else { a };
                        t.anchor = None;
                    }
                }
            }
            "line.duplicate" | "line.duplicateUp" => self.duplicate_line(id == "line.duplicateUp"),
            "line.delete" => self.delete_line(),
            "line.moveUp" => self.move_line(-1),
            "line.moveDown" => self.move_line(1),
            "line.insertBelow" => {
                if let Some(t) = self.text() {
                    let (l, _) = t.doc.borrow().pos_to_lc(t.cursor);
                    t.cursor = t.doc.borrow().lc_to_pos(l, usize::MAX);
                    t.anchor = None;
                }
                self.newline();
            }
            "line.join" => self.join_lines(),
            "view.palette" => self.open_picker(PickKind::Command),
            "view.menu" => self.overlay = Some(Overlay::Menu { menu: 0, item: 0 }),
            "view.toggleSidebar" => {
                self.sidebar = !self.sidebar;
                self.focus = if self.sidebar { Focus::Sidebar } else { Focus::Editor };
            }
            "view.togglePanel" => {
                if self.panel && self.focus != Focus::Panel {
                    self.focus = Focus::Panel;
                } else if self.panel {
                    self.panel = false;
                    self.focus = Focus::Editor;
                } else {
                    self.panel = true;
                    self.focus = Focus::Panel;
                    if self.terminals.is_empty() {
                        self.new_terminal(None);
                    }
                }
            }
            "view.maximizePanel" => {
                self.panel = true;
                self.panel_max = !self.panel_max;
                if self.terminals.is_empty() {
                    self.new_terminal(None);
                }
            }
            "view.zen" => {
                self.zen = !self.zen;
                if self.zen {
                    self.sidebar = false;
                    self.panel = false;
                    self.focus = Focus::Editor;
                }
            }
            "view.explorer" | "view.search" | "view.git" | "view.outline" => {
                self.side = match id {
                    "view.explorer" => SideView::Explorer,
                    "view.search" => SideView::Search,
                    "view.git" => SideView::Git,
                    _ => SideView::Outline,
                };
                self.sidebar = true;
                self.zen = false;
                self.focus = Focus::Sidebar;
                match self.side {
                    SideView::Git => self.refresh_git(),
                    SideView::Outline => self.refresh_outline(),
                    SideView::Search => self.search.field = 0,
                    SideView::Explorer => self.refresh_tree(),
                }
            }
            "view.cycleFocus" | "view.cycleFocusBack" => {
                let order: Vec<Focus> = [(self.sidebar, Focus::Sidebar), (true, Focus::Editor), (self.panel, Focus::Panel)].into_iter().filter(|(on, _)| *on).map(|(_, f)| f).collect();
                let i = order.iter().position(|f| *f == self.focus).unwrap_or(0) as isize;
                let step = if id == "view.cycleFocus" { 1 } else { -1 };
                self.focus = order[(i + step).rem_euclid(order.len() as isize) as usize];
            }
            "view.focusEditor" => self.focus = Focus::Editor,
            "view.splitRight" | "view.splitDown" => {
                self.split_down = id == "view.splitDown";
                if self.groups.len() == 1 {
                    let copy = match self.tab() {
                        Some(Tab::Text(t)) => Some(Tab::Text(TextTab { doc: t.doc.clone(), hl: t.hl.clone(), cursor: t.cursor, anchor: None, top: t.top, left: 0, want_col: None, view_h: t.view_h })),
                        _ => None,
                    };
                    let mut g = Group::default();
                    if let Some(c) = copy {
                        g.tabs.push(c);
                    }
                    self.groups.push(g);
                }
                self.group = 1;
                self.focus = Focus::Editor;
            }
            "view.closeSplit" => {
                if self.groups.len() > 1 {
                    let g = self.groups.remove(1);
                    for t in g.tabs {
                        let dup = t.path().is_some() && self.groups[0].tabs.iter().any(|o| o.path() == t.path());
                        if !dup {
                            self.groups[0].tabs.push(t);
                        }
                    }
                    self.group = 0;
                }
            }
            "view.otherGroup" => {
                if self.groups.len() > 1 {
                    self.group = 1 - self.group;
                    self.focus = Focus::Editor;
                }
            }
            "view.nextTab" | "view.previousTab" => {
                let g = &mut self.groups[self.group];
                if !g.tabs.is_empty() {
                    let n = g.tabs.len() as isize;
                    let step = if id == "view.nextTab" { 1 } else { -1 };
                    g.active = (g.active as isize + step).rem_euclid(n) as usize;
                    self.find = None;
                }
            }
            "view.sidebarWider" => self.sidebar_width = (self.sidebar_width + 4).min(self.term_size.0.saturating_sub(20)),
            "view.sidebarNarrower" => self.sidebar_width = self.sidebar_width.saturating_sub(4).max(12),
            "view.panelTaller" => self.panel_height = (self.panel_height + 2).min(self.term_size.1.saturating_sub(6)),
            "view.panelShorter" => self.panel_height = self.panel_height.saturating_sub(2).max(4),
            "view.splitGrow" => self.split_ratio = if self.group == 0 { (self.split_ratio + 5).min(85) } else { self.split_ratio.saturating_sub(5).max(15) },
            "view.splitShrink" => self.split_ratio = if self.group == 0 { self.split_ratio.saturating_sub(5).max(15) } else { (self.split_ratio + 5).min(85) },
            "view.wordWrap" => {
                self.wrap = !self.wrap;
                self.say(if self.wrap { tr("Word wrap on") } else { tr("Word wrap off") }, false);
            }
            "view.lineNumbers" => {
                self.line_numbers = match self.line_numbers.as_str() {
                    "on" => "relative",
                    "relative" => "off",
                    _ => "on",
                }
                .into();
            }
            "view.whitespace" => self.whitespace = !self.whitespace,
            "view.theme" => self.open_picker(PickKind::Theme),
            "view.language" => self.open_picker(PickKind::Language),
            "view.asHex" | "view.asText" | "view.inspectBinary" => {
                if let Some(p) = self.tab().and_then(|t| t.path()) {
                    let view = match id {
                        "view.asHex" => "hex",
                        "view.asText" => "text",
                        _ => "binary",
                    };
                    self.open_as(&p, Some(view));
                }
            }
            "view.imageDescription" => {
                if let Some(Tab::Image(i)) = self.tab_mut() {
                    i.show_description = !i.show_description;
                }
            }
            "go.line" => self.overlay = Some(Overlay::Prompt { title: tr("Go to line (line or line:column)").into(), input: LineInput::default(), kind: PromptKind::GotoLine }),
            "go.symbol" => self.open_picker(PickKind::Symbol),
            "go.top" | "go.bottom" => {
                if let Some(t) = self.text() {
                    t.cursor = if id == "go.top" { 0 } else { t.doc.borrow().rope.len_chars() };
                    t.anchor = None;
                }
            }
            "terminal.new" => self.new_terminal(None),
            "terminal.kill" => {
                if !self.terminals.is_empty() {
                    self.terminals.remove(self.term);
                    self.term = self.term.min(self.terminals.len().saturating_sub(1));
                    if self.terminals.is_empty() {
                        self.panel = false;
                        self.focus = Focus::Editor;
                    }
                }
            }
            "terminal.next" | "terminal.previous" => {
                if !self.terminals.is_empty() {
                    let n = self.terminals.len() as isize;
                    self.term = (self.term as isize + if id == "terminal.next" { 1 } else { -1 }).rem_euclid(n) as usize;
                    self.panel = true;
                }
            }
            "terminal.run" => {
                if self.tab().is_some_and(|t| t.modified()) {
                    self.save_current(false);
                }
                let file = self.tab().and_then(|t| t.path());
                match tools::run::run_command(file.as_deref(), &self.root) {
                    Some(c) => self.new_terminal(Some(&c)),
                    None => self.open_picker(PickKind::Task),
                }
            }
            "terminal.task" => self.open_picker(PickKind::Task),
            "terminal.copyScreen" => {
                if let Some(t) = self.terminals.get(self.term) {
                    let text = t.parser.screen().contents();
                    self.copy_text(text.trim_end().to_string());
                }
            }
            "terminal.paste" => {
                let text = crate::clipboard::paste().unwrap_or_else(|| self.clipboard.clone());
                if let Some(t) = self.terminals.get_mut(self.term) {
                    t.paste(&text);
                }
            }
            "git.refresh" => self.refresh_git(),
            "git.stageAll" => {
                let r = tools::vcs::git_output(&["add", "-A"], Some(&self.root));
                self.git_result(r);
            }
            "git.commit" => self.overlay = Some(Overlay::Prompt { title: tr("Commit message").into(), input: LineInput::default(), kind: PromptKind::Commit }),
            "git.push" => self.new_terminal(Some("git push")),
            "git.pull" => self.new_terminal(Some("git pull")),
            "git.diffFile" => {
                if let Some(p) = self.tab().and_then(|t| t.path()) {
                    self.git_diff_tab(&p);
                }
            }
            "git.log" => {
                match tools::vcs::git_output(&["log", "-200", "--date=short", "--pretty=format:%h\t%ad\t%an\t%s%d"], Some(&self.root)) {
                    Ok(out) => {
                        let lines = out
                            .lines()
                            .map(|l| {
                                let p: Vec<&str> = l.splitn(4, '\t').collect();
                                vec![
                                    (format!("{} ", p.first().unwrap_or(&"")), "syntaxNumber"),
                                    (format!("{} ", p.get(1).unwrap_or(&"")), "textMuted"),
                                    (format!("{:<16} ", p.get(2).unwrap_or(&"")), "syntaxType"),
                                    (p.get(3).unwrap_or(&"").to_string(), "text"),
                                ]
                            })
                            .collect();
                        self.add_tab(Tab::Page(PageTab { title: tr("Git History").into(), path: None, lines, top: 0, left: 0, view_h: 20 }));
                    }
                    Err(e) => self.say(&e.to_string(), true),
                }
            }
            "git.checkout" => self.open_picker(PickKind::Branch),
            "settings.open" => {
                let p = crate::config::settings_path();
                if !p.exists() {
                    let _ = std::fs::create_dir_all(p.parent().unwrap_or(Path::new(".")));
                    let _ = std::fs::write(&p, "{\n}\n");
                }
                self.open(&p);
            }
            "settings.change" => self.open_picker(PickKind::Setting),
            "settings.reload" => self.reload_settings(),
            "help.keys" => self.keys_page(),
            "help.welcome" => self.welcome(),
            "help.about" => self.say(&format!("RYTE {} — {}", env!("CARGO_PKG_VERSION"), tr("terminal edition")), false),
            other => self.say(&trf("Unknown command %1", &[other]), true),
        }
    }
}
