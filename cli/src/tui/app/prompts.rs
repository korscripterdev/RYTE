//! Pickers, prompts and confirmations.

use super::*;

impl App {
    pub fn open_picker(&mut self, kind: PickKind) {
        let (title, items, free): (String, Vec<PickItem>, bool) = match &kind {
            PickKind::Command => (
                tr("Type a command").into(),
                COMMANDS
                    .iter()
                    .map(|c| PickItem::new(format!("{}: {}", tr(c.menu), tr(c.title)), c.id).hint(c.keys.first().copied().unwrap_or("")).detail(c.id))
                    .collect(),
                false,
            ),
            PickKind::File => {
                let mut items = Vec::new();
                if let Ok(w) = tools::files::walker(std::slice::from_ref(&self.root), Default::default()) {
                    for e in w.filter_map(|e| e.ok()).filter(|e| e.file_type().is_some_and(|t| t.is_file())).take(100_000) {
                        let rel = e.path().strip_prefix(&self.root).unwrap_or(e.path()).display().to_string();
                        items.push(PickItem::new(file_name(e.path()), e.path().display().to_string()).detail(rel));
                    }
                }
                (tr("Go to file (name or path)").into(), items, false)
            }
            PickKind::Recent => (
                tr("Open recent").into(),
                self.recent.iter().filter(|p| p.exists()).map(|p| PickItem::new(file_name(p), p.display().to_string()).detail(p.display().to_string())).collect(),
                false,
            ),
            PickKind::Theme => (tr("Color theme").into(), Theme::ids().into_iter().map(|(id, name)| PickItem::new(name, id).detail(id)).collect(), false),
            PickKind::Language => (
                tr("Language mode").into(),
                highlight::syntaxes().syntaxes().iter().map(|s| PickItem::new(s.name.clone(), s.name.clone()).detail(s.file_extensions.join(" "))).collect(),
                false,
            ),
            PickKind::Setting => (
                tr("Setting to change").into(),
                crate::config::schema()
                    .iter()
                    .map(|d| PickItem::new(format!("{} — {}", d.title, crate::config::show_value(&self.settings.get(&d.key))), d.key.clone()).detail(format!("{}  {}", d.key, d.description)))
                    .collect(),
                false,
            ),
            PickKind::SettingValue(key) => {
                let d = crate::config::definition(key);
                let options: Vec<String> = match d.map(|d| d.kind.as_str()) {
                    Some("bool") => vec!["true".into(), "false".into()],
                    _ => d.map(|d| d.options.clone()).unwrap_or_default(),
                };
                (key.clone(), options.into_iter().map(|o| PickItem::new(o.clone(), o)).collect(), false)
            }
            PickKind::Task => {
                let mut items: Vec<PickItem> = tools::run::tasks(&self.root).into_iter().map(|t| PickItem::new(format!("{}: {}", t.source, t.name), t.command.clone()).detail(t.command)).collect();
                if let Some(c) = tools::run::run_command(self.tab().and_then(|t| t.path()).as_deref(), &self.root) {
                    items.insert(0, PickItem::new(tr("Run the current file or project"), c.clone()).detail(c));
                }
                (tr("Task to run").into(), items, true)
            }
            PickKind::Branch => {
                let out = tools::vcs::git_output(&["branch", "--sort=-committerdate", "--format=%(refname:short)"], Some(&self.root)).unwrap_or_default();
                (tr("Switch to branch").into(), out.lines().map(|b| PickItem::new(b, b)).collect(), true)
            }
            PickKind::Symbol => {
                self.refresh_outline();
                (tr("Go to symbol").into(), self.outline.iter().map(|(l, s)| PickItem::new(s.trim(), l.to_string()).hint(format!("{}", l + 1))).collect(), false)
            }
        };
        let mut p = Picker::new(title, items);
        p.free_text = free;
        self.overlay = Some(Overlay::Picker(p, kind));
    }

    pub(super) fn accept_pick(&mut self, kind: PickKind, value: String, typed: String) {
        match kind {
            PickKind::Command => self.run(&value),
            PickKind::File | PickKind::Recent => self.open(Path::new(&value)),
            PickKind::Theme => {
                self.set_theme(&value);
                self.write_setting("workbench.colorTheme", serde_json::Value::String(value));
            }
            PickKind::Language => {
                if let (Some(Tab::Text(t)), Some(s)) = (self.tab(), highlight::syntaxes().find_syntax_by_name(&value)) {
                    t.hl.borrow_mut().set_syntax(s);
                }
            }
            PickKind::Setting => {
                let d = crate::config::definition(&value);
                if d.is_some_and(|d| d.kind == "bool" || !d.options.is_empty()) {
                    self.open_picker(PickKind::SettingValue(value));
                } else {
                    let current = crate::config::show_value(&self.settings.get(&value));
                    self.overlay = Some(Overlay::Prompt { title: trf("New value for %1", &[&value]), input: LineInput::with(&current), kind: PromptKind::SettingValue(value) });
                }
            }
            PickKind::SettingValue(key) => match crate::config::parse_value(&key, &value) {
                Ok(v) => self.write_setting(&key, v),
                Err(e) => self.say(&e.to_string(), true),
            },
            PickKind::Task => self.new_terminal(Some(if value.is_empty() { &typed } else { &value })),
            PickKind::Branch => {
                let b = if value.is_empty() { typed } else { value };
                match tools::vcs::git_output(&["switch", &b], Some(&self.root)) {
                    Ok(_) => {
                        self.say(&trf("Switched to %1", &[&b]), false);
                        self.refresh_git();
                        self.refresh_tree();
                    }
                    Err(e) => self.say(&e.to_string(), true),
                }
            }
            PickKind::Symbol => {
                if let (Ok(line), Some(t)) = (value.parse::<usize>(), self.text()) {
                    let pos = t.doc.borrow().lc_to_pos(line, 0);
                    t.cursor = pos;
                    t.anchor = None;
                    t.top = line.saturating_sub(5);
                }
            }
        }
    }

    pub fn write_setting(&mut self, key: &str, value: serde_json::Value) {
        let result = crate::config::load_user().and_then(|mut m| {
            m.insert(key.to_string(), value.clone());
            crate::config::save_user(&m)
        });
        match result {
            Ok(()) => {
                self.reload_settings();
                self.say(&format!("{key} = {}", crate::config::show_value(&value)), false);
            }
            Err(e) => self.say(&e.to_string(), true),
        }
    }

    pub(super) fn accept_prompt(&mut self, kind: PromptKind, text: String) {
        let path_of = |t: &str| {
            let p = PathBuf::from(shellexpand(t));
            if p.is_absolute() {
                p
            } else {
                self.root.join(p)
            }
        };
        match kind {
            PromptKind::Open => {
                let (p, line, col) = split_location(&text);
                self.open(&path_of(&p));
                if let (Some(l), Some(t)) = (line, self.text()) {
                    t.cursor = t.doc.borrow().lc_to_pos(l.saturating_sub(1), col.unwrap_or(1).saturating_sub(1));
                }
            }
            PromptKind::OpenFolder => {
                let p = path_of(&text);
                if p.is_dir() {
                    self.open(&p);
                } else {
                    self.say(&trf("%1 is not a folder", &[&p.display().to_string()]), true);
                }
            }
            PromptKind::SaveAs => {
                let p = path_of(&text);
                if let Some(t) = self.text() {
                    t.doc.borrow_mut().path = Some(p.clone());
                    let first = t.doc.borrow().line(0);
                    t.hl.borrow_mut().set_syntax(highlight::syntax_for(Some(&p), &first));
                }
                self.save_current(false);
                self.refresh_tree();
            }
            PromptKind::GotoLine => {
                let (_, l, c) = split_location(&format!("x:{}", text.trim()));
                if let (Some(l), Some(t)) = (l, self.text()) {
                    let pos = t.doc.borrow().lc_to_pos(l.saturating_sub(1), c.unwrap_or(1).saturating_sub(1));
                    t.cursor = pos;
                    t.anchor = None;
                    t.top = l.saturating_sub(t.view_h / 2 + 1);
                }
            }
            PromptKind::NewFile(dir) | PromptKind::NewFolder(dir) if text.trim().is_empty() => {
                let _ = dir;
            }
            PromptKind::NewFile(dir) => {
                let p = dir.join(text.trim());
                if p.exists() {
                    self.say(&trf("%1 already exists", &[&file_name(&p)]), true);
                    return;
                }
                if let Some(parent) = p.parent() {
                    let _ = std::fs::create_dir_all(parent);
                }
                match std::fs::write(&p, tools::run::template(&p)) {
                    Ok(()) => {
                        self.expanded.insert(dir);
                        self.refresh_tree();
                        self.open(&p);
                    }
                    Err(e) => self.say(&e.to_string(), true),
                }
            }
            PromptKind::NewFolder(dir) => match std::fs::create_dir_all(dir.join(text.trim())) {
                Ok(()) => {
                    self.expanded.insert(dir);
                    self.refresh_tree();
                }
                Err(e) => self.say(&e.to_string(), true),
            },
            PromptKind::Rename(from) => {
                let to = if text.contains('/') || text.contains('\\') { path_of(&text) } else { from.with_file_name(text.trim()) };
                if to.exists() {
                    self.say(&trf("%1 already exists", &[&file_name(&to)]), true);
                    return;
                }
                if let Some(parent) = to.parent() {
                    let _ = std::fs::create_dir_all(parent);
                }
                match std::fs::rename(&from, &to) {
                    Ok(()) => {
                        for g in &mut self.groups {
                            for t in &mut g.tabs {
                                if let Tab::Text(t) = t {
                                    let mut d = t.doc.borrow_mut();
                                    if let Some(p) = d.path.clone() {
                                        if let Ok(rest) = p.strip_prefix(&from) {
                                            d.path = Some(if rest.as_os_str().is_empty() { to.clone() } else { to.join(rest) });
                                        }
                                    }
                                }
                            }
                        }
                        self.refresh_tree();
                        self.refresh_git();
                    }
                    Err(e) => self.say(&e.to_string(), true),
                }
            }
            PromptKind::Commit => {
                if text.trim().is_empty() {
                    self.say(tr("Commit message is empty"), true);
                    return;
                }
                if self.git_entries.iter().all(|e| e.index == ' ' || e.index == '?') {
                    let _ = tools::vcs::git_output(&["add", "-A"], Some(&self.root));
                }
                match tools::vcs::git_output(&["commit", "-m", &text], Some(&self.root)) {
                    Ok(out) => self.say(out.lines().next().unwrap_or("committed"), false),
                    Err(e) => self.say(&e.to_string(), true),
                }
                self.refresh_git();
            }
            PromptKind::SettingValue(key) => match crate::config::parse_value(&key, &text) {
                Ok(v) => self.write_setting(&key, v),
                Err(e) => self.say(&e.to_string(), true),
            },
        }
    }

    pub(super) fn accept_confirm(&mut self, kind: ConfirmKind, save: bool) {
        match kind {
            ConfirmKind::Quit => {
                if !save || self.save_all() {
                    self.quit = true;
                }
            }
            ConfirmKind::CloseTab(g, i) => {
                if save {
                    let prev = (self.group, self.groups[g].active);
                    self.group = g;
                    self.groups[g].active = i;
                    self.save_current(false);
                    if self.tab().is_some_and(|t| t.modified()) {
                        return; // Save As prompt or an error
                    }
                    self.group = prev.0.min(self.groups.len() - 1);
                }
                self.close_tab(g, i, true);
            }
            ConfirmKind::Delete(p) => match trash(&p) {
                Ok(()) => {
                    self.refresh_tree();
                    self.refresh_git();
                    self.say(&trf("Moved %1 to the trash", &[&file_name(&p)]), false);
                }
                Err(e) => self.say(&trf("Could not move to the trash: %1", &[&e.to_string()]), true),
            },
            ConfirmKind::ReplaceAll => self.replace_all(),
            ConfirmKind::Revert => {
                if let Some(t) = self.text() {
                    let path = t.doc.borrow().path.clone();
                    if let Some(p) = path {
                        if let Ok(d) = Doc::open(p) {
                            let text = d.rope.to_string();
                            let len = t.doc.borrow().rope.len_chars();
                            let c = t.cursor;
                            t.doc.borrow_mut().replace(0, len, &text, c, 0);
                            t.cursor = t.cursor.min(t.doc.borrow().rope.len_chars());
                            t.anchor = None;
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- commands
}
