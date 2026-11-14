//! Comparing files and reading Git. Git itself does the work; this formats it.

use crate::cli::{DiffArgs, GitCmd};
use anyhow::{bail, Context, Result};
use similar::{ChangeTag, TextDiff};
use std::path::Path;
use std::process::Command;
use unicode_width::UnicodeWidthStr;

pub fn read_text(p: &Path) -> Result<String> {
    let data = std::fs::read(p).with_context(|| format!("reading {}", p.display()))?;
    Ok(String::from_utf8_lossy(&data).replace("\r\n", "\n"))
}

pub fn diff(a: &DiffArgs) -> Result<()> {
    let (mut left, mut right) = (read_text(&a.left)?, read_text(&a.right)?);
    if a.ignore_whitespace {
        let squash = |t: &str| t.lines().map(|l| l.split_whitespace().collect::<Vec<_>>().join(" ")).collect::<Vec<_>>().join("\n");
        left = squash(&left);
        right = squash(&right);
    }
    let d = TextDiff::from_lines(&left, &right);
    let color = crate::color_enabled();
    if a.stat {
        let (mut add, mut del) = (0, 0);
        for c in d.iter_all_changes() {
            match c.tag() {
                ChangeTag::Insert => add += 1,
                ChangeTag::Delete => del += 1,
                ChangeTag::Equal => {}
            }
        }
        println!("{} → {}: +{add} -{del}", a.left.display(), a.right.display());
        return Ok(());
    }
    if a.side_by_side {
        let width = crossterm::terminal::size().map(|(w, _)| w as usize).unwrap_or(120).max(40);
        let half = (width - 3) / 2;
        let fit = |s: &str| {
            let mut out = String::new();
            for ch in s.chars() {
                if (out.clone() + &ch.to_string()).width() > half {
                    break;
                }
                out.push(ch);
            }
            let pad = half - out.width();
            out + &" ".repeat(pad)
        };
        for op in d.ops() {
            for c in d.iter_changes(op) {
                let text = c.value().trim_end_matches('\n');
                let line = match c.tag() {
                    ChangeTag::Equal => format!("{} │ {}", fit(text), fit(text)),
                    ChangeTag::Delete => format!("{} < {}", fit(text), fit("")),
                    ChangeTag::Insert => format!("{} > {}", fit(""), fit(text)),
                };
                match (color, c.tag()) {
                    (true, ChangeTag::Delete) => println!("\x1b[31m{line}\x1b[0m"),
                    (true, ChangeTag::Insert) => println!("\x1b[32m{line}\x1b[0m"),
                    _ => println!("{line}"),
                }
            }
        }
        return Ok(());
    }
    let text = d.unified_diff().context_radius(a.unified).header(&a.left.display().to_string(), &a.right.display().to_string()).to_string();
    for line in text.lines() {
        match (color, line.chars().next()) {
            (true, Some('+')) if !line.starts_with("+++") => println!("\x1b[32m{line}\x1b[0m"),
            (true, Some('-')) if !line.starts_with("---") => println!("\x1b[31m{line}\x1b[0m"),
            (true, Some('@')) => println!("\x1b[36m{line}\x1b[0m"),
            _ => println!("{line}"),
        }
    }
    Ok(())
}

pub fn git_output(args: &[&str], cwd: Option<&Path>) -> Result<String> {
    let mut cmd = Command::new("git");
    cmd.args(args);
    if let Some(c) = cwd {
        cmd.current_dir(c);
    }
    let out = cmd.output().context("git is not installed or not in PATH")?;
    if !out.status.success() {
        bail!("{}", String::from_utf8_lossy(&out.stderr).trim());
    }
    Ok(String::from_utf8_lossy(&out.stdout).into_owned())
}

pub struct StatusEntry {
    pub index: char,
    pub worktree: char,
    pub path: String,
}

pub fn status(cwd: Option<&Path>) -> Result<(String, Vec<StatusEntry>)> {
    let out = git_output(&["status", "--porcelain=v1", "-b", "-uall"], cwd)?;
    let mut branch = String::new();
    let mut entries = Vec::new();
    for line in out.lines() {
        if let Some(b) = line.strip_prefix("## ") {
            branch = b.to_string();
        } else if line.len() > 3 {
            let mut c = line.chars();
            let index = c.next().unwrap();
            let worktree = c.next().unwrap();
            let path = line[3..].rsplit(" -> ").next().unwrap_or(&line[3..]).trim_matches('"').to_string();
            entries.push(StatusEntry { index, worktree, path });
        }
    }
    Ok((branch, entries))
}

pub fn describe_status(e: &StatusEntry) -> &'static str {
    match (e.index, e.worktree) {
        ('?', '?') => "untracked",
        ('A', _) => "added",
        ('D', _) | (_, 'D') => "deleted",
        ('R', _) => "renamed",
        ('U', _) | (_, 'U') => "conflict",
        (_, 'M') | ('M', _) => "modified",
        _ => "changed",
    }
}

pub fn git(cmd: &GitCmd) -> Result<()> {
    match cmd {
        GitCmd::Status { json } => {
            let (branch, entries) = status(None)?;
            if *json {
                let v: Vec<_> = entries
                    .iter()
                    .map(|e| serde_json::json!({"path": e.path, "staged": e.index != ' ' && e.index != '?', "state": describe_status(e)}))
                    .collect();
                println!("{}", serde_json::to_string_pretty(&serde_json::json!({"branch": branch, "files": v}))?);
                return Ok(());
            }
            println!("on {branch}");
            if entries.is_empty() {
                println!("nothing to commit");
            }
            for e in &entries {
                let staged = e.index != ' ' && e.index != '?';
                println!("  {}{}  {:<10} {}", e.index, e.worktree, describe_status(e), e.path);
                let _ = staged;
            }
        }
        GitCmd::Log { count, graph, path } => {
            let n = format!("-{count}");
            let mut args = vec!["log", n.as_str(), "--date=short", "--pretty=format:%h %ad %an  %s%d"];
            if *graph {
                args.push("--graph");
            }
            let p;
            if let Some(path) = path {
                p = path.display().to_string();
                args.push("--");
                args.push(&p);
            }
            print!("{}", git_output(&args, None)?);
            println!();
        }
        GitCmd::Diff { staged, path } => {
            let mut args = vec!["diff"];
            if *staged {
                args.push("--cached");
            }
            if crate::color_enabled() {
                args.push("--color=always");
            }
            let p;
            if let Some(path) = path {
                p = path.display().to_string();
                args.push("--");
                args.push(&p);
            }
            print!("{}", git_output(&args, None)?);
        }
        GitCmd::Branches => {
            print!("{}", git_output(&["branch", "--sort=-committerdate", "--format=%(HEAD) %(refname:short)  %(committerdate:relative)  %(subject)"], None)?);
        }
        GitCmd::Blame { file } => {
            let out = git_output(&["blame", "--date=short", "-c", &file.display().to_string()], None)?;
            print!("{out}");
        }
        GitCmd::Show { rev } => {
            print!("{}", git_output(&["show", "--stat", "--patch", rev], None)?);
        }
    }
    Ok(())
}
