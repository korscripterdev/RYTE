# Source layout: Studio features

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
| `codec/` | everything that reads or writes media, with Qt's media backend that ships with RYTE (no FFmpeg to install): `MediaInfo`, `MediaProbe`, `AudioDecoder`, `AudioEncoder`, `MediaWriter` (sound and pictures into MP4, MP3, M4A, FLAC…), `VideoFrameReader` (exact frames by seeking, or every frame in order) |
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
| `game/` | `SceneEditor*` (toolbar, inspector, objects, play, export, script); `GameRuntime` (the engine host; the engine is `resources/engine/ryte-engine.js`, see `docs/GAME-ENGINE.md`) |
