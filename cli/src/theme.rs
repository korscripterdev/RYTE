//! The GUI's themes in terminal colors. RYTE OLED is the base; the bundled theme files only
//! override some keys, exactly like the GUI reads them.

use ratatui::style::Color;
use std::collections::HashMap;

const BUNDLED: [(&str, &str); 3] = [
    ("ryte-midnight", include_str!("../../resources/themes/ryte-midnight.json")),
    ("ryte-daylight", include_str!("../../resources/themes/ryte-daylight.json")),
    ("ryte-glass", include_str!("../../resources/themes/ryte-glass.json")),
];

const OLED: &[(&str, &str)] = &[
    ("background", "#000000"),
    ("surface", "#0a0a0a"),
    ("surfaceAlt", "#121212"),
    ("elevated", "#161616"),
    ("border", "#1f1f1f"),
    ("hover", "#1b1b1b"),
    ("text", "#e4e4e4"),
    ("textMuted", "#7c7c7c"),
    ("accent", "#d6d6d6"),
    ("accentText", "#0a0a0a"),
    ("selection", "#2a2a2a"),
    ("statusBar", "#000000"),
    ("statusBarText", "#8a8a8a"),
    ("tabActive", "#151515"),
    ("tabInactive", "#000000"),
    ("editorBackground", "#000000"),
    ("editorText", "#d4d4d4"),
    ("editorLineHighlight", "#0d0d0d"),
    ("editorLineNumber", "#3a3a3a"),
    ("editorLineNumberActive", "#bdbdbd"),
    ("editorCursor", "#f2f2f2"),
    ("editorSelection", "#303030"),
    ("editorFindMatch", "#4a4434"),
    ("syntaxKeyword", "#aeb6c1"),
    ("syntaxType", "#c8c0ae"),
    ("syntaxFunction", "#e6e6e6"),
    ("syntaxString", "#a4b29b"),
    ("syntaxNumber", "#c3a88a"),
    ("syntaxComment", "#5c5c5c"),
    ("syntaxPreprocessor", "#999999"),
    ("syntaxOperator", "#8c8c8c"),
    ("syntaxConstant", "#c3a88a"),
    ("syntaxAnnotation", "#999999"),
    ("syntaxTag", "#aeb6c1"),
    ("error", "#c96a6a"),
    ("warning", "#c2a36c"),
    ("info", "#8e9faf"),
    ("success", "#8eab8e"),
    ("gitAdded", "#7f9d7f"),
    ("gitModified", "#a8946c"),
    ("gitDeleted", "#ad6b6b"),
    ("gitUntracked", "#8c9aa6"),
];

#[derive(Clone)]
pub struct Theme {
    pub id: String,
    pub name: String,
    pub dark: bool,
    colors: HashMap<String, (u8, u8, u8)>,
    pub truecolor: bool,
}

pub fn parse_hex(s: &str) -> Option<(u8, u8, u8, u8)> {
    let h = s.trim().trim_start_matches('#');
    let p = |i: usize| u8::from_str_radix(h.get(i..i + 2)?, 16).ok();
    match h.len() {
        6 => Some((p(0)?, p(2)?, p(4)?, 255)),
        8 => Some((p(0)?, p(2)?, p(4)?, p(6)?)),
        3 => {
            let c = |i: usize| u8::from_str_radix(&h[i..i + 1], 16).ok().map(|v| v * 17);
            Some((c(0)?, c(1)?, c(2)?, 255))
        }
        _ => None,
    }
}

impl Theme {
    pub fn ids() -> Vec<(&'static str, &'static str)> {
        vec![
            ("ryte-oled", "RYTE OLED"),
            ("ryte-midnight", "RYTE Graphite"),
            ("ryte-glass", "RYTE Glass"),
            ("ryte-daylight", "RYTE Daylight"),
            ("terminal", "Terminal colors"),
        ]
    }

    pub fn load(id: &str) -> Theme {
        let truecolor = supports_truecolor();
        let mut colors: HashMap<String, (u8, u8, u8)> = OLED.iter().map(|(k, v)| (k.to_string(), rgb(v))).collect();
        let mut t = Theme { id: "ryte-oled".into(), name: "RYTE OLED".into(), dark: true, colors: HashMap::new(), truecolor };
        if let Some((bid, json)) = BUNDLED.iter().find(|(bid, _)| *bid == id) {
            if let Ok(v) = serde_json::from_str::<serde_json::Value>(json) {
                t.id = bid.to_string();
                t.name = v["name"].as_str().unwrap_or(bid).to_string();
                t.dark = v["dark"].as_bool().unwrap_or(true);
                let base = if t.dark { (0, 0, 0) } else { (255, 255, 255) };
                for (k, c) in v["colors"].as_object().into_iter().flatten() {
                    if let Some((r, g, b, a)) = c.as_str().and_then(parse_hex) {
                        // Translucent colors are blended onto the background, as the GUI paints them.
                        let mix = |x: u8, y: u8| ((x as u32 * a as u32 + y as u32 * (255 - a as u32)) / 255) as u8;
                        colors.insert(k.clone(), (mix(r, base.0), mix(g, base.1), mix(b, base.2)));
                    }
                }
            }
        } else if id == "terminal" {
            t.id = "terminal".into();
            t.name = "Terminal colors".into();
        }
        t.colors = colors;
        t
    }

    pub fn c(&self, key: &str) -> Color {
        if self.id == "terminal" {
            return match key {
                "editorBackground" | "background" | "surface" | "surfaceAlt" | "statusBar" | "tabInactive" => Color::Reset,
                "textMuted" | "editorLineNumber" | "syntaxComment" | "statusBarText" => Color::DarkGray,
                "accent" | "editorCursor" => Color::White,
                "selection" | "editorSelection" | "hover" | "elevated" | "tabActive" | "editorLineHighlight" => Color::DarkGray,
                "syntaxKeyword" | "syntaxTag" => Color::Magenta,
                "syntaxString" | "success" | "gitAdded" => Color::Green,
                "syntaxNumber" | "syntaxConstant" | "warning" | "gitModified" => Color::Yellow,
                "syntaxType" | "info" | "gitUntracked" => Color::Cyan,
                "error" | "gitDeleted" => Color::Red,
                "border" => Color::DarkGray,
                _ => Color::Reset,
            };
        }
        let (r, g, b) = self.colors.get(key).copied().unwrap_or((200, 200, 200));
        self.color(r, g, b)
    }

    pub fn color(&self, r: u8, g: u8, b: u8) -> Color {
        if self.truecolor {
            Color::Rgb(r, g, b)
        } else {
            Color::Indexed(to_256(r, g, b))
        }
    }

    pub fn rgb_of(&self, key: &str) -> (u8, u8, u8) {
        self.colors.get(key).copied().unwrap_or((200, 200, 200))
    }
}

fn rgb(hex: &str) -> (u8, u8, u8) {
    let (r, g, b, _) = parse_hex(hex).unwrap_or((200, 200, 200, 255));
    (r, g, b)
}

pub fn supports_truecolor() -> bool {
    if let Ok(v) = std::env::var("RYTE_TRUECOLOR") {
        return v != "0";
    }
    let ct = std::env::var("COLORTERM").unwrap_or_default();
    if ct.contains("truecolor") || ct.contains("24bit") {
        return true;
    }
    // Windows Terminal, VS Code, iTerm2, WezTerm and kitty all draw 24-bit color.
    ["WT_SESSION", "WEZTERM_PANE", "KITTY_WINDOW_ID"].iter().any(|v| std::env::var_os(v).is_some())
        || matches!(std::env::var("TERM_PROGRAM").as_deref(), Ok("iTerm.app" | "vscode" | "WezTerm" | "ghostty"))
}

/// Nearest color in the xterm 256-color cube or gray ramp.
pub fn to_256(r: u8, g: u8, b: u8) -> u8 {
    let level = |v: u8| -> u8 {
        if v < 48 {
            0
        } else if v < 115 {
            1
        } else {
            ((v as u16 - 35) / 40) as u8
        }
    };
    let (lr, lg, lb) = (level(r), level(g), level(b));
    let cube = 16 + 36 * lr + 6 * lg + lb;
    let steps = [0u8, 95, 135, 175, 215, 255];
    let cube_rgb = (steps[lr as usize], steps[lg as usize], steps[lb as usize]);
    let avg = (r as u16 + g as u16 + b as u16) / 3;
    let gray_index = if avg > 238 { 23 } else { (avg.saturating_sub(3) / 10) as u8 };
    let gray = 8 + gray_index * 10;
    let dist = |a: (u8, u8, u8)| {
        let d = |x: u8, y: u8| (x as i32 - y as i32).pow(2);
        d(a.0, r) + d(a.1, g) + d(a.2, b)
    };
    if dist((gray, gray, gray)) < dist(cube_rgb) {
        232 + gray_index
    } else {
        cube
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn colors() {
        assert_eq!(parse_hex("#ff8000"), Some((255, 128, 0, 255)));
        assert_eq!(parse_hex("#fff"), Some((255, 255, 255, 255)));
        assert_eq!(to_256(0, 0, 0), 16);
        assert_eq!(to_256(255, 255, 255), 231);
        let t = Theme::load("ryte-daylight");
        assert!(!t.dark);
        assert_eq!(t.rgb_of("editorBackground"), (255, 255, 255));
    }
}
