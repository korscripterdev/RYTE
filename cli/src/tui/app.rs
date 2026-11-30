//! The terminal IDE's state and everything that changes it: tabs, editing, side bar, panel,
//! overlays and commands. Drawing lives in ui.rs.

use super::buffer::{col_for_display, display_width, Doc};
use super::commands::{self, COMMANDS, MENUS};
use super::input::{LineInput, PickItem, Picker};
use super::term::{default_shell, Terminal};
use crate::config::Settings;
use crate::highlight::{self, LineCache};
use crate::i18n::{tr, trf};
use crate::theme::Theme;
use crate::tools;
use crossterm::event::{KeyCode, KeyEvent, KeyModifiers};
use std::cell::RefCell;
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::time::Instant;

mod tabs;
mod workspace;
mod prompts;
mod actions;
mod editing;
mod find;
mod keys;

// ------------------------------------------------------------------ tabs

pub struct TextTab {
    pub doc: Rc<RefCell<Doc>>,
    pub hl: Rc<RefCell<LineCache>>,
    pub cursor: usize,
    pub anchor: Option<usize>,
    pub top: usize,
    pub left: usize,
    pub want_col: Option<usize>,
    pub view_h: usize,
}

pub struct HexTab {
    pub path: PathBuf,
    pub data: Vec<u8>,
    pub cursor: usize,
    pub top: usize,
    pub view_h: usize,
}

/// Foreground and background colour of each terminal cell, row by row.
pub type CellGrid = Vec<Vec<(tools::image::Rgb, tools::image::Rgb)>>;

pub struct ImageTab {
    pub path: PathBuf,
    pub img: Option<image::DynamicImage>,
    pub description: Vec<String>,
    pub show_description: bool,
    /// The picture as cells for the last size it was drawn at.
    pub cells: Option<((u16, u16), CellGrid)>,
}

/// A read-only page of styled lines: help, binary inspection, git history.
pub struct PageTab {
    pub title: String,
    pub path: Option<PathBuf>,
    pub lines: Vec<Vec<(String, &'static str)>>, // (text, theme color key)
    pub top: usize,
    pub left: usize,
    pub view_h: usize,
}

pub struct DiffRow {
    pub left: Option<(usize, String)>,
    pub right: Option<(usize, String)>,
    pub tag: similar::ChangeTag,
}

pub struct DiffTab {
    pub title: String,
    pub rows: Vec<DiffRow>,
    pub top: usize,
    pub view_h: usize,
}

pub enum Tab {
    Text(TextTab),
    Hex(HexTab),
    Image(ImageTab),
    Page(PageTab),
    Diff(DiffTab),
}

impl Tab {
    pub fn path(&self) -> Option<PathBuf> {
        match self {
            Tab::Text(t) => t.doc.borrow().path.clone(),
            Tab::Hex(h) => Some(h.path.clone()),
            Tab::Image(i) => Some(i.path.clone()),
            Tab::Page(p) => p.path.clone(),
            Tab::Diff(_) => None,
        }
    }
    pub fn title(&self) -> String {
        match self {
            Tab::Page(p) => p.title.clone(),
            Tab::Diff(d) => d.title.clone(),
            Tab::Hex(h) => format!("{} (hex)", file_name(&h.path)),
            _ => self.path().map(|p| file_name(&p)).unwrap_or_else(|| tr("Untitled").to_string()),
        }
    }
    pub fn modified(&self) -> bool {
        matches!(self, Tab::Text(t) if t.doc.borrow().modified())
    }
}

pub fn file_name(p: &Path) -> String {
    p.file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_else(|| p.display().to_string())
}

#[derive(Default)]
pub struct Group {
    pub tabs: Vec<Tab>,
    pub active: usize,
}

// ------------------------------------------------------------------ parts of the window

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Focus {
    Sidebar,
    Editor,
    Panel,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SideView {
    Explorer,
    Search,
    Git,
    Outline,
}

pub struct Node {
    pub path: PathBuf,
    pub depth: usize,
    pub dir: bool,
}

pub struct SearchState {
    pub query: LineInput,
    pub replace: LineInput,
    pub field: usize, // 0 query, 1 replace, 2 results
    pub case: bool,
    pub regex: bool,
    pub word: bool,
    pub results: Vec<tools::files::Match>,
    pub selected: usize,
    pub error: Option<String>,
}

pub struct FindBar {
    pub query: LineInput,
    pub replace: LineInput,
    pub replace_on: bool,
    pub on_replace: bool,
    pub case: bool,
    pub regex: bool,
    pub word: bool,
    pub matches: Vec<(usize, usize)>,
    pub current: usize,
    pub version: u64,
    pub error: Option<String>,
}

pub enum PickKind {
    Command,
    File,
    Recent,
    Theme,
    Language,
    Setting,
    SettingValue(String),
    Task,
    Branch,
    Symbol,
}

pub enum PromptKind {
    Open,
    OpenFolder,
    SaveAs,
    GotoLine,
    NewFile(PathBuf),
    NewFolder(PathBuf),
    Rename(PathBuf),
    Commit,
    SettingValue(String),
}

pub enum ConfirmKind {
    Quit,
    CloseTab(usize, usize),
    Delete(PathBuf),
    ReplaceAll,
    Revert,
}

pub enum Overlay {
    Picker(Picker, PickKind),
    Prompt { title: String, input: LineInput, kind: PromptKind },
    Confirm { message: String, kind: ConfirmKind, save_option: bool },
    Menu { menu: usize, item: usize },
}

pub struct Options {
    pub paths: Vec<String>,
    pub goto: Option<String>,
    pub readonly: bool,
    pub theme: Option<String>,
    pub sidebar: bool,
    pub panel: bool,
    pub terminal: bool,
    pub zen: bool,
    pub sidebar_width: Option<u16>,
    pub panel_height: Option<u16>,
    pub wrap: Option<bool>,
    pub tab_size: Option<usize>,
    pub line_numbers: Option<String>,
    pub whitespace: bool,
    pub exec: Vec<String>,
    pub diff: Option<(PathBuf, PathBuf)>,
    pub view: Option<String>,
    pub new_file: bool,
    pub restore: bool,
}

pub struct App {
    pub root: PathBuf,
    pub settings: Settings,
    pub theme: Theme,
    pub syn_theme: syntect::highlighting::Theme,
    pub groups: Vec<Group>,
    pub group: usize,
    pub split_down: bool,
    pub split_ratio: u16,
    pub focus: Focus,
    pub sidebar: bool,
    pub sidebar_width: u16,
    pub side: SideView,
    pub panel: bool,
    pub panel_height: u16,
    pub panel_max: bool,
    pub zen: bool,
    pub wrap: bool,
    pub tab_size: usize,
    pub insert_spaces: bool,
    pub line_numbers: String,
    pub whitespace: bool,
    pub readonly: bool,
    pub nodes: Vec<Node>,
    pub expanded: std::collections::HashSet<PathBuf>,
    pub node_sel: usize,
    pub side_scroll: usize,
    pub search: SearchState,
    pub git_branch: String,
    pub git_entries: Vec<tools::vcs::StatusEntry>,
    pub git_sel: usize,
    pub outline: Vec<(usize, String)>,
    pub outline_sel: usize,
    pub terminals: Vec<Terminal>,
    pub term: usize,
    pub overlay: Option<Overlay>,
    pub find: Option<FindBar>,
    pub message: Option<(String, Instant, bool)>,
    pub clipboard: String,
    pub closed: Vec<PathBuf>,
    pub recent: Vec<PathBuf>,
    pub quit: bool,
    pub term_size: (u16, u16),
    pub panel_area: (u16, u16),
    pub osc52: Option<String>,
    pub keyboard_enhanced: bool,
}

const SESSION_FILE: &str = "cli-session.json";

impl App {
    pub fn new(o: Options) -> App {
        let settings = Settings::load();
        let theme_id = o.theme.clone().unwrap_or_else(|| {
            let t = settings.string("workbench.colorTheme");
            if t.is_empty() {
                "ryte-oled".into()
            } else {
                t
            }
        });
        let theme = Theme::load(&theme_id);
        let syn_theme = highlight::syntect_theme(&theme);
        // A folder argument becomes the workspace; otherwise the current folder.
        let mut root = std::env::current_dir().unwrap_or_else(|_| PathBuf::from("."));
        let mut files = Vec::new();
        for p in &o.paths {
            let (path, _, _) = split_location(p);
            if Path::new(&path).is_dir() {
                root = std::fs::canonicalize(&path).unwrap_or_else(|_| PathBuf::from(&path));
            } else {
                files.push(p.clone());
            }
        }
        let tab_size = o.tab_size.unwrap_or(settings.int("editor.tabSize").clamp(1, 16) as usize);
        let wrap = o.wrap.unwrap_or(settings.string("editor.wordWrap") != "off");
        let mut app = App {
            root: root.clone(),
            sidebar: o.sidebar && !o.zen,
            sidebar_width: o.sidebar_width.unwrap_or(30),
            side: SideView::Explorer,
            panel: (o.panel && o.terminal) && !o.zen,
            panel_height: o.panel_height.unwrap_or(12),
            panel_max: false,
            zen: o.zen,
            wrap,
            tab_size,
            insert_spaces: settings.bool("editor.insertSpaces"),
            line_numbers: o.line_numbers.clone().unwrap_or_else(|| settings.string("editor.lineNumbers")),
            whitespace: o.whitespace || settings.string("editor.renderWhitespace") == "all",
            readonly: o.readonly,
            settings,
            theme,
            syn_theme,
            groups: vec![Group::default()],
            group: 0,
            split_down: false,
            split_ratio: 50,
            focus: Focus::Editor,
            nodes: Vec::new(),
            expanded: [root].into_iter().collect(),
            node_sel: 0,
            side_scroll: 0,
            search: SearchState { query: LineInput::default(), replace: LineInput::default(), field: 0, case: false, regex: false, word: false, results: Vec::new(), selected: 0, error: None },
            git_branch: String::new(),
            git_entries: Vec::new(),
            git_sel: 0,
            outline: Vec::new(),
            outline_sel: 0,
            terminals: Vec::new(),
            term: 0,
            overlay: None,
            find: None,
            message: None,
            clipboard: String::new(),
            closed: Vec::new(),
            recent: load_recent(),
            quit: false,
            term_size: (80, 24),
            panel_area: (80, 10),
            osc52: None,
            keyboard_enhanced: false,
        };
        app.refresh_tree();
        app.refresh_git();
        if let Some((l, r)) = &o.diff {
            app.open_diff(l, r);
        }
        let mut restored = false;
        if files.is_empty() && o.diff.is_none() && o.restore && !o.new_file {
            restored = app.restore_session();
        }
        for (i, f) in files.iter().enumerate() {
            let (path, mut line, mut col) = split_location(f);
            if i == 0 {
                if let Some(g) = &o.goto {
                    let (_, l, c) = split_location(&format!("x:{g}"));
                    line = l;
                    col = c;
                }
            }
            if path == "-" {
                let mut text = String::new();
                let _ = std::io::Read::read_to_string(&mut std::io::stdin(), &mut text);
                app.add_tab(text_tab(Doc::new(&text, None)));
            } else {
                app.open_as(Path::new(&path), o.view.as_deref());
                if let (Some(l), Tab::Text(t)) = (line, app.tab_mut_unchecked()) {
                    let pos = t.doc.borrow().lc_to_pos(l.saturating_sub(1), col.unwrap_or(1).saturating_sub(1));
                    t.cursor = pos;
                    t.top = l.saturating_sub(6);
                }
            }
        }
        if o.new_file || (files.is_empty() && !restored && o.diff.is_none()) {
            if o.new_file {
                app.add_tab(text_tab(Doc::new("", None)));
            } else {
                app.welcome();
            }
        }
        if o.terminal {
            app.new_terminal(None);
        }
        for id in &o.exec {
            if commands::find(id).is_some() {
                app.run(id);
            } else {
                app.say(&trf("Unknown command %1", &[id]), true);
            }
        }
        app
    }

    // ---------------------------------------------------------------- messages and helpers

    pub fn say(&mut self, text: &str, error: bool) {
        self.message = Some((text.to_string(), Instant::now(), error));
    }

    pub fn tab(&self) -> Option<&Tab> {
        let g = &self.groups[self.group];
        g.tabs.get(g.active)
    }

    pub fn tab_mut(&mut self) -> Option<&mut Tab> {
        let g = &mut self.groups[self.group];
        g.tabs.get_mut(g.active)
    }

    fn tab_mut_unchecked(&mut self) -> &mut Tab {
        self.tab_mut().expect("a tab was just opened")
    }

    pub fn text(&mut self) -> Option<&mut TextTab> {
        match self.tab_mut() {
            Some(Tab::Text(t)) => Some(t),
            _ => None,
        }
    }
}

// ------------------------------------------------------------------ helpers

pub fn text_tab(doc: Doc) -> Tab {
    let first = doc.line(0);
    let syntax = highlight::syntax_for(doc.path.as_deref(), &first);
    let big = doc.rope.len_bytes() > 20 * 1024 * 1024;
    let mut cache = LineCache::new(syntax);
    if big {
        cache.enabled = false; // very large files open instantly, without colors
    }
    Tab::Text(TextTab { doc: Rc::new(RefCell::new(doc)), hl: Rc::new(RefCell::new(cache)), cursor: 0, anchor: None, top: 0, left: 0, want_col: None, view_h: 20 })
}

fn image_tab(path: &Path) -> Option<Tab> {
    let img = tools::image::open(path).ok();
    let description = match &img {
        Some(i) => tools::image::describe(path, i),
        None => vec![file_name(path), tr("This image could not be decoded.").to_string()],
    };
    Some(Tab::Image(ImageTab { path: path.to_path_buf(), show_description: img.is_none(), img, description, cells: None }))
}

pub fn diff_tab(title: String, left: &str, right: &str) -> DiffTab {
    let d = similar::TextDiff::from_lines(left, right);
    let mut rows = Vec::new();
    for op in d.ops() {
        let changes: Vec<_> = d.iter_changes(op).collect();
        let dels: Vec<_> = changes.iter().filter(|c| c.tag() == similar::ChangeTag::Delete).collect();
        let ins: Vec<_> = changes.iter().filter(|c| c.tag() == similar::ChangeTag::Insert).collect();
        if dels.is_empty() && ins.is_empty() {
            for c in changes {
                rows.push(DiffRow {
                    left: c.old_index().map(|i| (i + 1, c.value().trim_end_matches('\n').to_string())),
                    right: c.new_index().map(|i| (i + 1, c.value().trim_end_matches('\n').to_string())),
                    tag: similar::ChangeTag::Equal,
                });
            }
            continue;
        }
        // Pair deleted and inserted lines side by side.
        for i in 0..dels.len().max(ins.len()) {
            let l = dels.get(i).map(|c| (c.old_index().unwrap_or(0) + 1, c.value().trim_end_matches('\n').to_string()));
            let r = ins.get(i).map(|c| (c.new_index().unwrap_or(0) + 1, c.value().trim_end_matches('\n').to_string()));
            let tag = match (&l, &r) {
                (Some(_), None) => similar::ChangeTag::Delete,
                (None, Some(_)) => similar::ChangeTag::Insert,
                _ => similar::ChangeTag::Delete, // changed line: shown as both
            };
            rows.push(DiffRow { left: l, right: r, tag });
        }
    }
    DiffTab { title, rows, top: 0, view_h: 20 }
}

fn scroll(top: usize, len: usize, h: usize, key: KeyCode) -> usize {
    let max = len.saturating_sub(h.max(1));
    match key {
        KeyCode::Up | KeyCode::Char('k') => top.saturating_sub(1),
        KeyCode::Down | KeyCode::Char('j') => (top + 1).min(max),
        KeyCode::PageUp => top.saturating_sub(h),
        KeyCode::PageDown | KeyCode::Char(' ') => (top + h).min(max),
        KeyCode::Home | KeyCode::Char('g') => 0,
        KeyCode::End | KeyCode::Char('G') => max,
        _ => top,
    }
}

fn read_head(p: &Path) -> Vec<u8> {
    use std::io::Read;
    let mut buf = vec![0u8; 8192];
    let n = std::fs::File::open(p).and_then(|mut f| f.read(&mut buf)).unwrap_or(0);
    buf.truncate(n);
    buf
}

/// "file.rs:12:5" → ("file.rs", Some(12), Some(5)); Windows drive letters are kept.
pub fn split_location(s: &str) -> (String, Option<usize>, Option<usize>) {
    let parts: Vec<&str> = s.rsplitn(3, ':').collect();
    let num = |x: &str| x.parse::<usize>().ok().filter(|n| *n > 0);
    match parts.as_slice() {
        [c, l, p] if num(c).is_some() && num(l).is_some() && !p.is_empty() => (p.to_string(), num(l), num(c)),
        [l, rest @ ..] if num(l).is_some() && !rest.is_empty() => {
            let path = rest.iter().rev().cloned().collect::<Vec<_>>().join(":");
            (path, num(l), None)
        }
        _ => (s.to_string(), None, None),
    }
}

fn shellexpand(s: &str) -> String {
    if let Some(rest) = s.strip_prefix("~/") {
        if let Some(h) = dirs::home_dir() {
            return h.join(rest).display().to_string();
        }
    }
    s.to_string()
}

fn complete_path(input: &mut LineInput, root: &Path) {
    let text = shellexpand(&input.text);
    let p = PathBuf::from(&text);
    let full = if p.is_absolute() { p } else { root.join(&p) };
    let (dir, prefix) = if text.ends_with('/') || text.ends_with('\\') { (full.clone(), String::new()) } else { (full.parent().map(Path::to_path_buf).unwrap_or_default(), file_name(&full)) };
    let Ok(rd) = std::fs::read_dir(&dir) else { return };
    let mut names: Vec<(String, bool)> = rd.filter_map(|e| e.ok()).map(|e| (e.file_name().to_string_lossy().into_owned(), e.path().is_dir())).filter(|(n, _)| n.starts_with(&prefix)).collect();
    names.sort();
    if names.is_empty() {
        return;
    }
    // Longest common prefix of the candidates.
    let mut common = names[0].0.clone();
    for (n, _) in &names[1..] {
        while !n.starts_with(&common) {
            common.pop();
        }
    }
    let base = &text[..text.len() - prefix.len()];
    let mut out = format!("{base}{common}");
    if names.len() == 1 && names[0].1 {
        out.push('/');
    }
    input.set(&out);
}

fn glob_match(pattern: &str, name: &str) -> bool {
    if !pattern.contains('*') && !pattern.contains('?') {
        return pattern == name;
    }
    let re = format!("^{}$", regex::escape(pattern).replace(r"\*", ".*").replace(r"\?", "."));
    regex::Regex::new(&re).is_ok_and(|r| r.is_match(name))
}

fn load_recent() -> Vec<PathBuf> {
    let path = crate::config::data_dir().join(SESSION_FILE);
    std::fs::read_to_string(path)
        .ok()
        .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok())
        .map(|v| v["_recent"].as_array().into_iter().flatten().filter_map(|x| x.as_str().map(PathBuf::from)).collect())
        .unwrap_or_default()
}

/// Moves to the system trash rather than deleting for good.
pub fn trash(p: &Path) -> std::io::Result<()> {
    let ok = |s: std::process::ExitStatus| if s.success() { Ok(()) } else { Err(std::io::Error::other("the trash command failed")) };
    if cfg!(target_os = "macos") {
        let script = format!("tell application \"Finder\" to delete POSIX file \"{}\"", p.display().to_string().replace('"', "\\\""));
        if std::process::Command::new("osascript").args(["-e", &script]).stdout(std::process::Stdio::null()).stderr(std::process::Stdio::null()).status().is_ok_and(|s| s.success()) {
            return Ok(());
        }
        let trash = dirs::home_dir().ok_or_else(|| std::io::Error::other("no home"))?.join(".Trash");
        let mut dest = trash.join(file_name(p));
        let mut n = 1;
        while dest.exists() {
            dest = trash.join(format!("{} {n}", file_name(p)));
            n += 1;
        }
        return std::fs::rename(p, dest);
    }
    if cfg!(windows) {
        let kind = if p.is_dir() { "DeleteDirectory" } else { "DeleteFile" };
        let script = format!(
            "Add-Type -AssemblyName Microsoft.VisualBasic; [Microsoft.VisualBasic.FileIO.FileSystem]::{kind}('{}', 'OnlyErrorDialogs', 'SendToRecycleBin')",
            p.display().to_string().replace('\'', "''")
        );
        return ok(std::process::Command::new("powershell").args(["-NoProfile", "-Command", &script]).status()?);
    }
    if std::process::Command::new("gio").args(["trash", &p.display().to_string()]).status().is_ok_and(|s| s.success()) {
        return Ok(());
    }
    // The freedesktop trash folder, by hand.
    let base = dirs::data_dir().ok_or_else(|| std::io::Error::other("no data folder"))?.join("Trash");
    std::fs::create_dir_all(base.join("files"))?;
    std::fs::create_dir_all(base.join("info"))?;
    let name = file_name(p);
    std::fs::write(base.join("info").join(format!("{name}.trashinfo")), format!("[Trash Info]\nPath={}\n", p.display()))?;
    std::fs::rename(p, base.join("files").join(name))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn locations() {
        assert_eq!(split_location("a.rs:12:5"), ("a.rs".into(), Some(12), Some(5)));
        assert_eq!(split_location("a.rs:12"), ("a.rs".into(), Some(12), None));
        assert_eq!(split_location("C:\\x\\a.rs:3"), ("C:\\x\\a.rs".into(), Some(3), None));
        assert_eq!(split_location("C:\\x\\a.rs"), ("C:\\x\\a.rs".into(), None, None));
        assert!(glob_match("*.log", "x.log"));
        assert!(!glob_match("*.log", "x.txt"));
        assert!(glob_match(".git", ".git"));
    }

    #[test]
    fn diff_rows_pair_changes() {
        let d = diff_tab("t".into(), "a\nb\nc\n", "a\nB\nc\nd\n");
        assert_eq!(d.rows.len(), 4);
        assert_eq!(d.rows[1].left.as_ref().unwrap().1, "b");
        assert_eq!(d.rows[1].right.as_ref().unwrap().1, "B");
        assert!(d.rows[3].left.is_none());
    }
}
