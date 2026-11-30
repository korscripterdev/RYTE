//! Searching files (with replace) and folder trees. Both honor .gitignore like the GUI.

use crate::cli::{SearchArgs, TreeArgs};
use anyhow::{bail, Context, Result};
use regex::Regex;
use serde_json::json;
use std::path::{Path, PathBuf};

pub struct Match {
    pub path: PathBuf,
    pub line: usize, // 1-based
    pub column: usize,
    pub text: String,
}

pub fn build_regex(pattern: &str, regex: bool, ignore_case: bool, word: bool) -> Result<Regex> {
    let mut p = if regex { pattern.to_string() } else { regex::escape(pattern) };
    if word {
        p = format!(r"\b(?:{p})\b");
    }
    regex::RegexBuilder::new(&p).case_insensitive(ignore_case).build().with_context(|| format!("bad pattern {pattern}"))
}

/// Which files a walk visits: hidden ones, ones .gitignore skips, and globs to include or exclude.
#[derive(Clone, Copy, Default)]
pub struct WalkOptions<'a> {
    pub hidden: bool,
    pub no_ignore: bool,
    pub globs: &'a [String],
    pub exclude: &'a [String],
}

impl<'a> WalkOptions<'a> {
    fn of(a: &'a SearchArgs) -> Self {
        WalkOptions { hidden: a.hidden, no_ignore: a.no_ignore, globs: &a.glob, exclude: &a.exclude }
    }
}

pub fn walker(paths: &[PathBuf], w: WalkOptions) -> Result<ignore::Walk> {
    let WalkOptions { hidden, no_ignore, globs, exclude } = w;
    let first = paths.first().cloned().unwrap_or_else(|| PathBuf::from("."));
    let mut b = ignore::WalkBuilder::new(&first);
    for p in paths.iter().skip(1) {
        b.add(p);
    }
    b.hidden(!hidden).git_ignore(!no_ignore).ignore(!no_ignore).git_exclude(!no_ignore).parents(!no_ignore);
    if !globs.is_empty() || !exclude.is_empty() {
        let mut o = ignore::overrides::OverrideBuilder::new(&first);
        for g in globs {
            o.add(g)?;
        }
        for g in exclude {
            o.add(&format!("!{g}"))?;
        }
        b.overrides(o.build()?);
    }
    Ok(b.build())
}

/// Every match in the files under `paths`, skipping binary files.
pub fn search_files(re: &Regex, paths: &[PathBuf], w: WalkOptions, max_per_file: usize, mut cb: impl FnMut(Match) -> bool) -> Result<()> {
    for entry in walker(paths, w)? {
        let Ok(entry) = entry else { continue };
        if !entry.file_type().is_some_and(|t| t.is_file()) {
            continue;
        }
        let Ok(data) = std::fs::read(entry.path()) else { continue };
        if super::text::looks_binary(&data) {
            continue;
        }
        let text = String::from_utf8_lossy(&data);
        let mut n = 0;
        for (i, line) in text.lines().enumerate() {
            if let Some(m) = re.find(line) {
                n += 1;
                let column = line[..m.start()].chars().count() + 1;
                if !cb(Match { path: entry.path().to_path_buf(), line: i + 1, column, text: line.to_string() }) {
                    return Ok(());
                }
                if n >= max_per_file {
                    break;
                }
            }
        }
    }
    Ok(())
}

pub fn search(a: &SearchArgs) -> Result<()> {
    let re = build_regex(&a.pattern, a.regex, a.ignore_case, a.word)?;
    let paths = if a.paths.is_empty() { vec![PathBuf::from(".")] } else { a.paths.clone() };
    if let Some(replacement) = &a.replace {
        return replace(&re, replacement, &paths, a);
    }
    let max = a.max_count.unwrap_or(usize::MAX);
    let color = crate::color_enabled();
    let mut counts: Vec<(PathBuf, usize)> = Vec::new();
    let mut last_file: Option<PathBuf> = None;
    search_files(&re, &paths, WalkOptions::of(a), max, |m| {
        if a.count || a.files_with_matches {
            match counts.last_mut() {
                Some((p, n)) if *p == m.path => *n += 1,
                _ => counts.push((m.path.clone(), 1)),
            }
            return true;
        }
        if a.json {
            println!("{}", json!({"path": m.path.display().to_string(), "line": m.line, "column": m.column, "text": m.text}));
            return true;
        }
        if last_file.as_ref() != Some(&m.path) {
            if last_file.is_some() {
                println!();
            }
            if color {
                println!("\x1b[1;35m{}\x1b[0m", m.path.display());
            } else {
                println!("{}", m.path.display());
            }
            last_file = Some(m.path.clone());
        }
        if a.context > 0 {
            if let Ok(t) = std::fs::read_to_string(&m.path) {
                let lines: Vec<&str> = t.lines().collect();
                let from = m.line.saturating_sub(a.context + 1);
                let to = (m.line + a.context).min(lines.len());
                for (i, l) in lines.iter().enumerate().take(to).skip(from) {
                    let sep = if i + 1 == m.line { ':' } else { '-' };
                    println!("{:>5}{sep} {}", i + 1, if i + 1 == m.line { highlight(&re, l, color) } else { l.to_string() });
                }
                println!("   --");
            }
        } else {
            println!("{:>5}: {}", m.line, highlight(&re, &m.text, color));
        }
        true
    })?;
    if a.files_with_matches {
        counts.iter().for_each(|(p, _)| println!("{}", p.display()));
    } else if a.count {
        counts.iter().for_each(|(p, n)| println!("{}:{n}", p.display()));
    }
    Ok(())
}

fn highlight(re: &Regex, line: &str, color: bool) -> String {
    if !color {
        return line.to_string();
    }
    re.replace_all(line, |c: &regex::Captures| format!("\x1b[1;31m{}\x1b[0m", &c[0])).into_owned()
}

fn replace(re: &Regex, replacement: &str, paths: &[PathBuf], a: &SearchArgs) -> Result<()> {
    let rep = if a.regex { replacement.to_string() } else { replacement.replace('$', "$$") };
    let mut files = 0;
    let mut total = 0;
    for entry in walker(paths, WalkOptions::of(a))? {
        let Ok(entry) = entry else { continue };
        if !entry.file_type().is_some_and(|t| t.is_file()) {
            continue;
        }
        let Ok(data) = std::fs::read(entry.path()) else { continue };
        if super::text::looks_binary(&data) {
            continue;
        }
        let Ok(text) = String::from_utf8(data) else { continue };
        let n = re.find_iter(&text).count();
        if n == 0 {
            continue;
        }
        files += 1;
        total += n;
        let new = re.replace_all(&text, rep.as_str());
        if a.dry_run {
            println!("{}: {n} replacement(s)", entry.path().display());
            for (old, new) in text.lines().zip(new.lines()).filter(|(o, n)| o != n).take(5) {
                println!("  - {old}\n  + {new}");
            }
        } else {
            std::fs::write(entry.path(), new.as_bytes()).with_context(|| format!("writing {}", entry.path().display()))?;
            println!("{}: {n}", entry.path().display());
        }
    }
    println!("{} {total} match(es) in {files} file(s)", if a.dry_run { "would replace" } else { "replaced" });
    Ok(())
}

pub fn human_size(n: u64) -> String {
    let units = ["B", "KB", "MB", "GB", "TB"];
    let mut v = n as f64;
    let mut i = 0;
    while v >= 1024.0 && i < units.len() - 1 {
        v /= 1024.0;
        i += 1;
    }
    if i == 0 {
        format!("{n} B")
    } else {
        format!("{v:.1} {}", units[i])
    }
}

pub fn tree(a: &TreeArgs) -> Result<()> {
    let root = a.path.clone().unwrap_or_else(|| PathBuf::from("."));
    if !root.exists() {
        bail!("{} does not exist", root.display());
    }
    let mut b = ignore::WalkBuilder::new(&root);
    b.hidden(!a.all).git_ignore(!a.no_ignore).ignore(!a.no_ignore).parents(!a.no_ignore).sort_by_file_path(|x, y| {
        // Folders first, then by name, ignoring case.
        let (dx, dy) = (x.is_dir(), y.is_dir());
        dy.cmp(&dx).then_with(|| x.to_string_lossy().to_lowercase().cmp(&y.to_string_lossy().to_lowercase()))
    });
    if let Some(d) = a.depth {
        b.max_depth(Some(d));
    }
    let entries: Vec<ignore::DirEntry> = b.build().filter_map(|e| e.ok()).filter(|e| e.depth() > 0).filter(|e| !a.dirs_only || e.file_type().is_some_and(|t| t.is_dir())).collect();
    if a.json {
        let v: Vec<_> = entries
            .iter()
            .map(|e| json!({"path": e.path().display().to_string(), "folder": e.file_type().is_some_and(|t| t.is_dir()), "bytes": e.metadata().map(|m| m.len()).unwrap_or(0)}))
            .collect();
        println!("{}", serde_json::to_string_pretty(&v)?);
        return Ok(());
    }
    println!("{}", root.display());
    // For each entry: is it the last among its siblings? Decides └── versus ├──.
    let parent_of = |e: &ignore::DirEntry| e.path().parent().map(Path::to_path_buf);
    let mut dirs = 0;
    let mut files = 0;
    let mut last_at_depth: Vec<bool> = Vec::new(); // for each open ancestor: was it the last child?
    for (i, e) in entries.iter().enumerate() {
        let last = !entries[i + 1..].iter().take_while(|o| o.depth() >= e.depth()).any(|o| o.depth() == e.depth() && parent_of(o) == parent_of(e));
        last_at_depth.truncate(e.depth() - 1);
        let prefix: String = last_at_depth.iter().map(|l| if *l { "    " } else { "│   " }).collect();
        last_at_depth.push(last);
        let dir = e.file_type().is_some_and(|t| t.is_dir());
        if dir {
            dirs += 1;
        } else {
            files += 1;
        }
        let size = if a.size && !dir { format!(" ({})", human_size(e.metadata().map(|m| m.len()).unwrap_or(0))) } else { String::new() };
        let name = e.file_name().to_string_lossy();
        println!("{prefix}{}{}{}{size}", if last { "└── " } else { "├── " }, name, if dir { "/" } else { "" });
    }
    println!("\n{dirs} folders, {files} files");
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn patterns() {
        assert!(build_regex("a.b", false, false, false).unwrap().is_match("a.b"));
        assert!(!build_regex("a.b", false, false, false).unwrap().is_match("axb"));
        assert!(build_regex("cat", false, true, true).unwrap().is_match("A CAT sat"));
        assert!(!build_regex("cat", false, false, true).unwrap().is_match("concatenate"));
        assert!(build_regex("(", true, false, false).is_err());
        assert_eq!(human_size(1536), "1.5 KB");
    }
}
