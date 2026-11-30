//! Opening files, pages and tabs.

use super::*;

impl App {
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

    pub(super) fn text_file_tab(&mut self, path: &Path) -> Option<Tab> {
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

    pub(super) fn hex_tab(&mut self, path: &Path) -> Option<Tab> {
        match std::fs::read(path) {
            Ok(data) => Some(Tab::Hex(HexTab { path: path.to_path_buf(), data, cursor: 0, top: 0, view_h: 20 })),
            Err(e) => {
                self.say(&e.to_string(), true);
                None
            }
        }
    }

    pub(super) fn binary_page(&mut self, path: &Path) -> Option<Tab> {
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

    pub(super) fn describe_page(&mut self, path: &Path) -> Option<Tab> {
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
}
