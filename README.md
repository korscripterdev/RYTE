<p align="center"><img src="resources/app/ryte.png" width="128" alt="RYTE"></p>

<h1 align="center">RYTE</h1>
<p align="center">A native C++ code editor with an OLED look, rounded UI and smooth motion — by <b>korscripterdev</b>.</p>
<p align="center"><b>English</b> · <a href="README.ko.md">한국어</a> · <a href="README.ja.md">日本語</a></p>

---

RYTE is written from scratch in **C++20 + Qt 6** and builds with **CMake + Ninja** on **Windows**, **macOS** and **Debian / Ubuntu**. The terminal edition `ryte` is written in **Rust** (`cli/`).
Language support, build tools, Git and the font viewer are built in; optional extensions run in a separate process.
RYTE is a desktop application; no Android or iOS app is provided. Android features are development tools used from the desktop.

## Features

| Area | What you get |
| --- | --- |
| Editor | Syntax highlighting (C, C++, C#, Java, Kotlin, Gradle/Groovy, Python, CMake, JSON, XML, YAML, TOML, Markdown, shell, PowerShell, JS/TS, Rust, Go), multi-cursor, code folding, minimap, git change gutter, word highlight, **IntelliSense** with fuzzy matching, kind icons, documentation and auto-imports, **offline completion engine** (scopes, types and members, a project-wide symbol index, generated code such as loops, checks, switch cases, getters, setters, constructors and missing method bodies, next-line and sequence prediction, learning from your choices; no AI, GPU or internet; see [docs/COMPLETION.md](docs/COMPLETION.md)), **inline suggestions** (gray ghost text, Tab to accept; the engine, language servers, optional Claude or Ollama), hover cards with types, documentation and problems, 470+ snippets for ~40 languages with tab stops, indent guides, auto-indent, auto-close pairs, comment toggles, line moves, find & replace (regex), split editors, sticky scroll, bracket pair colorization, Emmet, expand/shrink selection, line and case transforms, EditorConfig, file encodings (UTF-8/16, EUC-KR, Shift JIS, GBK, Big5, Windows code pages…) with automatic detection of legacy encodings, Markdown preview, SVG as image or code; Pretendard interface font and D2Coding for Hangul in code |
| Language servers | Completion, signature help, hover, diagnostics, go to definition / declaration / type definition / implementation, find references, rename, quick fixes, formatting, outline and breadcrumbs through LSP. Servers are found on `PATH` or **downloaded automatically on first use**: clangd (C/C++), basedpyright (Python), csharp-ls (C#), Eclipse JDT LS (Java), Kotlin Language Server, typescript-language-server (JS/TS), HTML / CSS / JSON language servers, Bash, YAML, Intelephense (PHP), Dockerfile, gopls (Go), rust-analyzer (Rust), lua-language-server, SourceKit-LSP (Swift), Dart, ZLS (Zig). Peek definition, format selection, organize imports |
| Build & run | Detects CMake, Gradle (Groovy/Kotlin DSL), Maven, .NET and Python projects — Run (F5), Build (Ctrl+Shift+B), Test, Clean, Gradle task list, VS Code–style `tasks.json`, and “Run current file” for single `.py`, `.java`, `.kt`, `.cs`, `.c`, `.cpp`, … files |
| Media | Audio (mp3, wav, ogg, flac, m4a…) and video (mp4, mkv, webm, avi, mov…) playback with seek, loop, speed, volume and full screen; image viewer with smooth zoom, sharp pixels and a pixel grid, Space+drag panning, pixel color readout |
| Web | Live HTML preview rendered by Chromium (Qt WebEngine) that follows the HTML and its linked CSS/JS/images, with a toggle for the live link, JavaScript and DevTools; a built-in web browser in RYTE's style with Google search, find in page and DevTools, running on the system web view (Edge WebView2 on Windows, WKWebView on macOS) |
| File associations | Register .py, .js, .ts and other types so File Explorer opens them in RYTE (per user, plus an optional "Open with RYTE" context menu); files go to the running window |
| Documents | PDF viewer with thumbnails, page field, fit width / fit page / zoom, find and dark pages; animated GIF/WebP/APNG playback with pause and frame stepping |
| Help | Built-in guide (F1) in all ten UI languages, plus command/shortcut and settings references generated from the running program |
| Font viewer | Click any `.ttf`, `.otf`, `.ttc`, `.woff` or `.woff2` file: type-tester you can write in directly, size slider, waterfall, full glyph grid with details, and all name-table metadata |
| Git | Status colors in the explorer, stage/unstage, commit, discard, branches, push/pull/fetch, remotes, side-by-side diff editor, blame annotations, stash, merge conflict actions, timeline, init and clone; GitHub pull requests and issues (list, read, check out, create) |
| Security | Secrets in code (provider keys, tokens, private keys, passwords) marked and hidden on screen, checked before each commit, moved to `.env` in one step, searched in the workspace and Git history; built-in rules for risky code (SQL from strings, eval, shell=True, innerHTML, disabled TLS …) and Semgrep; dependency vulnerabilities from lock files via OSV.dev |
| Theme Studio | Edit every color (UI, editor, syntax, and syntax colors per language), your own wording for any interface text (a language pack kept apart from updates), corner radius, border width, panel gaps, window & panel opacity, background image, icon size and per-icon replacements, fonts and animation — live, then save / import / export as JSON |
| Motion | Gliding activity indicator, animated side bar and panel, tab fade, popup pop-in, toast slide-in, smooth caret, fading caret blink, smooth scrolling (all adjustable or off) |
| Workbench | Command center, command palette (Ctrl+Shift+P), quick open (Ctrl+P), go to symbol (Ctrl+Shift+O), explorer with Open Editors and Timeline, search and replace in files, multiple and split terminals, keyboard shortcuts editor (`keybindings.json`), a **Tools menu with 220+ utilities** (text case, encode/decode, hashes, inserts, line tools, JSON/CSV/XML, numbers and units, Markdown, bookmarks, Go Back/Forward, clipboard history, HTML tag tools, Git extras, toggles), file compare, Local History, recent files, reopen closed editor, output, problems, references, outline, welcome page, settings, zen mode, session restore with hot exit (unsaved changes survive a restart), scratch tabs, recent edit locations (Ctrl+Tab), drag & drop (tabs and files onto any edge to split, Shift+drop inserts paths, images into Markdown), Korean initial-consonant search (ㅍㅇㅇㄱ → 파일 열기), automatic English input for shortcuts |
| Extensions | VS Code–style extensions you make yourself: install from a `.rytex` / `.vsix` file, a folder or a download link, enable, disable and uninstall (none are installed by default). Built-in templates (command, color theme, snippets, language, webview, tree view, language features, language server) with live reload while you write them and `.rytex` packaging. Extensions run in a separate process (QuickJS) with the `ryte` / `vscode` API: commands, key bindings, menus, settings, themes (VS Code color themes converted), snippets, languages, TextMate grammars, file icon themes, language servers, side bar views, status bar items, webviews, completion / hover / definition / formatting / inline suggestion providers and diagnostics. See [docs/EXTENSIONS.md](docs/EXTENSIONS.md) |
| Settings | 694 settings in 35 categories, defined once in `resources/settings/schema.json` and stored in a VS Code–style `settings.json` (with `"[python]": { … }` per-language overrides), plus workspace settings from `.vscode/settings.json`. Searchable settings page with per-language scope, modified markers and reset, or edit the JSON directly |
| Python | Interpreter picker (workspace venvs, conda, pyenv, `py` launcher, PATH) used for run, debug, the language server and the terminal; REPL with Shift+Enter to run the selection or line; create a `.venv` in one step |
| Debugging | Debug Adapter Protocol: conditional breakpoints, hit counts and logpoints, inline values while paused, `.vscode/launch.json` configurations with `preLaunchTask`, stepping, call stack, variables, watch, debug console, hover evaluation — lldb-dap/GDB, debugpy, netcoredbg, java-debug, kotlin-debug-adapter |
| Profiling | Run › Profile Current Python File (RYTE's own sampler, nothing to install) and Profile Program… (`/usr/bin/sample` on macOS, `perf` on Linux); a flame graph you can zoom into, a function table by self and total time, search, and double-click to open the source |
| Code coverage | LCOV, Cobertura XML and Go coverage reports (lcov, llvm-cov, gcovr, Jest, c8, pytest-cov, coverlet, go test), found in the workspace and reloaded when they change; Python files and pytest run with RYTE's own line tracer; a Coverage tab with every file's percentage, and lines that ran or never ran colored in the editors |
| Languages | 350+ languages highlighted (KSyntaxHighlighting); UI in English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский and Português (Brasil) |
| Jupyter notebooks | `.ipynb` files as notebooks: code, Markdown and raw cells; Shift+Enter / Ctrl+Enter / Alt+Enter, Run All, Interrupt, Restart; one Python process keeps the variables (RYTE brings its own small kernel, so Jupyter need not be installed); printed text, errors, HTML tables, Markdown, PNG / JPEG / SVG pictures and matplotlib figures under each cell, saved in Jupyter's format |
| Data viewers | CSV / TSV as a sortable, filterable table that edits the file; JSON as a tree with paths, search and value editing; a hex editor with find, go to offset and a value inspector; SQLite databases with table browsing, WHERE filters, row editing and a SQL console |
| Database client | PostgreSQL and MySQL / MariaDB servers through their own command-line clients (psql, mysql), with passwords in the system keychain; schemas, tables and columns, an SQL editor that runs the statement at the cursor, a result grid with CSV export, and row editing saved in one transaction for tables with a primary key |
| Ports, env profiles & logs | Listening TCP ports with their process, stop or force quit; `.env.dev` / `.env.staging` / `.env.prod` profiles for new terminals, builds, tests and debugging (production shown in red, asks before switching); filtered read-only log view; pinned clipboard items; a check for TODO / debug leftovers before committing |
| Docker | Containers grouped by Compose project, with start, stop, restart and remove; logs and a shell inside a container in the terminal; images with remove; Compose up and down for the workspace; through the docker CLI, so Docker Desktop, OrbStack, Colima and remote hosts all work |
| Dev containers | `.devcontainer/devcontainer.json` (image or Dockerfile, build args, workspaceFolder, users, environment, forwarded ports, runArgs, postCreateCommand): Reopen in Container builds and starts it with the folder mounted, then language servers, tasks, runs and terminals work inside; Rebuild and Reopen Locally; a running container is reused when the folder opens |
| Binary inspector | ELF, PE (.exe / .dll) and Mach-O (including universal) files open with format, architecture, entry point and SHA-256, plus sections with entropy, symbols, imports, exports, linked libraries and ASCII / UTF-16 strings; filter, sort, copy, and jump to any row's bytes in the hex editor |
| Start and launcher | New window from the Dock or Ctrl+Shift+N, New Project, single-file mode for a file opened on its own, a first-run setup wizard (language, theme, font, VS Code / JetBrains / Sublime keys), and the ⚡ launcher that searches every setting, theme, command and open editor (or Google) |
| Assets and shaders | Oversized images and sounds and non-power-of-two textures in Problems with a one-click Compress; live GLSL / HLSL / Unity ShaderLab preview on a sphere, cube or sprite |
| Reversing | A reversing workspace: pick the file and CPU (x86, ARM, ARM64, MIPS, RISC-V, PowerPC), an IDA-style function window (every function found, with segment, start, length, blocks and attributes; double-click to go to it), disassembly (Capstone), a control-flow graph and **F5** decompiled C from Ghidra's decompiler; strings with the code that uses them, cross-references (**X**), names (**N**), comments (**;**), function prototypes (**Y**) and C types (**Shift+F1**) that carry into the decompiled C, saved in a `.ryteidb` file beside the binary; run or debug the file from the toolbar, or emulate x86-64 / ARM64 code from any instruction (**Shift+F9**) with editable registers and the debugger's step keys, imports stepped over. `.jar` / `.class` files decompile to Java with Vineflower or CFR using your installed Java |
| Memory scanner | Hackable Studio *Reverse: Memory Scanner*: find a value in a debugged program's memory and narrow it on rescans (equals / increased / decreased / changed / unchanged), then edit or freeze it; reads and writes through the debug adapter (no extra OS privilege), so the target runs under RYTE's debugger and is paused |
| Terminal edition | `ryte` (Rust): the same editor in the terminal, keyboard only — explorer, search and replace in files, Git, outline, tabs, splits, an integrated terminal, syntax colors, images as colored text or descriptions, shared settings.json, 10 languages. With a subcommand it is a scriptable toolbox (`settings`, `hex`, `inspect`, `json`, `csv`, `search --replace`, `diff`, `git`, `hash`, `calc` …, 298 arguments). `ryte --gui` opens the desktop app |
| AI | A chat with Claude, OpenAI, Gemini (Google AI Studio), OpenRouter, NVIDIA NIM, Grok, Ollama or any OpenAI-compatible server; models typed or listed from the service, keys in the system keychain. The AI reads and searches the folder, loads skills and calls MCP tools, writes, edits and deletes files and runs commands under permissions you choose (ask every time, let RYTE judge the risk, or allow all), and every change it made is listed per chat with diffs and undo, its commands with live output; chats export as Markdown or JSON. Skills and slash commands in Claude Code's layout, chat history, a system prompt, and Claude Code / Gemini CLI / Codex CLI in the terminal (installed on request). One switch turns all AI off. It also runs RYTE's own tools: text tools (decoding, hashes, conversions), reading executables, ffmpeg conversion and recording RYTE's window; **Give the AI Full Access…** allows everything after one warning. |
| Archives | ZIP, 7z, RAR, TAR (gz / xz / bz2 / zst), ISO, CAB, DEB, RPM and more open as a file list: extract all or some, open one with a double-click, Extract Here and Compress… in the explorer. ZIP passwords with AES-256 or ZipCrypto, done by RYTE itself; extraction never writes outside the chosen folder |
| Packaging | Turn a built program (a file, or its folder) into a macOS .app / .dmg, a Debian .deb, an Arch .pkg.tar.zst or a Windows installer .exe (NSIS); .deb and .pkg.tar.zst are made without dpkg or pacman |
| Vector Editor | SVG shapes edited as paths: select, drag nodes and curve handles, pen tool, unite / subtract / intersect, align, fill and stroke, undo; groups, gradients and text are kept |
| APK tools | Decode an APK and build it back with apktool, aligned and signed with the debug key when the Android SDK build-tools are there |
| Numbered items & code pictures | Renumber lists after deleting or moving an item (1. 3. 4. → 1. 2. 3., a list starting at 123 → 1), check numbering, switch styles (1. 1) (1) a. i. 가. ① 1번), reverse; only comments and strings change in code. Mosaic over code on screen, and Code Screenshot: the code as a framed picture to draw on (pen, brush, highlighter, shapes, arrows, text, mosaic) |
| Media converter | Drop many sound and video files and convert them all to MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V or GIF, with three quality levels or a lossless re-pack; uses ffmpeg (choosing the encoders it has) or RYTE's own codec for sound |
| Programs | Run programs and installers from the explorer (.app, .pkg, .dmg, .exe, .msi, .AppImage, .deb, scripts, Wine), after asking; Open With… another program |
| AI workspace | **AI › Open Agent Workspace**: assign roles and tasks to Claude Code, Gemini CLI or Codex agents, choose models, connect through official CLI sign-in, run a team sequentially with result handoffs, chat with each agent or the team, stop execution, and keep project-specific configuration and conversation history. Same-provider agents share the official CLI’s current local account; RYTE does not store login tokens. See [AI workspace](docs/AI-WORKSPACE.md).; a project snapshot before agents edit files, and a Changes tab to review each changed file in the diff editor and revert single changes, files or everything |
| AI coding CLIs | Start Claude Code, Codex, Gemini CLI, OpenCode, Aider, Cursor, Copilot, Goose, Kimi, Kiro, Cline or Continue in their own terminals (every feature of the CLI works), each in its own Git worktree and branch so agents never edit the same files; review, merge or drop each agent's work, send selected code to an agent |
| OS development | Run a kernel, disk image or ISO in QEMU with the serial port in a terminal; debug it through QEMU's GDB stub with your editor breakpoints (gdb or lldb); check Multiboot 1/2 headers; decode GDT and IDT entries; start from a Multiboot kernel template |
| SSH, SFTP and FTP | Saved hosts; SSH sessions in the terminal with the system's OpenSSH (keys, agent, `~/.ssh/config`), one login shared with the file browser; browse, download, upload, rename, delete, and edit remote files in RYTE (saving uploads them); FTP/FTPS through curl with keychain passwords; generate and copy SSH keys |
| Remote folders | A folder on an SSH host opened as the workspace through a local copy, synced both ways with rsync over the shared OpenSSH login (changes and deletions here go up within seconds, the server's come back every 15 seconds; files not sent yet are never overwritten); a terminal opened in the remote folder for git, builds and tests |
| Co-editing | Host a session on the open folder or join one by address and code; several people type in the same file at once (operational transformation, nothing lost), with each person's cursor and selection in their color; the host lets each guest in, and a guest's Ctrl+S saves the host's file |
| Packet captures | `.pcap` / `.pcapng` files as a packet list (Ethernet, VLAN, IPv4/IPv6, ARP, TCP, UDP, ICMP, DNS, HTTP, TLS server name) with a Wireshark-style filter (`tcp.port==443 !arp`), each packet's layers with the selected field's bytes highlighted, and Follow TCP Stream |
| HTTP client | `.http` / `.rest` files with `###` requests, variables, `.env`, `$uuid` / `$timestamp`, file bodies; send with Ctrl+Alt+Enter and see a formatted response; copy as curl or paste curl as a request |
| API workbench | OpenAPI / Swagger (YAML or JSON, `$ref`, example bodies from schemas), GraphQL by introspection, gRPC through `grpcurl` and WebSocket (connect, send, message log); request forms filled from the description and a local mock server that answers with the examples |
| Code map | Class inheritance graph, call list with caller / callee graph, a 3D call graph you can turn and zoom, file dependencies from includes and imports, function complexity and possibly unused functions (read from the source text, so an estimate) |
| Lab | Plot sandbox (formulas of x, other names become sliders, `t` animates); time-travel debugging for Python: record every line and local variable into a `.trace`, step backwards and forwards with the editor following, jump to the line that last changed a variable |
| Load test | 1–200 concurrent users for up to 10 minutes with live requests per second, response time and errors, then median / 90% / 99% times and status codes; asks before testing hosts outside the local network |
| Translation editor | `.json`, `.arb`, `.po` and Qt `.ts` files as one table per language, missing strings marked, AI fill with the chat's model; unchanged files saved byte for byte |
| Scheduled jobs | Cron expressions in words with the next runs; edit the crontab of this computer or an SSH host as a table; systemd timers and their unit files |
| Dependencies | Packages from npm, pip / pyproject, Cargo, Go, vcpkg and CMake FetchContent; on request, licenses and newest versions from the registries and known vulnerabilities from osv.dev; CycloneDX 1.5 SBOM export |
| Screen recording | RYTE's window or editor area recorded to GIF or MP4 with ffmpeg, up to 2 minutes |
| Git graph & rebase | Commit graph with lanes, branch / tag labels, details and per-commit actions (checkout, branch, tag, cherry-pick, revert, reset); interactive rebase (pick, reword, squash, fixup, drop, reorder) without a text editor |
| Scripts & tests | SCRIPTS section for npm / pnpm / yarn / bun, make, just, task, composer, deno, cargo and go; Testing panel for pytest, Go, Rust, Jest / Vitest and CTest with run all / failed / one test and output |
| Sessions | Save the open tabs and layout as named sessions; tabs follow the Git branch you switch to |
| Workspace & Studios | Workspace Home with project templates; `.ryproj` project files; Code, Dev, Designer and Hackable Studios in one window. Hackable Studio gathers reversing and security analysis (programs in the folder, reversing, hex, secrets, vulnerable dependencies, Semgrep, Java and APK decoding) in its own workspace. Dev Studio has its own workspace: a project side bar (screens, flows, scenes, assets) with one Run button and New buttons, and a project hub start page. Dev Studio's UI Designer (`.ryui`: elements, gradients, shadows, multi-select, align / distribute / arrange, anchors for responsive layouts, nested layout containers, linked screens, HTML, Qt Quick (QML) and React export) and Designer Studio's Pixel Studio (pixel and soft brushes with pen pressure, box / lasso / magic-wand selections, free transform, colour adjustments, palette files, select / move, flip / rotate, clipboard, canvas size, layers with opacity and blend modes, animation frames with onion skin and playback, sprite sheets, animated GIF export, `.rypix`). The AI chat keeps separate chats per Studio; in Dev Studio it can change the open UI design after you approve |
| Flows | Dev Studio visual programs (`.ryflow`): steps wired by dragging, Python expressions, run / step / breakpoints / variables, the same program as nested blocks, export to a Python script that prints the same |
| Shaders | Dev Studio node-based fragment shaders (`.ryshader`): `uv`, `time`, `float`, `color`, maths (`mix`, `add`, `mul`, `sin`, `fract`, `length`) and an `output` node wired output-to-input, turned into GLSL and shown live on a quad (offscreen OpenGL context, macOS / Windows / Linux); copy the GLSL or export a `.frag` |
| Games | Dev Studio 2D game scenes (`.ryscene`): objects with components, behaviours, no-code events and JavaScript; tilemaps painted with brush / fill / erase and tilesets; animation states (Animator); a keyframe timeline; 2D lights, parallax and repeating backgrounds; A* pathfinding around solid tiles; an asset browser; locked layers; play in the editor with pause, frame step, event breakpoints and a watch list; Export Game to one HTML5 page, an installable web app (PWA), an itch.io zip or a desktop program (`ryte-player`, Qt libraries copied in with macdeployqt / windeployqt) |
| Recovery & sharing | Recovery Center: automatic and manual project snapshots (content-addressed, in `.ryte/snapshots`), per-file or whole-project restore that saves the current state first and never deletes newer files, damage check. `.rypack` export / import of a whole project with secrets left out and every path, size and SHA-256 checked on import |
| Documents, 3D, CAD, sound | Read-only DOCX, HWPX, HWP 5, XLSX and PPTX with Markdown / HTML / CSV export (no outside library: own ZIP, DEFLATE and OLE readers); OBJ / STL / PLY 3D viewer; DXF drawings with layers and SVG / PNG export; sound waveform and trimming, audio and video editors (some export and frame-reading operations require installed FFmpeg/ffprobe when Qt’s FFmpeg plugin is unavailable) |
| Android | Devices and emulators through adb, live logcat with level and text filters, APK install, screenshots |
| Layout | Buttons in the top-right corner toggle the primary side bar, panel and secondary side bar; the side bar can sit left or right and the panel bottom, left or right |

### Recent workflows

- **AI agents:** *AI: Open Agent Workspace* assigns tasks, chooses official CLI accounts and models,
  runs agents in sequence and forwards results. The AI sidebar's **Switch Agent** selector continues
  the selected agent's conversation. *Build Agent: Build and Fix with AI* repeats build → fix with a
  bounded number of attempts; *Build Agent: Stop* cancels it. *AI CLI: Give Agents RYTE's Tools (MCP)…*
  copies setup commands for the bundled `ryte-mcp` executable (read access stays inside the agent folder). **AI Screen**: the AI starts a hidden RYTE of its own, clicks and types through it and gets a picture after every step (in the AI chat and through `ryte-mcp`), while you watch it live in the AI Screen tab; your mouse and windows are never touched. On macOS and Windows the AI can also build and start any app or game with a window and play it (`win_*` tools: the window goes to an invisible screen RYTE adds, so it stays off your screen; keys go to that program only and a click moves your pointer there and back in a few hundredths of a second; no virtual machine; on Windows the window is moved off every monitor instead and input is sent as window messages, so there is no pointer jump and no extra permission is needed, though some GPU/DirectX game windows may capture black), and AI Workspace agents can get that with the **Build, run and play apps** access level. If such an agent opens a window without win_start, RYTE moves that window to the invisible screen too, so nothing the agent launches reaches your screen.
- **Encrypted pair programming:** *Collaborate: Host WebRTC Pair Programming…* / *Join WebRTC Pair
  Programming…* exchange invitation and answer tokens, then use a reliable encrypted data channel for
  shared files, concurrent edits and cursors. The host approves each guest. Qt WebEngine is required;
  STUN/TURN is configurable, with no bundled signaling or relay service. Pairing is one host and one
  guest; terminal, voice and video sharing are not included. The original TCP collaboration remains
  available for LAN / SSH / VPN use. See [collaboration details](docs/COLLABORATION.md).
- **Game behaviours:** *New Behaviour Plugin…* creates a JavaScript plugin next to the saved scene.
  Field descriptions become inspector controls; update/collision callbacks run in editor and exported
  games. See [Plugins](docs/GAME-ENGINE.md#plugins). The game editor also has lights, parallax, locked
  layers, pathfinding, a keyframe timeline, an asset browser and desktop export.
- **UI styles:** **Copy Style** / **Paste Style** transfers colours, border, corners, font and shadow
  between selected UI elements as one undo step.

Advanced workflows now include executable game logic graphs, Clang AST/data impact analysis, vector
and Bézier plots, read-only SQL, schema mocks, grouped terminals, package updates with project checks,
source GPU report capture/import, rr recording archives, and watched LLDB function replacement with
declared POD state migration. See [Advanced tools](docs/ADVANCED-TOOLS.md) for commands, supported
backends, target contracts and verification limits. Collaborative editor/debugger view sharing adds
explicit host-approved control over the shared widget.

## Installing

- **Windows**: run `RYTE-Setup-<version>-x64.exe` (per-user, no administrator rights; options for shortcuts, File Explorer integration and PATH). A portable zip is published as well.
- **macOS**: open `RYTE-<version>-macOS.dmg` and drag RYTE onto Applications. *Help › Shell Command: Install 'ryte' Command in PATH* adds the terminal edition to PATH.
- **Debian 12+ / Ubuntu 22.04+**: `sudo apt install ./ryte_<version>_amd64.deb`, then `ryte` (terminal) or `ryte-gui` (desktop app). A portable `RYTE-linux-x64.tar.gz` is published as well.
- **All at once**: `RYTE-<version>-all-platforms.zip` holds the installers, portable builds and `ryte` for every platform.

Help › Check for Updates… looks for a newer release (also once a day; turn off with the setting *Check for Updates*).

To build the Windows installer yourself: `.\scripts\package-windows.ps1` (writes `dist\RYTE-Setup-<version>-x64.exe`).
On Debian / Ubuntu, `scripts/package-linux.sh <build dir> <Qt prefix>` bundles Qt and writes the `.deb` and `.tar.gz`.
On macOS, `scripts/package-macos.sh` bundles Qt, signs (Developer ID from `RYTE_SIGN_IDENTITY`, ad hoc otherwise), notarizes with `RYTE_NOTARY_PROFILE` and writes `dist/RYTE-<version>-macOS.dmg`.

## Building

Requirements: CMake ≥ 3.21, Ninja, Qt ≥ 6.7 (CI uses 6.8.3), and a C++20 compiler (MSVC 2022, Xcode clang or GCC 11+). With Rust (`cargo`) installed, the build also makes the terminal edition (`-DRYTE_CLI=OFF` skips it); `cargo test --manifest-path cli/Cargo.toml` runs its tests.
Optional Qt modules: Qt Multimedia (audio/video), Qt Image Formats, Qt PDF (PDF viewer), and Qt WebEngine with Qt WebChannel and Qt Positioning (HTML preview and web browser). Features whose module is missing are left out of the build.
The first configure downloads brotli and woff2 (for `.woff2` support; `-DRYTE_WOFF2=OFF` skips them), and for reversing Capstone (`-DRYTE_DISASM=OFF`), Ghidra's decompiler from ghidra-native, built with its CPU specs and needing Python 3 to apply its patches (`-DRYTE_DECOMPILER=OFF`), and the CFR and Vineflower jars (`-DRYTE_JAVA_DECOMPILERS=OFF`).

**The build menu** (any OS): double-click `build-tools/windows-build.cmd`, `build-tools/macos-build.command` or run `build-tools/debian-build.sh`. Press **1** to build; the other numbers change the settings in `build-tools/build.yml` (build type, Qt folder, which modules, tests, packaging, signing …). Missing tools are found first and installed on a yes (winget, Homebrew, apt, aqtinstall for Qt, rustup), or the menu says how to install them by hand. The menu itself is a small Rust program, compiled once on first use.

**Windows** (sets up the MSVC environment for you):

```powershell
.\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.8.3\msvc2022_64
```

**macOS**:

```bash
./scripts/build.sh macos-universal ~/Qt/6.8.3/macos
```

Or directly with presets: `cmake --preset release` then `cmake --build --preset release`.

Unit tests (Qt Test) build with the app: `ctest --preset release --output-on-failure`.

## CI

- `.github/workflows/tests.yml` builds and runs the unit tests on macOS and Windows, and the terminal edition's tests on Linux, macOS and Windows, on every push and pull request.
- `.github/workflows/macbuild.yml` builds a universal (arm64 + x86_64) `RYTE.app`, runs the tests, bundles Qt and produces a `.dmg`, signed and notarized when the `MACOS_CERTIFICATE` / `APPLE_*` secrets are set.
- `.github/workflows/windowsbuild.yml` builds `RYTE.exe` and `bin\ryte.exe`, bundles Qt and produces the installer and a `.zip`.
- `.github/workflows/debianbuild.yml` builds on Ubuntu 22.04 (runs on Debian 12) and produces the `.deb` and `.tar.gz`.
- `.github/workflows/crossbuild.yml` runs all three and puts everything into `RYTE-<version>-all-platforms.zip`.

Pushing a `v*` tag attaches the files to a GitHub release.

## Roadmap

See the [documentation index](docs/README.md) for usage and development guides, [ROADMAP.md](ROADMAP.md) for the phased plan toward full VS Code feature coverage, and [changelogs.md](changelogs.md) for what changed in each version.

## Themes

Themes are JSON files (`ryte-theme/1`). Built-ins: RYTE OLED, Midnight, Glass and Daylight.
Custom themes are stored in the app data folder (`%APPDATA%\korscripterdev\RYTE\themes` on Windows,
`~/Library/Application Support/korscripterdev/RYTE/themes` on macOS).
