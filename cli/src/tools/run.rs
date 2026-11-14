//! Running code and tasks, the desktop app, completions, doctor and PATH setup.

use crate::cli::{Cli, CompletionsArgs, NewArgs, RunArgs, TasksArgs};
use anyhow::{bail, Context, Result};
use std::path::{Path, PathBuf};
use std::process::Command;

pub struct Task {
    pub name: String,
    pub source: &'static str,
    pub command: String,
}

/// npm scripts, make targets, cargo, just recipes, go — what the project offers to run.
pub fn tasks(root: &Path) -> Vec<Task> {
    let mut out = Vec::new();
    if let Ok(text) = std::fs::read_to_string(root.join("package.json")) {
        if let Ok(v) = serde_json::from_str::<serde_json::Value>(&text) {
            let runner = if root.join("pnpm-lock.yaml").exists() {
                "pnpm"
            } else if root.join("yarn.lock").exists() {
                "yarn"
            } else if root.join("bun.lockb").exists() || root.join("bun.lock").exists() {
                "bun"
            } else {
                "npm"
            };
            for (k, _) in v["scripts"].as_object().into_iter().flatten() {
                out.push(Task { name: k.clone(), source: "npm", command: format!("{runner} run {k}") });
            }
        }
    }
    for makefile in ["Makefile", "makefile", "GNUmakefile"] {
        if let Ok(text) = std::fs::read_to_string(root.join(makefile)) {
            for line in text.lines() {
                if let Some((target, _)) = line.split_once(':') {
                    let t = target.trim();
                    if !t.is_empty() && !line.starts_with(['\t', ' ', '.', '#']) && !t.contains(['$', '%', '=', ' ']) && !line.contains(":=") {
                        out.push(Task { name: t.into(), source: "make", command: format!("make {t}") });
                    }
                }
            }
            break;
        }
    }
    if root.join("Cargo.toml").exists() {
        for t in ["build", "run", "test", "check", "clippy", "fmt"] {
            out.push(Task { name: t.into(), source: "cargo", command: format!("cargo {t}") });
        }
    }
    if let Ok(text) = std::fs::read_to_string(root.join("justfile")).or_else(|_| std::fs::read_to_string(root.join("Justfile"))) {
        for line in text.lines() {
            if let Some((name, _)) = line.split_once(':') {
                let n = name.split_whitespace().next().unwrap_or("");
                if !n.is_empty() && !line.starts_with([' ', '\t', '#']) && n.chars().all(|c| c.is_alphanumeric() || c == '-' || c == '_') && !line.contains(":=") {
                    out.push(Task { name: n.into(), source: "just", command: format!("just {n}") });
                }
            }
        }
    }
    if root.join("go.mod").exists() {
        for t in ["build", "run .", "test ./..."] {
            out.push(Task { name: t.into(), source: "go", command: format!("go {t}") });
        }
    }
    if root.join("CMakeLists.txt").exists() {
        out.push(Task { name: "configure".into(), source: "cmake", command: "cmake -S . -B build".into() });
        out.push(Task { name: "build".into(), source: "cmake", command: "cmake --build build".into() });
    }
    out
}

/// The command that runs a file, chosen by its extension, or the project when no file is given.
pub fn run_command(file: Option<&Path>, root: &Path) -> Option<String> {
    let q = |p: &Path| {
        let s = p.display().to_string();
        if s.contains(' ') {
            format!("\"{s}\"")
        } else {
            s
        }
    };
    if let Some(f) = file {
        let ext = f.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
        let stem = f.file_stem().and_then(|s| s.to_str()).unwrap_or("a");
        let py = if cfg!(windows) { "python" } else { "python3" };
        return Some(match ext.as_str() {
            "py" => format!("{py} {}", q(f)),
            "js" | "mjs" | "cjs" => format!("node {}", q(f)),
            "ts" => format!("npx tsx {}", q(f)),
            "rb" => format!("ruby {}", q(f)),
            "go" => format!("go run {}", q(f)),
            "rs" => {
                if root.join("Cargo.toml").exists() {
                    "cargo run".into()
                } else {
                    format!("rustc {} -o {stem} && ./{stem}", q(f))
                }
            }
            "c" => format!("cc {} -o {stem} && ./{stem}", q(f)),
            "cpp" | "cc" | "cxx" => format!("c++ -std=c++20 {} -o {stem} && ./{stem}", q(f)),
            "java" => format!("java {}", q(f)),
            "sh" | "bash" => format!("bash {}", q(f)),
            "zsh" => format!("zsh {}", q(f)),
            "ps1" => format!("pwsh -File {}", q(f)),
            "php" => format!("php {}", q(f)),
            "lua" => format!("lua {}", q(f)),
            "pl" => format!("perl {}", q(f)),
            "swift" => format!("swift {}", q(f)),
            "kt" | "kts" => format!("kotlinc -script {}", q(f)),
            "dart" => format!("dart run {}", q(f)),
            "r" => format!("Rscript {}", q(f)),
            "jl" => format!("julia {}", q(f)),
            "cs" => "dotnet run".into(),
            "html" | "htm" => return None,
            _ => return None,
        });
    }
    if root.join("Cargo.toml").exists() {
        Some("cargo run".into())
    } else if root.join("package.json").exists() {
        let t = tasks(root);
        t.iter().find(|t| t.name == "dev" || t.name == "start").map(|t| t.command.clone()).or(Some("npm start".into()))
    } else if root.join("go.mod").exists() {
        Some("go run .".into())
    } else if root.join("main.py").exists() {
        Some(format!("{} main.py", if cfg!(windows) { "python" } else { "python3" }))
    } else if root.join("Makefile").exists() {
        Some("make".into())
    } else {
        None
    }
}

pub fn shell_command(command: &str) -> Command {
    if cfg!(windows) {
        let mut c = Command::new("cmd");
        c.args(["/C", command]);
        c
    } else {
        let mut c = Command::new(std::env::var("SHELL").unwrap_or_else(|_| "/bin/sh".into()));
        c.args(["-c", command]);
        c
    }
}

fn exit_with(status: std::process::ExitStatus) -> Result<()> {
    if status.success() {
        Ok(())
    } else {
        std::process::exit(status.code().unwrap_or(1));
    }
}

pub fn run(a: &RunArgs) -> Result<()> {
    let root = std::env::current_dir()?;
    let mut cmd = run_command(a.file.as_deref(), &root).context("do not know how to run this; give a file or use `ryte tasks`")?;
    if !a.args.is_empty() {
        cmd.push(' ');
        cmd.push_str(&a.args.join(" "));
    }
    if a.dry_run {
        println!("{cmd}");
        return Ok(());
    }
    eprintln!("> {cmd}");
    exit_with(shell_command(&cmd).status()?)
}

pub fn tasks_cmd(a: &TasksArgs) -> Result<()> {
    let root = std::env::current_dir()?;
    let list = tasks(&root);
    if let Some(name) = &a.name {
        let t = list.iter().find(|t| &t.name == name || format!("{}:{}", t.source, t.name) == *name).with_context(|| format!("no task {name}"))?;
        eprintln!("> {}", t.command);
        return exit_with(shell_command(&t.command).status()?);
    }
    if a.json {
        let v: Vec<_> = list.iter().map(|t| serde_json::json!({"name": t.name, "source": t.source, "command": t.command})).collect();
        println!("{}", serde_json::to_string_pretty(&v)?);
    } else if list.is_empty() {
        println!("no tasks found (package.json, Makefile, Cargo.toml, justfile, go.mod, CMakeLists.txt)");
    } else {
        for t in list {
            println!("{:<6} {:<24} {}", t.source, t.name, t.command);
        }
    }
    Ok(())
}

pub fn template(path: &Path) -> &'static str {
    match path.extension().and_then(|e| e.to_str()).unwrap_or("") {
        "html" | "htm" => "<!doctype html>\n<html lang=\"en\">\n<head>\n\t<meta charset=\"utf-8\">\n\t<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n\t<title></title>\n</head>\n<body>\n\n</body>\n</html>\n",
        "py" => "def main():\n    pass\n\n\nif __name__ == \"__main__\":\n    main()\n",
        "rs" => "fn main() {\n}\n",
        "c" => "#include <stdio.h>\n\nint main(void)\n{\n\treturn 0;\n}\n",
        "cpp" | "cc" => "#include <iostream>\n\nint main()\n{\n\treturn 0;\n}\n",
        "go" => "package main\n\nfunc main() {\n}\n",
        "sh" => "#!/usr/bin/env bash\nset -euo pipefail\n\n",
        "json" => "{\n}\n",
        "md" => "# Title\n\n",
        _ => "",
    }
}

pub fn new_file(a: &NewArgs) -> Result<bool> {
    if a.file.exists() && !a.force {
        bail!("{} exists (use --force to overwrite)", a.file.display());
    }
    if let Some(dir) = a.file.parent().filter(|d| !d.as_os_str().is_empty()) {
        std::fs::create_dir_all(dir)?;
    }
    std::fs::write(&a.file, template(&a.file))?;
    #[cfg(unix)]
    if a.file.extension().is_some_and(|e| e == "sh") {
        use std::os::unix::fs::PermissionsExt;
        std::fs::set_permissions(&a.file, std::fs::Permissions::from_mode(0o755))?;
    }
    println!("created {}", a.file.display());
    Ok(!a.no_open)
}

/// The desktop app: next to this binary when installed together, else the usual install places.
pub fn gui_path() -> Option<PathBuf> {
    if let Some(p) = std::env::var_os("RYTE_GUI") {
        return Some(PathBuf::from(p));
    }
    let exe = std::env::current_exe().ok()?.canonicalize().ok()?;
    let dir = exe.parent()?;
    let mut candidates: Vec<PathBuf> = Vec::new();
    if cfg!(target_os = "macos") {
        candidates.push(dir.join("../MacOS/RYTE")); // RYTE.app/Contents/Helpers/ryte
        candidates.push(dir.join("RYTE.app/Contents/MacOS/RYTE")); // build folder
        candidates.push(PathBuf::from("/Applications/RYTE.app/Contents/MacOS/RYTE"));
        if let Some(home) = dirs::home_dir() {
            candidates.push(home.join("Applications/RYTE.app/Contents/MacOS/RYTE"));
        }
    } else if cfg!(windows) {
        candidates.push(dir.join("../RYTE.exe")); // <install>\bin\ryte.exe
        candidates.push(dir.join("RYTE.exe"));
        if let Some(local) = dirs::data_local_dir() {
            candidates.push(local.join("Programs/RYTE/RYTE.exe"));
        }
        candidates.push(PathBuf::from(r"C:\Program Files\RYTE\RYTE.exe"));
    } else {
        candidates.push(dir.join("../RYTE")); // /opt/ryte/bin/ryte
        candidates.push(dir.join("RYTE"));
        candidates.push(PathBuf::from("/opt/ryte/RYTE"));
    }
    candidates.into_iter().find(|p| p.is_file()).and_then(|p| p.canonicalize().ok())
}

pub fn launch_gui(paths: &[String], new_window: bool, wait: bool) -> Result<()> {
    let gui = gui_path().context("the RYTE desktop app was not found; install it or set RYTE_GUI to its program")?;
    let mut cmd = Command::new(&gui);
    if new_window {
        cmd.arg("--new-window");
    }
    for p in paths {
        // Absolute paths: the app may already be running in another folder.
        let abs = std::fs::canonicalize(p.split(':').next().unwrap_or(p)).map(|a| a.display().to_string()).unwrap_or_else(|_| p.clone());
        cmd.arg(abs);
    }
    if wait {
        exit_with(cmd.status()?)
    } else {
        cmd.stdin(std::process::Stdio::null()).stdout(std::process::Stdio::null()).stderr(std::process::Stdio::null());
        cmd.spawn().with_context(|| format!("starting {}", gui.display()))?;
        Ok(())
    }
}

pub fn completions(a: &CompletionsArgs) -> Result<()> {
    use clap::CommandFactory;
    let mut cmd = Cli::command();
    clap_complete::generate(a.shell, &mut cmd, "ryte", &mut std::io::stdout());
    Ok(())
}

pub fn doctor() -> Result<()> {
    let ok = |b: bool| if b { "ok  " } else { "--  " };
    let has = |prog: &str, arg: &str| Command::new(prog).arg(arg).output().is_ok_and(|o| o.status.success());
    println!("{}ryte {} ({}, {})", ok(true), env!("CARGO_PKG_VERSION"), std::env::consts::OS, std::env::consts::ARCH);
    println!("{}24-bit color{}", ok(crate::theme::supports_truecolor()), if crate::theme::supports_truecolor() { "" } else { " (256 colors are used; set COLORTERM=truecolor if your terminal can)" });
    let size = crossterm::terminal::size().unwrap_or((0, 0));
    println!("{}terminal size {}×{}", ok(size.0 >= 80 && size.1 >= 20), size.0, size.1);
    println!("{}git", ok(has("git", "--version")));
    let clip = crate::clipboard::backend();
    println!("{}system clipboard: {}", ok(clip.is_some()), clip.unwrap_or("only inside ryte (and OSC 52 for copy)"));
    match gui_path() {
        Some(p) => println!("{}desktop app {}", ok(true), p.display()),
        None => println!("{}desktop app not found", ok(false)),
    }
    let settings = crate::config::settings_path();
    match crate::config::load_user() {
        Ok(m) => println!("{}settings {} ({} changed)", ok(true), settings.display(), m.len()),
        Err(e) => println!("{}settings: {e}", ok(false)),
    }
    let exe_dir = std::env::current_exe()?.parent().map(Path::to_path_buf).unwrap_or_default();
    let on_path = std::env::var_os("PATH").is_some_and(|p| std::env::split_paths(&p).any(|d| d.canonicalize().ok() == exe_dir.canonicalize().ok() || d.join(exe_name()).exists()));
    println!("{}ryte in PATH{}", ok(on_path), if on_path { "" } else { " (run `ryte --install-path`)" });
    Ok(())
}

fn exe_name() -> &'static str {
    if cfg!(windows) {
        "ryte.exe"
    } else {
        "ryte"
    }
}

const RC_MARK: &str = "# Added by ryte --install-path";

#[cfg(unix)]
fn shell_rc_files() -> Vec<PathBuf> {
    let home = dirs::home_dir().unwrap_or_default();
    let shell = std::env::var("SHELL").unwrap_or_default();
    let mut v = Vec::new();
    if shell.ends_with("zsh") || cfg!(target_os = "macos") {
        v.push(home.join(".zshrc"));
    }
    if shell.ends_with("bash") || !cfg!(target_os = "macos") {
        v.push(home.join(".bashrc"));
    }
    v.push(home.join(".profile"));
    v
}

/// Unix: a link in ~/.local/bin (added to the shell's PATH if missing). Windows: the user PATH.
pub fn install_path(remove: bool) -> Result<()> {
    let exe = std::env::current_exe()?.canonicalize()?;
    #[cfg(unix)]
    {
        let bin = dirs::home_dir().context("no home folder")?.join(".local/bin");
        let link = bin.join("ryte");
        if remove {
            if link.is_symlink() {
                std::fs::remove_file(&link)?;
            }
            for rc in shell_rc_files() {
                if let Ok(text) = std::fs::read_to_string(&rc) {
                    if text.contains(RC_MARK) {
                        let kept: Vec<&str> = text.lines().filter(|l| !l.contains(RC_MARK) && !l.contains("ryte-path-line")).collect();
                        std::fs::write(&rc, kept.join("\n") + "\n")?;
                    }
                }
            }
            println!("removed {}", link.display());
            return Ok(());
        }
        std::fs::create_dir_all(&bin)?;
        if link.is_symlink() || link.exists() {
            std::fs::remove_file(&link)?;
        }
        std::os::unix::fs::symlink(&exe, &link)?;
        println!("linked {} → {}", link.display(), exe.display());
        let in_path = std::env::var_os("PATH").is_some_and(|p| std::env::split_paths(&p).any(|d| d == bin));
        if !in_path {
            for rc in shell_rc_files().into_iter().take(1) {
                let mut text = std::fs::read_to_string(&rc).unwrap_or_default();
                if !text.contains(RC_MARK) {
                    text.push_str(&format!("\n{RC_MARK}\nexport PATH=\"$HOME/.local/bin:$PATH\" # ryte-path-line\n"));
                    std::fs::write(&rc, text)?;
                    println!("added ~/.local/bin to PATH in {}; open a new terminal", rc.display());
                }
            }
        }
        Ok(())
    }
    #[cfg(windows)]
    {
        let dir = exe.parent().context("no folder")?.display().to_string().trim_start_matches(r"\\?\").to_string();
        // [Environment]::SetEnvironmentVariable keeps long PATHs intact, unlike setx.
        let script = format!(
            "$p=[Environment]::GetEnvironmentVariable('Path','User'); $parts=@($p -split ';' | Where-Object {{ $_ -and $_ -ne '{dir}' }}); {} [Environment]::SetEnvironmentVariable('Path', ($parts -join ';'), 'User')",
            if remove { "" } else { "$parts += '{dir}';" }
        )
        .replace("{dir}", &dir);
        let status = Command::new("powershell").args(["-NoProfile", "-Command", &script]).status()?;
        if !status.success() {
            bail!("could not change the user PATH");
        }
        println!("{} {dir} {} the user PATH; open a new terminal", if remove { "removed" } else { "added" }, if remove { "from" } else { "to" });
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_tasks_and_runners() {
        let dir = std::env::temp_dir().join(format!("ryte-tasks-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("package.json"), r#"{"scripts":{"dev":"vite","test":"vitest"}}"#).unwrap();
        std::fs::write(dir.join("Makefile"), "all: build\n\nbuild:\n\tcc x.c\n.PHONY: all\nVAR := 1\n").unwrap();
        let t = tasks(&dir);
        let names: Vec<_> = t.iter().map(|t| format!("{}:{}", t.source, t.name)).collect();
        assert!(names.contains(&"npm:dev".to_string()));
        assert!(names.contains(&"make:build".to_string()));
        assert!(!names.iter().any(|n| n.contains("PHONY") || n.contains("VAR")));
        assert_eq!(run_command(None, &dir).unwrap(), "npm run dev");
        assert!(run_command(Some(Path::new("a.py")), &dir).unwrap().ends_with("a.py"));
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
