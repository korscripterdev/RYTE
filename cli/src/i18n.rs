//! The terminal UI speaks the same ten languages as the GUI. Text is looked up by its English
//! source, like Qt's tr(); a missing translation falls back to English.

use std::collections::HashMap;
use std::sync::OnceLock;

pub const LANGUAGES: [&str; 10] = ["en", "ko", "ja", "zh_CN", "zh_TW", "es", "fr", "de", "ru", "pt_BR"];

static LANG: OnceLock<usize> = OnceLock::new();

/// Picks the language: --lang, then RYTE_LANG, LC_ALL, LC_MESSAGES, LANG, then the system's.
pub fn init(explicit: Option<&str>) {
    let candidates = explicit
        .map(str::to_string)
        .into_iter()
        .chain(["RYTE_LANG", "LC_ALL", "LC_MESSAGES", "LANG"].iter().filter_map(|v| std::env::var(v).ok()))
        .chain(std::iter::once_with(system_language).flatten()); // asking the system is slow; only when needed
    let index = candidates.filter(|c| !c.is_empty() && c != "C" && c != "POSIX").find_map(|c| match_language(&c)).unwrap_or(0);
    let _ = LANG.set(index);
}

pub fn match_language(tag: &str) -> Option<usize> {
    let t = tag.split('.').next().unwrap_or(tag).replace('-', "_");
    let lower = t.to_ascii_lowercase();
    if lower.starts_with("zh") {
        let traditional = lower.contains("tw") || lower.contains("hk") || lower.contains("mo") || lower.contains("hant");
        return Some(if traditional { 4 } else { 3 });
    }
    if lower.starts_with("pt") {
        return Some(9);
    }
    let base = lower.split('_').next().unwrap_or("");
    LANGUAGES.iter().position(|l| *l == base)
}

#[cfg(windows)]
fn system_language() -> Option<String> {
    // PowerShell knows the UI culture; cheap enough once at startup.
    let out = std::process::Command::new("powershell").args(["-NoProfile", "-Command", "(Get-UICulture).Name"]).output().ok()?;
    Some(String::from_utf8_lossy(&out.stdout).trim().to_string())
}

#[cfg(target_os = "macos")]
fn system_language() -> Option<String> {
    let out = std::process::Command::new("defaults").args(["read", "-g", "AppleLanguages"]).output().ok()?;
    let text = String::from_utf8_lossy(&out.stdout);
    text.split('"').nth(1).map(str::to_string)
}

#[cfg(all(unix, not(target_os = "macos")))]
fn system_language() -> Option<String> {
    None
}

fn table() -> &'static HashMap<&'static str, [&'static str; 9]> {
    static T: OnceLock<HashMap<&'static str, [&'static str; 9]>> = OnceLock::new();
    T.get_or_init(|| crate::i18n_table::ENTRIES.iter().map(|(k, v)| (*k, *v)).collect())
}

pub fn tr(source: &'static str) -> &'static str {
    let index = *LANG.get().unwrap_or(&0);
    if index == 0 {
        return source;
    }
    table().get(source).map(|t| t[index - 1]).filter(|s| !s.is_empty()).unwrap_or(source)
}

/// tr() with %1, %2 … replaced in order.
pub fn trf(source: &'static str, args: &[&str]) -> String {
    let mut s = tr(source).to_string();
    for (i, a) in args.iter().enumerate().rev() {
        s = s.replace(&format!("%{}", i + 1), a);
    }
    s
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn languages() {
        assert_eq!(match_language("ko_KR.UTF-8"), Some(1));
        assert_eq!(match_language("zh-Hant-TW"), Some(4));
        assert_eq!(match_language("zh_CN"), Some(3));
        assert_eq!(match_language("pt-BR"), Some(9));
        assert_eq!(match_language("en_US"), Some(0));
        assert_eq!(match_language("xx"), None);
    }

    #[test]
    fn every_entry_is_complete() {
        for (k, v) in crate::i18n_table::ENTRIES {
            for (i, t) in v.iter().enumerate() {
                assert!(!t.is_empty(), "{k} has no {} translation", LANGUAGES[i + 1]);
                // Placeholders must survive translation.
                for n in 1..=4 {
                    let p = format!("%{n}");
                    assert_eq!(k.contains(&p), t.contains(&p), "{k} -> {t}: {p}");
                }
            }
        }
    }
}
