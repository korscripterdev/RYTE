//! Syntax highlighting with syntect's grammars, colored with the RYTE theme's syntax colors.
//! Lines are highlighted on demand and the parser state is kept per line, so an edit only
//! re-highlights from the edited line down to what is on screen.

use crate::theme::Theme;
use std::path::Path;
use std::str::FromStr;
use std::sync::OnceLock;
use syntect::highlighting::{Color, HighlightState, Highlighter, ScopeSelectors, StyleModifier, ThemeItem, ThemeSettings};
use syntect::parsing::{ParseState, ScopeStack, SyntaxReference, SyntaxSet};

pub fn syntaxes() -> &'static SyntaxSet {
    static SET: OnceLock<SyntaxSet> = OnceLock::new();
    SET.get_or_init(SyntaxSet::load_defaults_newlines)
}

pub fn syntax_for(path: Option<&Path>, first_line: &str) -> &'static SyntaxReference {
    let set = syntaxes();
    path.and_then(|p| {
        let name = p.file_name()?.to_str()?;
        let ext = p.extension().and_then(|e| e.to_str()).unwrap_or(name);
        // A few common files syntect names differently.
        let alias = match ext {
            "tsx" | "ts" | "mts" | "cts" => "js",
            "jsx" | "mjs" | "cjs" => "js",
            "h" | "hpp" | "hh" | "cxx" | "cc" => "cpp",
            "yml" => "yaml",
            "jsonc" | "json5" => "json",
            "toml" | "ini" | "cfg" | "conf" | "editorconfig" => "ini",
            "zsh" | "bashrc" | "zshrc" => "sh",
            "kts" => "kt",
            "svg" | "xaml" | "plist" | "ts.xml" => "xml",
            "cmake" => "cmake",
            "vue" | "svelte" => "html",
            _ => ext,
        };
        set.find_syntax_by_extension(alias)
            .or_else(|| set.find_syntax_by_extension(name))
            .or_else(|| match name {
                "Makefile" | "makefile" | "GNUmakefile" => set.find_syntax_by_name("Makefile"),
                "Dockerfile" => set.find_syntax_by_extension("sh"),
                "CMakeLists.txt" => set.find_syntax_by_extension("sh"),
                _ => None,
            })
    })
    .or_else(|| set.find_syntax_by_first_line(first_line))
    .unwrap_or_else(|| set.find_syntax_plain_text())
}

pub fn language_name(path: &Path) -> String {
    let first = std::fs::read_to_string(path).ok().and_then(|t| t.lines().next().map(str::to_string)).unwrap_or_default();
    syntax_for(Some(path), &first).name.clone()
}

/// A syntect theme that maps scopes to the RYTE theme's syntax colors.
pub fn syntect_theme(t: &Theme) -> syntect::highlighting::Theme {
    let c = |key: &str| {
        let (r, g, b) = t.rgb_of(key);
        Color { r, g, b, a: 255 }
    };
    let rules: &[(&str, &str)] = &[
        ("comment, punctuation.definition.comment", "syntaxComment"),
        ("string, string.quoted, punctuation.definition.string", "syntaxString"),
        ("constant.numeric", "syntaxNumber"),
        ("constant.language, constant.character, constant.other, support.constant, variable.language", "syntaxConstant"),
        ("keyword, storage, keyword.control, storage.type, storage.modifier", "syntaxKeyword"),
        ("keyword.operator, punctuation.separator, punctuation.accessor", "syntaxOperator"),
        ("entity.name.function, support.function, meta.function-call variable.function, variable.function", "syntaxFunction"),
        ("entity.name.type, entity.name.class, entity.name.struct, entity.name.enum, support.type, support.class, entity.other.inherited-class", "syntaxType"),
        ("meta.preprocessor, keyword.control.import, keyword.control.directive, meta.directive", "syntaxPreprocessor"),
        ("entity.name.tag, meta.tag", "syntaxTag"),
        ("entity.other.attribute-name, meta.attribute, storage.type.annotation, punctuation.definition.annotation, meta.annotation", "syntaxAnnotation"),
        ("markup.heading, entity.name.section", "syntaxKeyword"),
        ("markup.inserted", "gitAdded"),
        ("markup.deleted", "gitDeleted"),
        ("invalid", "error"),
    ];
    syntect::highlighting::Theme {
        name: Some(t.name.clone()),
        author: None,
        settings: ThemeSettings { foreground: Some(c("editorText")), background: Some(c("editorBackground")), ..Default::default() },
        scopes: rules
            .iter()
            .map(|(sel, key)| ThemeItem {
                scope: ScopeSelectors::from_str(sel).expect("valid selector"),
                style: StyleModifier { foreground: Some(c(key)), background: None, font_style: None },
            })
            .collect(),
    }
}

pub type Span = (u8, u8, u8, usize); // color and length in bytes

/// Highlighted lines of one document, computed lazily and kept until an edit invalidates them.
pub struct LineCache {
    syntax: &'static SyntaxReference,
    /// State at the start of each line; `states[i]` exists for every computed line i.
    states: Vec<(ParseState, HighlightState)>,
    spans: Vec<Vec<Span>>,
    pub enabled: bool,
}

impl LineCache {
    pub fn new(syntax: &'static SyntaxReference) -> Self {
        LineCache { syntax, states: Vec::new(), spans: Vec::new(), enabled: syntax.name != "Plain Text" }
    }

    pub fn syntax_name(&self) -> &str {
        &self.syntax.name
    }

    pub fn set_syntax(&mut self, syntax: &'static SyntaxReference) {
        *self = LineCache::new(syntax);
    }

    /// Forget everything from this line down (after an edit there).
    pub fn invalidate_from(&mut self, line: usize) {
        // states[line] (the state where the line starts) depends only on lines above it.
        self.states.truncate(line + 1);
        self.spans.truncate(line);
    }

    /// Spans for `line`, highlighting the lines before it first if needed.
    pub fn line(&mut self, line: usize, text_of: impl Fn(usize) -> String, theme: &syntect::highlighting::Theme) -> Option<&[Span]> {
        if !self.enabled {
            return None;
        }
        // shortcut: very far jumps highlight everything above once (linear); a checkpointed
        // restart would make jumps into the middle of huge files instant.
        if line > self.spans.len() + 200_000 {
            return None;
        }
        let highlighter = Highlighter::new(theme);
        while self.spans.len() <= line {
            let i = self.spans.len();
            let (mut parse, mut hl) = match self.states.get(i) {
                Some(s) => s.clone(),
                None => (ParseState::new(self.syntax), HighlightState::new(&highlighter, ScopeStack::new())),
            };
            if self.states.len() == i {
                self.states.push((parse.clone(), hl.clone()));
            }
            let mut text = text_of(i);
            if text.len() > 20_000 {
                // Same limit as the GUI's editor.maxTokenizationLineLength default.
                self.spans.push(Vec::new());
                self.states.push((parse, hl));
                continue;
            }
            text.push('\n');
            let ops = parse.parse_line(&text, syntaxes()).unwrap_or_default();
            let mut spans = Vec::new();
            for (style, piece, _) in syntect::highlighting::RangedHighlightIterator::new(&mut hl, &ops, &text, &highlighter) {
                spans.push((style.foreground.r, style.foreground.g, style.foreground.b, piece.len()));
            }
            self.spans.push(spans);
            self.states.push((parse, hl));
        }
        self.spans.get(line).map(Vec::as_slice)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn picks_languages_and_colors() {
        assert_eq!(syntax_for(Some(Path::new("a.rs")), "").name, "Rust");
        assert_eq!(syntax_for(Some(Path::new("a.py")), "").name, "Python");
        assert_eq!(syntax_for(None, "#!/usr/bin/env python3").name, "Python");
        let theme = Theme::load("ryte-oled");
        let st = syntect_theme(&theme);
        let mut cache = LineCache::new(syntax_for(Some(Path::new("a.rs")), ""));
        let lines = ["fn main() {", "    // hi", "}"];
        let spans = cache.line(1, |i| lines[i].to_string(), &st).unwrap().to_vec();
        let comment = theme.rgb_of("syntaxComment");
        assert!(spans.iter().any(|s| (s.0, s.1, s.2) == comment));
        let total: usize = spans.iter().map(|s| s.3).sum();
        assert_eq!(total, "    // hi\n".len());
    }
}
