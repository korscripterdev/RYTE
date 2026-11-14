//! `ryte settings …`: the same settings.json the desktop app uses.

use crate::cli::SettingsCmd;
use crate::config::{self, show_value};
use anyhow::{bail, Context, Result};
use serde_json::Value;

fn known(key: &str) -> Result<&'static config::Definition> {
    config::definition(key).with_context(|| {
        let close: Vec<&str> = config::schema().iter().filter(|d| d.key.contains(key) || key.contains(&d.key)).take(5).map(|d| d.key.as_str()).collect();
        if close.is_empty() {
            format!("unknown setting {key} (try `ryte settings search`)")
        } else {
            format!("unknown setting {key}; did you mean {}?", close.join(", "))
        }
    })
}

/// Returns true when the caller should open settings.json in the editor.
pub fn run(cmd: &SettingsCmd) -> Result<bool> {
    let s = config::Settings::load();
    match cmd {
        SettingsCmd::Get { key, json, default } => {
            let d = known(key)?;
            let v = if *default { d.default.clone() } else { s.get(key) };
            println!("{}", if *json { v.to_string() } else { show_value(&v) });
        }
        SettingsCmd::Set { key, value, json } => {
            known(key)?;
            let v = if *json { serde_json::from_str(value).context("not valid JSON")? } else { config::parse_value(key, value)? };
            let mut user = config::load_user()?;
            user.insert(key.clone(), v.clone());
            config::save_user(&user)?;
            println!("{key} = {}", show_value(&v));
        }
        SettingsCmd::Unset { key } => {
            let mut user = config::load_user()?;
            if user.remove(key).is_none() {
                println!("{key} already has its default");
            } else {
                config::save_user(&user)?;
                println!("{key} back to {}", show_value(&s.get(key)).trim());
                let _ = known(key);
            }
        }
        SettingsCmd::List { modified, category, json, keys } => {
            let defs = config::schema().iter().filter(|d| !*modified || s.user.contains_key(&d.key)).filter(|d| {
                category.as_ref().is_none_or(|c| d.category.to_lowercase().contains(&c.to_lowercase()))
            });
            if *json {
                let m: serde_json::Map<String, Value> = defs.map(|d| (d.key.clone(), s.get(&d.key))).collect();
                println!("{}", serde_json::to_string_pretty(&Value::Object(m))?);
            } else if *keys {
                defs.for_each(|d| println!("{}", d.key));
            } else {
                let mut last = String::new();
                for d in defs {
                    if d.category != last {
                        println!("\n[{}]", d.category);
                        last = d.category.clone();
                    }
                    let mark = if s.user.contains_key(&d.key) { "*" } else { " " };
                    println!("{mark} {:<48} {}", d.key, show_value(&s.get(&d.key)));
                }
            }
        }
        SettingsCmd::Search { text, json } => {
            let t = text.to_lowercase();
            let hits: Vec<_> = config::schema()
                .iter()
                .filter(|d| [&d.key, &d.title, &d.description, &d.category].iter().any(|f| f.to_lowercase().contains(&t)))
                .collect();
            if *json {
                let v: Vec<_> = hits.iter().map(|d| serde_json::json!({"key": d.key, "title": d.title, "value": s.get(&d.key)})).collect();
                println!("{}", serde_json::to_string_pretty(&v)?);
            } else {
                for d in hits {
                    println!("{:<48} {}  —  {}", d.key, show_value(&s.get(&d.key)), d.title);
                }
            }
        }
        SettingsCmd::Describe { key } => {
            let d = known(key)?;
            println!("{}  ({})", d.title, d.key);
            println!("{}", d.description);
            println!("category  {}", d.category);
            println!("type      {}", d.kind);
            println!("default   {}", show_value(&d.default));
            println!("value     {}{}", show_value(&s.get(key)), if s.user.contains_key(key) { "  (changed)" } else { "" });
            if !d.options.is_empty() {
                println!("options   {}", d.options.join(", "));
            }
        }
        SettingsCmd::Categories => {
            let mut seen = Vec::new();
            for d in config::schema() {
                if !seen.contains(&d.category) {
                    seen.push(d.category.clone());
                }
            }
            for c in seen {
                let n = config::schema().iter().filter(|d| d.category == c).count();
                println!("{c} ({n})");
            }
        }
        SettingsCmd::Reset { yes } => {
            if !*yes {
                eprint!("Remove all {} of your settings? [y/N] ", s.user.len());
                let mut answer = String::new();
                std::io::stdin().read_line(&mut answer)?;
                if !answer.trim().eq_ignore_ascii_case("y") {
                    println!("kept");
                    return Ok(false);
                }
            }
            let path = config::settings_path();
            if path.exists() {
                std::fs::copy(&path, path.with_extension("json.bak"))?;
            }
            config::save_user(&serde_json::Map::new())?;
            println!("settings reset (backup: {})", path.with_extension("json.bak").display());
        }
        SettingsCmd::Path => println!("{}", config::settings_path().display()),
        SettingsCmd::Edit => return Ok(true),
        SettingsCmd::Validate => {
            let user = config::load_user()?;
            let mut problems = 0;
            for (k, v) in &user {
                if k.starts_with('[') {
                    continue; // per-language block
                }
                match config::definition(k) {
                    None => {
                        problems += 1;
                        println!("unknown   {k}");
                    }
                    Some(d) => {
                        let fits = match d.kind.as_str() {
                            "bool" => v.is_boolean(),
                            "int" => v.is_i64() || v.is_u64(),
                            "double" => v.is_number(),
                            "list" => v.is_array(),
                            "enum" => v.as_str().is_some_and(|x| d.options.is_empty() || d.options.iter().any(|o| o == x)),
                            "json" => true,
                            _ => v.is_string(),
                        };
                        if !fits {
                            problems += 1;
                            println!("wrong     {k}: {} is not a {}", v, d.kind);
                        }
                    }
                }
            }
            if problems > 0 {
                bail!("{problems} problem(s) in {}", config::settings_path().display());
            }
            println!("{} settings, all valid", user.len());
        }
        SettingsCmd::Export { file } => {
            std::fs::write(file, serde_json::to_string_pretty(&Value::Object(config::load_user()?))? + "\n")?;
            println!("wrote {}", file.display());
        }
        SettingsCmd::Import { file, merge } => {
            let text = std::fs::read_to_string(file)?;
            let Value::Object(incoming) = serde_json::from_str(&config::strip_jsonc(&text))? else {
                bail!("{} must hold a JSON object", file.display());
            };
            let mut user = if *merge { config::load_user()? } else { serde_json::Map::new() };
            let n = incoming.len();
            user.extend(incoming);
            config::save_user(&user)?;
            println!("imported {n} settings");
        }
    }
    Ok(false)
}
