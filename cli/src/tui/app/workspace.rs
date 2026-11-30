//! The tree, Git, outline, search, terminals, the session, settings and closing.

use super::*;

impl App {
    pub fn refresh_tree(&mut self) {
        let show_hidden = self.settings.bool("explorer.showHiddenFiles");
        let exclude = self.settings.list("files.exclude");
        let mut nodes = Vec::new();
        fn walk(dir: &Path, depth: usize, expanded: &std::collections::HashSet<PathBuf>, hidden: bool, exclude: &[String], out: &mut Vec<Node>) {
            let Ok(rd) = std::fs::read_dir(dir) else { return };
            let mut entries: Vec<(PathBuf, bool)> = rd
                .filter_map(|e| e.ok())
                .map(|e| (e.path(), e.file_type().map(|t| t.is_dir()).unwrap_or(false)))
                .filter(|(p, _)| {
                    let name = file_name(p);
                    (hidden || !name.starts_with('.')) && !exclude.iter().any(|x| glob_match(x, &name))
                })
                .collect();
            entries.sort_by(|a, b| b.1.cmp(&a.1).then_with(|| file_name(&a.0).to_lowercase().cmp(&file_name(&b.0).to_lowercase())));
            for (p, d) in entries {
                let open = d && expanded.contains(&p);
                out.push(Node { path: p.clone(), depth, dir: d });
                if open && out.len() < 50_000 {
                    walk(&p, depth + 1, expanded, hidden, exclude, out);
                }
            }
        }
        walk(&self.root, 0, &self.expanded, show_hidden, &exclude, &mut nodes);
        self.nodes = nodes;
        self.node_sel = self.node_sel.min(self.nodes.len().saturating_sub(1));
    }

    pub fn refresh_git(&mut self) {
        match tools::vcs::status(Some(&self.root)) {
            Ok((b, e)) => {
                self.git_branch = b.trim_start_matches("No commits yet on ").split("...").next().unwrap_or(&b).to_string();
                self.git_entries = e;
            }
            Err(_) => {
                self.git_branch.clear();
                self.git_entries.clear();
            }
        }
        self.git_sel = self.git_sel.min(self.git_entries.len().saturating_sub(1));
    }

    pub fn refresh_outline(&mut self) {
        self.outline.clear();
        let Some(Tab::Text(t)) = self.tab() else { return };
        let doc = t.doc.borrow();
        let re = regex::Regex::new(
            r"^\s*(?:(?:pub(?:\([^)]*\))?|export|default|async|static|public|private|protected|abstract|final|inline|virtual|unsafe|extern)\s+)*(fn|struct|enum|trait|impl|mod|class|interface|type|def|function|func|object|record|namespace|module)\s+([A-Za-z_$][\w$:<>]*)",
        )
        .unwrap();
        let heading = regex::Regex::new(r"^(#{1,6})\s+(.+)").unwrap();
        let arrow = regex::Regex::new(r"^\s*(?:export\s+)?(?:const|let|var)\s+([A-Za-z_$][\w$]*)\s*=\s*(?:async\s*)?(?:\([^)]*\)|[A-Za-z_$][\w$]*)\s*=>").unwrap();
        let markdown = t.hl.borrow().syntax_name() == "Markdown";
        let mut found = Vec::new();
        for i in 0..doc.line_count().min(200_000) {
            let line = doc.line(i);
            if markdown {
                if let Some(c) = heading.captures(&line) {
                    found.push((i, format!("{}{}", "  ".repeat(c[1].len() - 1), &c[2])));
                }
            } else if let Some(c) = re.captures(&line) {
                let indent = line.len() - line.trim_start().len();
                found.push((i, format!("{}{} {}", " ".repeat(indent.min(12)), &c[1], &c[2])));
            } else if let Some(c) = arrow.captures(&line) {
                found.push((i, format!("const {}", &c[1])));
            }
        }
        drop(doc);
        self.outline = found;
        self.outline_sel = 0;
    }

    pub fn run_search(&mut self) {
        let s = &mut self.search;
        s.results.clear();
        s.selected = 0;
        s.error = None;
        if s.query.text.is_empty() {
            return;
        }
        let re = match tools::files::build_regex(&s.query.text, s.regex, !s.case, s.word) {
            Ok(r) => r,
            Err(e) => {
                s.error = Some(e.to_string());
                return;
            }
        };
        let mut results = Vec::new();
        let _ = tools::files::search_files(&re, std::slice::from_ref(&self.root), Default::default(), 1000, |m| {
            results.push(m);
            results.len() < 5000
        });
        self.search.results = results;
        self.search.field = if self.search.results.is_empty() { 0 } else { 2 };
    }

    // ---------------------------------------------------------------- terminals

    pub fn new_terminal(&mut self, command: Option<&str>) {
        let shell = default_shell(&self.settings.string("terminal.integrated.shell"));
        let args = self.settings.list("terminal.integrated.shellArgs");
        let cwd = {
            let c = self.settings.string("terminal.integrated.cwd");
            if c.is_empty() {
                self.root.clone()
            } else {
                PathBuf::from(c)
            }
        };
        let (cols, rows) = self.panel_area;
        match Terminal::spawn(&shell, &args, &cwd, rows.max(5), cols.max(20), command) {
            Ok(t) => {
                self.terminals.push(t);
                self.term = self.terminals.len() - 1;
                self.panel = true;
                self.focus = Focus::Panel;
            }
            Err(e) => self.say(&format!("{e:#}"), true),
        }
    }

    // ---------------------------------------------------------------- session

    pub(super) fn session_key(&self) -> String {
        self.root.display().to_string()
    }

    pub fn save_session(&self) {
        let path = crate::config::data_dir().join(SESSION_FILE);
        let mut all: serde_json::Map<String, serde_json::Value> =
            std::fs::read_to_string(&path).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
        let files: Vec<String> = self.groups.iter().flat_map(|g| g.tabs.iter()).filter_map(|t| match t {
            Tab::Text(_) | Tab::Image(_) => t.path().map(|p| p.display().to_string()),
            _ => None,
        }).collect();
        all.insert(self.session_key(), serde_json::json!({ "files": files }));
        all.insert("_recent".into(), serde_json::json!(self.recent.iter().map(|p| p.display().to_string()).collect::<Vec<_>>()));
        if let Some(dir) = path.parent() {
            let _ = std::fs::create_dir_all(dir);
        }
        let _ = std::fs::write(&path, serde_json::to_string_pretty(&serde_json::Value::Object(all)).unwrap_or_default());
    }

    pub(super) fn restore_session(&mut self) -> bool {
        let path = crate::config::data_dir().join(SESSION_FILE);
        let Some(all) = std::fs::read_to_string(&path).ok().and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok()) else {
            return false;
        };
        let files: Vec<String> = all[self.session_key()]["files"].as_array().into_iter().flatten().filter_map(|v| v.as_str().map(str::to_string)).collect();
        let mut any = false;
        for f in files {
            if Path::new(&f).is_file() {
                self.open(Path::new(&f));
                any = true;
            }
        }
        if any {
            self.groups[0].active = 0;
        }
        any
    }

    // ---------------------------------------------------------------- saving and closing

    pub fn save_current(&mut self, ask_name: bool) {
        let Some(Tab::Text(t)) = self.tab() else {
            self.say(tr("Only text files can be saved"), true);
            return;
        };
        let doc = t.doc.clone();
        if ask_name || doc.borrow().path.is_none() {
            let start = doc.borrow().path.as_ref().map(|p| p.display().to_string()).unwrap_or_else(|| format!("{}/", self.root.display()));
            self.overlay = Some(Overlay::Prompt { title: tr("Save As").into(), input: LineInput::with(&start), kind: PromptKind::SaveAs });
            return;
        }
        let trim = self.settings.bool("files.trimTrailingWhitespace");
        let final_nl = self.settings.bool("files.insertFinalNewline");
        let result = doc.borrow_mut().save(trim, final_nl);
        match result {
            Ok(()) => {
                let name = doc.borrow().path.as_ref().map(|p| file_name(p)).unwrap_or_default();
                self.say(&trf("Saved %1", &[&name]), false);
                if let Some(t) = self.text() {
                    t.cursor = t.cursor.min(t.doc.borrow().rope.len_chars());
                }
                self.refresh_git();
                if doc.borrow().path.as_deref() == Some(crate::config::settings_path().as_path()) {
                    self.reload_settings();
                }
            }
            Err(e) => self.say(&trf("Could not save: %1", &[&e.to_string()]), true),
        }
    }

    pub fn reload_settings(&mut self) {
        self.settings = Settings::load();
        self.tab_size = self.settings.int("editor.tabSize").clamp(1, 16) as usize;
        self.insert_spaces = self.settings.bool("editor.insertSpaces");
        self.wrap = self.settings.string("editor.wordWrap") != "off";
        self.line_numbers = self.settings.string("editor.lineNumbers");
        let t = self.settings.string("workbench.colorTheme");
        if !t.is_empty() && t != self.theme.id {
            self.set_theme(&t);
        }
        self.refresh_tree();
        self.say(tr("Settings reloaded"), false);
    }

    pub fn set_theme(&mut self, id: &str) {
        self.theme = Theme::load(id);
        self.syn_theme = highlight::syntect_theme(&self.theme);
        for g in &self.groups {
            for t in &g.tabs {
                if let Tab::Text(t) = t {
                    t.hl.borrow_mut().invalidate_from(0);
                }
            }
        }
    }

    pub fn close_tab(&mut self, g: usize, i: usize, force: bool) {
        let Some(tab) = self.groups.get(g).and_then(|gr| gr.tabs.get(i)) else { return };
        // Another view of the same document keeps its changes alive.
        let shared = matches!(tab, Tab::Text(t) if Rc::strong_count(&t.doc) > 1);
        if tab.modified() && !force && !shared {
            self.overlay = Some(Overlay::Confirm {
                message: trf("Save changes to %1?", &[&tab.title()]),
                kind: ConfirmKind::CloseTab(g, i),
                save_option: true,
            });
            return;
        }
        if let Some(p) = tab.path() {
            self.closed.push(p);
        }
        let group = &mut self.groups[g];
        group.tabs.remove(i);
        if group.active >= group.tabs.len() {
            group.active = group.tabs.len().saturating_sub(1);
        }
        if group.tabs.is_empty() && self.groups.len() > 1 {
            self.groups.remove(g);
            self.group = 0;
        }
        self.find = None;
    }

    pub fn request_quit(&mut self) {
        let mut docs: Vec<*const RefCell<Doc>> = self.groups.iter().flat_map(|g| g.tabs.iter()).filter_map(|t| match t {
            Tab::Text(t) if t.doc.borrow().modified() => Some(Rc::as_ptr(&t.doc)),
            _ => None,
        }).collect();
        docs.sort();
        docs.dedup();
        let unsaved = docs.len();
        if unsaved > 0 {
            self.overlay = Some(Overlay::Confirm { message: trf("%1 file(s) have unsaved changes. Save them before quitting?", &[&unsaved.to_string()]), kind: ConfirmKind::Quit, save_option: true });
        } else {
            self.quit = true;
        }
    }

    pub fn save_all(&mut self) -> bool {
        let mut ok = true;
        let mut seen = Vec::new();
        for g in &self.groups {
            for t in &g.tabs {
                if let Tab::Text(t) = t {
                    let ptr = Rc::as_ptr(&t.doc);
                    if seen.contains(&ptr) {
                        continue;
                    }
                    seen.push(ptr);
                    let mut d = t.doc.borrow_mut();
                    if d.modified() {
                        ok &= d.path.is_some() && d.save(self.settings.bool("files.trimTrailingWhitespace"), self.settings.bool("files.insertFinalNewline")).is_ok();
                    }
                }
            }
        }
        if !ok {
            self.say(tr("Some files could not be saved (untitled files need Save As)"), true);
        }
        ok
    }

    // ---------------------------------------------------------------- overlays
}
