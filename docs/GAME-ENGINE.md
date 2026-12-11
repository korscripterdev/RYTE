# RYTE's 2D game engine

Dev Studio's game scenes (`.ryscene`) run on RYTE's own engine, `resources/engine/ryte-engine.js`.
The same file runs in three places:

- **in the editor** — `GameRuntime` (`src/studio/GameRuntime.{h,cpp}`) hosts it in `QJSEngine`
  (Qt QML) for ▶ Play: input, a fixed-step update, the display list painted with `QPainter`, sounds;
- **in exported games** — *Export Game…* writes one HTML page with the engine, the scene and every
  picture and sound inlined, drawn on a `<canvas>`;
- **in tests** — `tests/tst_game.cpp` loads scenes, steps frames and checks positions, variables
  and collisions.

The engine has no access to files or the network. Assets are read by the host, only from the
scene's folder.

## Scene file

```json
{
  "formatVersion": 1, "name": "Level 1", "width": 960, "height": 540, "background": "#2a2f3a",
  "gravity": [0, 1400],
  "variables": { "score": 0, "lives": 3 },
  "assets": { "images": { "hero": "hero.png" }, "sounds": { "coin": "coin.wav" } },
  "templates": { "bullet": { "components": { … } } },
  "entities": [ { "id": "player", "name": "Player", "x": 200, "y": 380, "tags": ["player"],
                  "components": { … } } ]
}
```

`x`, `y` are the entity's centre in pixels, y down. `"screen": true` keeps an entity fixed on the
screen (a HUD) instead of in the world.

## Components

| component | fields |
|---|---|
| `shape` | `type` (`rect`, `circle`), `width`, `height` or `radius`, `color`, `round` |
| `sprite` | `image` (asset name), `width`, `height`, `color` (tint), `flipX`, `frames` (a sheet: `cols`, `rows`, `count`, `fps`, `playing`; named clips in `clips` — `"idle 0-3, run 4-9@12, jump 10-12 once"`, frame numbers left to right, `@fps` optional, `once` stops on the last frame — and the clip in `play`) |
| `animator` | `transitions`: `[{ "from": "idle", "to": "run", "if": "speed > 10" }]` switch the sprite's clip (`from` `*` = any). Checked in order every frame, the first match wins. Conditions see `vx`, `vy`, `speed`, `grounded`, `finished` (a `once` clip has ended), `state` and the game's names; an empty `if` waits for `finished`. The editor's **Animator** tab edits them and shows the playing state |
| `text` | `text` (`{score}` shows a variable), `size`, `color`, `align` |
| `body` | `type` (`dynamic` — falls and is pushed; `static` — solid; `kinematic` — moves by its speed only), `bounce`, `friction`, `gravityScale`, `drag`, `maxSpeed` |
| `collider` | `type` (`box`, `circle`), `width`, `height` or `radius`, `trigger` (reports, does not block) |
| `camera` | `follow`, `zoom`, `smooth` (0–1) |
| `tilemap` | `map` (rows of characters split by new lines or `\|`; `.` and space are empty; the entity is the top-left corner), `tileSize`, `colors` (`"#:#6b4f3a =:#2e8b57"`), `solid` (characters that block, default `#`; collisions report the tilemap entity), `tileset` (an image asset), `tilesetColumns`, `tilesetRows` (its grid) and `tiles` (`"#:0 =:5"`: the tileset tile each character draws, counted left to right, then down; characters without one use `colors`). The editor's **Tiles** tab paints the map with the mouse (brush, fill, erase) |
| `particles` | `rate` (per second), `life` (seconds), `speed`, `angle` (degrees, 0 = right, -90 = up), `spread`, `gravity`, `size`, `color`, `fade`, `emitting`, `max`, `offsetX`, `offsetY` |
| `behaviors` | ready-made behaviours, below |
| `events` | no-code events, below |
| `script` | JavaScript, below |

## Behaviours

| `type` | does | fields |
|---|---|---|
| `platformer` | ←/→ or A/D run, ↑/W/Space jumps when on the ground | `speed`, `jump` |
| `topdown` | arrows or WASD move in eight directions | `speed`, `turn` (face the way it moves) |
| `rotate` | spins | `speed` (degrees a second) |
| `move` | moves steadily | `vx`, `vy` |
| `follow` | walks towards another entity | `target` (its name), `speed`, `distance` |
| `wrap` | leaving one edge comes back on the other | — |
| `destroyOffscreen` | removed when far outside the view | `margin` |
| `blink` | blinks | `rate` |
| `spawner` | creates a template every few seconds | `template`, `interval` |
| `collectible` | touched by `by` (tag, default `player`): adds to a variable, plays a sound, disappears | `by`, `variable`, `amount`, `sound` |
| `hurt` | touching `target` takes from a variable; at 0 the scene restarts | `target`, `variable`, `amount`, `restart` |

## Events (no code)

`components.events` is a list of `{ "when": …, "if": …, "do": [actions] }`.

`when`: `start`, `update` (every frame), `key:ArrowUp` (pressed this frame), `keydown:a` (held),
`collide` or `collide:enemy` (with a tag or name), `click`, `every:2` (seconds).
`if` (optional) is an expression: numbers, `+ - * / %`, comparisons, `&& || !`, variables by name,
`self.x`, `other.vy`, `Player.y` (an entity by name), `mouse.x`, `time`, `width`, `height`, and the
functions `random(a, b)`, `randint(a, b)` (whole numbers, both ends included), `min`, `max`, `abs`,
`floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin`, `cos` and `atan2(y, x)` (degrees),
`distance(x1, y1, x2, y2)` and `count("tag")` (live entities with the tag). Any other call is an error.

Actions (`"action"`; `target` is `self` by default, or `other`, or another entity's name; numbers may
be expressions):

| action | fields |
|---|---|
| `setVar` / `addVar` | `name`, `value` |
| `move` / `moveTo` | `dx`, `dy` / `x`, `y` |
| `setVelocity` / `impulse` | `vx`, `vy` |
| `rotate` | `degrees` |
| `spawn` | `template`, `x`, `y`, `vx`, `vy` |
| `destroy`, `show`, `hide` | — |
| `setText` | `text` (`{score}` works) |
| `playAnim` | `name` (a clip of the sprite's `clips`; asking for the clip already playing keeps it going) |
| `burst` | `count` (particles at once from the target's `particles`) |
| `tween` | `property` (`x`, `y`, `rotation`, `scaleX`, `scaleY`, `alpha`), `to` (expression), `relative`, `seconds`, `ease` (`linear`, `easeIn`, `easeOut`, `easeInOut`, `bounce`, `back`); a new tween of the same value replaces the old one |
| `playMusic` | `sound`, `volume` (0–1), `loop` (default true); one track at a time |
| `stopMusic` | — |
| `setMusicVolume` | `volume` (0–1) |
| `playSound` | `sound` |
| `changeScene` / `restart` | `scene` (another `.ryscene` of the folder) / — |
| `log` | `text` |
| `shake` | `strength` (pixels), `seconds`; runs on real time, so it ends during slow motion too |
| `setTimeScale` | `value` (0–10; 1 normal, 0.3 slow motion, 0 pause) |
| `save` / `load` | — ; keeps `vars` as JSON (RYTE: one file per game folder in the app data, at most 1 MB; exported game: `localStorage`) |

## Debugging in the editor

While ▶ Play runs: **Pause** (F6) and **Step Frame** (F10, 1/60 s) hold the game; **● Breakpoint** on an
event (`"breakpoint": true`) pauses the game when that event runs, also when set while playing. The
events that ran in the last frame are highlighted in the Events list, and the **Watch** tab shows the
variables and the selected object's position and speed. The engine keeps `fired` (`{ id, event }` per
event that ran this frame) and `breakHit`; `snapshot()` returns both. Exported games ignore breakpoints.

## Scripts

`components.script` is JavaScript for one entity. It may define:

```js
function onStart(self, game) { }
function onUpdate(self, game, dt) { self.x += 50 * dt; }
function onCollide(self, other, game) { if (other.tags.includes('enemy')) game.vars.lives--; }
function onKey(self, key, game) { }
function onClick(self, game) { }
```

`game` offers `vars`, `time`, `width`, `height`, `camera`, `mouse`, `find(name)` (by name), `findAll(tag)`,
`spawn(template, x, y)`, `destroy(entity)`, `key(k)` (held), `keyPressed(k)` (this frame),
`playSound(name)`, `playMusic(name, loop, volume)`, `stopMusic()`, `setMusicVolume(v)`, `emit(entity, count)`, `changeScene(name)`, `log(text)`,
`save()`, `loadSave()` (true when a save was found) and `timeScale`. An entity has `x`, `y`, `vx`, `vy`,
`rotation`, `visible`, `tags`, `grounded`, `state` (free for your data) and `components`.
Errors appear in the editor's status line and the game keeps running.

## Physics

Axis-aligned boxes and circles; dynamic bodies get gravity (scene `gravity` × `gravityScale`),
are pushed out of static and other dynamic bodies, and set `grounded` when standing on something.
Triggers only report collisions. A frame's time step is capped at 0.1 s, so a slow machine slows the
game down instead of letting things pass through walls.

## Export

**Export Game…** writes the same engine with the scene and every asset (as data URLs) into one HTML5 page;
the *Web app (PWA)* target adds `manifest.webmanifest`, a cache-first `sw.js` (its cache name changes with
the page) and 192/512 px icons drawn from the scene, and the *itch.io* target zips the page as `index.html`.
Service workers need HTTPS or localhost, so the offline copy only starts from a web server. Code:
`src/studio/game/GameExport.cpp`.

## Limits

No rotated collision shapes, joints, audio mixing beyond sounds and one music track, or networking. The editor needs a build with Qt QML; without it scenes can be edited as data only.
