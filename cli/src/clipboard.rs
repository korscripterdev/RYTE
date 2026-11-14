//! The system clipboard through the platform's own tools, plus OSC 52 so copying also works
//! over SSH. Without any of them, copy and paste still work inside ryte.

use std::io::Write;
use std::process::{Command, Stdio};

fn which(prog: &str) -> bool {
    std::env::var_os("PATH").is_some_and(|p| std::env::split_paths(&p).any(|d| d.join(prog).is_file() || d.join(format!("{prog}.exe")).is_file()))
}

/// The copy and paste commands for this system, if any.
fn tools() -> Option<(Vec<&'static str>, Vec<&'static str>)> {
    if cfg!(target_os = "macos") {
        return Some((vec!["pbcopy"], vec!["pbpaste"]));
    }
    if cfg!(windows) {
        return Some((
            vec!["powershell", "-NoProfile", "-Command", "[Console]::InputEncoding=[Text.Encoding]::UTF8; $input | Out-String | Set-Clipboard"],
            vec!["powershell", "-NoProfile", "-Command", "[Console]::OutputEncoding=[Text.Encoding]::UTF8; Get-Clipboard -Raw"],
        ));
    }
    if std::env::var_os("WAYLAND_DISPLAY").is_some() && which("wl-copy") {
        return Some((vec!["wl-copy"], vec!["wl-paste", "--no-newline"]));
    }
    if which("xclip") {
        return Some((vec!["xclip", "-selection", "clipboard"], vec!["xclip", "-selection", "clipboard", "-o"]));
    }
    if which("xsel") {
        return Some((vec!["xsel", "--clipboard", "--input"], vec!["xsel", "--clipboard", "--output"]));
    }
    None
}

pub fn backend() -> Option<&'static str> {
    tools().map(|(c, _)| c[0])
}

pub fn copy(text: &str) -> bool {
    let Some((cmd, _)) = tools() else { return false };
    let Ok(mut child) = Command::new(cmd[0]).args(&cmd[1..]).stdin(Stdio::piped()).stdout(Stdio::null()).stderr(Stdio::null()).spawn() else {
        return false;
    };
    let wrote = child.stdin.take().is_some_and(|mut s| s.write_all(text.as_bytes()).is_ok());
    // Out-String adds a newline on Windows; nothing to do about it without a native API.
    wrote && child.wait().is_ok_and(|s| s.success())
}

pub fn paste() -> Option<String> {
    let (_, cmd) = tools()?;
    let out = Command::new(cmd[0]).args(&cmd[1..]).stderr(Stdio::null()).output().ok()?;
    if !out.status.success() {
        return None;
    }
    let mut s = String::from_utf8_lossy(&out.stdout).into_owned();
    if cfg!(windows) && s.ends_with("\r\n") {
        s.truncate(s.len() - 2);
    }
    Some(s.replace("\r\n", "\n"))
}

/// The terminal's own clipboard escape (most terminals, also over SSH).
pub fn osc52(text: &str) -> String {
    use base64::Engine;
    format!("\x1b]52;c;{}\x07", base64::engine::general_purpose::STANDARD.encode(text))
}
