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
- Still open: logpoints, inline values, `launch.json` compatible run configurations

## Phase 4 — Workspace & settings
- ✅ 337 schema-driven settings, `settings.json` (with per-language overrides) alongside a searchable settings UI
- ✅ Python interpreter selection, environment activation, REPL
- ✅ Multiple and split terminals; still open: real PTY (ConPTY / forkpty)
- ✅ Keyboard shortcuts editor with `keybindings.json`
- ✅ `tasks.json` tasks (dependsOn, per-OS, variables); still open: problem matchers
- ✅ Search & replace across files, include/exclude globs; still open: search editor
- ✅ File compare (side-by-side diff editor), Local History, Open Editors, EditorConfig, file encodings
- User snippets, multi-root workspaces

## Phase 5 — Advanced language features
- ✅ Sticky scroll, bracket pair colorization, Emmet for HTML/CSS, go to declaration / type definition / implementation
- ✅ Expand/shrink selection, line and case transforms, go to bracket, column selection mode
- Semantic highlighting, inlay hints, code lens
- Call/type hierarchy, workspace symbols, document highlights, linked editing

## Phase 6 — Git & collaboration
- ✅ Blame annotations, timeline, merge conflict actions, stash, checkout to branch
- Tags, graph view
- GitHub pull requests & issues (optional)

## Phase 7 — Polish
- ✅ UI translations: English + 9 languages (ko, ja, zh_CN, zh_TW, es, fr, de, ru, pt_BR)
- Accessibility, auto-update, crash reporting
- ✅ Windows installer and macOS DMG
- Signed & notarized macOS builds
