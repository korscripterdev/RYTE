# Source layout

Where to look before you change something, and the house rules for splitting code. The Studio features have
their own section below.

## Where things are

| Folder | What lives there |
|---|---|
| `src/main.cpp` | Start-up: settings, language, the window, the test driver. |
| `src/ui/` | The main window, split by role (`MainWindowMenus.cpp`, `MainWindowLayout.cpp`, `MainWindowGit.cpp`…), the palette, settings, help, and the Command System (`CommandSystem*.cpp`, `CommandBuiltins*.cpp`, `CommandConsole.cpp`; see [COMMANDS.md](COMMANDS.md)). |
| `src/editor/` | The code editor (`CodeEditor*.cpp` by role), its tab, highlighting, find, snippets, diff. |
| `src/core/` | Logic with no widgets: settings, keybindings, tasks, diffs, archives, the command-line parser, LSP/DAP message framing, the test driver. Most unit tests compile files from here. |
| `src/completion/` | The completion engine (its own CMake target; [COMPLETION.md](COMPLETION.md)). |
| `src/lsp/`, `src/debug/` | Language-server and debug-adapter clients and their panels. |
| `src/terminal/` | The integrated terminal: PTY, VT screen, view. |
| `src/git/`, `src/explorer/`, `src/project/`, `src/testing/` | Git and GitHub, the file tree and search, projects and recovery, test runners. |
| `src/extensions/`, `src/exthost/` | VS Code-style extensions and the separate extension host process ([EXTENSIONS.md](EXTENSIONS.md)). |
| `src/ai/` | AI chat, actions and permissions, AI CLI agents. |
| `src/collab/` | TCP/WebRTC sessions, engine project synchronization, shared views and CLI AI debate. |
| `src/theme/` | Themes, icon themes, language packs. |
| `src/office/`, `src/media/`, `src/studio/` | The Studios (below). |
| `src/data/`, `src/http/`, `src/sql/`, `src/pdf/`, `src/fontview/`, `src/web/` | Viewers and editors for data files, HTTP requests, SQLite, PDF, fonts, web pages and shaders. |
| `src/reverse/`, `src/security/`, `src/osdev/`, `src/android/`, `src/remote/`, `src/python/` | Binaries, decompilers and the x86-64/ARM64 emulator (`reverse/Emulator.cpp`, its test builds its fixtures with `scripts/emulator_fixtures.py`), security checks, OS development, adb, SSH/SFTP and remote folders synced with rsync (`remote/ExecTarget.cpp`: where a folder's language servers, tasks and runs execute — an SSH host or a dev container — and the path mapping), Python environments. |
| `src/codemap/`, `src/loadtest/`, `src/cron/`, `src/sbom/`, `src/translate/` | The developer kits beside `</>` in the title strip (wired in `ui/MainWindowDevKits.cpp`): code map (pattern-based static analysis), load test runner and chart, cron parsing and crontab / systemd views, dependency manifests with registry / osv.dev lookups and CycloneDX export, and the translation table for JSON / ARB / PO / TS. The API workbench is `http/ApiSpec.cpp` + `http/ApiView.cpp` (YAML reader in `core/Yaml.cpp`); screen recording is `media/ScreenRecorder.cpp`. Their logic is tested by `tests/tst_devkits.cpp`. |
| `src/notebook/` | Jupyter notebooks: the nbformat 4 model, the editor tab, and the built-in Python kernel (a script that speaks JSON lines). |
| `src/profiler/` | Profiling: the call-tree model and readers for macOS sample, perf and the Python sampler, the runner, and the flame graph tab. |
| `src/coverage/` | Line coverage: LCOV, Cobertura and Go report readers, the Python line tracer, and the Coverage tab. |
| `src/dbclient/` | The database client: connections, running SQL through psql / mysql and reading their output, and the Database tab. |
| `src/docker/` | Docker through its CLI: reading containers and images, the Docker tab, and `devcontainer.json` (`DevContainer.cpp`; the commands are in `ui/MainWindowDevContainer.cpp`). |
| `src/collab/` | Real-time co-editing: text operations and their transform (operational transformation), and the host/guest session over TCP. The window side is `src/ui/MainWindowCollab.cpp`. |
| `src/pcap/` | Packet captures: reading pcap / pcapng, decoding the layers, the display filter, following a TCP stream, and the capture tab. |
| `cli/` | The terminal edition `ryte` in Rust. `cli/src/tui/app.rs` holds the TUI state; its methods are in `cli/src/tui/app/` by role (`tabs`, `workspace`, `prompts`, `actions`, `editing`, `find`, `keys`). |
| `tests/` | Unit tests (each compiles only the sources it needs) and `tests/e2e/` (the whole app by keyboard). |
| `translations/`, `resources/help/` | Qt catalogs for 9 languages and help in 10. |

The Studio features live in one folder per feature, and each large piece is cut into files by role,
so a change touches a small file whose name says what it holds.

## Conventions

- **`Name.h` / `Name.cpp`** — the class or module and its core (construction, loading, saving, undo).
- **`NameToolbar.cpp`, `NameExport.cpp`, `NameScript.cpp`…** — more of the same class, one role per
  file. `…Script.cpp` is always the `Scriptable` side (state and operations for extensions and the AI).
- **`NameParts.h`** — an editor's private pieces shared by its files: helper widgets (canvas, timeline,
  grid model) and helper functions. Functions are `inline` in a namespace named after the editor
  (`SheetParts`, `AudioParts`…), so two editors' helpers never clash.
- **`NameInternal.h`** — the same for a non-widget module (`Scene3D::Internal`, `AudioDsp::Internal`…).
- Includes are written from `src/` (`#include "office/sheet/SheetEditor.h"`). CMake picks up new
  `.cpp` files by itself; test targets list their sources in `tests/CMakeLists.txt`.
- Helper classes in different files must have different names (a duplicate name across two `.cpp`
  files is undefined behaviour and crashed RYTE once): keep them in the editor's namespace or give
  them the editor's prefix.

## office/

| folder | what |
|---|---|
| `common/` | `EditorKit` (toolbars, dialogs, file pickers shared by every editor), `Scriptable` |
| `document/` | `DocumentEditor*` (toolbar, formatting, insert, find, script); `DocxIO` (open / save by format), `DocxReader`, `DocxWriter`, `DocxIOInternal.h` |
| `sheet/` | `SheetEditor*` (toolbar, data, export and charts, script); `Workbook` (model, `WorkbookFormat`, `WorkbookCsv`, `WorkbookXlsx`); the formula engine: `Formula.cpp` (public side), `FormulaEngine.h` (parser and evaluator), `FormulaLexer`, `FormulaValues`, `FormulaFunctions` (the table), and the functions by subject: `FormulaMath`, `FormulaStatistics`, `FormulaLogic`, `FormulaLookup`, `FormulaText`, `FormulaDates`, `FormulaFinance` |
| `slides/` | `SlideEditor*` (toolbar, slides, script); `Presentation` (model), `PresentationPptxRead`, `PresentationPptxWrite`, `PresentationRender` |
| `model3d/` | `ModelEditor*` (toolbar, panels, script); `Scene3D` (objects, primitives, tools), `Scene3DGltf`, `Scene3DFbx`, `Scene3DFiles` (OBJ, STL, PLY, JSON), `Scene3DRender`; `Mesh` |
| `cad/` | `DrawingEditor*` (toolbar, modify, export, script); `Dxf` (read), `DxfEdit` (write, geometry, DWG converter) |
| `viewers/` | the read-only viewers: `OfficeViewer`, `ModelViewer`, `DrawingViewer`, `ViewerKit`; `OfficeDoc` readers (`OfficeDocText`, `OfficeDocHwp`, `OfficeDocSheets`), `LegacyOffice` (.doc .xls .ppt) |

## media/

| folder | what |
|---|---|
| `codec/` | everything that reads or writes media, with Qt’s media backend; native-only Qt builds use installed FFmpeg/ffprobe for export and frame reading: `MediaInfo`, `MediaProbe`, `AudioDecoder`, `AudioEncoder`, `MediaWriter` (sound and pictures into MP4, MP3, M4A, FLAC…), `VideoFrameReader` (exact frames by seeking, or every frame in order) |
| `audio/` | `AudioEditor*` (toolbar, playback, effects, analysis, script); `AudioDsp` (`AudioDspFiles`, `AudioDspEdit`, `AudioDspEffects`, `AudioDspNoise`, `AudioDspAnalysis`); `Audio` (plain WAV for the asset checks); `WaveformView` and the trim tool |
| `video/` | `VideoEditor*` (media list, inspector, render, script), `VideoTimelineView.h`; `VideoProject` (model), `VideoCompositor` (one frame), `VideoAudioMix` (the sound), `VideoRenderer` (preview frames and export) |
| `player/` | `MediaViewer`, the simple player |

## studio/

| folder | what |
|---|---|
| `home/` | `StudioHome` |
| `pixel/` | `PixelEditor*` (edit, palette, file, Photo menu, script); `PixelDoc` (layers, frames, .rypix, GIF), `PixelOps`, `PhotoOps` |
| `ui/` | `UiDesigner*` (scene, export, AI, app); `UiDocument` (`UiDocumentExport`, `UiDocumentLayout`); `AppRunner` (running a design as an app) |
| `flow/` | `FlowEditor`; `Flow` (`FlowExpression`, `FlowRunner`, `FlowBlocks`) |
| `shader/` | `.ryshader` node graph model, editor, validation and GLSL export. |
| `game/` | `SceneEditor*` (toolbar, inspector, objects, play, export, script); `GameRuntime` (the engine host; the engine is `resources/engine/ryte-engine.js`, see `docs/GAME-ENGINE.md`) |

## Keeping it maintainable

- `python3 scripts/maintenance.py` reports file sizes, long functions, repeated blocks, include cycles,
  untranslated widget text and translation gaps. It only reads; `report out.md` writes them all into one file.
  `status` also builds and runs `ctest` and `cargo test`.
- A file past 1,000 lines, or a function past about 150, is a candidate to split. Split it by responsibility, and
  give each file a name that says what it holds. Splitting just to make files smaller doesn't help.
- Code that two modules copy goes into one shared function in the lower module. For example, LSP and DAP framing
  is in `core/ContentLength`, and the OS key is `Tasks::osKey`. Add a test where the code reads untrusted input.
- Include what a file names and no more. Lists copied from another file slow every build.
- A refactor commit changes no behaviour. Fixes go in their own commits.
