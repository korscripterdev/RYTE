//! Every command of the terminal IDE: its id (for --exec), title, menu and default keys.

use crossterm::event::{KeyCode, KeyEvent, KeyModifiers};

pub struct Command {
    pub id: &'static str,
    pub title: &'static str,
    pub menu: &'static str,
    pub keys: &'static [&'static str],
}

macro_rules! cmds {
    ($($id:literal, $title:literal, $menu:literal, [$($k:literal),*];)*) => {
        pub const COMMANDS: &[Command] = &[$(Command { id: $id, title: $title, menu: $menu, keys: &[$($k),*] }),*];
    };
}

cmds! {
    "file.new", "New File", "File", ["Ctrl+N"];
    "file.open", "Open File…", "File", ["Ctrl+O"];
    "file.openFolder", "Open Folder…", "File", [];
    "file.quickOpen", "Go to File…", "File", ["Ctrl+P"];
    "file.recent", "Open Recent…", "File", ["Ctrl+R"];
    "file.save", "Save", "File", ["Ctrl+S"];
    "file.saveAs", "Save As…", "File", ["Ctrl+Shift+S", "F12"];
    "file.saveAll", "Save All", "File", ["Ctrl+Alt+S"];
    "file.revert", "Revert File", "File", [];
    "file.close", "Close Editor", "File", ["Ctrl+W", "Ctrl+F4"];
    "file.closeOthers", "Close Other Editors", "File", [];
    "file.closeAll", "Close All Editors", "File", [];
    "file.reopen", "Reopen Closed Editor", "File", ["Ctrl+Shift+T"];
    "file.openInGui", "Open in RYTE Desktop", "File", [];
    "file.copyPath", "Copy Path of Active File", "File", [];
    "app.quit", "Quit", "File", ["Ctrl+Q"];
    "edit.undo", "Undo", "Edit", ["Ctrl+Z"];
    "edit.redo", "Redo", "Edit", ["Ctrl+Y", "Ctrl+Shift+Z"];
    "edit.cut", "Cut", "Edit", ["Ctrl+X"];
    "edit.copy", "Copy", "Edit", ["Ctrl+C"];
    "edit.paste", "Paste", "Edit", ["Ctrl+V"];
    "edit.find", "Find", "Edit", ["Ctrl+F"];
    "edit.replace", "Replace", "Edit", ["Ctrl+H"];
    "edit.findNext", "Find Next", "Edit", ["F3"];
    "edit.findPrevious", "Find Previous", "Edit", ["Shift+F3"];
    "edit.toggleComment", "Toggle Line Comment", "Edit", ["Ctrl+/", "Ctrl+7", "Ctrl+_"];
    "edit.formatJson", "Format JSON", "Edit", [];
    "edit.trimWhitespace", "Trim Trailing Whitespace", "Edit", [];
    "edit.sortLines", "Sort Lines", "Edit", [];
    "edit.upperCase", "Transform to Uppercase", "Edit", [];
    "edit.lowerCase", "Transform to Lowercase", "Edit", [];
    "edit.insertUuid", "Insert UUID", "Edit", [];
    "edit.insertDate", "Insert Date and Time", "Edit", [];
    "select.all", "Select All", "Selection", ["Ctrl+A"];
    "select.line", "Select Line", "Selection", ["Ctrl+L"];
    "select.word", "Select Word / Next Match", "Selection", ["Ctrl+D"];
    "select.bracket", "Go to Matching Bracket", "Selection", ["Ctrl+]", "Ctrl+5"];
    "line.duplicate", "Duplicate Line", "Selection", ["Alt+Shift+Down"];
    "line.duplicateUp", "Duplicate Line Up", "Selection", ["Alt+Shift+Up"];
    "line.delete", "Delete Line", "Selection", ["Ctrl+Shift+K", "Ctrl+K"];
    "line.moveUp", "Move Line Up", "Selection", ["Alt+Up"];
    "line.moveDown", "Move Line Down", "Selection", ["Alt+Down"];
    "line.insertBelow", "Insert Line Below", "Selection", ["Ctrl+Enter"];
    "line.join", "Join Lines", "Selection", [];
    "view.palette", "Show All Commands", "View", ["F1", "Ctrl+Shift+P", "Alt+P"];
    "view.menu", "Open Menu Bar", "View", ["F10"];
    "view.toggleSidebar", "Toggle Side Bar", "View", ["Ctrl+B"];
    "view.togglePanel", "Toggle Panel", "View", ["Ctrl+J", "Ctrl+`", "Ctrl+Space", "F4"];
    "view.maximizePanel", "Maximize Panel", "View", ["Shift+F4"];
    "view.zen", "Zen Mode", "View", ["F11"];
    "view.explorer", "Explorer", "View", ["Ctrl+Shift+E", "Alt+1"];
    "view.search", "Search in Files", "View", ["Ctrl+Shift+F", "Alt+2"];
    "view.git", "Source Control", "View", ["Ctrl+Shift+G", "Alt+3"];
    "view.outline", "Outline", "View", ["Ctrl+Shift+O", "Alt+4"];
    "view.cycleFocus", "Focus Next Part", "View", ["F6"];
    "view.cycleFocusBack", "Focus Previous Part", "View", ["Shift+F6"];
    "view.focusEditor", "Focus Editor", "View", ["Alt+0"];
    "view.splitRight", "Split Editor Right", "View", ["Ctrl+\\", "Ctrl+4"];
    "view.splitDown", "Split Editor Down", "View", [];
    "view.closeSplit", "Close Split", "View", [];
    "view.otherGroup", "Focus Other Editor Group", "View", ["Ctrl+Alt+Right", "Ctrl+Alt+Left"];
    "view.nextTab", "Next Editor", "View", ["Ctrl+PageDown", "Alt+Right"];
    "view.previousTab", "Previous Editor", "View", ["Ctrl+PageUp", "Alt+Left"];
    "view.sidebarWider", "Wider Side Bar", "View", ["Alt+Shift+Right"];
    "view.sidebarNarrower", "Narrower Side Bar", "View", ["Alt+Shift+Left"];
    "view.panelTaller", "Taller Panel", "View", ["Ctrl+Alt+Up"];
    "view.panelShorter", "Shorter Panel", "View", ["Ctrl+Alt+Down"];
    "view.splitGrow", "Bigger Editor Group", "View", ["Ctrl+Alt+="];
    "view.splitShrink", "Smaller Editor Group", "View", ["Ctrl+Alt+-"];
    "view.wordWrap", "Toggle Word Wrap", "View", ["Alt+Z"];
    "view.lineNumbers", "Line Numbers: On, Relative, Off", "View", [];
    "view.whitespace", "Toggle Whitespace", "View", [];
    "view.theme", "Color Theme…", "View", [];
    "view.language", "Change Language Mode…", "View", [];
    "view.asHex", "Reopen as Hex", "View", [];
    "view.asText", "Reopen as Text", "View", [];
    "view.imageDescription", "Image: Picture or Description", "View", [];
    "view.inspectBinary", "Inspect Binary", "View", [];
    "go.line", "Go to Line…", "Go", ["Ctrl+G"];
    "go.symbol", "Go to Symbol…", "Go", ["Ctrl+T"];
    "go.top", "Go to Start", "Go", [];
    "go.bottom", "Go to End", "Go", [];
    "terminal.new", "New Terminal", "Terminal", ["Ctrl+Shift+`", "Alt+T"];
    "terminal.kill", "Kill Terminal", "Terminal", [];
    "terminal.next", "Next Terminal", "Terminal", [];
    "terminal.previous", "Previous Terminal", "Terminal", [];
    "terminal.run", "Run File or Project", "Terminal", ["F5"];
    "terminal.task", "Run Task…", "Terminal", ["Ctrl+Shift+B", "Alt+B"];
    "terminal.copyScreen", "Copy Terminal Screen", "Terminal", [];
    "terminal.paste", "Paste into Terminal", "Terminal", ["Ctrl+Shift+V", "Alt+V"];
    "git.refresh", "Git: Refresh", "Git", [];
    "git.stageAll", "Git: Stage All", "Git", [];
    "git.commit", "Git: Commit…", "Git", [];
    "git.push", "Git: Push", "Git", [];
    "git.pull", "Git: Pull", "Git", [];
    "git.diffFile", "Git: Changes in This File", "Git", [];
    "git.log", "Git: History", "Git", [];
    "git.checkout", "Git: Switch Branch…", "Git", [];
    "settings.open", "Settings (JSON)", "Settings", ["Ctrl+,"];
    "settings.change", "Change a Setting…", "Settings", [];
    "settings.reload", "Reload Settings", "Settings", [];
    "help.keys", "Keyboard Shortcuts", "Help", ["Ctrl+Shift+/", "Alt+K"];
    "help.welcome", "Welcome", "Help", [];
    "help.about", "About", "Help", [];
}

pub const MENUS: &[&str] = &["File", "Edit", "Selection", "View", "Go", "Terminal", "Git", "Settings", "Help"];

pub fn find(id: &str) -> Option<&'static Command> {
    COMMANDS.iter().find(|c| c.id == id)
}

/// "Ctrl+Shift+P" → the key event it describes.
pub fn parse_key(spec: &str) -> Option<(KeyCode, KeyModifiers)> {
    let mut mods = KeyModifiers::NONE;
    let parts: Vec<&str> = spec.split('+').collect();
    // "Ctrl+Alt+=" and "Ctrl+Alt+-" end with the key; "Ctrl++" is not used.
    let (key, modifiers) = parts.split_last()?;
    for m in modifiers {
        match *m {
            "Ctrl" => mods |= KeyModifiers::CONTROL,
            "Shift" => mods |= KeyModifiers::SHIFT,
            "Alt" => mods |= KeyModifiers::ALT,
            _ => return None,
        }
    }
    let code = match *key {
        "Enter" => KeyCode::Enter,
        "Up" => KeyCode::Up,
        "Down" => KeyCode::Down,
        "Left" => KeyCode::Left,
        "Right" => KeyCode::Right,
        "PageUp" => KeyCode::PageUp,
        "PageDown" => KeyCode::PageDown,
        "Space" => KeyCode::Char(' '),
        "Tab" => KeyCode::Tab,
        k if k.starts_with('F') && k.len() > 1 => KeyCode::F(k[1..].parse().ok()?),
        k if k.chars().count() == 1 => KeyCode::Char(k.chars().next()?.to_ascii_lowercase()),
        _ => return None,
    };
    Some((code, mods))
}

/// Normalizes what terminals send so it can be compared with parse_key's result.
pub fn normalize(k: &KeyEvent) -> (KeyCode, KeyModifiers) {
    let mut mods = k.modifiers & (KeyModifiers::CONTROL | KeyModifiers::SHIFT | KeyModifiers::ALT);
    let code = match k.code {
        KeyCode::Char(c) if c.is_ascii_uppercase() => {
            mods |= KeyModifiers::SHIFT;
            KeyCode::Char(c.to_ascii_lowercase())
        }
        // Shift on punctuation changes the character itself; keep it only where a binding uses it.
        KeyCode::Char(c) if !c.is_alphanumeric() && c != ' ' && !matches!(c, '`' | '/' | '?') => {
            mods.remove(KeyModifiers::SHIFT);
            KeyCode::Char(c)
        }
        KeyCode::Char('?') => {
            mods |= KeyModifiers::SHIFT;
            KeyCode::Char('/')
        }
        KeyCode::Char('~') => {
            mods |= KeyModifiers::SHIFT;
            KeyCode::Char('`')
        }
        KeyCode::BackTab => {
            mods |= KeyModifiers::SHIFT;
            KeyCode::Tab
        }
        // Legacy terminals send Ctrl+@ (NUL) for Ctrl+Space and Ctrl+`.
        KeyCode::Null => {
            mods |= KeyModifiers::CONTROL;
            KeyCode::Char(' ')
        }
        c => c,
    };
    (code, mods)
}

pub fn command_for(k: &KeyEvent) -> Option<&'static str> {
    let n = normalize(k);
    COMMANDS.iter().find(|c| c.keys.iter().any(|spec| parse_key(spec) == Some(n))).map(|c| c.id)
}

pub fn first_key(id: &str) -> &'static str {
    find(id).and_then(|c| c.keys.first().copied()).unwrap_or("")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn keys() {
        let ctrl_shift_p = KeyEvent::new(KeyCode::Char('P'), KeyModifiers::CONTROL | KeyModifiers::SHIFT);
        assert_eq!(command_for(&ctrl_shift_p), Some("view.palette"));
        assert_eq!(command_for(&KeyEvent::new(KeyCode::Char('s'), KeyModifiers::CONTROL)), Some("file.save"));
        assert_eq!(command_for(&KeyEvent::new(KeyCode::F(1), KeyModifiers::NONE)), Some("view.palette"));
        assert_eq!(command_for(&KeyEvent::new(KeyCode::Char('a'), KeyModifiers::NONE)), None);
        assert_eq!(command_for(&KeyEvent::new(KeyCode::Char('='), KeyModifiers::CONTROL | KeyModifiers::ALT)), Some("view.splitGrow"));
        // Ids are unique and every binding parses.
        let mut ids: Vec<_> = COMMANDS.iter().map(|c| c.id).collect();
        ids.sort();
        ids.dedup();
        assert_eq!(ids.len(), COMMANDS.len());
        for c in COMMANDS {
            for k in c.keys {
                assert!(parse_key(k).is_some(), "{k}");
            }
            assert!(MENUS.contains(&c.menu), "{}", c.id);
        }
    }
}
