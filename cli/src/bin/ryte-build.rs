//! The RYTE build menu: reads build-tools/build.yml, lets you change it by number, checks and
//! installs what the build needs (with your yes), then configures, builds, tests and packages.

#[path = "../i18n.rs"]
mod i18n;
#[path = "../i18n_table.rs"]
mod i18n_table;

use i18n::{tr, trf};
use std::io::{BufRead, Write};
use std::path::{Path, PathBuf};
use std::process::Command;

// ------------------------------------------------------------------ build.yml

/// The subset of YAML build.yml uses: two-level maps, scalars, inline lists, # comments.
mod yaml {
    use std::collections::BTreeMap;

    pub type Doc = BTreeMap<String, BTreeMap<String, String>>;

    fn strip_comment(s: &str) -> &str {
        let mut quote = None;
        for (i, c) in s.char_indices() {
            match (c, quote) {
                ('"' | '\'', None) => quote = Some(c),
                (q, Some(open)) if q == open => quote = None,
                ('#', None) if i == 0 || s[..i].ends_with(' ') => return &s[..i],
                _ => {}
            }
        }
        s
    }

    pub fn unquote(v: &str) -> String {
        let v = v.trim();
        if v.len() >= 2 && ((v.starts_with('"') && v.ends_with('"')) || (v.starts_with('\'') && v.ends_with('\''))) {
            v[1..v.len() - 1].to_string()
        } else {
            v.to_string()
        }
    }

    pub fn parse(text: &str) -> Doc {
        let mut doc = Doc::new();
        let mut section = String::new();
        for raw in text.lines() {
            let line = strip_comment(raw).trim_end();
            if line.trim().is_empty() {
                continue;
            }
            let indented = line.starts_with(' ') || line.starts_with('\t');
            let Some((k, v)) = line.trim().split_once(':') else { continue };
            if !indented {
                section = k.trim().to_string();
                doc.entry(section.clone()).or_default();
            } else if !section.is_empty() {
                doc.entry(section.clone()).or_default().insert(k.trim().to_string(), unquote(v));
            }
        }
        doc
    }

    /// Replaces one value in place, keeping the line's comment and the rest of the file.
    pub fn set(text: &str, section: &str, key: &str, value: &str) -> String {
        let shown = if value.is_empty() || value.contains(['#', ':']) || value.starts_with(' ') { format!("\"{value}\"") } else { value.to_string() };
        let mut out = Vec::new();
        let mut current = String::new();
        let mut done = false;
        let lines: Vec<&str> = text.lines().collect();
        for (i, raw) in lines.iter().enumerate() {
            let indented = raw.starts_with(' ') || raw.starts_with('\t');
            if !indented && raw.contains(':') && !raw.trim_start().starts_with('#') {
                // Leaving the section without finding the key: add it at the section's end.
                if !done && current == section {
                    out.push(format!("  {key}: {shown}"));
                    done = true;
                }
                current = raw.split(':').next().unwrap_or("").trim().to_string();
            }
            if !done && current == section && indented {
                if let Some((k, rest)) = raw.trim_start().split_once(':') {
                    if k.trim() == key {
                        let indent = &raw[..raw.len() - raw.trim_start().len()];
                        let comment = rest.find(" #").filter(|_| !rest.trim_start().starts_with('"')).map(|c| &rest[c..]).unwrap_or("");
                        let pad = if comment.is_empty() { String::new() } else { " ".repeat(28usize.saturating_sub(indent.len() + key.len() + 2 + shown.len())) };
                        out.push(format!("{indent}{key}: {shown}{pad}{comment}"));
                        done = true;
                        continue;
                    }
                }
            }
            out.push(raw.to_string());
            let _ = i;
        }
        if !done {
            if current != section {
                out.push(String::new());
                out.push(format!("{section}:"));
            }
            out.push(format!("  {key}: {shown}"));
        }
        out.join("\n") + "\n"
    }

    pub fn list(v: &str) -> Vec<String> {
        let t = v.trim();
        let inner = t.strip_prefix('[').and_then(|r| r.strip_suffix(']')).unwrap_or(t);
        inner.split(',').map(unquote).filter(|s| !s.is_empty()).collect()
    }
}

// ------------------------------------------------------------------ the system

#[derive(Clone, Copy, PartialEq)]
enum Os {
    Windows,
    MacOs,
    Debian,
}

fn os() -> Os {
    if cfg!(windows) {
        Os::Windows
    } else if cfg!(target_os = "macos") {
        Os::MacOs
    } else {
        Os::Debian
    }
}

fn section() -> &'static str {
    match os() {
        Os::Windows => "windows",
        Os::MacOs => "macos",
        Os::Debian => "debian",
    }
}

fn which(prog: &str) -> Option<PathBuf> {
    let path = std::env::var_os("PATH")?;
    let exts: Vec<String> = if cfg!(windows) { vec![".exe".into(), ".cmd".into(), ".bat".into(), String::new()] } else { vec![String::new()] };
    let mut dirs: Vec<PathBuf> = std::env::split_paths(&path).collect();
    if let Some(home) = std::env::var_os(if cfg!(windows) { "USERPROFILE" } else { "HOME" }) {
        dirs.push(PathBuf::from(home).join(".cargo").join("bin")); // rustup's place, before a new shell picks it up
    }
    for d in dirs {
        for e in &exts {
            let p = d.join(format!("{prog}{e}"));
            if p.is_file() {
                return Some(p);
            }
        }
    }
    None
}

fn expand(p: &str) -> PathBuf {
    if let Some(rest) = p.strip_prefix("~/") {
        if let Some(home) = std::env::var_os("HOME").or_else(|| std::env::var_os("USERPROFILE")) {
            return PathBuf::from(home).join(rest);
        }
    }
    PathBuf::from(p)
}

fn ask(question: &str) -> bool {
    print!("{question} [y/n] ");
    let _ = std::io::stdout().flush();
    let mut line = String::new();
    let _ = std::io::stdin().lock().read_line(&mut line);
    matches!(line.trim().to_lowercase().as_str(), "y" | "yes" | "ㅛ" | "예" | "네")
}

fn read_line(prompt: &str) -> String {
    print!("{prompt}");
    let _ = std::io::stdout().flush();
    let mut line = String::new();
    let _ = std::io::stdin().lock().read_line(&mut line);
    line.trim().to_string()
}

/// Runs a command line in the shell, showing it first; true when it succeeded.
fn shell(line: &str, cwd: &Path) -> bool {
    println!("\n> {line}");
    let status = if cfg!(windows) {
        Command::new("cmd").args(["/C", line]).current_dir(cwd).status()
    } else {
        Command::new("sh").args(["-c", line]).current_dir(cwd).status()
    };
    status.is_ok_and(|s| s.success())
}

// ------------------------------------------------------------------ dependencies

struct Need {
    name: &'static str,
    found: bool,
    /// The command that installs it here; None when it cannot be installed automatically.
    install: Option<String>,
    /// How to get it by hand.
    manual: String,
}

fn qt_ok(qt: &Path) -> bool {
    qt.join("lib/cmake/Qt6/Qt6Config.cmake").is_file()
}

fn vs_install_path() -> Option<PathBuf> {
    let vswhere = PathBuf::from(std::env::var("ProgramFiles(x86)").unwrap_or_else(|_| r"C:\Program Files (x86)".into())).join(r"Microsoft Visual Studio\Installer\vswhere.exe");
    let out = Command::new(vswhere)
        .args(["-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"])
        .output()
        .ok()?;
    let p = String::from_utf8_lossy(&out.stdout).trim().to_string();
    (!p.is_empty()).then(|| PathBuf::from(p))
}

fn python() -> Option<&'static str> {
    ["python3", "python", "py"].into_iter().find(|p| which(p).is_some())
}

fn needs(doc: &yaml::Doc) -> Vec<Need> {
    let common = doc.get("common").cloned().unwrap_or_default();
    let mine = doc.get(section()).cloned().unwrap_or_default();
    let on = |k: &str| common.get(k).map(|v| v == "true").unwrap_or(true);
    let qt = expand(mine.get("qt").map(String::as_str).unwrap_or(""));
    let qt_version = common.get("qt_version").cloned().unwrap_or_else(|| "6.8.3".into());
    let mut modules = vec!["qtimageformats"];
    if on("multimedia") {
        modules.push("qtmultimedia");
    }
    if on("pdf") {
        modules.push("qtpdf");
    }
    if on("web_engine") && os() != Os::Debian {
        modules.extend(["qtwebengine", "qtwebchannel", "qtpositioning"]);
    }
    let py = python().unwrap_or("python3");
    let (host, arch) = match os() {
        Os::Windows => ("windows", "win64_msvc2022_64"),
        Os::MacOs => ("mac", "clang_64"),
        Os::Debian => ("linux", "linux_gcc_64"),
    };
    // Qt goes where build.yml says: aqtinstall puts <version>/<arch dir> under -O.
    let qt_base = qt.parent().and_then(Path::parent).map(|p| p.display().to_string()).unwrap_or_default();
    let qt_install = format!("{py} -m pip install --user aqtinstall && {py} -m aqt install-qt {host} desktop {qt_version} {arch} -m {} -O \"{qt_base}\"", modules.join(" "));
    let mut v = Vec::new();
    match os() {
        Os::Windows => {
            let winget = which("winget").is_some();
            let wg = |id: &str| winget.then(|| format!("winget install --accept-package-agreements --accept-source-agreements -e --id {id}"));
            v.push(Need { name: "Visual Studio 2022 C++ build tools", found: vs_install_path().is_some(),
                install: winget.then(|| "winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override \"--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended\"".into()),
                manual: "https://visualstudio.microsoft.com/visual-cpp-build-tools/ (workload: Desktop development with C++)".into() });
            v.push(Need { name: "CMake", found: which("cmake").is_some(), install: wg("Kitware.CMake"), manual: "https://cmake.org/download/".into() });
            v.push(Need { name: "Ninja", found: which("ninja").is_some(), install: wg("Ninja-build.Ninja"), manual: "https://github.com/ninja-build/ninja/releases".into() });
            v.push(Need { name: "Git", found: which("git").is_some(), install: wg("Git.Git"), manual: "https://git-scm.com/download/win".into() });
            if on("terminal_edition") {
                v.push(Need { name: "Rust", found: which("cargo").is_some(), install: wg("Rustlang.Rustup"), manual: "https://rustup.rs".into() });
            }
            v.push(Need { name: "Python", found: python().is_some(), install: wg("Python.Python.3.12"), manual: "https://www.python.org/downloads/".into() });
        }
        Os::MacOs => {
            let brew = which("brew").is_some();
            let b = |pkg: &str| brew.then(|| format!("brew install {pkg}"));
            v.push(Need { name: "Xcode Command Line Tools", found: Command::new("xcode-select").arg("-p").output().is_ok_and(|o| o.status.success()),
                install: Some("xcode-select --install".into()), manual: "xcode-select --install".into() });
            v.push(Need { name: "Homebrew", found: brew,
                install: Some("/bin/bash -c \"$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)\"".into()), manual: "https://brew.sh".into() });
            v.push(Need { name: "CMake", found: which("cmake").is_some(), install: b("cmake"), manual: "brew install cmake".into() });
            v.push(Need { name: "Ninja", found: which("ninja").is_some(), install: b("ninja"), manual: "brew install ninja".into() });
            if on("terminal_edition") {
                v.push(Need { name: "Rust", found: which("cargo").is_some(), install: b("rust"), manual: "https://rustup.rs".into() });
            }
            if on("package") {
                v.push(Need { name: "create-dmg", found: which("create-dmg").is_some(), install: b("create-dmg"), manual: "brew install create-dmg (hdiutil is used without it)".into() });
            }
        }
        Os::Debian => {
            let apt = which("apt-get").is_some();
            let a = |pkgs: &str| apt.then(|| format!("sudo apt-get install -y {pkgs}"));
            v.push(Need { name: "C++ compiler", found: which("g++").is_some() || which("clang++").is_some(), install: a("g++"), manual: "sudo apt install g++".into() });
            v.push(Need { name: "CMake", found: which("cmake").is_some(), install: a("cmake"), manual: "sudo apt install cmake".into() });
            v.push(Need { name: "Ninja", found: which("ninja").is_some(), install: a("ninja-build"), manual: "sudo apt install ninja-build".into() });
            v.push(Need { name: "Git", found: which("git").is_some(), install: a("git"), manual: "sudo apt install git".into() });
            v.push(Need { name: "OpenGL and X11 headers", found: Path::new("/usr/include/GL/gl.h").exists() && Path::new("/usr/include/xkbcommon").exists(),
                install: a("libgl1-mesa-dev libxkbcommon-dev libfontconfig1-dev libfreetype-dev libxcb-cursor0"), manual: "sudo apt install libgl1-mesa-dev libxkbcommon-dev libfontconfig1-dev libfreetype-dev libxcb-cursor0".into() });
            v.push(Need { name: "pip", found: python().is_some_and(|p| Command::new(p).args(["-m", "pip", "--version"]).output().is_ok_and(|o| o.status.success())),
                install: a("python3-pip"), manual: "sudo apt install python3-pip".into() });
            if on("terminal_edition") {
                v.push(Need { name: "Rust", found: which("cargo").is_some(),
                    install: Some("curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y".into()), manual: "https://rustup.rs".into() });
            }
            if on("package") {
                v.push(Need { name: "patchelf and dpkg-deb", found: which("patchelf").is_some() && which("dpkg-deb").is_some(), install: a("patchelf dpkg-dev"), manual: "sudo apt install patchelf dpkg-dev".into() });
            }
        }
    }
    v.push(Need { name: "Qt", found: qt_ok(&qt), install: python().map(|_| qt_install.clone()),
        manual: trf("Install Qt %1 for this system (https://www.qt.io/download-qt-installer or %2) and set \"qt\" in build.yml.", &[&qt_version, &qt_install]) });
    v
}

/// Lists what is missing and offers to install each; false when something is still missing.
fn check(root: &Path, doc: &yaml::Doc) -> bool {
    println!("\n{}", tr("Checking what the build needs…"));
    let mut ok = true;
    for n in needs(doc) {
        if n.found {
            println!("  ✓ {}", n.name);
            continue;
        }
        println!("  ✗ {}", n.name);
        match &n.install {
            Some(cmd) if ask(&trf("%1 is missing. Install it now?", &[n.name])) => {
                if shell(cmd, root) {
                    println!("  ✓ {}", trf("%1 installed. A new terminal may be needed before it is found.", &[n.name]));
                } else {
                    println!("  ✗ {}", trf("Installing %1 failed. Do it by hand: %2", &[n.name, &n.manual]));
                    ok = false;
                }
            }
            Some(_) => {
                println!("    {}", trf("Install it by hand: %1", &[&n.manual]));
                ok = false;
            }
            None => {
                println!("    {}", trf("%1 cannot be installed automatically here. Install it by hand: %2", &[n.name, &n.manual]));
                ok = false;
            }
        }
    }
    ok
}

// ------------------------------------------------------------------ building

fn build_dir(root: &Path, doc: &yaml::Doc) -> PathBuf {
    let universal = doc.get("macos").and_then(|m| m.get("universal")).is_some_and(|v| v == "true");
    let preset = if os() == Os::MacOs && universal { "macos-universal" } else { "release" };
    let os_dir = match os() {
        Os::Windows => "Windows",
        Os::MacOs => "Darwin",
        Os::Debian => "Linux",
    };
    root.join("build").join(os_dir).join(preset)
}

fn cmake_args(root: &Path, doc: &yaml::Doc) -> Vec<String> {
    let common = doc.get("common").cloned().unwrap_or_default();
    let mine = doc.get(section()).cloned().unwrap_or_default();
    let on = |k: &str| common.get(k).map(|v| v == "true").unwrap_or(true);
    let flag = |b: bool| if b { "ON" } else { "OFF" };
    let mut a = vec![
        "-S".into(),
        root.display().to_string(),
        "-B".into(),
        build_dir(root, doc).display().to_string(),
        "-G".into(),
        "Ninja".into(),
        format!("-DCMAKE_BUILD_TYPE={}", common.get("build_type").map(String::as_str).unwrap_or("Release")),
        format!("-DCMAKE_PREFIX_PATH={}", expand(mine.get("qt").map(String::as_str).unwrap_or("")).display()),
        format!("-DRYTE_CLI={}", flag(on("terminal_edition"))),
        format!("-DRYTE_EXTENSION_HOST={}", flag(on("extension_host"))),
        format!("-DRYTE_WOFF2={}", flag(on("woff2"))),
        format!("-DRYTE_TESTS={}", flag(on("tests"))),
    ];
    // Optional Qt modules are found automatically; turning one off hides it from CMake.
    for (key, package) in [("web_engine", "Qt6WebEngineWidgets"), ("pdf", "Qt6PdfWidgets"), ("multimedia", "Qt6MultimediaWidgets"), ("sql", "Qt6Sql")] {
        if !on(key) {
            a.push(format!("-DCMAKE_DISABLE_FIND_PACKAGE_{package}=ON"));
        }
    }
    if os() == Os::MacOs && mine.get("universal").is_some_and(|v| v == "true") {
        a.push("-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64".into());
        a.push("-DCMAKE_OSX_DEPLOYMENT_TARGET=12.0".into());
    }
    a.extend(common.get("extra_cmake_args").map(|v| yaml::list(v)).unwrap_or_default());
    a
}

fn quote(s: &str) -> String {
    if s.contains([' ', ';', '&', '(', ')']) {
        format!("\"{s}\"")
    } else {
        s.to_string()
    }
}

fn build(root: &Path, doc: &yaml::Doc) -> bool {
    if !check(root, doc) && !ask(tr("Some things are missing. Try building anyway?")) {
        return false;
    }
    let common = doc.get("common").cloned().unwrap_or_default();
    let on = |k: &str| common.get(k).is_some_and(|v| v == "true");
    let dir = build_dir(root, doc);
    if on("clean") && dir.exists() {
        println!("{}", trf("Deleting %1", &[&dir.display().to_string()]));
        let _ = std::fs::remove_dir_all(&dir);
    }
    let configure = std::iter::once("cmake".to_string()).chain(cmake_args(root, doc).iter().map(|a| quote(a))).collect::<Vec<_>>().join(" ");
    let jobs = common.get("jobs").and_then(|j| j.parse::<u32>().ok()).filter(|j| *j > 0);
    let compile = format!("cmake --build {}{}", quote(&dir.display().to_string()), jobs.map(|j| format!(" --parallel {j}")).unwrap_or_default());
    // MSVC needs its environment; vcvars64 sets it for the commands that follow.
    let prefix = if os() == Os::Windows {
        vs_install_path().map(|p| format!("call \"{}\" >nul && ", p.join(r"VC\Auxiliary\Build\vcvars64.bat").display())).unwrap_or_default()
    } else {
        String::new()
    };
    println!("\n{}", tr("Building RYTE…"));
    if !shell(&format!("{prefix}{configure}"), root) || !shell(&format!("{prefix}{compile}"), root) {
        println!("\n✗ {}", tr("The build failed. The messages above say why."));
        return false;
    }
    if on("tests") && !shell(&format!("ctest --test-dir {} --output-on-failure", quote(&dir.display().to_string())), root) {
        println!("\n✗ {}", tr("Some unit tests failed."));
        return false;
    }
    if on("package") {
        let mine = doc.get(section()).cloned().unwrap_or_default();
        let qt = expand(mine.get("qt").map(String::as_str).unwrap_or("")).display().to_string();
        let ok = match os() {
            Os::Windows => shell(&format!("{prefix}powershell -NoProfile -ExecutionPolicy Bypass -File scripts\\package-windows.ps1 -SkipBuild -QtDir {}", quote(&qt)), root),
            Os::MacOs => {
                let preset = if mine.get("universal").is_some_and(|v| v == "true") { "macos-universal" } else { "release" };
                let mut env = String::new();
                if let Some(id) = mine.get("sign_identity").filter(|s| !s.is_empty()) {
                    env += &format!("RYTE_SIGN_IDENTITY={} ", quote(id));
                }
                if let Some(p) = mine.get("notary_profile").filter(|s| !s.is_empty()) {
                    env += &format!("RYTE_NOTARY_PROFILE={} ", quote(p));
                }
                shell(&format!("{env}scripts/package-macos.sh --skip-build --preset {preset} --qt {}", quote(&qt)), root)
            }
            Os::Debian => shell(&format!("scripts/package-linux.sh {} {}", quote(&dir.display().to_string()), quote(&qt)), root),
        };
        if !ok {
            println!("\n✗ {}", tr("Packaging failed."));
            return false;
        }
        println!("\n{}", trf("Packages are in %1", &[&root.join("dist").display().to_string()]));
    }
    println!("\n✓ {}", trf("Done. RYTE is in %1", &[&dir.display().to_string()]));
    true
}

// ------------------------------------------------------------------ the menu

const BANNER: &str = r"
  ____  _   _ ___ _     ____
 | __ )| | | |_ _| |   |  _ \
 |  _ \| | | || || |   | | | |
 | |_) | |_| || || |___| |_| |
 |____/ \___/|___|_____|____/
";

struct Item {
    section: &'static str,
    key: &'static str,
    label: &'static str,
    choices: &'static [&'static str], // empty: free text
}

fn items() -> Vec<Item> {
    let mut v = vec![
        Item { section: "common", key: "build_type", label: tr("Build type"), choices: &["Release", "Debug", "RelWithDebInfo"] },
        Item { section: section(), key: "qt", label: tr("Qt folder"), choices: &[] },
        Item { section: "common", key: "qt_version", label: tr("Qt version to install"), choices: &[] },
        Item { section: "common", key: "terminal_edition", label: tr("Terminal edition (ryte)"), choices: &["true", "false"] },
        Item { section: "common", key: "extension_host", label: tr("JavaScript extensions"), choices: &["true", "false"] },
        Item { section: "common", key: "woff2", label: tr("WOFF2 fonts"), choices: &["true", "false"] },
        Item { section: "common", key: "web_engine", label: tr("HTML preview and browser (Qt WebEngine)"), choices: &["true", "false"] },
        Item { section: "common", key: "pdf", label: tr("PDF viewer"), choices: &["true", "false"] },
        Item { section: "common", key: "multimedia", label: tr("Audio and video"), choices: &["true", "false"] },
        Item { section: "common", key: "sql", label: tr("SQLite browser"), choices: &["true", "false"] },
        Item { section: "common", key: "tests", label: tr("Run the unit tests"), choices: &["true", "false"] },
        Item { section: "common", key: "package", label: tr("Make the installer / package"), choices: &["true", "false"] },
        Item { section: "common", key: "clean", label: tr("Clean build folder first"), choices: &["true", "false"] },
        Item { section: "common", key: "jobs", label: tr("Parallel jobs (0 = all cores)"), choices: &[] },
        Item { section: "common", key: "extra_cmake_args", label: tr("Extra CMake arguments"), choices: &[] },
    ];
    if os() == Os::MacOs {
        v.push(Item { section: "macos", key: "universal", label: tr("Universal app (arm64 + x86_64)"), choices: &["true", "false"] });
        v.push(Item { section: "macos", key: "sign_identity", label: tr("Signing identity"), choices: &[] });
        v.push(Item { section: "macos", key: "notary_profile", label: tr("Notarization profile"), choices: &[] });
    }
    v
}

fn find_root() -> Option<PathBuf> {
    let starts = [std::env::current_dir().ok(), std::env::current_exe().ok()];
    for start in starts.into_iter().flatten() {
        for dir in start.ancestors() {
            if dir.join("build-tools/build.yml").is_file() && dir.join("CMakeLists.txt").is_file() {
                return Some(dir.to_path_buf());
            }
        }
    }
    None
}

fn main() {
    i18n::init(std::env::args().skip_while(|a| a != "--lang").nth(1).as_deref());
    let Some(root) = find_root() else {
        eprintln!("{}", tr("Run this from the RYTE source folder (where build-tools/build.yml is)."));
        std::process::exit(1);
    };
    let file = root.join("build-tools/build.yml");
    if std::env::args().any(|a| a == "--build") {
        let doc = yaml::parse(&std::fs::read_to_string(&file).unwrap_or_default());
        std::process::exit(if build(&root, &doc) { 0 } else { 1 });
    }
    if std::env::args().any(|a| a == "--check") {
        let doc = yaml::parse(&std::fs::read_to_string(&file).unwrap_or_default());
        std::process::exit(if check(&root, &doc) { 0 } else { 1 });
    }
    loop {
        let text = std::fs::read_to_string(&file).unwrap_or_default();
        let doc = yaml::parse(&text);
        print!("\x1b[2J\x1b[H");
        println!("{BANNER}");
        println!("  RYTE · {} · {}\n", section(), file.display());
        println!("   1  {}", tr("Build now"));
        let list = items();
        for (i, it) in list.iter().enumerate() {
            let value = doc.get(it.section).and_then(|m| m.get(it.key)).cloned().unwrap_or_default();
            let shown = match value.as_str() {
                "true" => tr("on").to_string(),
                "false" => tr("off").to_string(),
                "" => "—".to_string(),
                v => v.to_string(),
            };
            let pad = 44usize.saturating_sub(unicode_width::UnicodeWidthStr::width(it.label)); // Hangul and CJK are two columns wide
            println!("  {:>2}  {}{} {shown}", i + 2, it.label, " ".repeat(pad));
        }
        println!("\n   c  {}", tr("Check and install what the build needs"));
        println!("   o  {}", tr("Open build.yml in your editor"));
        println!("   q  {}", tr("Quit"));
        let choice = read_line(&format!("\n{} ", tr("Choose:")));
        match choice.as_str() {
            "1" => {
                build(&root, &doc);
                read_line(&format!("\n{}", tr("Press Enter to go back to the menu.")));
            }
            "c" | "C" => {
                check(&root, &doc);
                read_line(&format!("\n{}", tr("Press Enter to go back to the menu.")));
            }
            "o" | "O" => {
                let opener = if cfg!(windows) { "start \"\"" } else if cfg!(target_os = "macos") { "open" } else { "xdg-open" };
                shell(&format!("{opener} {}", quote(&file.display().to_string())), &root);
            }
            "q" | "Q" | "" => break,
            n => {
                let Some(it) = n.parse::<usize>().ok().and_then(|i| i.checked_sub(2)).and_then(|i| list.get(i)) else { continue };
                let current = doc.get(it.section).and_then(|m| m.get(it.key)).cloned().unwrap_or_default();
                let new = if it.choices.len() == 2 && it.choices[0] == "true" {
                    // On/off flips.
                    if current == "true" { "false".to_string() } else { "true".to_string() }
                } else if !it.choices.is_empty() {
                    let next = it.choices.iter().position(|c| *c == current).map(|i| (i + 1) % it.choices.len()).unwrap_or(0);
                    it.choices[next].to_string()
                } else {
                    let typed = read_line(&format!("{} [{current}]: ", it.label));
                    if typed.is_empty() {
                        continue;
                    }
                    typed
                };
                let _ = std::fs::write(&file, yaml::set(&text, it.section, it.key, &new));
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::yaml;

    const SAMPLE: &str = "# top\ncommon:\n  build_type: Release          # kind\n  tests: true\n  extra: []\n\nmacos:\n  qt: ~/Qt/6.8.3/macos  # where\n  sign: \"\"\n";

    #[test]
    fn parses_and_keeps_comments() {
        let d = yaml::parse(SAMPLE);
        assert_eq!(d["common"]["build_type"], "Release");
        assert_eq!(d["macos"]["qt"], "~/Qt/6.8.3/macos");
        assert_eq!(d["macos"]["sign"], "");
        let t = yaml::set(SAMPLE, "common", "build_type", "Debug");
        assert!(t.contains("build_type: Debug"));
        assert!(t.contains("# kind"));
        assert!(t.starts_with("# top\n"));
        assert_eq!(yaml::parse(&t)["common"]["tests"], "true");
        let t = yaml::set(&t, "macos", "universal", "true"); // a new key lands in its section
        assert_eq!(yaml::parse(&t)["macos"]["universal"], "true");
        let t = yaml::set(&t, "windows", "qt", "C:/Qt/x"); // a new section
        assert_eq!(yaml::parse(&t)["windows"]["qt"], "C:/Qt/x");
        let t = yaml::set(&t, "macos", "sign", "Developer ID Application: A (X)");
        assert_eq!(yaml::parse(&t)["macos"]["sign"], "Developer ID Application: A (X)");
        assert_eq!(yaml::list("[\"-DA=1\", -DB=2]"), vec!["-DA=1", "-DB=2"]);
    }
}
