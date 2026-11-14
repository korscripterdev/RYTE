//! Drawing the terminal IDE into ratatui's buffer.

use super::app::*;
use super::buffer::display_width;
use super::commands::{COMMANDS, MENUS};
use crate::i18n::{tr, trf};
use ratatui::buffer::Buffer;
use ratatui::layout::{Position, Rect};
use ratatui::style::{Color, Modifier, Style};
use ratatui::Frame;
use unicode_segmentation::UnicodeSegmentation;
use unicode_width::UnicodeWidthStr;

/// Writes text from (x, y), at most `max` columns; returns the columns used.
pub fn put(buf: &mut Buffer, x: u16, y: u16, max: u16, text: &str, style: Style) -> u16 {
    let area = buf.area;
    if y >= area.bottom() || x >= area.right() {
        return 0;
    }
    let max = max.min(area.right() - x);
    let mut used = 0u16;
    for g in text.graphemes(true) {
        let g = if g == "\t" { " " } else { g };
        let w = g.width() as u16;
        if w == 0 {
            continue;
        }
        if used + w > max {
            break;
        }
        let cell = &mut buf[(x + used, y)];
        cell.set_symbol(g).set_style(style);
        if w == 2 {
            buf[(x + used + 1, y)].set_symbol("").set_style(style);
        }
        used += w;
    }
    used
}

fn fill(buf: &mut Buffer, r: Rect, style: Style) {
    let r = r.intersection(buf.area);
    for y in r.top()..r.bottom() {
        for x in r.left()..r.right() {
            buf[(x, y)].set_symbol(" ").set_style(style);
        }
    }
}

fn mix(app: &App, key: &str, onto: &str, amount: f32) -> Color {
    let (a, b) = (app.theme.rgb_of(key), app.theme.rgb_of(onto));
    let m = |x: u8, y: u8| (x as f32 * amount + y as f32 * (1.0 - amount)) as u8;
    app.theme.color(m(a.0, b.0), m(a.1, b.1), m(a.2, b.2))
}

pub struct Areas {
    pub sidebar: Option<Rect>,
    pub editor: Rect,
    pub panel: Option<Rect>,
}

pub fn layout(app: &App, size: Rect) -> (Option<Rect>, Areas, Rect) {
    let menu = if app.zen { None } else { Some(Rect::new(0, 0, size.width, 1)) };
    let top = u16::from(menu.is_some());
    let status = Rect::new(0, size.height.saturating_sub(1), size.width, 1);
    let body = Rect::new(0, top, size.width, size.height.saturating_sub(top + 1));
    let side_w = if app.sidebar && !app.zen { app.sidebar_width.min(body.width.saturating_sub(20)) } else { 0 };
    let sidebar = (side_w > 0).then(|| Rect::new(0, body.y, side_w, body.height));
    let right = Rect::new(side_w, body.y, body.width - side_w, body.height);
    let panel_h = if app.panel && !app.zen {
        if app.panel_max { right.height.saturating_sub(3) } else { app.panel_height.min(right.height.saturating_sub(5)) }
    } else {
        0
    };
    let panel = (panel_h > 2).then(|| Rect::new(right.x, right.bottom() - panel_h, right.width, panel_h));
    let editor = Rect::new(right.x, right.y, right.width, right.height - if panel.is_some() { panel_h } else { 0 });
    (menu, Areas { sidebar, editor, panel }, status)
}

pub fn draw(f: &mut Frame, app: &mut App) {
    let size = f.area();
    app.term_size = (size.width, size.height);
    let bg = Style::default().bg(app.theme.c("editorBackground")).fg(app.theme.c("text"));
    fill(f.buffer_mut(), size, bg);
    let (menu, areas, status) = layout(app, size);
    let mut cursor: Option<(u16, u16)> = None;
    if let Some(m) = menu {
        draw_menu_bar(f.buffer_mut(), app, m);
    }
    if let Some(s) = areas.sidebar {
        draw_sidebar(f.buffer_mut(), app, s, &mut cursor);
    }
    draw_editor_area(f.buffer_mut(), app, areas.editor, &mut cursor);
    if let Some(p) = areas.panel {
        draw_panel(f.buffer_mut(), app, p, &mut cursor);
    }
    draw_status(f.buffer_mut(), app, status);
    if app.overlay.is_some() {
        cursor = None;
        draw_overlay(f.buffer_mut(), app, size, &mut cursor);
    }
    if let Some((x, y)) = cursor {
        f.set_cursor_position(Position::new(x, y));
    }
}

// ------------------------------------------------------------------ bars

fn draw_menu_bar(buf: &mut Buffer, app: &App, r: Rect) {
    let style = Style::default().bg(app.theme.c("surface")).fg(app.theme.c("textMuted"));
    fill(buf, r, style);
    let open = match app.overlay {
        Some(Overlay::Menu { menu, .. }) => Some(menu),
        _ => None,
    };
    let mut x = r.x + 1;
    for (i, m) in MENUS.iter().enumerate() {
        let label = format!(" {} ", tr(m));
        let s = if open == Some(i) { Style::default().bg(app.theme.c("accent")).fg(app.theme.c("accentText")) } else { style };
        x += put(buf, x, r.y, r.right().saturating_sub(x), &label, s);
    }
    let name = app.root.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let right = format!("{name}  ·  F1 {}  F10 {} ", tr("Commands"), tr("Menu"));
    let w = right.width() as u16;
    if r.width > x + w + 2 {
        put(buf, r.right() - w, r.y, w, &right, style);
    }
}

fn draw_status(buf: &mut Buffer, app: &App, r: Rect) {
    let style = Style::default().bg(app.theme.c("statusBar")).fg(app.theme.c("statusBarText"));
    fill(buf, r, style);
    let mut left = String::new();
    if !app.git_branch.is_empty() {
        left.push_str(&format!(" ⎇ {}", app.git_branch));
        if !app.git_entries.is_empty() {
            left.push_str(&format!(" ●{}", app.git_entries.len()));
        }
        left.push_str("  ");
    }
    let mut x = r.x + put(buf, r.x, r.y, r.width, &left, style);
    if let Some((msg, at, error)) = &app.message {
        if at.elapsed().as_secs() < 5 {
            let s = style.fg(app.theme.c(if *error { "error" } else { "success" }));
            x += put(buf, x, r.y, r.width.saturating_sub(x), msg, s);
        }
    }
    let mut right = Vec::new();
    match app.tab() {
        Some(Tab::Text(t)) => {
            let d = t.doc.borrow();
            let (l, c) = d.pos_to_lc(t.cursor);
            if let Some(a) = t.anchor.filter(|a| *a != t.cursor) {
                right.push(trf("%1 selected", &[&(a.max(t.cursor) - a.min(t.cursor)).to_string()]));
            }
            right.push(trf("Ln %1, Col %2", &[&(l + 1).to_string(), &(c + 1).to_string()]));
            right.push(if app.insert_spaces { trf("Spaces: %1", &[&app.tab_size.to_string()]) } else { trf("Tab: %1", &[&app.tab_size.to_string()]) });
            right.push(if d.bom { "UTF-8 BOM".into() } else { "UTF-8".into() });
            right.push(if d.crlf { "CRLF".into() } else { "LF".into() });
            right.push(t.hl.borrow().syntax_name().to_string());
            if d.readonly {
                right.push(tr("Read-only").into());
            }
        }
        Some(Tab::Hex(h)) => right.push(format!("{:#x} / {}", h.cursor, h.data.len())),
        _ => {}
    }
    if app.wrap {
        right.push(tr("Wrap").into());
    }
    let text = format!("{}  ", right.join("   "));
    let w = text.width() as u16;
    if r.width > x + w {
        put(buf, r.right() - w, r.y, w, &text, style);
    }
}

// ------------------------------------------------------------------ side bar

fn draw_sidebar(buf: &mut Buffer, app: &mut App, r: Rect, cursor: &mut Option<(u16, u16)>) {
    let focused = app.focus == Focus::Sidebar;
    let base = Style::default().bg(app.theme.c("surface")).fg(app.theme.c("text"));
    fill(buf, r, base);
    // Right border.
    for y in r.top()..r.bottom() {
        buf[(r.right() - 1, y)].set_symbol("│").set_style(base.fg(app.theme.c("border")));
    }
    let inner = Rect::new(r.x, r.y, r.width - 1, r.height);
    let views = [(SideView::Explorer, tr("Explorer")), (SideView::Search, tr("Search")), (SideView::Git, tr("Git")), (SideView::Outline, tr("Outline"))];
    let mut x = inner.x + 1;
    for (i, (v, name)) in views.iter().enumerate() {
        let active = *v == app.side;
        let s = if active { base.fg(app.theme.c("accent")).add_modifier(Modifier::BOLD) } else { base.fg(app.theme.c("textMuted")) };
        let label = if active { name.to_uppercase() } else { format!("{}", i + 1) };
        x += put(buf, x, inner.y, inner.right().saturating_sub(x), &label, s) + 2;
    }
    let content = Rect::new(inner.x, inner.y + 1, inner.width, inner.height.saturating_sub(1));
    let sel_style = if focused { Style::default().bg(app.theme.c("selection")).fg(app.theme.c("text")) } else { Style::default().bg(app.theme.c("hover")).fg(app.theme.c("text")) };
    match app.side {
        SideView::Explorer => {
            let h = content.height as usize;
            if app.node_sel < app.side_scroll {
                app.side_scroll = app.node_sel;
            } else if app.node_sel >= app.side_scroll + h {
                app.side_scroll = app.node_sel + 1 - h;
            }
            if app.nodes.is_empty() {
                put(buf, content.x + 1, content.y, content.width.saturating_sub(1), tr("This folder is empty"), base.fg(app.theme.c("textMuted")));
            }
            let open: Vec<_> = app.groups.iter().flat_map(|g| g.tabs.iter()).filter_map(|t| t.path()).collect();
            for (row, i) in (app.side_scroll..app.nodes.len()).take(h).enumerate() {
                let n = &app.nodes[i];
                let y = content.y + row as u16;
                let selected = i == app.node_sel;
                let mut s = if selected { sel_style } else { base };
                let git = app.git_entries.iter().find(|e| app.root.join(&e.path) == n.path || (n.dir && app.root.join(&e.path).starts_with(&n.path)));
                if let Some(e) = git {
                    s = s.fg(app.theme.c(match crate::tools::vcs::describe_status(e) {
                        "untracked" | "added" => "gitAdded",
                        "deleted" => "gitDeleted",
                        _ => "gitModified",
                    }));
                }
                if open.contains(&n.path) && !selected {
                    s = s.add_modifier(Modifier::BOLD);
                }
                if selected {
                    fill(buf, Rect::new(content.x, y, content.width, 1), s);
                }
                let icon = if n.dir { if app.expanded.contains(&n.path) { "▾ " } else { "▸ " } } else { "  " };
                let text = format!("{}{}{}", "  ".repeat(n.depth), icon, file_name(&n.path));
                put(buf, content.x + 1, y, content.width.saturating_sub(1), &text, s);
            }
        }
        SideView::Search => {
            let s = &app.search;
            let field = |buf: &mut Buffer, y: u16, label: &str, input: &super::input::LineInput, active: bool, cursor: &mut Option<(u16, u16)>| {
                let st = if active && focused { Style::default().bg(app.theme.c("elevated")).fg(app.theme.c("text")) } else { base.bg(app.theme.c("surfaceAlt")) };
                fill(buf, Rect::new(content.x + 1, y, content.width.saturating_sub(2), 1), st);
                let shown = if input.text.is_empty() { label.to_string() } else { input.text.clone() };
                let fg = if input.text.is_empty() { st.fg(app.theme.c("textMuted")) } else { st };
                put(buf, content.x + 2, y, content.width.saturating_sub(4), &shown, fg);
                if active && focused {
                    let before: String = input.text.chars().take(input.cursor).collect();
                    *cursor = Some(((content.x + 2 + before.width() as u16).min(content.right() - 2), y));
                }
            };
            field(buf, content.y, tr("Search"), &s.query, s.field == 0, cursor);
            field(buf, content.y + 1, tr("Replace"), &s.replace, s.field == 1, cursor);
            let flags = format!(
                " {}Aa {}.* {}ab  {}",
                if s.case { "■" } else { "□" },
                if s.regex { "■" } else { "□" },
                if s.word { "■" } else { "□" },
                tr("Alt+C/R/W")
            );
            put(buf, content.x, content.y + 2, content.width, &flags, base.fg(app.theme.c("textMuted")));
            let summary = if let Some(e) = &s.error {
                e.clone()
            } else if s.results.is_empty() {
                tr("Enter: search · Alt+Enter: replace all").to_string()
            } else {
                trf("%1 results", &[&s.results.len().to_string()])
            };
            put(buf, content.x + 1, content.y + 3, content.width.saturating_sub(1), &summary, base.fg(app.theme.c("textMuted")));
            let list = Rect::new(content.x, content.y + 4, content.width, content.height.saturating_sub(4));
            let h = list.height as usize;
            let top = s.selected.saturating_sub(h.saturating_sub(1));
            let mut last_file: Option<&std::path::Path> = None;
            let mut y = list.y;
            for (i, m) in s.results.iter().enumerate().skip(top) {
                if y >= list.bottom() {
                    break;
                }
                if last_file != Some(m.path.as_path()) {
                    let rel = m.path.strip_prefix(&app.root).unwrap_or(&m.path).display().to_string();
                    put(buf, list.x + 1, y, list.width, &rel, base.fg(app.theme.c("accent")));
                    y += 1;
                    last_file = Some(&m.path);
                    if y >= list.bottom() {
                        break;
                    }
                }
                let st = if i == s.selected && s.field == 2 { sel_style } else { base };
                if i == s.selected && s.field == 2 {
                    fill(buf, Rect::new(list.x, y, list.width, 1), st);
                }
                put(buf, list.x + 2, y, list.width.saturating_sub(2), &format!("{:>4} {}", m.line, m.text.trim()), st);
                y += 1;
            }
        }
        SideView::Git => {
            let muted = base.fg(app.theme.c("textMuted"));
            if app.git_branch.is_empty() {
                put(buf, content.x + 1, content.y, content.width.saturating_sub(1), tr("Not a Git repository"), muted);
                return;
            }
            put(buf, content.x + 1, content.y, content.width.saturating_sub(1), &format!("⎇ {}", app.git_branch), base.fg(app.theme.c("accent")));
            put(buf, content.x + 1, content.y + 1, content.width.saturating_sub(1), tr("s stage · u unstage · c commit · p push"), muted);
            for (i, e) in app.git_entries.iter().enumerate().take(content.height.saturating_sub(3) as usize) {
                let y = content.y + 3 + i as u16;
                let staged = e.index != ' ' && e.index != '?';
                let state = crate::tools::vcs::describe_status(e);
                let color = match state {
                    "untracked" | "added" => "gitAdded",
                    "deleted" => "gitDeleted",
                    "conflict" => "error",
                    _ => "gitModified",
                };
                let st = if i == app.git_sel { sel_style } else { base };
                if i == app.git_sel {
                    fill(buf, Rect::new(content.x, y, content.width, 1), st);
                }
                let mark = if staged { "●" } else { "○" };
                let w = put(buf, content.x + 1, y, 3, &format!("{mark} "), st.fg(app.theme.c(color)));
                put(buf, content.x + 1 + w, y, content.width.saturating_sub(w + 1), &e.path, st);
            }
            if app.git_entries.is_empty() {
                put(buf, content.x + 1, content.y + 3, content.width.saturating_sub(1), tr("No changes"), muted);
            }
        }
        SideView::Outline => {
            let h = content.height as usize;
            let top = app.outline_sel.saturating_sub(h.saturating_sub(1));
            if app.outline.is_empty() {
                put(buf, content.x + 1, content.y, content.width.saturating_sub(1), tr("No symbols in this file"), base.fg(app.theme.c("textMuted")));
            }
            for (row, (i, (line, name))) in app.outline.iter().enumerate().skip(top).take(h).enumerate() {
                let y = content.y + row as u16;
                let st = if i == app.outline_sel { sel_style } else { base };
                if i == app.outline_sel {
                    fill(buf, Rect::new(content.x, y, content.width, 1), st);
                }
                let num = format!("{:>5} ", line + 1);
                let w = put(buf, content.x, y, 6, &num, st.fg(app.theme.c("textMuted")));
                put(buf, content.x + w, y, content.width.saturating_sub(w), name, st);
            }
        }
    }
}

// ------------------------------------------------------------------ editor

fn draw_editor_area(buf: &mut Buffer, app: &mut App, r: Rect, cursor: &mut Option<(u16, u16)>) {
    let n = app.groups.len();
    let rects: Vec<Rect> = if n == 1 {
        vec![r]
    } else if app.split_down {
        let h = (r.height as u32 * app.split_ratio as u32 / 100) as u16;
        vec![Rect::new(r.x, r.y, r.width, h), Rect::new(r.x, r.y + h, r.width, r.height - h)]
    } else {
        let w = (r.width as u32 * app.split_ratio as u32 / 100) as u16;
        vec![Rect::new(r.x, r.y, w, r.height), Rect::new(r.x + w, r.y, r.width - w, r.height)]
    };
    for (gi, gr) in rects.into_iter().enumerate() {
        let active_group = gi == app.group;
        let mut gr = gr;
        if n > 1 && gi == 1 {
            // A line between the groups.
            let st = Style::default().fg(app.theme.c("border")).bg(app.theme.c("editorBackground"));
            if app.split_down {
                for x in gr.left()..gr.right() {
                    buf[(x, gr.y)].set_symbol("─").set_style(st);
                }
                gr = Rect::new(gr.x, gr.y + 1, gr.width, gr.height.saturating_sub(1));
            } else {
                for y in gr.top()..gr.bottom() {
                    buf[(gr.x, y)].set_symbol("│").set_style(st);
                }
                gr = Rect::new(gr.x + 1, gr.y, gr.width.saturating_sub(1), gr.height);
            }
        }
        draw_tabs(buf, app, gi, Rect::new(gr.x, gr.y, gr.width, 1), active_group);
        let body = Rect::new(gr.x, gr.y + 1, gr.width, gr.height.saturating_sub(1));
        let focused = active_group && app.focus == Focus::Editor && app.overlay.is_none();
        let show_find = active_group && app.find.is_some() && matches!(app.groups[gi].tabs.get(app.groups[gi].active), Some(Tab::Text(_)));
        let (find_rect, body) = if show_find {
            let h = if app.find.as_ref().is_some_and(|f| f.replace_on) { 2 } else { 1 };
            (Some(Rect::new(body.x, body.y, body.width, h)), Rect::new(body.x, body.y + h, body.width, body.height.saturating_sub(h)))
        } else {
            (None, body)
        };
        if show_find && app.find.as_ref().is_some_and(|f| f.version != text_version(app)) {
            app.update_find();
        }
        let find_matches = if active_group { app.find.as_ref().map(|f| (f.matches.clone(), f.current)) } else { None };
        let gidx = app.groups[gi].active;
        let theme = app.theme.clone();
        let syn = app.syn_theme.clone();
        let settings = (app.tab_size, app.wrap, app.line_numbers.clone(), app.whitespace);
        let Some(tab) = app.groups[gi].tabs.get_mut(gidx) else {
            let msg = trf("No file open. %1 opens a file, %2 shows every command.", &["Ctrl+P", "F1"]);
            put(buf, body.x + 2, body.y + 1, body.width.saturating_sub(4), &msg, Style::default().fg(theme.c("textMuted")).bg(theme.c("editorBackground")));
            continue;
        };
        match tab {
            Tab::Text(t) => {
                if let Some(c) = draw_text(buf, &theme, &syn, t, body, &settings, find_matches.as_ref()) {
                    if focused && app.find.is_none() {
                        *cursor = Some(c);
                    }
                }
            }
            Tab::Hex(h) => draw_hex(buf, &theme, h, body, focused),
            Tab::Image(i) => draw_image(buf, &theme, i, body),
            Tab::Page(p) => draw_page(buf, &theme, p, body),
            Tab::Diff(d) => draw_diff(buf, &theme, d, body),
        }
        if let Some(fr) = find_rect {
            draw_find(buf, app, fr, if focused { Some(&mut *cursor) } else { None });
        }
    }
}

fn text_version(app: &App) -> u64 {
    match app.tab() {
        Some(Tab::Text(t)) => t.doc.borrow().version,
        _ => 0,
    }
}

fn draw_tabs(buf: &mut Buffer, app: &App, gi: usize, r: Rect, active_group: bool) {
    let base = Style::default().bg(app.theme.c("tabInactive")).fg(app.theme.c("textMuted"));
    fill(buf, r, base);
    let g = &app.groups[gi];
    // Keep the active tab visible: start drawing from a tab that lets it fit.
    let labels: Vec<String> = g.tabs.iter().map(|t| format!(" {}{} ", t.title(), if t.modified() { " ●" } else { "" })).collect();
    let mut start = 0;
    while start < g.active && labels[start..=g.active].iter().map(|l| l.width() as u16 + 1).sum::<u16>() > r.width {
        start += 1;
    }
    let mut x = r.x;
    for (i, label) in labels.iter().enumerate().skip(start) {
        let active = i == g.active;
        let st = if active {
            let s = Style::default().bg(app.theme.c("tabActive")).fg(app.theme.c("text"));
            if active_group && app.focus == Focus::Editor { s.add_modifier(Modifier::BOLD) } else { s }
        } else {
            base
        };
        let w = put(buf, x, r.y, r.right().saturating_sub(x), label, st);
        x += w;
        if x < r.right() {
            buf[(x, r.y)].set_symbol("│").set_style(base.fg(app.theme.c("border")));
            x += 1;
        }
        if x >= r.right() {
            break;
        }
    }
}

type ViewSettings = (usize, bool, String, bool);

/// Draws a text document; returns the screen position of the cursor.
fn draw_text(
    buf: &mut Buffer,
    theme: &crate::theme::Theme,
    syn: &syntect::highlighting::Theme,
    t: &mut TextTab,
    r: Rect,
    (tab, wrap, numbers, whitespace): &ViewSettings,
    find: Option<&(Vec<(usize, usize)>, usize)>,
) -> Option<(u16, u16)> {
    let tab = *tab;
    let doc = t.doc.borrow();
    if let Some(from) = doc.dirty_from {
        t.hl.borrow_mut().invalidate_from(from);
    }
    drop(doc);
    t.doc.borrow_mut().dirty_from = None;
    let doc = t.doc.borrow();
    let bg = theme.c("editorBackground");
    let base = Style::default().bg(bg).fg(theme.c("editorText"));
    let lines = doc.line_count();
    let gutter = if numbers == "off" { 1 } else { (lines.to_string().len().max(3) + 2) as u16 };
    let text_w = r.width.saturating_sub(gutter + 1) as usize;
    let h = r.height as usize;
    t.view_h = h;
    if h == 0 || text_w == 0 {
        return None;
    }
    let (cl, cc) = doc.pos_to_lc(t.cursor);
    let cursor_line_text = doc.line(cl);
    let cursor_x = display_width(&cursor_line_text.chars().take(cc).collect::<String>(), tab, 0);
    // Scroll so the cursor is visible.
    if cl < t.top {
        t.top = cl;
    }
    if *wrap {
        // Rows needed from top to the cursor's row must fit.
        loop {
            let mut rows = 0;
            for l in t.top..cl {
                rows += (display_width(&doc.line(l), tab, 0) / text_w.max(1)) + 1;
            }
            rows += cursor_x / text_w.max(1) + 1;
            if rows <= h || t.top >= cl {
                break;
            }
            t.top += 1;
        }
        t.left = 0;
    } else {
        if cl >= t.top + h {
            t.top = cl + 1 - h;
        }
        if cursor_x < t.left {
            t.left = cursor_x.saturating_sub(4);
        } else if cursor_x >= t.left + text_w {
            t.left = cursor_x + 4 - text_w;
        }
    }
    t.top = t.top.min(lines.saturating_sub(1));
    let sel = t.anchor.filter(|a| *a != t.cursor).map(|a| (a.min(t.cursor), a.max(t.cursor)));
    let bracket = doc.matching_bracket(t.cursor);
    let sel_bg = theme.c("editorSelection");
    let find_bg = theme.c("editorFindMatch");
    let mut hl = t.hl.borrow_mut();
    let mut row = 0usize;
    let mut cursor_pos = None;
    let mut line = t.top;
    while row < h && line < lines {
        let text = doc.line(line);
        let line_start = doc.rope.line_to_char(line);
        let spans = hl.line(line, |i| doc.line(i), syn).map(|s| s.to_vec());
        let y = r.y + row as u16;
        let current = line == cl;
        let line_bg = if current { theme.c("editorLineHighlight") } else { bg };
        // Gutter.
        let num_style = Style::default().bg(bg).fg(theme.c(if current { "editorLineNumberActive" } else { "editorLineNumber" }));
        if numbers != "off" {
            let n = if numbers == "relative" && !current { (line as isize - cl as isize).unsigned_abs() } else { line + 1 };
            put(buf, r.x, y, gutter, &format!("{:>w$} ", n, w = gutter as usize - 1), num_style);
        }
        // Characters with their colors.
        let mut col = 0usize; // display column in the line
        let mut byte = 0usize;
        let mut span_i = 0usize;
        let mut span_end = spans.as_ref().and_then(|s| s.first()).map(|s| s.3).unwrap_or(usize::MAX);
        let mut visual_row = 0usize;
        let row_style = base.bg(line_bg);
        fill(buf, Rect::new(r.x + gutter, y, r.width - gutter, 1), row_style);
        for (ci, ch) in text.chars().enumerate() {
            let pos = line_start + ci;
            let w = if ch == '\t' { tab - col % tab } else { unicode_width::UnicodeWidthChar::width(ch).unwrap_or(0) };
            while byte >= span_end {
                span_i += 1;
                span_end += spans.as_ref().and_then(|s| s.get(span_i)).map(|s| s.3).unwrap_or(usize::MAX / 2);
            }
            let fg = spans.as_ref().and_then(|s| s.get(span_i)).map(|s| theme.color(s.0, s.1, s.2)).unwrap_or(theme.c("editorText"));
            byte += ch.len_utf8();
            let mut st = row_style.fg(fg);
            if sel.is_some_and(|(a, b)| pos >= a && pos < b) {
                st = st.bg(sel_bg);
            } else if let Some((m, cur)) = find {
                if let Ok(i) = m.binary_search_by(|(a, b)| if pos < *a { std::cmp::Ordering::Greater } else if pos >= *b { std::cmp::Ordering::Less } else { std::cmp::Ordering::Equal }) {
                    st = st.bg(find_bg);
                    if i == *cur {
                        st = st.add_modifier(Modifier::UNDERLINED);
                    }
                }
            }
            if bracket.is_some_and(|(a, b)| pos == a || pos == b) {
                st = st.add_modifier(Modifier::BOLD | Modifier::UNDERLINED);
            }
            // Where does this char go on screen?
            let (vx, vrow) = if *wrap { (col % text_w, col / text_w) } else { (col.wrapping_sub(t.left), 0) };
            if *wrap && vrow != visual_row {
                visual_row = vrow;
                row += 1;
                if row >= h {
                    break;
                }
                fill(buf, Rect::new(r.x + gutter, r.y + row as u16, r.width - gutter, 1), row_style);
            }
            let sy = r.y + row as u16;
            if pos == t.cursor {
                cursor_pos = Some((r.x + gutter + vx as u16, sy));
            }
            if (*wrap || col >= t.left) && vx + w <= text_w {
                let sx = r.x + gutter + vx as u16;
                let symbol = match ch {
                    '\t' if *whitespace => "→".to_string(),
                    '\t' => " ".to_string(),
                    ' ' if *whitespace => "·".to_string(),
                    c if c.is_control() => "?".to_string(),
                    c => c.to_string(),
                };
                let st2 = if *whitespace && (ch == ' ' || ch == '\t') { st.fg(theme.c("editorLineNumber")) } else { st };
                put(buf, sx, sy, w as u16, &symbol, st2);
                if ch == '\t' {
                    for k in 1..w {
                        buf[(sx + k as u16, sy)].set_symbol(" ").set_style(st);
                    }
                }
            }
            col += w;
        }
        // Cursor at the end of the line.
        if current && cc >= text.chars().count() {
            let (vx, vrow) = if *wrap { (col % text_w, col / text_w) } else { (col.wrapping_sub(t.left), 0) };
            let extra = if *wrap { vrow.saturating_sub(visual_row) } else { 0 };
            if row + extra < h && vx <= text_w {
                cursor_pos = Some((r.x + gutter + vx as u16, r.y + (row + extra) as u16));
            }
        }
        row += 1;
        line += 1;
    }
    if t.top + row >= lines && row < h {
        // Past the end.
        fill(buf, Rect::new(r.x, r.y + row as u16, r.width, (h - row) as u16), base);
    }
    // A thin scroll indicator on the right edge.
    if lines > h {
        let bar_h = ((h * h) / lines).max(1);
        let bar_y = (t.top * h) / lines;
        for i in 0..bar_h.min(h) {
            let y = r.y + (bar_y + i).min(h - 1) as u16;
            buf[(r.right() - 1, y)].set_symbol("▐").set_style(Style::default().fg(theme.c("border")).bg(bg));
        }
    }
    cursor_pos
}

fn draw_find(buf: &mut Buffer, app: &App, r: Rect, cursor: Option<&mut Option<(u16, u16)>>) {
    let Some(f) = app.find.as_ref() else { return };
    let base = Style::default().bg(app.theme.c("elevated")).fg(app.theme.c("text"));
    fill(buf, r, base);
    let count = if let Some(e) = &f.error {
        e.chars().take(30).collect()
    } else if f.matches.is_empty() {
        tr("No results").to_string()
    } else {
        format!("{}/{}", f.current + 1, f.matches.len())
    };
    let flags = format!("{}Aa {}.* {}ab  {count}", if f.case { "■" } else { "□" }, if f.regex { "■" } else { "□" }, if f.word { "■" } else { "□" });
    let fw = flags.width() as u16 + 2;
    let field_w = r.width.saturating_sub(fw + 12);
    let mut cur = None;
    let mut row = |y: u16, label: &str, input: &super::input::LineInput, active: bool| {
        put(buf, r.x + 1, y, 10, label, base.fg(app.theme.c("textMuted")));
        let st = if active { base.bg(app.theme.c("surfaceAlt")) } else { base };
        fill(buf, Rect::new(r.x + 11, y, field_w, 1), st);
        put(buf, r.x + 11, y, field_w, &input.text, st);
        if active {
            let before: String = input.text.chars().take(input.cursor).collect();
            cur = Some(((r.x + 11 + before.width() as u16).min(r.x + 11 + field_w), y));
        }
    };
    row(r.y, tr("Find"), &f.query, !f.on_replace);
    if f.replace_on && r.height > 1 {
        row(r.y + 1, tr("Replace"), &f.replace, f.on_replace);
    }
    put(buf, r.right().saturating_sub(fw), r.y, fw, &flags, base.fg(app.theme.c("textMuted")));
    if f.replace_on && r.height > 1 {
        let hint = tr("Enter: one · Alt+Enter: all");
        let w = hint.width() as u16;
        put(buf, r.right().saturating_sub(w + 1), r.y + 1, w, hint, base.fg(app.theme.c("textMuted")));
    }
    if let (Some(c), Some(slot)) = (cur, cursor) {
        *slot = Some(c);
    }
}

fn draw_hex(buf: &mut Buffer, theme: &crate::theme::Theme, h: &mut HexTab, r: Rect, focused: bool) {
    let base = Style::default().bg(theme.c("editorBackground")).fg(theme.c("editorText"));
    let muted = base.fg(theme.c("editorLineNumber"));
    let rows = r.height as usize;
    h.view_h = rows.max(1);
    let line = h.cursor / 16;
    if line < h.top {
        h.top = line;
    } else if line >= h.top + rows {
        h.top = line + 1 - rows;
    }
    for i in 0..rows {
        let off = (h.top + i) * 16;
        if off >= h.data.len() {
            break;
        }
        let y = r.y + i as u16;
        let chunk = &h.data[off..(off + 16).min(h.data.len())];
        let mut x = r.x + put(buf, r.x, y, 10, &format!("{off:08x}  "), muted);
        for (j, b) in chunk.iter().enumerate() {
            let at = off + j;
            let st = if at == h.cursor { base.bg(theme.c(if focused { "accent" } else { "selection" })).fg(theme.c(if focused { "accentText" } else { "text" })) } else if *b == 0 { muted } else { base };
            x += put(buf, x, y, 2, &format!("{b:02x}"), st);
            x += 1 + u16::from(j == 7);
        }
        let ax = r.x + 10 + 16 * 3 + 2;
        for (j, b) in chunk.iter().enumerate() {
            let c = if (0x20..0x7f).contains(b) { (*b as char).to_string() } else { "·".into() };
            let st = if off + j == h.cursor { base.bg(theme.c("selection")) } else if (0x20..0x7f).contains(b) { base } else { muted };
            put(buf, ax + j as u16, y, 1, &c, st);
        }
    }
}

fn draw_image(buf: &mut Buffer, theme: &crate::theme::Theme, img: &mut ImageTab, r: Rect) {
    let base = Style::default().bg(theme.c("editorBackground")).fg(theme.c("editorText"));
    let hint = tr("d: picture / description");
    put(buf, r.right().saturating_sub(hint.width() as u16 + 1), r.y, r.width, hint, base.fg(theme.c("textMuted")));
    if img.show_description || img.img.is_none() {
        for (i, l) in img.description.iter().enumerate().take(r.height as usize) {
            put(buf, r.x + 2, r.y + 1 + i as u16, r.width.saturating_sub(4), l, if i == 0 { base.fg(theme.c("accent")) } else { base });
        }
        return;
    }
    let area = (r.width.saturating_sub(2), r.height.saturating_sub(2));
    if img.cells.as_ref().is_none_or(|(s, _)| *s != area) {
        let bgc = theme.rgb_of("editorBackground");
        let cells = crate::tools::image::half_blocks(img.img.as_ref().unwrap(), area.0, area.1, bgc);
        img.cells = Some((area, cells));
    }
    let (_, cells) = img.cells.as_ref().unwrap();
    let w = cells.first().map_or(0, |r| r.len()) as u16;
    let x0 = r.x + (r.width.saturating_sub(w)) / 2;
    for (y, row) in cells.iter().enumerate() {
        for (x, (top, bottom)) in row.iter().enumerate() {
            let cell = &mut buf[(x0 + x as u16, r.y + 1 + y as u16)];
            cell.set_symbol("▀").set_fg(theme.color(top.0, top.1, top.2)).set_bg(theme.color(bottom.0, bottom.1, bottom.2));
        }
    }
    if let Some(first) = img.description.get(1) {
        put(buf, r.x + 1, r.bottom() - 1, r.width, first, base.fg(theme.c("textMuted")));
    }
}

fn draw_page(buf: &mut Buffer, theme: &crate::theme::Theme, p: &mut PageTab, r: Rect) {
    let base = Style::default().bg(theme.c("editorBackground")).fg(theme.c("editorText"));
    p.view_h = r.height as usize;
    for (i, line) in p.lines.iter().skip(p.top).take(r.height as usize).enumerate() {
        let mut x = r.x + 2;
        let mut skip = p.left; // columns scrolled off to the left
        for (text, key) in line {
            let text: String = text.chars().skip_while(|c| {
                let w = unicode_width::UnicodeWidthChar::width(*c).unwrap_or(0);
                if skip >= w.max(1) {
                    skip -= w.max(1);
                    true
                } else {
                    false
                }
            }).collect();
            let text = &text;
            let st = if *key == "accent" { base.fg(theme.c("accent")).add_modifier(Modifier::BOLD) } else { base.fg(theme.c(key)) };
            x += put(buf, x, r.y + i as u16, r.right().saturating_sub(x + 1), text, st);
        }
    }
}

fn draw_diff(buf: &mut Buffer, theme: &crate::theme::Theme, d: &mut DiffTab, r: Rect) {
    let base = Style::default().bg(theme.c("editorBackground")).fg(theme.c("editorText"));
    d.view_h = r.height as usize;
    let half = r.width / 2;
    let tint = |key: &str| {
        let (a, b) = (theme.rgb_of(key), theme.rgb_of("editorBackground"));
        let m = |x: u8, y: u8| (x as f32 * 0.25 + y as f32 * 0.75) as u8;
        theme.color(m(a.0, b.0), m(a.1, b.1), m(a.2, b.2))
    };
    let (del, add) = (tint("gitDeleted"), tint("gitAdded"));
    for (i, row) in d.rows.iter().skip(d.top).take(r.height as usize).enumerate() {
        let y = r.y + i as u16;
        let changed = row.tag != similar::ChangeTag::Equal;
        for (side, x, w, color) in [(&row.left, r.x, half, del), (&row.right, r.x + half, r.width - half, add)] {
            let st = if changed && side.is_some() { base.bg(color) } else if changed { base.bg(theme.c("surface")) } else { base };
            fill(buf, Rect::new(x, y, w, 1), st);
            if let Some((n, text)) = side {
                put(buf, x, y, 6, &format!("{n:>5} "), st.fg(theme.c("editorLineNumber")));
                put(buf, x + 6, y, w.saturating_sub(7), &text.replace('\t', "    "), st);
            }
        }
        buf[(r.x + half - 1, y)].set_symbol("│").set_style(base.fg(theme.c("border")));
    }
    let hint = tr("n / N: next or previous change");
    put(buf, r.right().saturating_sub(hint.width() as u16 + 1), r.bottom() - 1, r.width, hint, base.fg(theme.c("textMuted")));
}

// ------------------------------------------------------------------ panel

fn vt_color(theme: &crate::theme::Theme, c: vt100::Color, fallback: Color) -> Color {
    match c {
        vt100::Color::Default => fallback,
        vt100::Color::Idx(i) => Color::Indexed(i),
        vt100::Color::Rgb(r, g, b) => theme.color(r, g, b),
    }
}

fn draw_panel(buf: &mut Buffer, app: &mut App, r: Rect, cursor: &mut Option<(u16, u16)>) {
    let focused = app.focus == Focus::Panel && app.overlay.is_none();
    let base = Style::default().bg(app.theme.c("surface")).fg(app.theme.c("text"));
    fill(buf, r, base);
    for x in r.left()..r.right() {
        buf[(x, r.y)].set_symbol("─").set_style(base.fg(app.theme.c(if focused { "accent" } else { "border" })));
    }
    let mut x = r.x + 1;
    x += put(buf, x, r.y, r.width, &format!(" {} ", tr("TERMINAL")), base.fg(app.theme.c(if focused { "accent" } else { "textMuted" })).add_modifier(Modifier::BOLD));
    for (i, t) in app.terminals.iter().enumerate() {
        let st = if i == app.term { base.fg(app.theme.c("text")) } else { base.fg(app.theme.c("textMuted")) };
        let label = format!(" {}:{}{} ", i + 1, t.title, if t.exited.is_some() { " ✕" } else { "" });
        x += put(buf, x, r.y, r.right().saturating_sub(x), &label, st);
    }
    let hint = format!(" {} ", tr("F6 leave · Alt+T new · Shift+PgUp scroll"));
    let hw = hint.width() as u16;
    if r.right() > x + hw + 1 {
        put(buf, r.right() - hw - 1, r.y, hw, &hint, base.fg(app.theme.c("textMuted")));
    }
    let body = Rect::new(r.x + 1, r.y + 1, r.width.saturating_sub(2), r.height.saturating_sub(1));
    app.panel_area = (body.width, body.height);
    let theme = app.theme.clone();
    let Some(t) = app.terminals.get_mut(app.term) else {
        put(buf, body.x + 1, body.y, body.width, tr("No terminal. Alt+T opens one."), base.fg(theme.c("textMuted")));
        return;
    };
    t.resize(body.height, body.width);
    let fg = theme.c("text");
    let bg = theme.c("surface");
    let screen = t.parser.screen();
    for row in 0..body.height {
        for col in 0..body.width {
            let Some(cell) = screen.cell(row, col) else { continue };
            if cell.is_wide_continuation() {
                continue;
            }
            let mut st = Style::default().fg(vt_color(&theme, cell.fgcolor(), fg)).bg(vt_color(&theme, cell.bgcolor(), bg));
            if cell.bold() {
                st = st.add_modifier(Modifier::BOLD);
            }
            if cell.italic() {
                st = st.add_modifier(Modifier::ITALIC);
            }
            if cell.underline() {
                st = st.add_modifier(Modifier::UNDERLINED);
            }
            if cell.inverse() {
                st = st.add_modifier(Modifier::REVERSED);
            }
            let s = cell.contents();
            put(buf, body.x + col, body.y + row, body.width - col, if s.is_empty() { " " } else { &s }, st);
        }
    }
    if let Some(code) = t.exited {
        let msg = trf("The process exited (code %1). Enter closes this terminal.", &[&code.to_string()]);
        put(buf, body.x, body.bottom().saturating_sub(1), body.width, &msg, base.fg(theme.c("warning")));
    } else if focused && !screen.hide_cursor() && t.scroll == 0 {
        let (cy, cx) = screen.cursor_position();
        *cursor = Some((body.x + cx.min(body.width.saturating_sub(1)), body.y + cy.min(body.height.saturating_sub(1))));
    }
}

// ------------------------------------------------------------------ overlays

fn boxed(buf: &mut Buffer, app: &App, r: Rect, title: &str) -> Rect {
    let st = Style::default().bg(app.theme.c("elevated")).fg(app.theme.c("text"));
    let border = st.fg(app.theme.c("border"));
    fill(buf, r, st);
    for x in r.left()..r.right() {
        buf[(x, r.y)].set_symbol("─").set_style(border);
        buf[(x, r.bottom() - 1)].set_symbol("─").set_style(border);
    }
    for y in r.top()..r.bottom() {
        buf[(r.x, y)].set_symbol("│").set_style(border);
        buf[(r.right() - 1, y)].set_symbol("│").set_style(border);
    }
    for (x, y, s) in [(r.x, r.y, "╭"), (r.right() - 1, r.y, "╮"), (r.x, r.bottom() - 1, "╰"), (r.right() - 1, r.bottom() - 1, "╯")] {
        buf[(x, y)].set_symbol(s).set_style(border);
    }
    if !title.is_empty() {
        put(buf, r.x + 2, r.y, r.width.saturating_sub(4), &format!(" {title} "), st.fg(app.theme.c("accent")).add_modifier(Modifier::BOLD));
    }
    Rect::new(r.x + 1, r.y + 1, r.width.saturating_sub(2), r.height.saturating_sub(2))
}

fn draw_overlay(buf: &mut Buffer, app: &App, size: Rect, cursor: &mut Option<(u16, u16)>) {
    let st = Style::default().bg(app.theme.c("elevated")).fg(app.theme.c("text"));
    let muted = st.fg(app.theme.c("textMuted"));
    let sel = Style::default().bg(app.theme.c("selection")).fg(app.theme.c("text"));
    let w = size.width.saturating_sub(4).min(90);
    let x = (size.width - w) / 2;
    match app.overlay.as_ref().unwrap() {
        Overlay::Picker(p, _) => {
            let rows = (p.shown.len() as u16).clamp(1, size.height.saturating_sub(8).min(16));
            let inner = boxed(buf, app, Rect::new(x, 1, w, rows + 4), &p.title);
            let field = Rect::new(inner.x + 1, inner.y, inner.width.saturating_sub(2), 1);
            fill(buf, field, st.bg(app.theme.c("surfaceAlt")));
            put(buf, field.x + 1, field.y, field.width, &p.input.text, st.bg(app.theme.c("surfaceAlt")));
            let before: String = p.input.text.chars().take(p.input.cursor).collect();
            *cursor = Some((field.x + 1 + before.width() as u16, field.y));
            let list_y = inner.y + 2;
            let top = p.selected.saturating_sub(rows as usize - 1);
            if p.shown.is_empty() {
                put(buf, inner.x + 2, list_y, inner.width, tr("No matches"), muted);
            }
            for (row, (i, &item)) in p.shown.iter().enumerate().skip(top).take(rows as usize).enumerate() {
                let it = &p.items[item];
                let y = list_y + row as u16;
                let s = if i == p.selected { sel } else { st };
                fill(buf, Rect::new(inner.x, y, inner.width, 1), s);
                let hw = it.hint.width() as u16;
                let lw = put(buf, inner.x + 2, y, inner.width.saturating_sub(hw + 4), &it.label, s);
                if !it.detail.is_empty() && it.detail != it.label {
                    put(buf, inner.x + 4 + lw, y, inner.width.saturating_sub(lw + hw + 6), &it.detail, s.fg(app.theme.c("textMuted")));
                }
                if hw > 0 {
                    put(buf, inner.right().saturating_sub(hw + 1), y, hw, &it.hint, s.fg(app.theme.c("syntaxKeyword")));
                }
            }
        }
        Overlay::Prompt { title, input, kind } => {
            let inner = boxed(buf, app, Rect::new(x, 2, w, 4), title);
            let field = Rect::new(inner.x + 1, inner.y, inner.width.saturating_sub(2), 1);
            fill(buf, field, st.bg(app.theme.c("surfaceAlt")));
            // Long paths: show the end.
            let text_w = input.text.width();
            let skip = text_w.saturating_sub(field.width as usize - 2);
            let shown: String = input.text.chars().skip_while({
                let mut acc = 0;
                move |c| {
                    acc += unicode_width::UnicodeWidthChar::width(*c).unwrap_or(0);
                    acc <= skip
                }
            }).collect();
            put(buf, field.x + 1, field.y, field.width, if skip > 0 { &shown } else { &input.text }, st.bg(app.theme.c("surfaceAlt")));
            let before: String = input.text.chars().take(input.cursor).collect();
            *cursor = Some(((field.x + 1 + before.width().saturating_sub(skip) as u16).min(field.right()), field.y));
            let hint = if matches!(kind, PromptKind::Open | PromptKind::OpenFolder | PromptKind::SaveAs | PromptKind::Rename(_)) { tr("Enter: OK · Tab: complete · Esc: cancel") } else { tr("Enter: OK · Esc: cancel") };
            put(buf, inner.x + 1, inner.y + 1, inner.width, hint, muted);
        }
        Overlay::Confirm { message, save_option, .. } => {
            let mw = (message.width() as u16 + 6).clamp(30, w);
            let inner = boxed(buf, app, Rect::new((size.width - mw) / 2, size.height / 3, mw, 5), "");
            put(buf, inner.x + 2, inner.y, inner.width, message, st);
            let choices = if *save_option { tr("[S]ave   [D]on't save   [C]ancel") } else { tr("[Y]es   [N]o") };
            put(buf, inner.x + 2, inner.y + 2, inner.width, choices, st.fg(app.theme.c("accent")));
        }
        Overlay::Menu { menu, item } => {
            let items: Vec<_> = COMMANDS.iter().filter(|c| c.menu == MENUS[*menu]).collect();
            let mut mx = 1u16;
            for m in &MENUS[..*menu] {
                mx += tr(m).width() as u16 + 2;
            }
            let width = items.iter().map(|c| tr(c.title).width() + c.keys.first().map_or(0, |k| k.len()) + 6).max().unwrap_or(20) as u16;
            let h = (items.len() as u16 + 2).min(size.height.saturating_sub(2));
            let mx = mx.min(size.width.saturating_sub(width + 1));
            let inner = boxed(buf, app, Rect::new(mx, 1, width.min(size.width), h), "");
            let top = item.saturating_sub(inner.height as usize - 1);
            for (row, (i, c)) in items.iter().enumerate().skip(top).take(inner.height as usize).enumerate() {
                let y = inner.y + row as u16;
                let s = if i == *item { sel } else { st };
                fill(buf, Rect::new(inner.x, y, inner.width, 1), s);
                put(buf, inner.x + 1, y, inner.width, tr(c.title), s);
                if let Some(k) = c.keys.first() {
                    put(buf, inner.right().saturating_sub(k.len() as u16 + 1), y, k.len() as u16, k, s.fg(app.theme.c("textMuted")));
                }
            }
        }
    }
    let _ = mix;
}
