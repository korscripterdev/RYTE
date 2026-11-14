//! Settings shared with the RYTE GUI: the same settings.json (VS Code style, comments allowed)
//! and the same schema (resources/settings/schema.json) for defaults, types and descriptions.

use anyhow::{bail, Context, Result};
use serde_json::{Map, Value};
use std::path::PathBuf;
use std::sync::OnceLock;

const SCHEMA_JSON: &str = include_str!("../../resources/settings/schema.json");

#[derive(Clone, Debug)]
pub struct Definition {
    pub key: String,
    pub kind: String,
    pub default: Value,
    pub title: String,
    pub description: String,
    pub category: String,
    pub options: Vec<String>,
}

pub fn schema() -> &'static [Definition] {
    static DEFS: OnceLock<Vec<Definition>> = OnceLock::new();
    DEFS.get_or_init(|| {
        let root: Value = serde_json::from_str(SCHEMA_JSON).expect("embedded schema is valid JSON");
        let mut out = Vec::new();
        for cat in root["categories"].as_array().into_iter().flatten() {
            let category = cat["name"].as_str().unwrap_or_default().to_string();
            for s in cat["settings"].as_array().into_iter().flatten() {
                let options = s["options"]
                    .as_array()
                    .map(|o| {
                        o.iter()
                            .filter_map(|v| v.get("value").and_then(Value::as_str).or_else(|| v.as_str()).map(str::to_string))
                            .collect()
                    })
                    .unwrap_or_default();
                out.push(Definition {
                    key: s["key"].as_str().unwrap_or_default().to_string(),
                    kind: s["type"].as_str().unwrap_or_default().to_string(),
                    default: s["default"].clone(),
                    title: s["title"].as_str().unwrap_or_default().to_string(),
                    description: s["description"].as_str().unwrap_or_default().to_string(),
                    category: category.clone(),
                    options,
                });
            }
        }
        out
    })
}

pub fn definition(key: &str) -> Option<&'static Definition> {
    schema().iter().find(|d| d.key == key)
}

/// Where the GUI keeps its data (Qt's AppDataLocation for korscripterdev/RYTE).
pub fn data_dir() -> PathBuf {
    if let Some(dir) = std::env::var_os("RYTE_DATA_DIR") {
        return PathBuf::from(dir);
    }
    dirs::data_dir().unwrap_or_else(|| PathBuf::from(".")).join("korscripterdev").join("RYTE")
}

static OVERRIDE_PATH: OnceLock<PathBuf> = OnceLock::new();

pub fn set_settings_path(path: PathBuf) {
    let _ = OVERRIDE_PATH.set(path);
}

pub fn settings_path() -> PathBuf {
    OVERRIDE_PATH.get().cloned().unwrap_or_else(|| data_dir().join("settings.json"))
}

/// JSON with // and /* */ comments and trailing commas, as VS Code and RYTE write it.
pub fn strip_jsonc(text: &str) -> String {
    let b = text.as_bytes();
    let mut out = Vec::with_capacity(b.len());
    let mut i = 0;
    let mut in_string = false;
    while i < b.len() {
        let c = b[i];
        if in_string {
            out.push(c);
            if c == b'\\' && i + 1 < b.len() {
                out.push(b[i + 1]);
                i += 2;
                continue;
            }
            if c == b'"' {
                in_string = false;
            }
            i += 1;
            continue;
        }
        if c == b'"' {
            in_string = true;
            out.push(c);
            i += 1;
        } else if c == b'/' && b.get(i + 1) == Some(&b'/') {
            while i < b.len() && b[i] != b'\n' {
                i += 1;
            }
        } else if c == b'/' && b.get(i + 1) == Some(&b'*') {
            i += 2;
            while i + 1 < b.len() && !(b[i] == b'*' && b[i + 1] == b'/') {
                i += 1;
            }
            i += 2;
        } else if c == b',' {
            // Drop a comma that only has whitespace before the closing bracket.
            let mut j = i + 1;
            while j < b.len() && (b[j] as char).is_whitespace() {
                j += 1;
            }
            if j < b.len() && (b[j] == b'}' || b[j] == b']') {
                i += 1;
            } else {
                out.push(c);
                i += 1;
            }
        } else {
            out.push(c);
            i += 1;
        }
    }
    String::from_utf8(out).unwrap_or_default()
}

pub fn load_user() -> Result<Map<String, Value>> {
    let path = settings_path();
    let text = match std::fs::read_to_string(&path) {
        Ok(t) => t,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(Map::new()),
        Err(e) => return Err(e).with_context(|| format!("reading {}", path.display())),
    };
    let clean = strip_jsonc(&text);
    if clean.trim().is_empty() {
        return Ok(Map::new());
    }
    match serde_json::from_str::<Value>(&clean).with_context(|| format!("{} is not valid JSON", path.display()))? {
        Value::Object(m) => Ok(m),
        _ => bail!("{} must contain a JSON object", path.display()),
    }
}

pub fn save_user(map: &Map<String, Value>) -> Result<()> {
    let path = settings_path();
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let mut text = serde_json::to_string_pretty(&Value::Object(map.clone()))?;
    text.push('\n');
    // Write next to it and rename, so a crash never leaves half a settings file.
    let tmp = path.with_extension("json.tmp");
    std::fs::write(&tmp, text)?;
    std::fs::rename(&tmp, &path)?;
    Ok(())
}

/// Effective settings: schema defaults overlaid with the user's values.
#[derive(Clone, Default)]
pub struct Settings {
    pub user: Map<String, Value>,
}

impl Settings {
    pub fn load() -> Settings {
        Settings { user: load_user().unwrap_or_default() }
    }
    pub fn get(&self, key: &str) -> Value {
        if let Some(v) = self.user.get(key) {
            return v.clone();
        }
        definition(key).map(|d| d.default.clone()).unwrap_or(Value::Null)
    }
    pub fn bool(&self, key: &str) -> bool {
        self.get(key).as_bool().unwrap_or(false)
    }
    pub fn int(&self, key: &str) -> i64 {
        self.get(key).as_i64().unwrap_or(0)
    }
    pub fn string(&self, key: &str) -> String {
        match self.get(key) {
            Value::String(s) => s,
            Value::Null => String::new(),
            v => v.to_string(),
        }
    }
    pub fn list(&self, key: &str) -> Vec<String> {
        self.get(key).as_array().map(|a| a.iter().filter_map(|v| v.as_str().map(str::to_string)).collect()).unwrap_or_default()
    }
}

/// Turns text typed by a person into the setting's JSON type ("true", "4", "a, b" for lists).
pub fn parse_value(key: &str, text: &str) -> Result<Value> {
    let kind = definition(key).map(|d| d.kind.as_str()).unwrap_or("json");
    Ok(match kind {
        "bool" => match text.trim().to_ascii_lowercase().as_str() {
            "true" | "on" | "yes" | "1" => Value::Bool(true),
            "false" | "off" | "no" | "0" => Value::Bool(false),
            other => bail!("{key} takes true or false, not \"{other}\""),
        },
        "int" => Value::from(text.trim().parse::<i64>().with_context(|| format!("{key} takes a whole number"))?),
        "double" => Value::from(text.trim().parse::<f64>().with_context(|| format!("{key} takes a number"))?),
        "list" => {
            if text.trim_start().starts_with('[') {
                serde_json::from_str(text)?
            } else {
                Value::Array(text.split(',').map(str::trim).filter(|s| !s.is_empty()).map(|s| Value::String(s.into())).collect())
            }
        }
        "enum" => {
            let d = definition(key).unwrap();
            if !d.options.is_empty() && !d.options.iter().any(|o| o == text.trim()) {
                bail!("{key} takes one of: {}", d.options.join(", "));
            }
            Value::String(text.trim().into())
        }
        "json" => serde_json::from_str(text).unwrap_or_else(|_| Value::String(text.into())),
        _ => Value::String(text.into()),
    })
}

pub fn show_value(v: &Value) -> String {
    match v {
        Value::String(s) => s.clone(),
        Value::Array(a) if a.iter().all(Value::is_string) => {
            a.iter().filter_map(Value::as_str).collect::<Vec<_>>().join(", ")
        }
        other => other.to_string(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn jsonc() {
        let v: Value = serde_json::from_str(&strip_jsonc("{ // c\n \"a\": \"//x\", /* b */ \"b\": [1,2,],\n}")).unwrap();
        assert_eq!(v["a"], "//x");
        assert_eq!(v["b"].as_array().unwrap().len(), 2);
    }

    #[test]
    fn schema_loads() {
        assert!(schema().len() > 600);
        assert!(definition("editor.tabSize").is_some());
        assert_eq!(parse_value("editor.tabSize", "2").unwrap(), Value::from(2));
        assert!(parse_value("editor.tabSize", "x").is_err());
        assert_eq!(parse_value("files.exclude", "a, b").unwrap(), serde_json::json!(["a", "b"]));
    }
}
