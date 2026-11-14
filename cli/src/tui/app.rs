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

pub struct ImageTab {
    pub path: PathBuf,
    pub img: Option<image::DynamicImage>,
    pub description: Vec<String>,
    pub show_description: bool,
    /// The picture as cells for the last size it was drawn at.
    pub cells: Option<((u16, u16), Vec<Vec<(tools::image::Rgb, tools::image::Rgb)>>)>,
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

    pub fn add_tab(&mut self, tab: Tab) {
        let g = &mut self.groups[self.group];
        g.tabs.push(tab);
        g.active = g.tabs.len() - 1;
        self.focus = Focus::Editor;
        self.find = None;
    }

    // ---------------------------------------------------------------- opening

    pub fn open(&mut self, path: &Path) {
        self.open_as(path, None)
    }

    pub fn open_as(&mut self, path: &Path, view: Option<&str>) {
        let abs = if path.is_absolute() { path.to_path_buf() } else { self.root.join(path) };
        let abs = std::fs::canonicalize(&abs).unwrap_or(abs);
        if abs.is_dir() {
            self.root = abs;
            self.expanded = [self.root.clone()].into_iter().collect();
            self.refresh_tree();
            self.refresh_git();
            self.sidebar = true;
            self.side = SideView::Explorer;
            self.focus = Focus::Sidebar;
            return;
        }
        // Already open in this group: switch to it.
        if view.is_none() {
            if let Some(i) = self.groups[self.group].tabs.iter().position(|t| t.path().as_deref() == Some(abs.as_path()) && !matches!(t, Tab::Page(_))) {
                self.groups[self.group].active = i;
                self.focus = Focus::Editor;
                return;
            }
        }
        self.recent.retain(|p| p != &abs);
        self.recent.insert(0, abs.clone());
        self.recent.truncate(30);
        let ext = abs.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
        let image_ext = ["png", "jpg", "jpeg", "gif", "bmp", "webp", "ico", "tif", "tiff"].contains(&ext.as_str());
        let tab = match view {
            Some("hex") => self.hex_tab(&abs),
            Some("image") => image_tab(&abs),
            Some("binary") => self.binary_page(&abs),
            Some("text") => self.text_file_tab(&abs),
            _ if image_ext => image_tab(&abs),
            _ => {
                let head = read_head(&abs);
                if tools::text::looks_binary(&head) {
                    if tools::bytes::inspect_bytes(&std::fs::read(&abs).unwrap_or_default()).is_ok() {
                        self.binary_page(&abs)
                    } else if ["pdf", "mp3", "mp4", "mov", "wav", "zip", "gz", "ttf", "otf", "woff", "woff2"].contains(&ext.as_str()) {
                        self.describe_page(&abs)
                    } else {
                        self.hex_tab(&abs)
                    }
                } else {
                    self.text_file_tab(&abs)
                }
            }
        };
        if let Some(t) = tab {
            self.add_tab(t);
            if self.settings.bool("explorer.autoReveal") {
                self.reveal(&abs);
            }
        }
    }

    fn text_file_tab(&mut self, path: &Path) -> Option<Tab> {
        let size = std::fs::metadata(path).map(|m| m.len()).unwrap_or(0);
        let max = self.settings.int("files.maxSizeMB").max(1) as u64 * 1024 * 1024;
        if size > max.max(64 * 1024 * 1024) {
            self.say(&trf("%1 is too large to open as text; showing it as hex", &[&file_name(path)]), true);
            return self.hex_tab(path);
        }
        match Doc::open(path.to_path_buf()) {
            Ok(mut d) => {
                d.readonly = self.readonly;
                Some(text_tab(d))
            }
            Err(e) => {
                self.say(&format!("{}: {e}", file_name(path)), true);
                None
            }
        }
    }

    fn hex_tab(&mut self, path: &Path) -> Option<Tab> {
        match std::fs::read(path) {
            Ok(data) => Some(Tab::Hex(HexTab { path: path.to_path_buf(), data, cursor: 0, top: 0, view_h: 20 })),
            Err(e) => {
                self.say(&e.to_string(), true);
                None
            }
        }
    }

    fn binary_page(&mut self, path: &Path) -> Option<Tab> {
        let data = std::fs::read(path).ok()?;
        let info = match tools::bytes::inspect_bytes(&data) {
            Ok(i) => i,
            Err(e) => {
                self.say(&e.to_string(), true);
                return self.hex_tab(path);
            }
        };
        let mut lines: Vec<Vec<(String, &'static str)>> = vec![
            vec![(format!("{} · {} · {}-bit · {}", info.format, info.arch, info.bits, info.kind), "accent")],
            vec![(format!("{} {:#x}", tr("Entry point"), info.entry), "text")],
            vec![(format!("{} {} · SHA-256 {}", tr("Size"), tools::files::human_size(data.len() as u64), tools::bytes::digest("sha256", &data).unwrap_or_default()), "textMuted")],
        ];
        for n in &info.notes {
            lines.push(vec![(n.clone(), "warning")]);
        }
        lines.push(vec![]);
        lines.push(vec![(format!("{} ({})", tr("Sections"), info.sections.len()), "accent")]);
        for s in &info.sections {
            let color = if s.entropy > 7.2 { "error" } else { "text" };
            lines.push(vec![
                (format!("  {:<28} {:>#14x} {:>#10x} {:>10} {:<4} ", s.name, s.address, s.offset, s.size, s.flags), "text"),
                (format!("{:>5.2}", s.entropy), color),
            ]);
        }
        let mut list = |title: &str, v: &Vec<tools::bytes::Symbol>| {
            lines.push(vec![]);
            lines.push(vec![(format!("{title} ({})", v.len()), "accent")]);
            for s in v.iter().take(5000) {
                if s.library.is_empty() {
                    lines.push(vec![(format!("  {:>#14x}  ", s.address), "textMuted"), (s.name.clone(), "text")]);
                } else {
                    lines.push(vec![(format!("  {:<24} ", s.library), "textMuted"), (s.name.clone(), "text")]);
                }
            }
        };
        list(tr("Symbols"), &info.symbols);
        list(tr("Imports"), &info.imports);
        list(tr("Exports"), &info.exports);
        lines.push(vec![]);
        lines.push(vec![(format!("{} ({})", tr("Libraries"), info.libraries.len()), "accent")]);
        for l in &info.libraries {
            lines.push(vec![(format!("  {l}"), "text")]);
        }
        lines.push(vec![]);
        lines.push(vec![(tr("View: Reopen as Hex shows the bytes; ryte strings lists the text inside.").to_string(), "textMuted")]);
        Some(Tab::Page(PageTab { title: format!("{} ({})", file_name(path), info.format), path: Some(path.to_path_buf()), lines, top: 0, left: 0, view_h: 20 }))
    }

    fn describe_page(&mut self, path: &Path) -> Option<Tab> {
        let meta = std::fs::metadata(path).ok()?;
        let head = read_head(path);
        let kind = match head.get(..4) {
            Some(b"%PDF") => "PDF document",
            Some([0x50, 0x4b, 3, 4]) => "ZIP archive (also .docx, .xlsx, .jar, .apk)",
            Some([0x1f, 0x8b, _, _]) => "gzip compressed data",
            Some(b"ID3\x03") | Some(b"ID3\x04") => "MP3 audio",
            Some(b"RIFF") => "RIFF media (WAV audio or AVI video)",
            Some(b"OggS") => "Ogg media",
            Some([0, 1, 0, 0]) | Some(b"OTTO") | Some(b"true") => "font",
            Some(b"wOFF") | Some(b"wOF2") => "web font",
            _ if head.get(4..8) == Some(b"ftyp") => "MP4 / MOV / HEIC media",
            _ => "binary data",
        };
        let mut lines = vec![
            vec![(file_name(path), "accent")],
            vec![(format!("{}: {kind}", tr("Kind")), "text")],
            vec![(format!("{}: {}", tr("Size"), tools::files::human_size(meta.len())), "text")],
        ];
        if kind.starts_with("PDF") {
            let data = std::fs::read(path).unwrap_or_default();
            let pages = data.windows(10).filter(|w| w.starts_with(b"/Type /Page") && w[10 - 1] != b's').count();
            lines.push(vec![(format!("{}: {pages}", tr("Pages (estimated)")), "text")]);
        }
        lines.push(vec![]);
        lines.push(vec![(tr("This kind of file cannot be shown as text. File: Open in RYTE Desktop shows it fully.").to_string(), "textMuted")]);
        Some(Tab::Page(PageTab { title: file_name(path), path: Some(path.to_path_buf()), lines, top: 0, left: 0, view_h: 20 }))
    }

    pub fn open_diff(&mut self, left: &Path, right: &Path) {
        let (Ok(l), Ok(r)) = (tools::vcs::read_text(left), tools::vcs::read_text(right)) else {
            self.say(tr("Could not read both files"), true);
            return;
        };
        let title = format!("{} ↔ {}", file_name(left), file_name(right));
        self.add_tab(Tab::Diff(diff_tab(title, &l, &r)));
    }

    pub fn welcome(&mut self) {
        let k = |id: &str| commands::first_key(id).to_string();
        let mut lines: Vec<Vec<(String, &'static str)>> = vec![
            vec![("RYTE".into(), "accent"), (format!("  {}", env!("CARGO_PKG_VERSION")), "textMuted")],
            vec![(tr("A keyboard-only IDE in your terminal.").to_string(), "text")],
            vec![],
        ];
        for (id, label) in [
            ("view.palette", tr("Every command")),
            ("view.menu", tr("Menus")),
            ("file.quickOpen", tr("Go to a file")),
            ("file.open", tr("Open a file by path")),
            ("view.toggleSidebar", tr("Show or hide the side bar")),
            ("view.togglePanel", tr("Show or hide the terminal")),
            ("view.cycleFocus", tr("Move between side bar, editor and panel")),
            ("terminal.run", tr("Run this file or project")),
            ("help.keys", tr("All keyboard shortcuts")),
            ("app.quit", tr("Quit")),
        ] {
            lines.push(vec![(format!("  {:<16}", k(id)), "accent"), (label.to_string(), "text")]);
        }
        lines.push(vec![]);
        lines.push(vec![(trf("Folder: %1", &[&self.root.display().to_string()]), "textMuted")]);
        lines.push(vec![(trf("Settings are shared with the RYTE desktop app: %1", &[&crate::config::settings_path().display().to_string()]), "textMuted")]);
        self.add_tab(Tab::Page(PageTab { title: tr("Welcome").into(), path: None, lines, top: 0, left: 0, view_h: 20 }));
    }

    pub fn keys_page(&mut self) {
        let mut lines: Vec<Vec<(String, &'static str)>> = Vec::new();
        for menu in MENUS {
            lines.push(vec![(tr(menu).to_string(), "accent")]);
            for c in COMMANDS.iter().filter(|c| c.menu == *menu) {
                lines.push(vec![(format!("  {:<28}", c.keys.join(", ")), "syntaxKeyword"), (tr(c.title).to_string(), "text"), (format!("   {}", c.id), "textMuted")]);
            }
            lines.push(vec![]);
        }
        lines.push(vec![(tr("Side bar").to_string(), "accent")]);
        for (k, d) in [
            ("↑ ↓ ← →  Enter", tr("Move, open and close folders, open files")),
            ("n  /  Shift+N", tr("New file / new folder")),
            ("r  /  F2", tr("Rename or move")),
            ("d  /  Delete", tr("Move to trash")),
            ("c", tr("Copy path")),
            (".", tr("Show or hide hidden files")),
            ("s  u  a  c  p", tr("Git: stage, unstage, stage all, commit, push")),
            ("Tab", tr("Search: next field")),
            ("Alt+C  Alt+R  Alt+W", tr("Search: case, regular expression, whole word")),
        ] {
            lines.push(vec![(format!("  {k:<28}"), "syntaxKeyword"), (d.to_string(), "text")]);
        }
        lines.push(vec![]);
        lines.push(vec![(tr("Terminal panel").to_string(), "accent")]);
        lines.push(vec![(format!("  {:<28}", "F6 / Ctrl+J"), "syntaxKeyword"), (tr("Leave the terminal (every other key goes to the shell)").to_string(), "text")]);
        lines.push(vec![(format!("  {:<28}", "Shift+PageUp / PageDown"), "syntaxKeyword"), (tr("Scroll back").to_string(), "text")]);
        self.add_tab(Tab::Page(PageTab { title: tr("Keyboard Shortcuts").into(), path: None, lines, top: 0, left: 0, view_h: 20 }));
    }

    // ---------------------------------------------------------------- side bar data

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
        let _ = tools::files::search_files(&re, &[self.root.clone()], false, false, &[], &[], 1000, |m| {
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

    fn session_key(&self) -> String {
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

    fn restore_session(&mut self) -> bool {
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
                if let Ok(w) = tools::files::walker(&[self.root.clone()], false, false, &[], &[]) {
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

    fn accept_pick(&mut self, kind: PickKind, value: String, typed: String) {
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

    fn accept_prompt(&mut self, kind: PromptKind, text: String) {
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

    fn accept_confirm(&mut self, kind: ConfirmKind, save: bool) {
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

    fn git_result(&mut self, r: anyhow::Result<String>) {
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

    fn copy_cut(&mut self, cut: bool) {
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

    fn paste(&mut self) {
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

    fn indent_unit(&self) -> String {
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

    fn selected_lines(t: &TextTab) -> (usize, usize) {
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
                    if l.starts_with('\t') {
                        l[1..].to_string()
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

    fn comment_token(&self) -> Option<&'static str> {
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

    fn toggle_comment(&mut self) {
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

    fn duplicate_line(&mut self, up: bool) {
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

    fn delete_line(&mut self) {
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

    fn move_line(&mut self, dir: isize) {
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

    fn join_lines(&mut self) {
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

    fn select_word_or_next(&mut self) {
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

    fn transform_selection(&mut self, f: impl Fn(&str) -> String) {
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

    fn transform_lines(&mut self, f: impl Fn(Vec<String>) -> Vec<String>) {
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

    fn transform_doc(&mut self, f: impl Fn(&str) -> Result<String, String>) {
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

    pub fn open_find(&mut self, replace: bool) {
        let selected = self.text().and_then(|t| t.anchor.filter(|a| *a != t.cursor).map(|a| t.doc.borrow().slice(a.min(t.cursor), a.max(t.cursor))));
        if self.text().is_none() {
            return;
        }
        let keep = self.find.take();
        let mut f = keep.unwrap_or(FindBar {
            query: LineInput::default(),
            replace: LineInput::default(),
            replace_on: false,
            on_replace: false,
            case: false,
            regex: false,
            word: false,
            matches: Vec::new(),
            current: 0,
            version: u64::MAX,
            error: None,
        });
        if let Some(s) = selected.filter(|s| !s.contains('\n')) {
            f.query.set(&s);
        }
        f.replace_on = replace || f.replace_on;
        f.on_replace = false;
        f.version = u64::MAX;
        self.find = Some(f);
        self.update_find();
    }

    pub fn update_find(&mut self) {
        let Some(Tab::Text(t)) = self.tab() else { return };
        let doc = t.doc.clone();
        let cursor = t.cursor;
        let Some(f) = self.find.as_mut() else { return };
        let version = doc.borrow().version;
        f.matches.clear();
        f.error = None;
        f.version = version;
        if f.query.text.is_empty() {
            return;
        }
        let re = match tools::files::build_regex(&f.query.text, f.regex, !f.case, f.word) {
            Ok(r) => r,
            Err(e) => {
                f.error = Some(e.to_string());
                return;
            }
        };
        let d = doc.borrow();
        let text = d.rope.to_string();
        for m in re.find_iter(&text).take(100_000) {
            if m.start() == m.end() {
                continue;
            }
            f.matches.push((d.rope.byte_to_char(m.start()), d.rope.byte_to_char(m.end())));
        }
        f.current = f.matches.iter().position(|(a, _)| *a >= cursor).unwrap_or(0);
    }

    pub fn find_step(&mut self, dir: isize) {
        if self.find.is_none() {
            self.open_find(false);
        }
        let Some(f) = self.find.as_mut() else { return };
        if f.matches.is_empty() {
            return;
        }
        let n = f.matches.len() as isize;
        f.current = (f.current as isize + dir).rem_euclid(n) as usize;
        let (a, b) = f.matches[f.current];
        if let Some(t) = self.text() {
            t.anchor = Some(a);
            t.cursor = b;
        }
    }

    pub fn replace_one(&mut self) {
        let Some(f) = self.find.as_ref() else { return };
        let Some(&(a, b)) = f.matches.get(f.current) else { return };
        let (rep, regex, query, case, word) = (f.replace.text.clone(), f.regex, f.query.text.clone(), f.case, f.word);
        if let Some(t) = self.text() {
            let found = t.doc.borrow().slice(a, b);
            let new = if regex {
                tools::files::build_regex(&query, true, !case, word).map(|re| re.replace(&found, rep.as_str()).into_owned()).unwrap_or(rep)
            } else {
                rep
            };
            let c = t.cursor;
            t.doc.borrow_mut().replace(a, b, &new, c, a + new.chars().count());
            t.cursor = a + new.chars().count();
            t.anchor = None;
        }
        self.update_find();
        self.find_step(0);
    }

    pub fn replace_all(&mut self) {
        let Some(f) = self.find.as_ref() else { return };
        let (rep, query) = (f.replace.text.clone(), f.query.text.clone());
        let Ok(re) = tools::files::build_regex(&query, f.regex, !f.case, f.word) else { return };
        let rep = if f.regex { rep } else { rep.replace('$', "$$") };
        let n = f.matches.len();
        if let Some(t) = self.text() {
            let text = t.doc.borrow().rope.to_string();
            let new = re.replace_all(&text, rep.as_str()).into_owned();
            let len = t.doc.borrow().rope.len_chars();
            let c = t.cursor;
            t.doc.borrow_mut().replace(0, len, &new, c, c);
            t.cursor = c.min(t.doc.borrow().rope.len_chars());
            t.anchor = None;
        }
        self.update_find();
        self.say(&trf("Replaced %1 match(es)", &[&n.to_string()]), false);
    }

    // ---------------------------------------------------------------- explorer actions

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
    fn terminal_takes(k: &KeyEvent) -> bool {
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

    fn find_key(&mut self, k: KeyEvent) -> bool {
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

    fn search_key(&mut self, k: KeyEvent) -> bool {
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

    fn replace_in_files(&mut self) {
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

    fn sidebar_key(&mut self, k: KeyEvent) {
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
                            } else if k.code != KeyCode::Right && k.code != KeyCode::Char('l') || true {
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

    fn editor_key(&mut self, k: KeyEvent) {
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
            KeyCode::Char(c) if !ctrl && !(alt && !c.is_alphanumeric() && false) => {
                if alt {
                    return;
                }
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

    fn overlay_key(&mut self, k: KeyEvent) {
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
