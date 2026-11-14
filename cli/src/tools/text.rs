//! Text tools: codecs, escaping, JSON, CSV, line operations, case, line endings, counts.

use crate::cli::*;
use anyhow::{bail, Context, Result};
use base64::Engine;
use serde_json::{Map, Value};
use std::io::Read;
use std::path::Path;

pub fn input(text: &Option<String>, file: Option<&Path>) -> Result<Vec<u8>> {
    if let Some(t) = text {
        return Ok(t.as_bytes().to_vec());
    }
    if let Some(f) = file {
        return super::bytes::read(f);
    }
    let mut buf = Vec::new();
    std::io::stdin().read_to_end(&mut buf)?;
    Ok(buf)
}

fn output(bytes: &[u8], to: &Option<std::path::PathBuf>) -> Result<()> {
    match to {
        Some(p) => std::fs::write(p, bytes).with_context(|| format!("writing {}", p.display())),
        None => {
            use std::io::Write;
            let mut o = std::io::stdout().lock();
            o.write_all(bytes)?;
            if !bytes.ends_with(b"\n") {
                o.write_all(b"\n")?;
            }
            Ok(())
        }
    }
}

pub fn base64(a: &CodecArgs) -> Result<()> {
    let data = input(&a.text, a.file.as_deref())?;
    let engine = if a.url_safe { base64::engine::general_purpose::URL_SAFE } else { base64::engine::general_purpose::STANDARD };
    if a.decode {
        let clean: String = String::from_utf8_lossy(&data).chars().filter(|c| !c.is_whitespace()).collect();
        let lenient = base64::engine::GeneralPurpose::new(
            if a.url_safe { &base64::alphabet::URL_SAFE } else { &base64::alphabet::STANDARD },
            base64::engine::GeneralPurposeConfig::new().with_decode_padding_mode(base64::engine::DecodePaddingMode::Indifferent),
        );
        let bytes = lenient.decode(clean.as_bytes()).context("not valid Base64")?;
        return output(&bytes, &a.output);
    }
    let mut s = engine.encode(&data);
    if let Some(w) = a.wrap.filter(|w| *w > 0) {
        s = s.as_bytes().chunks(w).map(|c| String::from_utf8_lossy(c).into_owned()).collect::<Vec<_>>().join("\n");
    }
    output(s.as_bytes(), &a.output)
}

pub fn url_encode(text: &str, keep_slash: bool) -> String {
    let mut out = String::new();
    for b in text.bytes() {
        match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => out.push(b as char),
            b'/' if keep_slash => out.push('/'),
            _ => out.push_str(&format!("%{b:02X}")),
        }
    }
    out
}

pub fn url_decode(text: &str) -> Result<String> {
    let b = text.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < b.len() {
        match b[i] {
            b'%' => {
                let hex = b.get(i + 1..i + 3).and_then(|h| std::str::from_utf8(h).ok()).and_then(|h| u8::from_str_radix(h, 16).ok());
                match hex {
                    Some(v) => {
                        out.push(v);
                        i += 3;
                    }
                    None => {
                        out.push(b'%');
                        i += 1;
                    }
                }
            }
            b'+' => {
                out.push(b' ');
                i += 1;
            }
            c => {
                out.push(c);
                i += 1;
            }
        }
    }
    String::from_utf8(out).context("decoded bytes are not UTF-8")
}

pub fn url(a: &CodecArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&a.text, a.file.as_deref())?).trim_end_matches(['\n', '\r']).to_string();
    let out = if a.decode { url_decode(&text)? } else { url_encode(&text, a.url_safe) };
    output(out.as_bytes(), &a.output)
}

pub fn html_encode(text: &str) -> String {
    text.chars()
        .map(|c| match c {
            '&' => "&amp;".into(),
            '<' => "&lt;".into(),
            '>' => "&gt;".into(),
            '"' => "&quot;".into(),
            '\'' => "&#39;".into(),
            c => c.to_string(),
        })
        .collect()
}

pub fn html_decode(text: &str) -> String {
    let mut out = String::new();
    let mut rest = text;
    while let Some(i) = rest.find('&') {
        out.push_str(&rest[..i]);
        let tail = &rest[i..];
        let Some(end) = tail.find(';').filter(|e| *e < 12) else {
            out.push('&');
            rest = &tail[1..];
            continue;
        };
        let entity = &tail[1..end];
        let ch = match entity {
            "amp" => Some('&'),
            "lt" => Some('<'),
            "gt" => Some('>'),
            "quot" => Some('"'),
            "apos" => Some('\''),
            "nbsp" => Some('\u{a0}'),
            "copy" => Some('©'),
            e if e.starts_with("#x") || e.starts_with("#X") => u32::from_str_radix(&e[2..], 16).ok().and_then(char::from_u32),
            e if e.starts_with('#') => e[1..].parse().ok().and_then(char::from_u32),
            _ => None,
        };
        match ch {
            Some(c) => {
                out.push(c);
                rest = &tail[end + 1..];
            }
            None => {
                out.push('&');
                rest = &tail[1..];
            }
        }
    }
    out.push_str(rest);
    out
}

pub fn html(a: &CodecArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&a.text, a.file.as_deref())?).into_owned();
    let out = if a.decode { html_decode(&text) } else { html_encode(&text) };
    output(out.as_bytes(), &a.output)
}

pub fn escape(a: &EscapeArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&a.text, None)?).trim_end_matches(['\n', '\r']).to_string();
    let out = match a.mode.as_str() {
        "json" => serde_json::to_string(&text)?,
        "unescape-json" => serde_json::from_str::<String>(if text.starts_with('"') { &text } else { "" })
            .or_else(|_| serde_json::from_str::<String>(&format!("\"{text}\"")))
            .context("not a JSON string")?,
        "regex" => regex::escape(&text),
        "shell" => format!("'{}'", text.replace('\'', r"'\''")),
        "c" => text
            .chars()
            .map(|c| match c {
                '\n' => "\\n".into(),
                '\t' => "\\t".into(),
                '\r' => "\\r".into(),
                '"' => "\\\"".into(),
                '\\' => "\\\\".into(),
                c if (c as u32) < 0x20 => format!("\\x{:02x}", c as u32),
                c => c.to_string(),
            })
            .collect(),
        other => bail!("escape takes json, unescape-json, regex, shell or c, not {other}"),
    };
    println!("{out}");
    Ok(())
}

// ------------------------------------------------------------------ JSON

/// `$.items[0].name`, `items.0.name` or `/items/0/name`.
pub fn json_path<'a>(v: &'a Value, path: &str) -> Option<&'a Value> {
    let p = path.trim().trim_start_matches('$');
    let mut cur = v;
    let parts: Vec<String> = if p.starts_with('/') {
        p.split('/').skip(1).map(str::to_string).collect()
    } else {
        let mut out = Vec::new();
        let mut buf = String::new();
        let mut chars = p.chars().peekable();
        while let Some(c) = chars.next() {
            match c {
                '.' => {
                    if !buf.is_empty() {
                        out.push(std::mem::take(&mut buf));
                    }
                }
                '[' => {
                    if !buf.is_empty() {
                        out.push(std::mem::take(&mut buf));
                    }
                    let mut inner = String::new();
                    for d in chars.by_ref() {
                        if d == ']' {
                            break;
                        }
                        inner.push(d);
                    }
                    out.push(inner.trim_matches(['"', '\'']).to_string());
                }
                c => buf.push(c),
            }
        }
        if !buf.is_empty() {
            out.push(buf);
        }
        out
    };
    for part in parts {
        cur = match cur {
            Value::Object(m) => m.get(&part)?,
            Value::Array(a) => a.get(part.parse::<usize>().ok()?)?,
            _ => return None,
        };
    }
    Some(cur)
}

fn sort_keys(v: &mut Value) {
    match v {
        Value::Object(m) => {
            let mut entries: Vec<(String, Value)> = std::mem::take(m).into_iter().collect();
            entries.sort_by(|a, b| a.0.cmp(&b.0));
            for (k, mut val) in entries {
                sort_keys(&mut val);
                m.insert(k, val);
            }
        }
        Value::Array(a) => a.iter_mut().for_each(sort_keys),
        _ => {}
    }
}

fn all_paths(v: &Value, prefix: String, out: &mut Vec<String>) {
    match v {
        Value::Object(m) => {
            for (k, val) in m {
                let key = if k.chars().all(|c| c.is_alphanumeric() || c == '_') { format!("{prefix}.{k}") } else { format!("{prefix}[\"{k}\"]") };
                all_paths(val, key, out);
            }
        }
        Value::Array(a) => {
            for (i, val) in a.iter().enumerate() {
                all_paths(val, format!("{prefix}[{i}]"), out);
            }
        }
        _ => out.push(prefix),
    }
}

pub fn format_json(v: &Value, indent: &str) -> Result<String> {
    let mut buf = Vec::new();
    let fmt = serde_json::ser::PrettyFormatter::with_indent(indent.as_bytes());
    let mut ser = serde_json::Serializer::with_formatter(&mut buf, fmt);
    serde::Serialize::serialize(v, &mut ser)?;
    Ok(String::from_utf8(buf)?)
}

pub fn json(a: &JsonArgs) -> Result<()> {
    let raw = String::from_utf8_lossy(&input(&None, a.file.as_deref())?).into_owned();
    let text = if a.jsonc { crate::config::strip_jsonc(&raw) } else { raw };
    let mut v: Value = match serde_json::from_str(&text) {
        Ok(v) => v,
        Err(e) => bail!("invalid JSON at line {}, column {}: {e}", e.line(), e.column()),
    };
    if a.validate {
        println!("valid JSON");
        return Ok(());
    }
    if a.sort_keys {
        sort_keys(&mut v);
    }
    let target = match &a.query {
        Some(q) => json_path(&v, q).with_context(|| format!("nothing at {q}"))?.clone(),
        None => v,
    };
    if a.keys {
        match &target {
            Value::Object(m) => m.keys().for_each(|k| println!("{k}")),
            Value::Array(arr) => (0..arr.len()).for_each(|i| println!("{i}")),
            _ => bail!("not an object or array"),
        }
        return Ok(());
    }
    if a.paths {
        let mut out = Vec::new();
        all_paths(&target, "$".into(), &mut out);
        out.iter().for_each(|p| println!("{p}"));
        return Ok(());
    }
    if a.raw {
        if let Value::String(s) = &target {
            println!("{s}");
            return Ok(());
        }
    }
    let indent = if a.tabs { "\t".to_string() } else { " ".repeat(a.indent) };
    let out = if a.minify { serde_json::to_string(&target)? } else { format_json(&target, &indent)? };
    if a.in_place {
        let f = a.file.as_ref().context("--in-place needs a file")?;
        std::fs::write(f, out + "\n")?;
    } else {
        println!("{out}");
    }
    Ok(())
}

// ------------------------------------------------------------------ CSV

pub fn guess_delimiter(text: &str) -> char {
    let first = text.lines().next().unwrap_or("");
    [',', '\t', ';', '|'].into_iter().max_by_key(|d| first.matches(*d).count()).unwrap_or(',')
}

/// RFC 4180 fields: quotes, doubled quotes, newlines inside quotes, CRLF.
pub fn parse_csv(text: &str, delim: char) -> Vec<Vec<String>> {
    let mut rows = Vec::new();
    let mut row = Vec::new();
    let mut field = String::new();
    let mut quoted = false;
    let mut chars = text.chars().peekable();
    while let Some(c) = chars.next() {
        if quoted {
            if c == '"' {
                if chars.peek() == Some(&'"') {
                    field.push('"');
                    chars.next();
                } else {
                    quoted = false;
                }
            } else {
                field.push(c);
            }
        } else if c == '"' && field.is_empty() {
            quoted = true;
        } else if c == delim {
            row.push(std::mem::take(&mut field));
        } else if c == '\n' || c == '\r' {
            if c == '\r' && chars.peek() == Some(&'\n') {
                chars.next();
            }
            row.push(std::mem::take(&mut field));
            rows.push(std::mem::take(&mut row));
        } else {
            field.push(c);
        }
    }
    if !field.is_empty() || !row.is_empty() {
        row.push(field);
        rows.push(row);
    }
    rows
}

fn csv_field(s: &str, delim: char) -> String {
    if s.contains(delim) || s.contains('"') || s.contains('\n') {
        format!("\"{}\"", s.replace('"', "\"\""))
    } else {
        s.to_string()
    }
}

pub fn csv(a: &CsvArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&None, a.file.as_deref())?).into_owned();
    let delim = a.delimiter.unwrap_or_else(|| {
        if a.file.as_ref().is_some_and(|f| f.extension().is_some_and(|e| e == "tsv")) {
            '\t'
        } else {
            guess_delimiter(&text)
        }
    });
    let mut rows = parse_csv(&text, delim);
    let header: Vec<String> = if a.no_header {
        (1..=rows.iter().map(Vec::len).max().unwrap_or(0)).map(|i| format!("column{i}")).collect()
    } else if rows.is_empty() {
        Vec::new()
    } else {
        rows.remove(0)
    };
    let column = |name: &str| -> Result<usize> {
        if let Ok(n) = name.parse::<usize>() {
            if n >= 1 && n <= header.len() {
                return Ok(n - 1);
            }
        }
        header.iter().position(|h| h.eq_ignore_ascii_case(name.trim())).with_context(|| format!("no column {name}: {}", header.join(", ")))
    };
    if a.columns {
        header.iter().enumerate().for_each(|(i, h)| println!("{:>3}  {h}", i + 1));
        return Ok(());
    }
    for f in &a.filter {
        let (col, val, contains) = if let Some((c, v)) = f.split_once('~') {
            (c, v, true)
        } else if let Some((c, v)) = f.split_once('=') {
            (c, v, false)
        } else {
            bail!("--filter takes column=value or column~text");
        };
        let i = column(col)?;
        rows.retain(|r| {
            let cell = r.get(i).map(String::as_str).unwrap_or("");
            if contains {
                cell.to_lowercase().contains(&val.to_lowercase())
            } else {
                cell == val
            }
        });
    }
    if let Some(s) = &a.sort {
        let i = column(s)?;
        rows.sort_by(|x, y| {
            let (p, q) = (x.get(i).map(String::as_str).unwrap_or(""), y.get(i).map(String::as_str).unwrap_or(""));
            match (p.trim().parse::<f64>(), q.trim().parse::<f64>()) {
                (Ok(m), Ok(n)) => m.partial_cmp(&n).unwrap_or(std::cmp::Ordering::Equal),
                _ => p.cmp(q),
            }
        });
        if a.desc {
            rows.reverse();
        }
    }
    let selected: Vec<usize> = match &a.select {
        Some(s) => s.split(',').map(|c| column(c.trim())).collect::<Result<_>>()?,
        None => (0..header.len()).collect(),
    };
    if let Some(n) = a.limit {
        rows.truncate(n);
    }
    if a.stats {
        println!("{} rows", rows.len());
        for &i in &selected {
            let nums: Vec<f64> = rows.iter().filter_map(|r| r.get(i)?.trim().parse::<f64>().ok()).collect();
            let filled = rows.iter().filter(|r| r.get(i).is_some_and(|c| !c.trim().is_empty())).count();
            if nums.is_empty() {
                let unique: std::collections::HashSet<&str> = rows.iter().filter_map(|r| r.get(i).map(String::as_str)).collect();
                println!("{:<20} text    {filled} filled, {} distinct", header[i], unique.len());
            } else {
                let sum: f64 = nums.iter().sum();
                let min = nums.iter().cloned().fold(f64::INFINITY, f64::min);
                let max = nums.iter().cloned().fold(f64::NEG_INFINITY, f64::max);
                println!("{:<20} number  {} values, sum {sum}, min {min}, max {max}, average {:.4}", header[i], nums.len(), sum / nums.len() as f64);
            }
        }
        return Ok(());
    }
    if a.json {
        let arr: Vec<Value> = rows
            .iter()
            .map(|r| {
                let mut m = Map::new();
                for &i in &selected {
                    m.insert(header[i].clone(), Value::String(r.get(i).cloned().unwrap_or_default()));
                }
                Value::Object(m)
            })
            .collect();
        println!("{}", serde_json::to_string_pretty(&arr)?);
        return Ok(());
    }
    if a.csv {
        let line = |cells: Vec<&str>| cells.iter().map(|c| csv_field(c, delim)).collect::<Vec<_>>().join(&delim.to_string());
        println!("{}", line(selected.iter().map(|&i| header[i].as_str()).collect()));
        for r in &rows {
            println!("{}", line(selected.iter().map(|&i| r.get(i).map(String::as_str).unwrap_or("")).collect()));
        }
        return Ok(());
    }
    // A table sized to the content, at most 40 columns per cell.
    use unicode_width::UnicodeWidthStr;
    let cell = |s: &str| -> String { s.replace(['\n', '\r'], " ").chars().take(40).collect() };
    let widths: Vec<usize> = selected
        .iter()
        .map(|&i| rows.iter().map(|r| cell(r.get(i).map(String::as_str).unwrap_or("")).width()).chain([cell(&header[i]).width()]).max().unwrap_or(0))
        .collect();
    let pad = |s: String, w: usize| {
        let n = w.saturating_sub(s.width());
        s + &" ".repeat(n)
    };
    let render = |cells: Vec<String>| cells.into_iter().zip(&widths).map(|(c, w)| pad(c, *w)).collect::<Vec<_>>().join(" │ ");
    println!("{}", render(selected.iter().map(|&i| cell(&header[i])).collect()));
    println!("{}", widths.iter().map(|w| "─".repeat(*w)).collect::<Vec<_>>().join("─┼─"));
    for r in &rows {
        println!("{}", render(selected.iter().map(|&i| cell(r.get(i).map(String::as_str).unwrap_or(""))).collect()));
    }
    Ok(())
}

// ------------------------------------------------------------------ lines and case

pub fn lines(a: &LinesArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&None, a.file.as_deref())?).into_owned();
    let mut v: Vec<String> = text.lines().map(|l| if a.trim { l.trim().to_string() } else { l.to_string() }).collect();
    if a.remove_empty {
        v.retain(|l| !l.trim().is_empty());
    }
    if a.sort {
        if a.numeric {
            let key = |s: &str| s.trim().split(|c: char| !(c.is_ascii_digit() || c == '.' || c == '-')).next().and_then(|n| n.parse::<f64>().ok()).unwrap_or(f64::MAX);
            v.sort_by(|x, y| key(x).partial_cmp(&key(y)).unwrap_or(std::cmp::Ordering::Equal));
        } else if a.ignore_case {
            v.sort_by_key(|s| s.to_lowercase());
        } else {
            v.sort();
        }
    }
    if a.unique {
        let mut seen = std::collections::HashSet::new();
        v.retain(|l| seen.insert(if a.ignore_case { l.to_lowercase() } else { l.clone() }));
    }
    if a.reverse {
        v.reverse();
    }
    if a.number {
        let w = v.len().to_string().len();
        v = v.into_iter().enumerate().map(|(i, l)| format!("{:>w$}  {l}", i + 1)).collect();
    }
    let out = v.join("\n") + "\n";
    if a.in_place {
        std::fs::write(a.file.as_ref().context("--in-place needs a file")?, out)?;
    } else {
        print!("{out}");
    }
    Ok(())
}

pub fn words(text: &str) -> Vec<String> {
    // Splits camelCase, snake_case, kebab-case and spaces into lowercase words.
    let mut out = Vec::new();
    let mut cur = String::new();
    let chars: Vec<char> = text.chars().collect();
    for (i, &c) in chars.iter().enumerate() {
        if !c.is_alphanumeric() {
            if !cur.is_empty() {
                out.push(std::mem::take(&mut cur));
            }
            continue;
        }
        let boundary = c.is_uppercase()
            && !cur.is_empty()
            && (chars[i - 1].is_lowercase() || chars.get(i + 1).is_some_and(|n| n.is_lowercase()) && chars[i - 1].is_uppercase());
        if boundary {
            out.push(std::mem::take(&mut cur));
        }
        cur.extend(c.to_lowercase());
    }
    if !cur.is_empty() {
        out.push(cur);
    }
    out
}

pub fn convert_case(style: CaseStyle, text: &str) -> String {
    let cap = |w: &str| {
        let mut c = w.chars();
        c.next().map(|f| f.to_uppercase().collect::<String>() + c.as_str()).unwrap_or_default()
    };
    match style {
        CaseStyle::Upper => text.to_uppercase(),
        CaseStyle::Lower => text.to_lowercase(),
        CaseStyle::Swap => text.chars().map(|c| if c.is_uppercase() { c.to_lowercase().collect::<String>() } else { c.to_uppercase().collect() }).collect(),
        CaseStyle::Title => text.split(' ').map(|w| cap(&w.to_lowercase())).collect::<Vec<_>>().join(" "),
        CaseStyle::Snake => words(text).join("_"),
        CaseStyle::Kebab => words(text).join("-"),
        CaseStyle::Constant => words(text).join("_").to_uppercase(),
        CaseStyle::Pascal => words(text).iter().map(|w| cap(w)).collect(),
        CaseStyle::Camel => {
            let w = words(text);
            w.iter().enumerate().map(|(i, x)| if i == 0 { x.clone() } else { cap(x) }).collect()
        }
    }
}

pub fn case(a: &CaseArgs) -> Result<()> {
    let text = String::from_utf8_lossy(&input(&a.text, None)?).into_owned();
    for line in text.lines() {
        println!("{}", convert_case(a.style, line));
    }
    Ok(())
}

pub fn eol(a: &EolArgs) -> Result<()> {
    if a.files.is_empty() {
        bail!("give one or more files");
    }
    for f in &a.files {
        let data = std::fs::read(f)?;
        let crlf = data.windows(2).filter(|w| w == b"\r\n").count();
        let lf = data.iter().filter(|&&b| b == b'\n').count() - crlf;
        match a.to.as_deref() {
            None => println!(
                "{}: {}",
                f.display(),
                match (crlf, lf) {
                    (0, 0) => "no line endings".to_string(),
                    (0, _) => "LF".into(),
                    (_, 0) => "CRLF".into(),
                    (c, l) => format!("mixed ({c} CRLF, {l} LF)"),
                }
            ),
            Some(to) => {
                let text = String::from_utf8_lossy(&data).replace("\r\n", "\n");
                let out = match to.to_ascii_lowercase().as_str() {
                    "lf" => text,
                    "crlf" => text.replace('\n', "\r\n"),
                    other => bail!("--to takes lf or crlf, not {other}"),
                };
                std::fs::write(f, out)?;
                println!("{}: {}", f.display(), to.to_uppercase());
            }
        }
    }
    Ok(())
}

pub fn trim(a: &TrimArgs) -> Result<()> {
    let mut changed = 0;
    for f in &a.files {
        let text = std::fs::read_to_string(f).with_context(|| format!("{} is not UTF-8 text", f.display()))?;
        let crlf = text.contains("\r\n");
        let nl = if crlf { "\r\n" } else { "\n" };
        let mut out = text.lines().map(str::trim_end).collect::<Vec<_>>().join(nl);
        if a.final_newline {
            out = out.trim_end().to_string() + nl;
        } else if text.ends_with('\n') {
            out.push_str(nl);
        }
        if out != text {
            changed += 1;
            if a.check {
                println!("{}: needs trimming", f.display());
            } else {
                std::fs::write(f, out)?;
                println!("{}: trimmed", f.display());
            }
        }
    }
    if a.check && changed > 0 {
        bail!("{changed} file(s) have trailing whitespace");
    }
    Ok(())
}

pub fn indent(a: &IndentArgs) -> Result<()> {
    let text = std::fs::read_to_string(&a.file)?;
    let tw = a.tab_width.max(1);
    let out: Vec<String> = text
        .lines()
        .map(|l| {
            let lead: String = l.chars().take_while(|c| *c == ' ' || *c == '\t').collect();
            let width: usize = lead.chars().map(|c| if c == '\t' { tw } else { 1 }).sum();
            let rest = &l[lead.len()..];
            let new_lead = if a.tabs {
                "\t".repeat(width / tw) + &" ".repeat(width % tw)
            } else {
                let n = a.spaces.unwrap_or(tw);
                " ".repeat(width / tw * n + width % tw)
            };
            new_lead + rest
        })
        .collect();
    let mut joined = out.join("\n");
    if text.ends_with('\n') {
        joined.push('\n');
    }
    if a.in_place {
        std::fs::write(&a.file, joined)?;
    } else {
        print!("{joined}");
    }
    Ok(())
}

// ------------------------------------------------------------------ counts and stats

pub struct Counts {
    pub lines: usize,
    pub words: usize,
    pub chars: usize,
    pub bytes: usize,
}

pub fn count(data: &[u8]) -> Counts {
    let text = String::from_utf8_lossy(data);
    Counts { lines: data.iter().filter(|&&b| b == b'\n').count(), words: text.split_whitespace().count(), chars: text.chars().count(), bytes: data.len() }
}

pub fn wc(a: &WcArgs) -> Result<()> {
    let all = !(a.lines || a.words || a.chars || a.bytes);
    let files: Vec<std::path::PathBuf> = if a.files.is_empty() { vec!["-".into()] } else { a.files.clone() };
    let mut total = Counts { lines: 0, words: 0, chars: 0, bytes: 0 };
    for f in &files {
        let c = count(&super::bytes::read(f)?);
        let mut parts = Vec::new();
        if all || a.lines {
            parts.push(format!("{:>8}", c.lines));
        }
        if all || a.words {
            parts.push(format!("{:>8}", c.words));
        }
        if all || a.chars {
            parts.push(format!("{:>8}", c.chars));
        }
        if all || a.bytes {
            parts.push(format!("{:>8}", c.bytes));
        }
        println!("{} {}", parts.join(""), f.display());
        total.lines += c.lines;
        total.words += c.words;
        total.chars += c.chars;
        total.bytes += c.bytes;
    }
    if files.len() > 1 {
        println!("{:>8}{:>8}{:>8}{:>8} total", total.lines, total.words, total.chars, total.bytes);
    }
    Ok(())
}

pub fn looks_binary(data: &[u8]) -> bool {
    data[..data.len().min(8192)].contains(&0)
}

pub fn stat(a: &StatArgs) -> Result<()> {
    let mut arr = Vec::new();
    for f in &a.files {
        let meta = std::fs::metadata(f).with_context(|| format!("{}", f.display()))?;
        let mut v = serde_json::json!({ "path": f.display().to_string(), "bytes": meta.len(), "folder": meta.is_dir() });
        if meta.is_file() {
            let data = std::fs::read(f)?;
            let binary = looks_binary(&data);
            v["binary"] = binary.into();
            if !binary {
                let c = count(&data);
                let crlf = data.windows(2).filter(|w| w == b"\r\n").count();
                v["lines"] = c.lines.into();
                v["words"] = c.words.into();
                v["characters"] = c.chars.into();
                v["encoding"] = (if data.starts_with(&[0xef, 0xbb, 0xbf]) {
                    "UTF-8 with BOM"
                } else if std::str::from_utf8(&data).is_ok() {
                    "UTF-8"
                } else {
                    "not UTF-8 (legacy encoding)"
                })
                .into();
                v["lineEndings"] = (if crlf == 0 { "LF" } else if crlf == c.lines { "CRLF" } else { "mixed" }).into();
                v["language"] = crate::highlight::language_name(f).into();
                v["longestLine"] = String::from_utf8_lossy(&data).lines().map(|l| l.chars().count()).max().unwrap_or(0).into();
            } else if let Ok(info) = super::bytes::inspect_bytes(&data) {
                v["format"] = format!("{} {} {}", info.format, info.arch, info.kind).into();
            }
        }
        if let Ok(m) = meta.modified() {
            if let Ok(d) = m.duration_since(std::time::UNIX_EPOCH) {
                v["modified"] = super::misc::iso_time(d.as_secs() as i64, 0).into();
            }
        }
        arr.push(v);
    }
    if a.json {
        println!("{}", serde_json::to_string_pretty(&arr)?);
    } else {
        for v in arr {
            for (k, val) in v.as_object().unwrap() {
                println!("{k:<12} {}", crate::config::show_value(val));
            }
            println!();
        }
    }
    Ok(())
}

const LOREM: &str = "lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore magna aliqua ut enim ad minim veniam quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla pariatur excepteur sint occaecat cupidatat non proident sunt in culpa qui officia deserunt mollit anim id est laborum";

pub fn lorem(a: &LoremArgs) -> Result<()> {
    let words: Vec<&str> = LOREM.split(' ').collect();
    let take = |n: usize, start: usize| (0..n).map(|i| words[(start + i) % words.len()]).collect::<Vec<_>>();
    let sentence = |i: usize| {
        let mut s = take(8 + (i * 7) % 9, i * 11).join(" ");
        s[..1].make_ascii_uppercase();
        s + "."
    };
    if let Some(n) = a.words {
        println!("{}", take(n, 0).join(" "));
    } else if let Some(n) = a.sentences {
        println!("{}", (0..n).map(sentence).collect::<Vec<_>>().join(" "));
    } else {
        let p = a.paragraphs.unwrap_or(1);
        let paras: Vec<String> = (0..p).map(|i| (0..5).map(|j| sentence(i * 5 + j)).collect::<Vec<_>>().join(" ")).collect();
        println!("{}", paras.join("\n\n"));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn codecs() {
        assert_eq!(url_encode("a b/c", false), "a%20b%2Fc");
        assert_eq!(url_decode("a%20b+c%2F").unwrap(), "a b c/");
        assert_eq!(url_decode("100%").unwrap(), "100%");
        assert_eq!(html_decode("&lt;a&gt; &amp; &#65;&#x42; &bogus;"), "<a> & AB &bogus;");
        assert_eq!(html_encode("<\"&'>"), "&lt;&quot;&amp;&#39;&gt;");
    }

    #[test]
    fn json_paths() {
        let v: Value = serde_json::from_str(r#"{"items":[{"name":"x"}],"a b":1}"#).unwrap();
        assert_eq!(json_path(&v, "$.items[0].name").unwrap(), "x");
        assert_eq!(json_path(&v, "items.0.name").unwrap(), "x");
        assert_eq!(json_path(&v, "/items/0/name").unwrap(), "x");
        assert_eq!(json_path(&v, "$[\"a b\"]").unwrap(), 1);
        assert!(json_path(&v, "$.nope").is_none());
    }

    #[test]
    fn csv_parsing() {
        let rows = parse_csv("a,b\r\n\"x,1\",\"he said \"\"hi\"\"\"\n\"multi\nline\",2", ',');
        assert_eq!(rows.len(), 3);
        assert_eq!(rows[1][0], "x,1");
        assert_eq!(rows[1][1], "he said \"hi\"");
        assert_eq!(rows[2][0], "multi\nline");
        assert_eq!(guess_delimiter("a\tb\tc\n"), '\t');
    }

    #[test]
    fn cases() {
        assert_eq!(convert_case(CaseStyle::Snake, "parseHTTPResponse code"), "parse_http_response_code");
        assert_eq!(convert_case(CaseStyle::Camel, "hello_world-again"), "helloWorldAgain");
        assert_eq!(convert_case(CaseStyle::Pascal, "hello world"), "HelloWorld");
        assert_eq!(convert_case(CaseStyle::Constant, "maxSize"), "MAX_SIZE");
        assert_eq!(convert_case(CaseStyle::Kebab, "XMLHttpRequest"), "xml-http-request");
    }
}
