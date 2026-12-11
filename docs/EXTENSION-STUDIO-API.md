# Extensions and the Studio editors (`ryte.studio`)

Every Studio editor implements one interface (`src/office/common/Scriptable.h`): its content as JSON
(**state**) and changes as a list of JSON **operations**. Extensions reach it through `ryte.studio`,
and the AI uses the same interface. One `apply` is one undo step. If any operation fails, nothing
changes and the promise rejects with the reason.

```js
const ryte = require('ryte');

exports.activate = async (context) => {
	const info = await ryte.studio.info();              // { studio, kind, path, editable }
	if (info.kind === 'sheet') {
		const s = await ryte.studio.state({ range: 'A1:C10' });
		await ryte.studio.apply([{ op: 'set', cell: 'D1', value: '=SUM(A1:C1)' }]);
	}
};
```

## API

| Call | What it does |
|---|---|
| `info()` | The active tab: `studio` (`code`, `dev`, `designer`), `kind` (below, empty when it is not a Studio editor), `path`, `editable`. |
| `state(query?)` | The active editor's content as JSON; `query` narrows it (see each kind). |
| `apply(operations)` | Applies one operation or an array of them; resolves to a result object (`changed`, `created` ids…). |
| `switchTo(studio)` | `'code'`, `'dev'` or `'designer'`. |
| `open(path)` | Opens a file in RYTE (in the editor its type gets). |
| `create(kind, path)` | Writes a new empty file and opens it: `document` (.docx), `sheet` (.xlsx), `slides` (.pptx), `drawing` (.dxf), `model3d` (.ryscene3d), `video` (.ryvideo), `scene` (.ryscene). The path must not exist yet. |
| `registerSheetFunction(name, fn)` | Adds `=NAME(…)` to every spreadsheet. `fn(...args)` gets numbers, strings, booleans or `null`; it may be `async`. It returns a number, string or boolean (a string starting with `#` is an error value). Cells show `#BUSY!` until the first answer, then all open sheets recalculate; answers are cached by arguments. A thrown error shows `#EXT!`. Built-in names (SUM…) and another extension's names are refused (logged). |
| `registerProcessor(kind, id, title, fn)` | Adds a tool to *Studio: Run Extension Tool…* for editors of `kind` (or `'*'` for all). `fn(state)` gets the editor's state and returns operations to apply (or nothing). |
| `onDidChange(listener)` | Called with `{ kind, path, modified, studio }` when a Studio editor becomes modified or is saved. |
| `setStyleSheet(css)` | Qt style sheet rules over the whole RYTE window (for example `QTabBar::tab { … }`). One sheet per extension; `''` removes it. |
| `setWindowTitle(title)` | The window title (`title — RYTE`); `''` restores it. |

Everything an extension adds (sheet functions, tools, style sheet) is removed when it stops, is
disabled or the extension host restarts. Registrations return a `Disposable`.

## Kinds

### `document` — Word, Hancom, OpenDocument, RTF, HTML, Markdown, text

State: `text`, `paragraphs`, `characters`, `selection` (`start`, `end`). With `{ format: 'html' }` or
`{ format: 'markdown' }` the whole document comes in that format.

| op | fields |
|---|---|
| `insertText` | `text`, `at` (character position; default the cursor) |
| `replace` | `find`, `with`, `all` (bool) |
| `appendParagraph` | `text`, `style` (`normal`, `title`, `h1`…`h6`, `quote`, `code`) |
| `setHtml` / `setMarkdown` | `html` / `markdown` — replaces the content |
| `style` | `paragraph` (index), `style` |
| `format` | `start`, `end`, and any of `bold`, `italic`, `underline` (bool), `size` (pt), `color` (`#rrggbb`) |

### `sheet` — Excel

State: `sheets`, `sheet` (active), `range`, `values` (rows of evaluated values), `inputs` (what was
typed, formulas included), `current`, `selection`. Query: `sheet` (name), `range` (`A1:D20`).

| op | fields |
|---|---|
| `set` | `cell` (`B7`), `value` (number, bool or text; `=…` is a formula) |
| `setRange` | `range` (top-left start), `values` (array of rows) |
| `format` | `range`, any of `bold`, `italic`, `color`, `fill`, `align` (`left`, `center`, `right`), `numberFormat` (`0.00`, `#,##0`, `0%`, `yyyy-mm-dd`…) |
| `addSheet` / `renameSheet` / `activate` | `name` / `from`, `to` / `sheet` |
| `sort` | `range`, `column` (letter), `ascending`, `header` (bool) |

### `slides` — PowerPoint

State: `size`, `theme`, `current`, `slides` (each: `background`, `transition`, `notes`, `elements`
with `kind`, `role`, `x`, `y`, `width`, `height`, `text`, `shape`, `fill`).
Operations take `slide` (index, default the current one) and, for one element, `element` (index).

| op | fields |
|---|---|
| `addSlide` | `layout` (`title`, `titleContent`, `sectionHeader`, `twoContent`, `blank`), `at` |
| `deleteSlide` | — |
| `addText` | `text`, `x`, `y`, `width`, `height`, `size` |
| `addShape` | `shape` (`rect`, `roundRect`, `ellipse`, `triangle`, `diamond`, `rightArrow`, `star5`, `hexagon`, `line`), `fill`, `text`, rect |
| `setText` / `move` / `remove` | `element`; `text` / `x`, `y`, `width`, `height` |
| `notes` | `text` |
| `background` | `color` |
| `theme` | `id` |

### `model3d` — glTF, GLB, OBJ, STL, PLY, FBX, .ryscene3d

State: `objects` (each: `name`, `position`, `rotation`, `scale` as `[x, y, z]`, `color`, `visible`,
`vertices`, `triangles`), `selection`.

| op | fields |
|---|---|
| `add` | `primitive` (`cube`, `sphere`, `cylinder`, `cone`, `torus`, `plane`), `name`, `position`, `color` |
| `set` | `object` (index), any of `name`, `position`, `rotation` (degrees), `scale`, `color`, `visible` |
| `remove` / `duplicate` | `object` |

### `drawing` — DXF, DWG

State: `layers`, `layer` (current), `entities` (each: `kind`, `layer`, and `start` / `end`,
`points` / `closed`, `center` / `radius` / `start` / `end` angles, or `text`). Points are `[x, y]`.

| op | fields |
|---|---|
| `line` | `from`, `to`, `layer` |
| `polyline` | `points`, `closed` |
| `circle` / `arc` | `center`, `radius`, `start`, `end` (degrees, arcs) |
| `text` | `at`, `text`, `height` |
| `layer` | `name`, `color` (AutoCAD colour index 1–255) |
| `move` / `remove` | `entity` (index); `by` (`[dx, dy]`) |

### `audio` — sound

State: `rate`, `channels`, `frames`, `seconds`, `selection` (`[from, to]` seconds), `playhead`,
`markers`, `peakDb`, `lufs`, `path`. Edits use the selection, or the whole sound without one.

| op | fields |
|---|---|
| `select` | `from`, `to` (seconds) |
| `gain` / `normalize` | `db` (normalize: target peak) |
| `fadeIn` / `fadeOut` / `reverse` / `silence` / `delete` | — |
| `speed` / `stretch` / `pitch` | `factor` / `factor` / `semitones` |
| `eq` | `bands`: `[{ type: 'peak' \| 'lowshelf' \| 'highshelf' \| 'lowpass' \| 'highpass' \| 'notch', frequency, gain, q }]` |
| `compress` | `threshold` (dB), `ratio` |
| `reverb` | `room`, `wet` (0–1) |
| `samples` | `channel`, `data` (array of −1…1 floats) — replaces the selection |

### `video` — .ryvideo projects

State: the project JSON (`width`, `height`, `fps`, `tracks`, `clips` with `id`, `track`, `start`,
`in`, `out`, `file` or `text`, effects), `playhead`, `duration`, `selected`.

| op | fields |
|---|---|
| `addMedia` | `file`, `track`, `start` |
| `addTitle` | `text`, `start`, `duration` |
| `set` | `clip` (id) and clip properties |
| `split` | `clip`, `at` (seconds) |
| `remove` | `clip` |
| `playhead` | `at` |

### `scene` — game scenes (.ryscene)

State: the scene JSON (`width`, `height`, `background`, `gravity`, `variables`, `assets`, `templates`,
`entities` with `id`, `name`, `x`, `y`, `tags`, `screen` and `components` — `shape`, `sprite`, `text`,
`body`, `collider`, `camera`, `behaviors`, `events`, `script`), `selected`, `playing`. See
`docs/GAME-ENGINE.md`. An event with `"breakpoint": true` pauses the game in the editor when it runs.

While the game plays, the state also has `paused` and `live`: the running game's `time`, `frame`,
`vars`, `entities` (`id`, `name`, `x`, `y`, `vx`, `vy`, `grounded`), `fired` (the events that ran in
the last frame, `{ id, event }` with the event's index), `breakHit` (the breakpoint it stopped at)
and `errors`. Read it to check what a change really does.

| op | fields |
|---|---|
| `add` | `entity` (object; an `id` is made when missing) |
| `set` | `id`, `entity` (fields to change; `components` are merged) |
| `remove` | `id` |
| `scene` | `values` (scene fields such as `width`, `height`, `background`, `gravity`, `variables`) |
| `play` / `stop` | — (`play` starts after this call returns: send pause and step in the next call) |
| `pause` / `resume` | — (the running game) |
| `step` | `frames` (1–600; runs them and pauses; stops early at a breakpoint) |

### `image` — Pixel Studio (.rypix, PNG and other pictures)

State: `width`, `height`, `fps`, `frames`, `layers` (`name`, `visible`, `opacity`, `blend`),
`frame`, `layer`. Query: `{ pixels: true, x, y, w, h, frame, layer }` adds `#aarrggbb` rows (at most
256×256); `{ png: true, frame }` adds the frame as base64 PNG.
Operations take `frame` and `layer` (default the current ones); a region is `x`, `y`, `w`, `h`
(default the whole picture).

| op | fields |
|---|---|
| `setPixels` | `pixels`: `[{ x, y, color }]` |
| `fillRect` / `clear` | region, `color` |
| `filter` | `name`: `blur` (`radius`), `sharpen` (`amount`, `radius`, `threshold`), `noise`, `median`, `emboss`, `edges`, `pixelate` (`cell`), `vignette`, `motionBlur` (`angle`, `distance`), `oilPaint`, `levels`, `curves` (`points`: `[[in, out]…]`), `hueSaturation`, `colorBalance`, `exposure` (`stops`), `vibrance`, `temperature`, `threshold`, `posterize`, `sepia`, `autoLevels`, `heal`; region |
| `gradient` | `from`, `to`, `angle`, `radial`, region |
| `text` | `text`, `x`, `y`, `size`, `font`, `bold`, `color`, `shadow` |
| `drawImage` | `png` (base64), `x`, `y`, `w`, `h` |
| `addLayer` / `removeLayer` / `setLayer` | `name` / — / `name`, `visible`, `opacity`, `blend` |
| `addFrame` / `removeFrame` | `copy` / — |
| `resizeCanvas` | `width`, `height`, `centre` |
| `setFps` / `select` | `fps` / `frame`, `layer` |

### `vector` — SVG in the Vector Editor

State: `width`, `height`, `viewBox` of the drawing and `shapes` — each drawable shape in document
order with `index`, `tag` (path, rect, circle, ellipse, line, polyline, polygon, text), `id`, `d` (its
outline as absolute path data: M, L, Q, C, Z; empty for a text), `fill`, `stroke`, `strokeWidth`, `transform`,
`text` (the words of a text).
Indexes refer to the state before the apply; groups, gradients, text and styles are kept as written.

| op | fields |
|---|---|
| `addPath` | `d`, optional `fill` (default `none`), `stroke` (default `#000000`), `strokeWidth` |
| `setPath` | `index`, `d` (a shape that is not a path becomes one, keeping its other attributes) |
| `setStyle` | `index`, any of `fill`, `stroke`, `strokeWidth` |
| `delete` | `index` |

### `ui` — UI designs (.ryui)

State: the `.ryui` JSON (`title`, `width`, `height`, `background`, `elements`, `window`, `script`),
`selected`. Each operation is a change set — `{ add: [element…], update: [{ id, …properties }],
remove: [id…], screen: { width, height, background } }` — and may also carry `window` (app window
settings) and `script` (the app script).

## Messages (for other hosts)

`ryte/studio/info`, `state`, `apply`, `switch`, `open`, `create`, `styleSheet`, `windowTitle`,
`sheetFunction/register|unregister`, `processor/register|unregister` go from the extension host to
RYTE (`src/ui/MainWindowStudioApi.cpp`); `studio/sheetFunction/call`, `studio/processor/run` and
`studio/changed` go from RYTE to the host (`src/exthost/prelude.js`).
