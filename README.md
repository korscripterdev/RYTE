<p align="center"><img src="resources/app/ryte.png" width="128" alt="RYTE"></p>

<h1 align="center">RYTE</h1>
<p align="center">A native C++ code editor with an OLED look, rounded UI and smooth motion — by <b>korscripterdev</b>.</p>

---

RYTE is written from scratch in **C++20 + Qt 6** and builds with **CMake + Ninja** on **Windows** and **macOS**.
It has no extension system: language support, build tools, Git and the font viewer are built in.

## Features

| Area | What you get |
| --- | --- |
| Editor | Syntax highlighting (C, C++, C#, Java, Kotlin, Gradle/Groovy, Python, CMake, JSON, XML, YAML, TOML, Markdown, shell, PowerShell, JS/TS, Rust, Go), multi-cursor, code folding, minimap, git change gutter, word highlight, snippets, indent guides, auto-indent, auto-close pairs, comment toggles, line moves, find & replace (regex), split editors, Markdown preview |
| Language servers | Completion, signature help, hover, diagnostics, go to definition, find references, rename, quick fixes, formatting, outline and breadcrumbs through LSP. Servers are found on `PATH` or **downloaded automatically on first use**: clangd (C/C++), basedpyright (Python), csharp-ls (C#), Eclipse JDT LS (Java), Kotlin Language Server |
| Build & run | Detects CMake, Gradle (Groovy/Kotlin DSL), Maven, .NET and Python projects — Run (F5), Build (Ctrl+Shift+B), Test, Clean, Gradle task list, and “Run current file” for single `.py`, `.java`, `.kt`, `.cs`, `.c`, `.cpp`, … files |
| Font viewer | Click any `.ttf`, `.otf`, `.ttc`, `.woff` or `.woff2` file: type-tester you can write in directly, size slider, waterfall, full glyph grid with details, and all name-table metadata |
| Git | Status colors in the explorer, stage/unstage, commit, discard, branches, push/pull/fetch, remotes, diff view, init and clone |
| Theme Studio | Edit every color (UI, editor, syntax), corner radius, border width, panel gaps, window & panel opacity, background image, icon size and per-icon replacements, fonts and animation — live, then save / import / export as JSON |
| Motion | Gliding activity indicator, animated side bar and panel, tab fade, popup pop-in, toast slide-in, smooth caret, fading caret blink, smooth scrolling (all adjustable or off) |
| Workbench | Command center, command palette (Ctrl+Shift+P), quick open (Ctrl+P), go to symbol (Ctrl+Shift+O), explorer, search in files, terminal, output, problems, references, outline, welcome page, settings, zen mode, session restore, drag & drop |
| Layout | Buttons in the top-right corner toggle the primary side bar, panel and secondary side bar; the side bar can sit left or right and the panel bottom, left or right |

## Building

Requirements: CMake ≥ 3.21, Ninja, Qt ≥ 6.5 (6.8 recommended), and a C++20 compiler (MSVC 2022 or Xcode clang).
The first configure downloads brotli and woff2 (for `.woff2` support); pass `-DRYTE_WOFF2=OFF` to skip them.

**Windows** (sets up the MSVC environment for you):

```powershell
.\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.8.3\msvc2022_64 -Deploy
```

**macOS**:

```bash
./scripts/build.sh macos-universal ~/Qt/6.8.3/macos
```

Or directly with presets: `cmake --preset release` then `cmake --build --preset release`.

## CI

- `.github/workflows/macbuild.yml` builds a universal (arm64 + x86_64) `RYTE.app`, bundles Qt and produces a `.dmg`.
- `.github/workflows/windowsbuild.yml` builds `RYTE.exe`, bundles Qt and produces a `.zip`.

Pushing a `v*` tag attaches both to a GitHub release.

## Roadmap

See [ROADMAP.md](ROADMAP.md) for the phased plan toward full VS Code feature coverage.

## Themes

Themes are JSON files (`ryte-theme/1`). Built-ins: RYTE OLED, Midnight, Glass and Daylight.
Custom themes are stored in the app data folder (`%APPDATA%\korscripterdev\RYTE\themes` on Windows,
`~/Library/Application Support/korscripterdev/RYTE/themes` on macOS).
