# RYTE Roadmap

Goal: cover the VS Code feature set natively in C++ (without an extension system).
Work is split into phases; each phase ships as a buildable app.

## ✅ Phase 1 — Foundation
- C++20 / Qt 6 app built with CMake + Ninja (Windows, macOS universal), CI workflows
- Workbench: activity bar, explorer, search in files, source control, project panel, terminal, output, problems
- Editor: syntax highlighting for 20+ languages, find/replace, auto-indent, auto-close, comments, line moves
- Language servers (auto-download): clangd, basedpyright, csharp-ls, Eclipse JDT LS, Kotlin LS — completion, hover, diagnostics, definition, formatting
- Build & run: CMake, Gradle (Groovy/Kotlin DSL, task list), Maven, .NET, Python, single-file run
- Font viewer (TTF/OTF/TTC/WOFF/WOFF2), Theme Studio, OLED theme, rounded UI, animations

## ✅ Phase 2 — Core editing & layout
- Title-bar command center; layout buttons (customize layout, primary side bar, panel, secondary side bar)
- Side bar left/right, panel bottom/left/right, panel visible by default, activity/status bar toggles
- Split editor groups sharing the same document
- Multi-cursor (Alt+Click, Ctrl+Alt+↑/↓, Ctrl+D, Ctrl+Shift+L), code folding, minimap, git change gutter, word highlight
- LSP: signature help, find references, rename (F2), quick fix / code actions (Ctrl+.), document symbols
- Outline (secondary side bar), breadcrumbs, go to symbol (Ctrl+Shift+O), references panel
- Snippets, Markdown preview, transform/sort lines, next problem (F8)

## ✅ Phase 3 — Debugging
- Debug Adapter Protocol client
- Adapters: lldb-dap / GDB (C/C++), debugpy (Python), netcoredbg (C#), java-debug (Java), kotlin-debug-adapter
- Conditional breakpoints, step controls, call stack, variables, watch, debug console, hover evaluation
- ✅ Logpoints and hit counts, inline values while paused, `launch.json` configurations with `preLaunchTask` (0.17)

## Phase 4 — Workspace & settings
- ✅ 337 schema-driven settings, `settings.json` (with per-language overrides) alongside a searchable settings UI
- ✅ Python interpreter selection, environment activation, REPL
- ✅ Multiple and split terminals, real PTY terminal (ConPTY / forkpty) with a VT emulator and shell integration
- ✅ Keyboard shortcuts editor with `keybindings.json`
- ✅ `tasks.json` tasks (dependsOn, per-OS, variables) with problem matchers
- ✅ Search & replace across files, include/exclude globs, search editor (`.code-search`)
- ✅ File compare (side-by-side diff editor), Local History, Open Editors, EditorConfig, file encodings
- ✅ Snippet tab stops, choices, variables; user / workspace `.code-snippets`
- ✅ Multi-root workspaces (`.code-workspace`), Configure User Snippets
- ✅ Workspace-level settings (`.vscode/settings.json`, workspace `settings`)

## Phase 5 — Advanced language features
- ✅ IntelliSense rebuilt (fuzzy matching, kind icons, documentation, auto-imports, path completion) and inline suggestions (ghost text; local engine, LSP inlineCompletion, optional Claude / Ollama)
- ✅ Language servers for JS/TS, HTML, CSS, JSON, Bash, YAML, PHP, Dockerfile, Go, Rust, Lua, Swift, Dart, Zig; peek definition, format selection, organize imports
- ✅ 470+ bundled snippets for ~40 languages; Tools menu with 220+ utilities
- ✅ Sticky scroll, bracket pair colorization, Emmet for HTML/CSS, go to declaration / type definition / implementation
- ✅ Expand/shrink selection, line and case transforms, go to bracket, column selection mode
- ✅ Semantic highlighting, inlay hints, code lens
- ✅ Call/type hierarchy, workspace symbols
- ✅ Document highlights from the server (0.17); linked editing of tag names
- ✅ Offline completion engine (0.21): scopes, types, project index, code synthesis, line prediction, learning, adaptive performance; C interface for the terminal edition
- Terminal edition (Rust) using the completion engine through its C interface
- ✅ AI chat permissions, change history with diffs and undo, per-chat terminals, export (0.21)

## Phase 6 — Git & collaboration
- ✅ Blame annotations, timeline, merge conflict actions, stash, checkout to branch
- ✅ Tags, commit graph and interactive rebase (0.16)
- ✅ GitHub pull requests & issues (0.17)

## ✅ Extensions
- ✅ Extension host process (QuickJS) with the `ryte` / `vscode` API, contribution points and activation events
- ✅ Install from file / folder / download link, enable, disable, uninstall, package as `.rytex`
- ✅ Built-in templates, New Extension wizard, development folders with live reload
- ✅ TextMate grammars and file icon themes (0.17)
- Sidebar webview views

## Phase 7 — Polish
- ✅ UI translations: English + 9 languages (ko, ja, zh_CN, zh_TW, es, fr, de, ru, pt_BR)
- Accessibility, auto-update, crash reporting
- ✅ Windows installer and macOS DMG
- Signed & notarized macOS builds

## ✅ Foundations (0.17)
- ✅ Git history, unit tests (Qt Test, `ctest`) and CI on macOS and Windows
- ✅ Large and minified files open several times faster
- ✅ Security: secrets, risky code rules, Semgrep, dependency vulnerabilities (OSV.dev)
- ✅ Signed / notarized macOS packaging script, update check
