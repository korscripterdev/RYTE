//! One-line text fields and filtered lists, used by the palette, quick open, prompts and find.

use crossterm::event::{KeyCode, KeyEvent, KeyModifiers};

#[derive(Default, Clone)]
pub struct LineInput {
    pub text: String,
    pub cursor: usize, // in chars
}

impl LineInput {
    pub fn with(text: &str) -> LineInput {
        LineInput { text: text.to_string(), cursor: text.chars().count() }
    }

    fn byte(&self, char_index: usize) -> usize {
        self.text.char_indices().nth(char_index).map(|(b, _)| b).unwrap_or(self.text.len())
    }

    pub fn insert(&mut self, s: &str) {
        let b = self.byte(self.cursor);
        let clean: String = s.chars().filter(|c| !c.is_control()).collect();
        self.text.insert_str(b, &clean);
        self.cursor += clean.chars().count();
    }

    pub fn set(&mut self, s: &str) {
        self.text = s.to_string();
        self.cursor = s.chars().count();
    }

    /// Edits the field; returns false when the key is not one a text field uses.
    pub fn key(&mut self, k: KeyEvent) -> bool {
        let ctrl = k.modifiers.contains(KeyModifiers::CONTROL);
        let len = self.text.chars().count();
        match k.code {
            KeyCode::Char('u') if ctrl => {
                self.text.clear();
                self.cursor = 0;
            }
            KeyCode::Char('a') if ctrl => self.cursor = 0,
            KeyCode::Char('e') if ctrl => self.cursor = len,
            KeyCode::Char(c) if !ctrl || k.modifiers.contains(KeyModifiers::ALT) && ctrl => self.insert(&c.to_string()),
            KeyCode::Backspace if ctrl || k.modifiers.contains(KeyModifiers::ALT) => {
                // Delete the word before the cursor.
                let chars: Vec<char> = self.text.chars().collect();
                let mut p = self.cursor;
                while p > 0 && chars[p - 1] == ' ' {
                    p -= 1;
                }
                while p > 0 && chars[p - 1] != ' ' && chars[p - 1] != '/' {
                    p -= 1;
                }
                let (a, b) = (self.byte(p), self.byte(self.cursor));
                self.text.replace_range(a..b, "");
                self.cursor = p;
            }
            KeyCode::Backspace if self.cursor > 0 => {
                let (a, b) = (self.byte(self.cursor - 1), self.byte(self.cursor));
                self.text.replace_range(a..b, "");
                self.cursor -= 1;
            }
            KeyCode::Delete if self.cursor < len => {
                let (a, b) = (self.byte(self.cursor), self.byte(self.cursor + 1));
                self.text.replace_range(a..b, "");
            }
            KeyCode::Left => self.cursor = self.cursor.saturating_sub(1),
            KeyCode::Right => self.cursor = (self.cursor + 1).min(len),
            KeyCode::Home => self.cursor = 0,
            KeyCode::End => self.cursor = len,
            KeyCode::Backspace | KeyCode::Delete => {}
            _ => return false,
        }
        true
    }
}

/// Fuzzy score: every query char appears in order; consecutive and word-start hits score higher.
pub fn fuzzy(query: &str, text: &str) -> Option<i64> {
    if query.is_empty() {
        return Some(0);
    }
    let t: Vec<char> = text.chars().collect();
    let tl: Vec<char> = text.to_lowercase().chars().collect();
    if tl.len() != t.len() {
        return text.to_lowercase().contains(&query.to_lowercase()).then_some(1);
    }
    let mut score = 0i64;
    let mut ti = 0;
    let mut last: Option<usize> = None;
    for qc in query.to_lowercase().chars() {
        if qc == ' ' {
            continue;
        }
        let found = (ti..tl.len()).find(|&i| tl[i] == qc)?;
        score += 10;
        if last == Some(found.wrapping_sub(1)) {
            score += 15;
        }
        if found == 0 || !t[found - 1].is_alphanumeric() || (t[found].is_uppercase() && t[found - 1].is_lowercase()) {
            score += 20;
        }
        score -= (found - ti) as i64;
        last = Some(found);
        ti = found + 1;
    }
    Some(score - tl.len() as i64 / 4)
}

#[derive(Clone)]
pub struct PickItem {
    pub label: String,
    pub detail: String,
    pub hint: String,
    pub value: String,
}

impl PickItem {
    pub fn new(label: impl Into<String>, value: impl Into<String>) -> PickItem {
        PickItem { label: label.into(), detail: String::new(), hint: String::new(), value: value.into() }
    }
    pub fn detail(mut self, d: impl Into<String>) -> PickItem {
        self.detail = d.into();
        self
    }
    pub fn hint(mut self, h: impl Into<String>) -> PickItem {
        self.hint = h.into();
        self
    }
}

pub struct Picker {
    pub title: String,
    pub items: Vec<PickItem>,
    pub input: LineInput,
    pub shown: Vec<usize>,
    pub selected: usize,
    pub scroll: usize,
    /// Typed text that is not a list item is still accepted (paths, "Line 42").
    pub free_text: bool,
}

impl Picker {
    pub fn new(title: impl Into<String>, items: Vec<PickItem>) -> Picker {
        let mut p = Picker { title: title.into(), items, input: LineInput::default(), shown: Vec::new(), selected: 0, scroll: 0, free_text: false };
        p.filter();
        p
    }

    pub fn filter(&mut self) {
        let q = self.input.text.trim();
        let mut scored: Vec<(i64, usize)> = self
            .items
            .iter()
            .enumerate()
            .filter_map(|(i, it)| fuzzy(q, &it.label).map(|s| (s + 5, i)).or_else(|| fuzzy(q, &it.detail).map(|s| (s - 30, i))))
            .collect();
        if !q.is_empty() {
            scored.sort_by(|a, b| b.0.cmp(&a.0).then(a.1.cmp(&b.1)));
        }
        self.shown = scored.into_iter().map(|(_, i)| i).collect();
        self.selected = 0;
        self.scroll = 0;
    }

    pub fn current(&self) -> Option<&PickItem> {
        self.shown.get(self.selected).map(|&i| &self.items[i])
    }

    pub fn move_by(&mut self, delta: isize) {
        if self.shown.is_empty() {
            return;
        }
        let n = self.shown.len() as isize;
        self.selected = (self.selected as isize + delta).rem_euclid(n) as usize;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fuzzy_ranks_word_starts() {
        assert!(fuzzy("tsb", "Toggle Side Bar").unwrap() > fuzzy("tsb", "testsubject").unwrap());
        assert!(fuzzy("xyz", "abc").is_none());
        let mut i = LineInput::with("héllo");
        i.key(KeyEvent::new(KeyCode::Backspace, KeyModifiers::NONE));
        assert_eq!(i.text, "héll");
        i.cursor = 2;
        i.insert("한");
        assert_eq!(i.text, "hé한ll");
    }
}
