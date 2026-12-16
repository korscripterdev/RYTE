# Getting Started

RYTE is a native code editor. Everything is built in — there are no extensions to install.

- **Open a folder**: File › Open Folder… (Ctrl+K Ctrl+O), drag a folder onto the window, or pick one under *Recent* on the Welcome page. The folder becomes the workspace: the explorer, search, Git, language servers, build tools and the terminal all work inside it.
- **Open a file**: click it in the explorer, use Quick Open (Ctrl+P), File › Open File… (Ctrl+O), or drag it onto the window.
- **Find any command**: the Command Palette (Ctrl+Shift+P) lists every command with its shortcut. Type a few letters to filter.
- **Change anything**: Settings (Ctrl+,) holds every option. The Theme Studio changes how RYTE looks.
- RYTE remembers the open folder, files, layout and window size and restores them next time (*Settings › Workbench › Restore Session*).

## Agents, build fixes and MCP

- **AI Workspace** (*AI: Open Agent Workspace*): add an agent, assign a task, choose a CLI and model, then **Connect Account** and **Check Connection**. Sign-in uses the provider's official window. Agents of the same provider use its current CLI account. **Start Team** runs assignments in order; **Forward Result…** passes a result to another agent. The AI chat's **Switch Agent** selector changes the conversation; **Default AI Chat** returns to API chat.
- **Build Agent: Build and Fix with AI** builds the project and sends errors to the AI to fix, then rebuilds up to the configured attempt limit. Open a project and configure the AI first. Review the AI's file/command permissions; **Build Agent: Stop** cancels.
- **AI CLI: Give Agents RYTE's Tools (MCP)…** copies the setup command for the selected official CLI. Run it once in a terminal; `ryte-mcp` exposes RYTE text tools and executable analysis, limited to files inside the agent's working folder. This does not grant the agent every RYTE permission.
- **AI Screen** — the AI tests in its own RYTE: the tools `app_start`, `app_screenshot`, `app_click`, `app_type`, `app_key`, `app_scroll`, `app_drag`, `app_command`, `app_open`, `app_wait` and `app_stop` (in the AI chat, and in `ryte-mcp` for Claude Code, Gemini CLI and Codex) start a hidden copy of RYTE (offscreen, with its own settings), look at it and click or type, getting a picture after every step. It never moves your mouse or types into your windows. The **AI Screen** tab opens beside your code by itself and shows that copy live, where it last clicked and every step; **Stop the AI's RYTE** ends it (*AI: Watch the AI Screen* opens the tab). The AI chat asks once per chat first, because inside that copy the AI can do what RYTE does, such as editing files of the folder it opens. `app` picks the RYTE executable, so a fresh build can be tested. Only RYTE itself can be driven, including Dev Studio screens, flows and games run inside it; other programs cannot. AI chat models must accept pictures; the newest three are sent.
- **AI plays your apps** (macOS and Windows): the tools `win_start` (a .app, an executable or a shell command such as `cargo run`), `win_screenshot`, `win_click`, `win_type`, `win_key` (`hold_ms` holds a key, for games), `win_scroll`, `win_drag`, `win_wait` and `win_stop` let the AI build a program, start it, look at its window and click and press keys in it. RYTE adds an invisible screen and puts the program's window there, so it does not appear on your screen, and keys go to that program only. macOS does not let mouse input reach one program alone, so for each click your pointer jumps to the invisible screen and straight back (a few hundredths of a second); the program is sent back behind your app afterwards, so your typing is not interrupted. No virtual machine is used: no extra disk, and memory only for the program itself. You watch it live in the **AI Screen** tab, bring the window to your screen with **Show the Window** and stop it with **Stop the app**; quitting RYTE quits it too. The AI chat asks once per chat. In the AI Workspace, set an agent's **Access** to **Build, run and play apps**: it then runs commands without asking and gets these tools through `ryte-mcp` (Claude, Gemini and Codex CLIs), and is told to start windowed programs only with `win_start`; use it only in folders you trust. The program runs on this computer with your permissions. macOS must allow RYTE **Screen Recording** and **Accessibility** in System Settings › Privacy & Security; the first try opens the prompts. A rebuilt RYTE may need to be allowed again. For Gemini, RYTE installs itself as a Gemini extension (`~/.gemini/extensions/ryte`) when such an agent starts; Gemini uses it only in folders you trust, and deleting that folder removes it. If such an agent launches a windowed program itself instead of using win_start, RYTE moves that window to the invisible screen too, so it never lands on your screen. On Windows RYTE moves the window off every monitor instead of adding a screen, and sends clicks and keys as window messages, so there is no pointer jump and no extra permission is needed; capture can be black for some GPU/DirectX game windows, and games that read raw input may not receive the keys.

## WebRTC pair programming

Requires Qt WebEngine. From Collaborate (also in the lightning Lab menu), the host opens a project, chooses **Host WebRTC Pair Programming…**, starts hosting and presses **Create Invitation**. The guest chooses **Join WebRTC Pair Programming…**, pastes that token and presses **Create Answer**. Send the answer back privately; the host pastes it and presses **Connect with Answer**, then approves the guest. Files, concurrent edits and cursors use an encrypted data channel. **Open a Shared File…** opens more files; **Leave Session** disconnects. Closing the pairing window before connection cancels; after connection it stays active.

No public relay is provided. Across NAT, configure a STUN/TURN URL and any TURN username/password before creating tokens; credentials are not saved. Tokens include addresses and folder access: share privately. Pairing times out after five minutes; after failure create fresh tokens. One host and one guest; no terminal, audio or video sharing. TCP collaboration remains available separately and needs SSH/VPN on untrusted networks.

## Game additions and UI styles

- Save a `.ryscene`, then use **New Behaviour Plugin…** in the scene toolbar's more menu. Edit `plugins/<name>.js`, save it and choose its **(plugin)** entry in **Add Behaviour**. `RyteEngine.defineBehavior` defines inspector fields and `update(entity, settings, dt, game)` / `collide(entity, settings, other, game)` callbacks. Restart Play after changes. Plugins travel with HTML and desktop exports; share the plugins folder with scene source. See `docs/GAME-ENGINE.md`, Plugins.
- **Scene Settings** controls lighting darkness; a **Light** component adds colour/radius/brightness without wall shadows. **Parallax** changes camera movement (0 = screen, 1 = normal); sprite tiling repeats backgrounds. **Lock Layers…** prevents picking/dragging those layers. **Pathfinding** follows a named object around solid tilemap cells.
- In **Timeline**, choose a time, move the object and add keys from its current values; keys interpolate linearly. **Assets** lets you drag pictures into the scene or double-click to change a sprite. **Export Game… › Desktop program** packages the player, scene and assets; deployment tools bundle Qt, otherwise Qt must be installed on the target.
- In the UI editor, **Copy Style** remembers the selection's colours, border, corners, font and shadow. Select targets and **Paste Style**; one Undo restores the whole paste.


## Opening files

| What you open | Where it opens |
|---|---|
| Source code and text | The code editor with syntax highlighting for 350+ languages |
| Images (png, jpg, gif, bmp, webp, ico, icns, tiff, tga…) | The image viewer |
| SVG | You choose: the image viewer or the code editor (*Files › Open SVG Files*). Right-click switches with **Open as Code** / **Open as Image** |
| PDF | The PDF viewer |
| Fonts (ttf, otf, ttc, woff, woff2) | The font viewer |
| Audio (mp3, wav, ogg, opus, flac, aac, m4a, wma, aiff…) | The audio player |
| Video (mp4, mkv, webm, avi, mov, wmv, flv, mpg…) | The video player |
| Binary or unreadable files | A notice page with **Open Anyway** |

Files larger than *Files › Largest File to Open* are not opened as text.

## Workspace Home and .ryproj projects

- **Workspace Home** is the start page: New Project (templates: empty, C++ with CMake, Python, web page), Open Project, open a folder or file, Restore Last Session, the recent projects with a search box, Settings and Extensions. *Help › Welcome* shows it again.
- *Settings › Workbench › Startup* chooses what appears at start: Workspace Home, Last Project (even when Restore Session is off), Code Studio (an empty editor) or Chosen Project (*Startup Project*: a .ryproj, folder or .code-workspace).
- A **.ryproj** file describes a project for every Studio: name, type, id, the source / scene / asset / doc folders, per-platform build settings, plugins and dependencies. It is JSON meant for version control; your layout, AI chats and backups are never stored in it, nor are passwords, tokens or API keys (such keys are dropped). Double-click it or use *File › Open Project…*. Paths must stay inside the project; a file from a newer RYTE is refused, an older one is updated with the original kept as `.v0.bak`. Opening a project runs and installs nothing: listed plugins are only shown.
- *File › Project: Create .ryproj for This Folder* turns an existing folder into a project; only the new file is written.

## Studios

**Code**, **Dev** and **Designer** at the top switch Studios (also *View › Studio* and the command palette). Switching goes to that Studio's last tab; nothing is closed or reloaded, so cursors, zoom and unsaved changes stay. The highlighted Studio follows the active tab.
- **Code Studio**: the editor and everything else in RYTE.
- **Dev Studio workspace**: choosing **Dev** swaps the code tools for Dev Studio's own side bar. It shows the open folder as a project — **Screens** (`.ryui`), **Flows** (`.ryflow`), **Scenes** (`.ryscene`) and **Assets** (pictures, sounds, `plugins/*.js`) — with **Run** (runs the open screen as an app, runs the open flow, or plays the open scene) and **+ Screen / + Flow / + Scene**, which create a file in the project folder and open it. The start page asks *What will you make?* with tiles for an app screen, a flow and a 2D game, plus your recent Dev files. Choosing **Code** brings back the activity bar and side views.
- **Hackable Studio** (the **Hackable** button, *Studio: Hackable Studio*, Ctrl+Alt+4): reversing and security analysis in one workspace, for software you own or may analyse. Its side bar lists the programs in the open folder (ELF, PE and Mach-O by their header, plus .jar, .class, .apk and .dex; double-click to reverse one) and the tools: **Reverse**, **Hex**, **Secrets**, **Vulnerabilities**, **Semgrep**, **Git History**, **Java / JAR** and **APK**. The start page asks *What will you take apart?* with tiles for the same tools and recent programs. The reversing workspace, binary views and the Hex Editor open in it; choosing **Code** brings the code tools back.
- **Dev Studio › UI Designer** (`.ryui`): add text, buttons, boxes, inputs and images; drag them (they snap to an 8-pixel grid; Alt drags freely); edit name, text, position, size, font, colours, border, corner radius, opacity and rotation on the right; order the layers; undo and redo; choose a screen size; **Preview** or **Export HTML…** writes a standalone page next to the file.
- **Designer Studio › Pixel Studio** (PNG): pencil (B), eraser (E), line (L), fill (G) and colour picker (I); the right button erases; a palette and any colour with transparency; mirror drawing, pixel grid, zoom (Ctrl+wheel), undo and redo. *Designer Studio: Open Image in Pixel Studio…* edits the image on screen.
  - **Layers and frames**: the *Layers* list on the right (tick to show or hide, double-click to rename, + − ↑ ↓); below the canvas step through frames, **+ Frame** copies the current one, **Onion Skin** shows the frame before faintly, **Play** at the chosen fps, **Export Sprite Sheet…** puts every frame side by side in one PNG. Layers and frames are saved in a **.rypix** file; saving a layered picture as PNG asks first (*Save as .rypix* or *Flatten to PNG*). Up to 64 layers, 256 frames and 12000×12000.
  - **Drawing and editing**: the brush size box sets the pencil and eraser width; with a pen tablet, pressure makes it thinner. **Select** (M) drags a rectangle (a click clears it); **Move** (V) drags the selected pixels, or the whole layer. **Edit** holds Select All (Ctrl+A), Deselect (Ctrl+Shift+A), Copy, Cut, Paste (pasted pixels arrive selected, ready to move), Delete Pixels, Flip Horizontally / Vertically, Rotate 90° Clockwise (square selection or canvas) and **Canvas Size…** (keeps the picture at the top-left or centred). Each layer has an **Opacity** and a **Blend** mode (Normal, Multiply, Screen, Overlay, Add, Darken, Lighten). **Export GIF…** writes a looping animated GIF of every frame; GIF allows 255 colours per frame and no half-transparency, and RYTE tells you when colours had to be merged.
- **UI Designer extras**: *Gradient to* (with *Gradient angle*) gives a background a linear gradient, *Shadow blur* a soft drop shadow; both appear in Preview and the exported HTML.
- **UI Designer layout**: Ctrl-click (⌘-click on macOS) or drag on empty space to select several elements (Ctrl/Shift-click in the layer list too); dragging moves them together. **Align** lines them up (left, centres, right, top, middle, bottom; one element lines up with the screen) or distributes three or more evenly; **Arrange** places them in a row, a column or a grid with the gap you choose. **Anchor (horizontal / vertical)** says what an element keeps when the screen size changes: its left or right margin, its place from the centre, or both edges (stretch). Changing the screen size (including *Custom…*) moves anchored elements, the exported HTML follows the browser window when anything is anchored, and **Export QML…** (*Dev Studio: Export QML…*) writes a Qt Quick file with the same anchors, gradients and shadows that runs with `qml`. Drag the square at the bottom right of a selected element to resize it (snapped to the grid; Alt resizes freely), and right-click the canvas for Duplicate, Delete, To Front, To Back, Align and Arrange.
- **Studio AI chats**: the AI chat follows the Studio (its title shows *DEV STUDIO* or *DESIGNER STUDIO*), and each Studio keeps its own chats; the history (🕘) lists the current Studio's chats with a search box, *Rename Chat…* and *Delete Chat*. In Dev Studio the AI sees the open UI design and can change it: it shows the changes (added, changed, removed elements) and applies them only after you agree (*Settings › AI › Permission: Edit Files* set to *Allow all* skips the question); everything is one undo step. In Designer Studio the AI sees the picture's size and colours and gives advice; it does not draw.
Documents, spreadsheets, slides, 3D models, CAD drawings, sound, video and game scenes open in their own editors (see *Editors* below); with *Settings › Office, 3D & CAD › Edit Documents, Sheets, Slides, 3D and CAD* off, documents, 3D and drawings open in the read-only viewers described under *Flows, documents…*.

## Recovery Center and .rypack

- **Recovery Center** (*File › Workspace: Recovery Center*, or the link on Workspace Home) keeps **snapshots** of the whole project. When a `.ryproj` project opens, RYTE saves one automatically (at most once an hour; *Settings › Workbench*); **Create Checkpoint…** saves one with your own name, and checkpoints are never pruned. Pick a snapshot to see what changed, deleted or is new since; double-click a file for a diff. **Restore Selected Files** or **Restore Whole Project** first saves the current state as a snapshot, then puts files back; files added later are never deleted. **Check for Damage** verifies every stored file. Snapshots live in `.ryte/snapshots` inside the project (kept out of Git), and each file content is stored once.
- **.rypack**: *File › Workspace: Export Project as .rypack…* packs the project into one file to move or share. It lists what goes in first; Git data, build output, dependency folders, links, snapshots and files that look like secrets (`.env`, keys, certificates) stay out. *Workspace: Import .rypack…* (or opening a .rypack) asks where to put it, says which existing files would be replaced, checks every path, size and SHA-256 checksum before writing anything, and runs nothing; then the project opens.
- **AI changes and backups in the Recovery Center**: the files the AI chat wrote, edited or deleted in this project appear in the same timeline as the snapshots (marked ✦); double-click shows before and after, **Undo AI Change** puts the file back (asking first when it changed again since). **Backup › Back Up…** copies new snapshots to a folder you choose (a cloud-synced folder such as iCloud Drive, Dropbox or OneDrive, a network share or a disk); after that every automatic snapshot is copied there too. **Bring Back from Backup…** takes snapshots back into a project after checking every file's SHA-256.

## Log Center

- **Log Center** (*File › Workspace: Log Center*, Ctrl+Alt+Shift+L) shows what RYTE records: commands, studios and workspaces, builds, file saves, AI requests (never what was said), extensions, network requests, snapshots, Qt messages, memory and CPU, and crashes. Events come in live. **Pause** stops the view while recording goes on. **Clear** empties the view, but the files keep everything. The session list opens earlier sessions and archives.
- **Finding events:** filter by level, category, studio, project and time. Search for text or a regular expression (Ctrl+F), with or without matching case; matches are highlighted. **Statistics** counts events by level, category, module and minute; click a bar to filter. F2 bookmarks an event, F4 opens its source, and you can copy events as text or JSON.
- **Details:** the fields, structured data as a tree, the stack trace (double-click a frame to open it) and related events.
- **General and private logs:** the general log (on) keeps the same events with your user name, paths, IP and e-mail addresses, project names, keys and tokens masked. It is the one to share. The private full log (off) keeps everything. Only your account can read it, and older parts are archived encrypted with a key in the system key store. RYTE asks for your consent before turning it on. **Compare** shows one event in both logs. Passwords and keys are never written, only their length and form.
- **Files:** they are in the logs folder (the folder button, or *Settings › Logging › Logs Folder*): `full/general`, `full/private`, one file per category and per project, crash reports and diagnostics. Logs are rotated by size and by day, finished sessions are compressed, and old logs are removed after the retention period or above the size limit (*Settings › Logging*, applied at once). **Export** writes what the filters keep as TXT, LOG, JSONL, JSON, CSV, HTML, or a ZIP with a diagnostics report. RYTE never sends logs anywhere; a file you can share exists only when you export one.
- **Crashes:** a crash leaves a report with the last events in `crashes/`. If RYTE was stopped without quitting, the next start writes down what happened last. *⋯ › Crash Reports…* opens them.
- **Commands:** `COMMAND.LOG.OPEN`, `COMMAND.LOG.SEARCH "text" regex=true`, `COMMAND.LOG.FILTER WARNING`, `COMMAND.LOG.EXPORT log.html`, `COMMAND.LOG.SESSION.LIST`, `COMMAND.LOG.CRASH.OPEN` and more; `COMMAND.LOG.HELP` lists them all. Extensions write through `ryte.log`.

## Flows, documents, 3D, drawings, sound and Android

- **Studios**: **Ctrl+Alt+1 / 2 / 3** switch to Code, Dev and Designer; *Studio: Open Dev (Designer) Studio in New Window* opens that Studio beside this one. Pictures, fonts, sounds, videos, 3D models and drawings open in the Designer Studio, UI designs and flows in the Dev Studio (*Settings › Workbench › Studio Follows the File*). Click the Studio you are already in to open its start page: its **New …** buttons make a file at once (in the open folder, or Documents) — *New Game Scene*, *New Vector Drawing (SVG)*, *New UI Design*, *New Pixel Art* and more.
- **UI Designer containers and screens**: *Arrange › Group into Row / Column / Wrapping Container* puts the selected elements in a box that places them in order (*Layout of children*, *Gap*, *Padding*); moving the box moves what is inside, and containers can sit in containers. *On click, go to* links an element to another `.ryui` of the same folder: Preview and the exported HTML open that screen, React calls `onNavigate(screen)`, QML emits `navigate(screen)`. **Export React…** writes a `.jsx` function component.
- **Pixel Studio tools**: **Brush** (P) paints soft, anti-aliased strokes; **Lasso** (Q) selects any shape; **Wand** (W) selects an area of one colour within *Tolerance* (*Contiguous* off: that colour everywhere); Shift adds to a selection, *Edit › Invert Selection* flips it. *Edit › Transform…* (Ctrl+T) scales and rotates the selection at any angle (sharp or smooth), *Adjust Colours…* changes brightness, contrast and saturation with a live preview; *Invert Colours*, *Grayscale* and *Blur…* too. *Load Palette…* reads GIMP `.gpl`, JASC `.pal` and `.hex` palettes. Animated GIFs open with every frame and save back as GIF.
- **Flows** (*Dev Studio: New Flow*, `.ryflow`): a program drawn as steps — Print, Set Variable, If, While, End — wired by dragging from a step's dots to the next step. Expressions are Python (`x + 1`, `'Hi ' + name`, `x % 2 == 0`, `len()`, `round()`…). **Run** (F5), **Step** (F10), **Breakpoint** (F9) and **Stop** run it here; the Run tab shows what it printed and every variable, and the running step is highlighted. **Blocks** shows the same program as nested blocks (if / then / else, while); **Export Python…** writes a script that prints the same.
- **Shaders** (*Dev Studio: New Shader*, `.ryshader`): build a fragment shader from nodes — `uv`, `time`, `float`, `color`, maths (`mix`, `add`, `mul`, `sin`, `fract`, `length`) and an `output` — by wiring each node's output into another's input. The graph is turned into GLSL and runs live on a quad while you edit; **Copy GLSL** and **Export…** write the `.frag` file.
- **Documents** (read-only): **.docx**, **.hwpx** and **.hwp** (HWP 5, not password-protected or distribution documents) show their text, headings, bold / italic, lists and tables; **.xlsx** shows each sheet as a table; **.pptx** each slide's text. **Export…** saves Markdown, HTML or CSV. Pictures, page layout and slide design are not shown.
- **3D models**: **.obj**, **.stl** and **.ply** open in a viewer: drag to turn, wheel to zoom, double-click to reset; **Wireframe** and **Export PNG…**. Only the shape is read.
- **CAD drawings**: **.dxf** (text DXF) shows lines, circles, arcs, polylines, ellipses, points and text in their layer colours; drag to pan, wheel to zoom about the mouse, tick layers on and off, **Export…** to SVG or PNG. Hatches, dimensions and blocks are listed as not drawn.
- **Sound and video**: *Designer Studio: Show Waveform* draws a sound; drag across it and **Cut Out Selection…** saves that part. *Designer Studio: Trim Sound or Video…* cuts any sound or video exactly. Every format (WAV, MP3, M4A, FLAC, OGG, Opus, MP4, MOV…) is read and written inside RYTE, so nothing has to be installed.
- **Android** (*Android: Devices and Logcat*): the devices and emulators adb sees, a live logcat with a minimum level and a text filter, **Install APK…** and **Screenshot** (saved to Pictures and opened). It needs adb from the Android SDK platform-tools.
- **APK tools** (apktool): right-click an `.apk` › **Decode APK (apktool)** unpacks it next to itself (manifest, resources, smali); right-click the decoded folder › **Build APK (apktool)** builds `dist/<name>-unsigned.apk`, and when the Android SDK build-tools (zipalign, apksigner) and `~/.android/debug.keystore` are there it is aligned and signed with the debug key as `dist/<name>.apk`. The same is in *Android: Decode APK (apktool)…* and *Android: Build APK from Decoded Folder (apktool)…*. apktool comes from apktool.org (`brew install apktool`).

## Editors: documents, sheets, slides, 3D, CAD, sound, video and games

New files: *Designer Studio: New Document… / New Spreadsheet… / New Presentation… / New CAD Drawing… / New 3D Scene… / New Video Project…* and *Dev Studio: New Game Scene…*. Every editor has undo and redo, and saves with Ctrl+S.
- **Documents** (.docx; also opens .doc, .hwp, .hwpx, .odt, .rtf, .html, .md and .txt): paragraph styles (Title, Heading 1–6, Quote, Code), font and size, bold, italic, underline, strikethrough, subscript and superscript, text and highlight colour, alignment, line and paragraph spacing, bulleted and numbered lists, indent, tables (rows, columns, merge and split cells), pictures, links, page breaks, special characters, find and replace, and a word count. It saves .docx and exports PDF, ODT, HTML, Markdown and text. Formats RYTE cannot write (.doc, .hwp, .hwpx, .rtf) ask for a new file when saved.
- **Spreadsheets** (.xlsx, .xlsm; .xls opens too): formulas with about 140 functions (SUM, IF, VLOOKUP, XLOOKUP, SUMIFS, COUNTIFS, TEXT, dates, text and statistics), a formula bar with a name box, number formats, fonts, colours, borders, alignment, wrapping, merged cells, column widths, fill down / right and series, AutoSum, inserting and deleting rows and columns (formulas follow), sort, filter, find and replace, charts (columns, lines, pie, bars; saved as PNG) and several sheets. Copy and paste shifts relative references. It saves .xlsx, CSV, TSV and HTML.
- **Presentations** (.pptx; .ppt opens its text): slides with layouts and themes, text boxes, shapes and pictures; drag, resize with snapping, double-click to edit text; speaker notes; **Present** (F5 from the start, Shift+F5 from this slide) with fade, push and wipe transitions; export PDF, PNG pictures of each slide and a Markdown outline.
- **3D** (.glb, .gltf, .obj, .stl, .ply, .fbx and .ryscene3d): objects with position, rotation, scale and colour; drag to turn, right-drag to pan, wheel to zoom; **G / R / S** move, rotate and scale the selection by dragging, **X / Y / Z** lock an axis, F fits; primitives (cube, sphere, cylinder, cone, torus, plane); import models; mesh tools (merge, flip normals, origin to centre, drop to floor, apply transform). It saves GLB, glTF, OBJ (with MTL), STL, PLY and .ryscene3d; FBX is read only.
- **CAD** (.dxf; .dwg through the free ODA File Converter or LibreDWG, set under *Settings › Office, 3D & CAD › DWG Converter*): draw lines, polylines, rectangles, circles, arcs, text and points; snap to the grid and to ends, middles and centres, ortho (F8), typed points (`x,y` or `@dx,dy`), measure; select by clicking or a box and drag to move (Ctrl copies); move, copy, rotate, scale, mirror and rectangular array; layers (show, colour, current). It exports DXF R12, DWG, SVG, PNG and PDF.
- **Audio editor** (WAV, MP3, M4A/AAC, FLAC, OGG Vorbis, Opus, WMA, WavPack and the sound of videos, all read inside RYTE; *Settings › Audio & Video › Open Sound in the Audio Editor*): waveform and spectral views, zoom, selections and markers, recording from the microphone, cut, copy, paste, mix paste, silence and trim; effects with a preview: amplify, normalize (peak or RMS), fades, reverse, invert, DC removal, speed, time stretch and pitch shift that keep the other, parametric EQ, compressor, hard limiter, noise gate, noise reduction (capture a noise print first), reverb, echo, pan, stereo width, mono, swap channels and sample-rate conversion; tone and noise generators; statistics with LUFS loudness, and a frequency analysis. It saves WAV, MP3, M4A (AAC) and FLAC; a format it cannot write (Opus, WMA…) is saved as a new file.
- **Video editor** (.ryvideo; *Designer Studio: Edit This Video in the Video Editor* starts one from a video): video and audio tracks, clips from the media list, move, trim, split (S), close gaps, snapping, muting and hiding tracks, titles and colour cards, fades, brightness, contrast, saturation, speed, volume and transitions; frame previews and a quick preview from the playhead; export MP4 (H.264 with AAC sound), an animated GIF, a PNG of a frame, or the sound alone (WAV, MP3, M4A, FLAC).
- **Pixel Studio › Photo**: blur, unsharp mask, noise, median, emboss, edges, pixelate, vignette, motion blur and oil paint; levels, curves, hue / saturation, colour balance, exposure, vibrance, temperature / tint, threshold, posterize, sepia and auto levels; gradients, healing, text, image size and crop to selection. Pictures can be up to 12000×12000.

**Media backend compatibility.** The audio/video editors use Qt’s FFmpeg plugin when available. Qt builds with only a native backend need `ffmpeg` and `ffprobe` on PATH (macOS also checks the Homebrew locations) for media export, stream metadata and video frame reading. WAV editing and GIF/PNG export remain built in. The fallback streams video through a bounded local connection and uses temporary disk space for sound during combined video/audio export. Cancellation or encoder failure preserves the existing destination file.

- **Vector Editor** (SVG): right-click an `.svg` › **Edit in Vector Editor**, *Designer Studio: Edit SVG in Vector Editor…* or *Designer Studio: New Vector Drawing…*. **Select** (V) a shape and drag it, its nodes (squares) or curve handles (circles); Delete removes the chosen node, or the shape when no node is chosen. **Pen** (P): click for corners, drag for smooth curves, click the first node to close, Enter or a double-click finishes. **Fill…**, **No Fill**, **Stroke…** and the width box style the selection; the wheel zooms, the middle button pans, and every change can be undone. Rectangles, circles, ellipses, lines and polygons become paths when you edit them; groups and their transforms, gradients, text and styles stay as written. The AI and extensions edit it too (kind `vector`). Shift-click picks more shapes: drag one to move them all, **Combine** them (*Unite*, *Subtract Front from Back*, *Keep Overlap*; curves come out as many short lines) or **Align** them (one shape aligns with the page). Shapes inside nested `<svg>` elements edit in place. **Text** (T) places a text with a click; drag it to move it, double-click it (or click it with the Text tool) to change the words. **Layers** on the right lists the shapes from the top: pick one, move it forward or backward, or hide it.
- **Game scenes** (Dev Studio, `.ryscene`): RYTE's own 2D game engine. Place objects (shapes, sprites, text) and give them components: a body with gravity, a collider, a camera, or *fixed on screen* for a HUD. Add ready-made behaviours (platformer or top-down player, rotate, move, follow, wrap, destroy off-screen, blink, spawner, collectible, hurt), write events without code — when *start*, *every frame*, *key pressed / held*, *collides with a tag*, *clicked*, or *every N seconds*, optionally *only if* an expression is true, do *set / add to a variable, move, move to, set velocity, impulse, rotate, spawn from a template, destroy, play a sound, set text, show, hide, change scene, restart* — or write JavaScript per object (`onStart`, `onUpdate`, `onCollide`, `onKey`, `onClick`). **Play Game** (F5) runs it inside RYTE, Esc stops; **Export Game…** writes one HTML5 page with the game, the engine and every asset, a web app (PWA) folder that players can install and play offline once it is on an HTTPS server, or a zip for itch.io; it checks for missing assets first. A sprite sheet can hold named animations (*Animations*: `idle 0-3, run 4-9@12, jump 10-12 once`); *Start animation* picks the first one and the *Play animation* action switches clips. A **Tilemap** draws a level from rows of characters (`#` walls collide; colours per character), **Particles** make fire, smoke or sparks (*Burst of particles* fires many at once), and *Play music*, *Stop music* and *Set music volume* handle a looping background track. *Animate a value (tween)* moves, scales, turns or fades an object smoothly over the seconds you give, with an easing (ease in / out, bounce, back). *Shake the screen* shakes the camera, *Set game speed* gives slow motion or a pause (0), and *Save the game* / *Load the saved game* keep the variables between runs (in RYTE's app data; in an exported game, the browser's storage). Expressions can call `random(a, b)`, `randint(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin` and `cos` (degrees), `atan2(y, x)`, `distance(x1, y1, x2, y2)` and `count("tag")`.
- **Debugging games**: while a game plays, **Pause** (F6) and **Step Frame** (F10, 1/60 s) hold it. Select an event and press **● Breakpoint** to pause the game when that event runs (it works while playing too); the events that ran in the last frame are highlighted, and the **Watch** tab shows the variables and the selected object's position and speed. The AI chat can read the running game (time, variables, positions, which events ran) and pause or step it. *Settings › AI › Permission: Change Studio Editors* (also in the chat's ⋯ › Permissions) sets what the AI may do to an open game scene, UI design or other Studio editor: *Read only*, *Ask every time* or *Allow all*; every change it makes goes to the Log Center (category AI).
- **Painting tilemaps**: *Add › Tilemap (level)* places a level; select it and open the **Tiles** tab. Pick a tile, turn on **Paint Tiles** and click or drag in the scene: **Brush** paints tile by tile, **Fill** fills the joined area of the same tile, **Erase** clears; one stroke is one undo step, and right-drag still pans. **+ Colour Tile…** adds a coloured tile, **Solid (blocks)** makes the selected tile stop bodies. With a *Tileset picture* in Properties, **Cut into … tiles** splits it by the tile size and every tile of it can be painted.
- **Animator (animation states)**: for a sprite with *Animations*, the **Animator** tab switches clips by itself: each row says *From* (or *Any*), *To* and *When* (a condition such as `speed > 10`, `!grounded` or `hurt == 1`; empty waits for a clip played once to end). Rows are checked top to bottom every frame and the first match wins. The diagram above shows the states and arrows, and while the game plays it lights up the animation that is playing.
- **Lights, parallax, paths, keyframes and assets**: *Scene › Scene Settings…* has *Darkness for lights*; objects with a **Light** component then light up the dark around them (colour, radius, brightness), in RYTE and in exported games. *Parallax* in Properties moves an object slower than the camera (0 stays on screen, 0.5 half speed) and *Repeat sideways* on a sprite makes an endless background. The behaviour **Find a path to** walks to a named object around the solid tiles of a tilemap; scripts can call `game.findPath(x1, y1, x2, y2)`. *Scene › Lock Layers…* keeps objects on those layers from being picked or dragged in the scene (the list still selects them). The **Timeline** tab keys an object's position, turn, size and fade: click the strip to pick a time, move or change the object, press *Key Current Values*; *Length* and *Loop* set how it plays. The **Assets** tab shows the scene's pictures and sounds: drag a picture onto the scene to place it, double-click to give it to the selected sprite.
- **Desktop program**: *Export Game… › Desktop program* writes a program that plays the game in its own window (F11 full screen) — a `.app` on macOS, a folder with the program and a `game` folder elsewhere. When `macdeployqt` or `windeployqt` is found the Qt libraries are copied in so it runs on other computers; otherwise (and on Linux) it needs Qt 6 installed.
- **UI designs as apps**: *Dev Studio: Run App* opens the `.ryui` as a real window. *Dev Studio: App Window Settings…* chooses a frameless window, its own title bar, border colour and width, rounded corners, resizing, always on top and opacity; *Edit App Script…* and *Edit Click Script of the Selection…* add JavaScript (`app.text`, `app.setText`, `app.value`, `app.show` / `hide`, `app.navigate`, `app.message`, `app.setTitle`, `app.close`, `app.vars`).

## Windows, projects and the launcher

- **New window**: *File › New Window* (**Ctrl+Shift+N**), or on macOS right-click RYTE in the Dock › **New Window**. Each window is independent and starts on the start page, where **New Project…** asks for a place and a name and opens the new folder.
- **Single-file mode**: opening one file on its own (double-clicked, *Open With › RYTE*, `ryte --gui file.html`) while no folder is open makes the window an *Undefined Project*: only that file is edited there, and opening, dropping or quick-opening anything else is refused with a choice to leave the mode or open it in a new window. *File › Leave Single-File Mode* ends it; *Settings › Workbench › Single-File Mode* turns it off.
- **Setup wizard**: on the very first start RYTE asks for the display language, theme, editor font and size, and keyboard shortcuts (VS Code, JetBrains or Sublime Text). *Help › Setup Wizard…* runs it again.
- **Launcher** (the ⚡ button next to the search box, **Ctrl+Alt+Shift+T**): one search over every setting, theme, Theme Studio, command and open editor; anything else becomes a Google search. Searching the text of the project's files stays **Ctrl+Shift+F**.

## C / C++ assembly, memory layout and regex

- *View › C/C++: Show Assembly* puts the assembly of the open C or C++ file beside it (the installed cc / clang / gcc, options such as -O0 or -O3 at the top) and compiles again as you type. Each source line and its instructions share a colour; the caret's line is highlighted, and clicking an instruction jumps to its line.
- *View › C/C++: Show Memory Layout* draws every struct, class and union byte by byte from clang's own layout: fields in colour, padding hatched, with sizeof, alignment, how much is padding, and the size after ordering the fields by alignment.
- *View › Regex Tester* highlights every match while you write the pattern, lists the groups, and previews a replacement ($1 or \1).

## Asset checks and shader preview

- Images and sounds in the open folder are checked when it opens (*View › Assets: Check Sizes and Resolutions* checks again): files over the size recommended for mobile and the web, images larger than 2048 pixels on a side, and, in Unity, Godot or Unreal projects and textures / sprites folders, textures whose sides are not a power of two. They appear in Problems with a **Compress** button: images are scaled down (to powers of two when that was reported) and re-encoded; sounds are re-encoded inside RYTE (WAV at 16-bit 44.1 kHz, MP3 and M4A at 128 kbit/s). The original is kept in RYTE's data folder (asset-backups). Limits are in *Settings › Assets*.
- **Shader preview**: ▶ on a .frag, .glsl, .hlsl, .fx or Unity .shader file (or *View › Shader: Open Live Preview*) draws it beside the editor and redraws as you type. Switch between sphere, cube and sprite, a checker, UV or alpha texture (or your own image), a preview light, rotation and the background; compile errors show on top. GLSL, Shadertoy `mainImage`, HLSL and ShaderLab fragment programs work: HLSL and ShaderLab are translated to GLSL, with Properties defaults, `_Time` and the texture connected. Engine include files (UnityCG functions and the like) are not available, and every texture uses the preview texture.

# Workbench and Layout

The window is made of rounded panels:

- **Activity bar** (far left): Explorer, Search, Source Control, Project, Run and Debug, and at the bottom the Theme Studio and Settings. Click the active icon again to hide the side bar.
- **Development Tools** (the `</>` button left of the search box at the top): a menu with *Encode / Decode* (Base64, URL, hex, JWT…), Jupyter, the profiler, coverage, the database client, Docker, dev containers, remote development, collaboration, the reversing emulator and the packet analyzer.
- **Developer kits** (the seven buttons right of `</>`): API Workbench, Code Map, Load Test, Translation Editor, Scheduled Jobs, Dependencies and screen recording. Each is also a command in the command palette.
- **Primary side bar**: shows the view picked in the activity bar.
- **Editor area**: tabs of open files. Split it with Ctrl+\ to see files side by side; each split is an *editor group* (up to *Maximum Editor Groups*). Drag a tab or files to the left, right, top or bottom edge of an editor to split it there.
- **Secondary side bar**: the Outline of the current file.
- **Panel**: Terminal, Output, Problems, References and Debug Console.
- **Status bar**: Git branch, problems, cursor position, indentation, encoding, language, Python interpreter, language server state and theme. Click an item to act on it.

## Layout buttons

The four buttons at the top right toggle the primary side bar (Ctrl+B), the panel (Ctrl+J) and the secondary side bar (Ctrl+Alt+B). The first button opens **Customize Layout**: show or hide every part, move the side bar left or right, move the panel to the bottom, left or right, Zen Mode (Ctrl+K Z) and full screen (F11).

## Tabs

Drag tabs to reorder them, or drag one out of the tab bar onto another group to move it there, or onto an edge of an editor to split. Right-click a tab for Close, Close Others, Split Right, Copy Path and Reveal in Explorer. A dot (●) marks unsaved changes. Ctrl+PgDown and Ctrl+PgUp switch tabs; Ctrl+W closes one.

With more tabs than fit, the tab bar scrolls (mouse wheel or the arrows) and tabs keep their full titles; the edges fade where more tabs are hidden, and ▾ at the right lists every open editor. *Workbench › Tab Width › Shrink when crowded* makes tabs narrower first.

Ctrl+K Ctrl+W closes all editors and Ctrl+K U closes the saved ones. **Ctrl+Shift+T** reopens the editor you closed last. **Ctrl+R** (Open Recent) lists recent folders and files; File › New Window (Ctrl+Shift+N) opens another window.

## Recent locations, scratch tabs and unsaved changes

- **Ctrl+Tab** (Control+Tab on macOS) lists the places you edited last, with a preview of the code. Keep Ctrl held and press Tab to move down the list (Shift+Tab up); let go to jump there.
- **Scratch tabs** (File › New Scratch Tab…) are notes RYTE keeps for you without a file. Pick a language for syntax colors; they come back after a restart. *Open Scratch Tab…* lists them and *Delete Scratch Tab* removes one.
- **Hot exit**: RYTE closes without asking about unsaved changes and brings them back the next time it starts, untitled files included (*Files › Hot Exit*).
- **Drag and drop**: drop files on an editor to open them, on an edge to open them in a new split. Hold **Shift** while dropping to insert their paths (relative to the file) at that spot instead; drop files on the terminal to type their quoted paths.

## Command Palette and Quick Open

- **Ctrl+P** — find a file by name. Type `:` followed by a number to jump to a line.
- **Ctrl+Shift+P** — run any command.
- **Ctrl+Shift+O** — jump to a symbol (function, class…) in the current file.
- **Ctrl+G** — go to a line.
- Type only the first consonants of Korean words to find them: `ㅍㅇㅇㄱ` finds *파일 열기* (in the command palette, Quick Open and Settings).
- While you record a shortcut, and in the command palette when the UI is not Korean, the input method switches to English and back afterwards (*Workbench › Switch to English Input*).

The search box at the top of the window (the *command center*) opens Quick Open too.

## Command Console: everything from the keyboard

- **Ctrl+Alt+;** opens the Command Console (*View › Command Console*), also over an open dialog. Type `COMMAND.HELP` for the command groups, `COMMAND.SEARCH "save all"` to find one, **Tab** to complete names and arguments, **↑ ↓** for history.
- Every menu command has a name: *File › Save All* is `COMMAND.FILE.SAVE_ALL`, *Git: Pull* is `COMMAND.GIT.PULL`. Names ignore case, and the end of a name is enough when it is unique (`COMMAND.SAVE_ALL`). Arguments take quotes for spaces and `name=value`.
- **Ctrl+Shift+Alt+;** (or `COMMAND.GUI.INSPECT`) puts a number on everything you can use on screen. Then `COMMAND.CLICK 12`, `COMMAND.INPUT 23 "text"`, `COMMAND.SETVALUE 31 75`, `COMMAND.TOGGLE 42`, `COMMAND.FOCUS 5` and `COMMAND.INSPECT 15` work on it. If the screen changed, the number refuses instead of hitting something else.
- Dialog buttons go by their role, not their text: `COMMAND.CLICK.OK`, `COMMAND.CLICK.CANCEL`, `COMMAND.CLICK.YES`. `COMMAND.GUICLOSE.CURRENT` closes the front dialog or popup as Cancel.
- `COMMAND.CURSOR.MOVE`, `COMMAND.CURSOR.CLICK`, `COMMAND.CURSOR.DRAG` and `COMMAND.CURSOR.SCROLL` move a pointer of their own inside RYTE's windows (never elsewhere on the screen) for canvases and viewports. `COMMAND.INPUT.TEXT` and `COMMAND.INPUT.KEY CTRL+S` type and press keys.
- Several lines between `COMMAND.BEGIN` and `COMMAND.END`, or pasted at once, run as a macro, one step at a time (**Esc** stops). `COMMAND.MACRO.RECORD name` writes down what you run, menus and shortcuts included; `MACRO.RUN`, `MACRO.PREVIEW`, `MACRO.DEBUG` and `MACRO.EDIT` use it. Macros know `SET`, `$variables`, `REPEAT`, `IF`, `FUNCTION`/`CALL`, `WAIT` and `ON.ERROR CONTINUE`.
- `COMMAND.ALIAS`, `COMMAND.FAVORITE` and `COMMAND.HISTORY` keep your own short names and lines. *Help › Command Help* browses every command, and `COMMAND.HELP.EXPORT file.md` writes the whole reference. `COMMAND.SYSTEM.COVERAGE` reports what the commands reach.
- Menu commands run exactly as from the menu, with the same questions and the same Undo. Typed text and setting values stay out of the saved history and the log.

# Explorer

- Click a folder to open it — its arrow turns downward — and click again to close it.
- Single click opens a file (or double click, see *Explorer › Open on Single Click*).
- Right-click for New File, New Folder, Rename, Move to Trash, Copy Path, Copy Relative Path, Reveal in File Explorer/Finder and Open in Terminal.
- Drag files and folders to move them (with a confirmation you can turn off).
- File names show their state like in VS Code: **red** when the file has errors, **yellow** when it has warnings, otherwise the Git color. A badge after the name shows the number of problems and the Git letter — **M** modified, **U** untracked, **A** added, **D** deleted, **R** renamed, **!** conflict (e.g. `2, M`). Folders get a dot and the color of what they contain. Open Editors and editor tabs use the same colors (*Explorer › Decoration Badges*, *Problems › Problems on File Names*, *Workbench › Tab Decoration Colors / Badges*).
- Hidden files, excluded names (*Files › Exclude*, wildcards allowed), sort order, icons, indentation and row spacing are all in Settings › Explorer.

- **OPEN EDITORS** (above the folder) lists the open files by editor group; ● marks unsaved ones and × closes them.
- **TIMELINE** (below the folder) shows the active file's Local History and Git commits. Click an entry to compare it with the current file; right-click to restore it.
- Right-click a file › **Select for Compare**, then right-click another › **Compare with '…'** to open them in the diff editor.

**Multi-root workspaces**: *File › Add Folder to Workspace…* puts several folders in one window (or open several folders at once, or a VS Code `.code-workspace` file with *Open Workspace from File…*). Each folder gets its own tree with a header; right-click the header to add or remove folders, find in the folder or open a terminal. *Save Workspace As…* writes a `.code-workspace` file; search, Quick Open and the search editor cover every folder.
- **Expand all and screenshots**: the ⌄ button (or *Explorer: Expand All Folders*) opens every folder except those in *Keep Closed by Expand All* (`node_modules`, `.git`, `build` … by default; right-click a folder › *Exclude from Expand All*). Right-click › *Hide in Screenshot Mode* marks files and folders that *View: Toggle Screenshot Mode* hides (they look faded while the mode is off). The image button opens *Screenshot of the Folder Tree*: uncheck entries, expand or collapse folders, watch the preview, then copy or save it as PNG.

# Editing Code

## Basics

Undo Ctrl+Z, Redo Ctrl+Y, Cut/Copy/Paste Ctrl+X/C/V. Without a selection, Cut and Copy take the whole line. Tab and Shift+Tab indent and outdent the selected lines.

- **Move line**: Alt+Up / Alt+Down. **Copy line**: Shift+Alt+Down. **Delete line**: Ctrl+Shift+K.
- **Comment**: Ctrl+/ toggles line comments, Shift+Alt+A toggles a block comment, using the comment style of the language.
- **Auto-closing**: brackets and quotes close themselves; typing the closing character steps over it; Backspace between a pair removes both; typing a bracket with a selection wraps it.
- **Auto-indent**: Enter keeps the indentation and indents after `{`, `:` and similar; `}` outdents itself.
- **Indentation** is detected from the file when it opens (tabs or spaces and their width). The status bar shows the current indentation.
- **Transform**: Edit menu › Uppercase, Lowercase, Title Case, Sort Lines.
- **Format Document** (Shift+Alt+F) uses the language server; *Format On Save* does it on every save.

## Multiple cursors and selections

- Alt+click adds a cursor (or Ctrl+click, see *Multi-Cursor Modifier*).
- Ctrl+Alt+Up / Down adds a cursor on the line above or below.
- Ctrl+D selects the next occurrence of the selection; Ctrl+Shift+L selects all of them.
- **Alt+Shift+drag** makes a rectangular (column) selection.
- Everything you type is applied at every cursor. Escape returns to a single cursor.

## Find and replace

Ctrl+F opens the find bar and Ctrl+H adds Replace. Toggle *Match case* (Aa) and *Regular expression* (.*). Enter goes to the next match, Shift+Enter to the previous one. All matches are highlighted and counted. Search across the workspace with Ctrl+Shift+F.

## Folding, minimap and guides

- Click the arrows in the gutter or use Ctrl+Shift+[ and Ctrl+Shift+] to fold and unfold; Ctrl+K Ctrl+0 folds everything and Ctrl+K Ctrl+J unfolds everything.
- The minimap on the right shows the whole file; click or drag it to scroll.
- Indent guides, rulers, whitespace rendering, line numbers (normal, relative, every 10 lines) and the current-line highlight are in Settings › Editor.

## Zoom

Ctrl+= and Ctrl+- change the editor font size, Ctrl+0 resets it. Ctrl+mouse wheel does the same. Alt+mouse wheel scrolls faster.

## Selections, lines and brackets

- **Expand / Shrink Selection** (Shift+Alt+Right / Left) grows the selection to the word, string, brackets, line and block. **Select Line** is Ctrl+L.
- **Copy Line Up / Down** (Shift+Alt+Up / Down), **Insert Line Below / Above** (Ctrl+Enter / Ctrl+Shift+Enter), **Join Lines**, **Duplicate Selection**.
- Edit › **Lines**: sort ascending or descending, reverse, delete duplicates, trim trailing whitespace, convert indentation to spaces or tabs.
- Edit › **Transform**: UPPER, lower, Title, snake_case, camelCase, PascalCase and kebab-case.
- **Go to Bracket** (Ctrl+Shift+\) jumps to the matching bracket; *Select to Bracket* selects its contents. *Toggle Column Selection Mode* makes mouse and Shift+arrow selections rectangular.

## Emmet

In HTML, CSS and similar files, type an abbreviation and press **Tab**: `ul>li.item$*3` becomes a list of three items, `!` an HTML page, `.box` a div, `m10` `margin: 10px;`. Supports `>`, `+`, `^`, `*N`, `$` numbering, `#id`, `.class`, `[attr]`, `{text}`, groups and `lorem`. Turn it off with *Emmet: Expand on Tab*.

## Sticky scroll and bracket colors

While you scroll, the lines that open the current class, function and blocks stay at the top of the editor; click one to jump to it (*Sticky Scroll*). Brackets are colored by nesting depth, and unmatched closing brackets are shown as errors (*Bracket Pair Colorization*).

## Encodings, line endings and EditorConfig

- Click the encoding in the status bar to **Reopen with Encoding** or **Save with Encoding**: UTF-8, UTF-8 with BOM, UTF-16, EUC-KR/CP949, Shift JIS, GBK, Big5, Windows code pages and more. With *Guess Encoding* on, a file that is not valid UTF-8 opens in the encoding its bytes fit best (an old Korean file made on Windows opens as EUC-KR / CP949), and a notice says so.
- Click LF/CRLF to change the line endings and the indentation item to switch between tabs and spaces, change the size or detect it again.
- **.editorconfig** files are followed: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` and `insert_final_newline` (*Files › EditorConfig*).

# Everyday Conveniences

## Tabs and groups

- A click in the explorer opens a **preview tab** (title in italics) that the next click reuses; double-click, edit or press Ctrl+K Enter to keep it (*Workbench › Preview Tabs*).
- Middle-click closes a tab; double- or middle-click the empty tab row for a new file. Ctrl/⌘+click and Shift+click select several tabs to close or drag together.
- Files with the same name show the folder that tells them apart (`index.ts · src`). Hover a tab to see the first lines of the file.
- Right-click a tab for a **tab color**, *Lock Group* (new editors open elsewhere), *Open in New Window* (or drag the tab out of the window) and *Split Down*. Pinned tabs show only their icon.
- The ▾ button lists a group's tabs. Ctrl+1…9 go to a tab (9 is the last). Double-click the line between groups to make them equal; *Flip Editor Layout* (Shift+Alt+0) swaps rows and columns.
- *Workbench* settings: wrap tabs onto several rows, same-width tabs, a limit on open editors, enlarge the active group. The split layout comes back after a restart, and Ctrl+Shift+T reopens a closed group.

## Typing helpers

- Brackets and quotes closed for you are faded until you type past them; the { } button in the status bar turns auto-closing on and off.
- Enter inside a string splits it the way the language joins strings; Enter in a comment continues it. Blank lines lose the indentation you left on them.
- Ctrl+; adds or removes `;` at the end of the lines. *Toggle Trailing Commas* and *Reindent Selection* tidy lists and pasted blocks.
- Well-known typos are fixed as you type (`teh` → `the`); Undo brings back what you typed. Add your own in *Editor › Own Typo Corrections*.
- *Editor › Undo Steps* undoes word by word or by pauses; *File › Undo History…* goes back to any step. *Revert File* can itself be undone.
- The **AB** button in Replace keeps the case: `foo` → `bar`, `Foo` → `Bar`, `FOO` → `BAR`.

## Copy and paste

- Ctrl+C without a selection flashes the copied line. Copied code keeps its syntax colors in documents and mail. *Copy Without Indentation* and *Copy Reference…* (path:line, Markdown, remote link) are in Tools › Files.
- After a paste, a small button offers: plain text, adjusted or original indentation, as a string, or **JSON as types** (TypeScript, Python, Go, Rust, C#, Java, Kotlin, Swift, C++).
- In Markdown, pasting a link over selected text makes `[text](link)`, spreadsheet cells become a table and formatted web text becomes Markdown.
- Files copied in the file manager paste as relative paths in the editor and as files in the explorer (Ctrl+C / Ctrl+V there copies files).

## More copy, paste and drag

- With several cursors, pasting as many lines as there are cursors gives each cursor its own line. A pasted screenshot in Markdown asks for a file name; pasted text that looks like a password or API key gets a warning.
- **Alt+drop** a source file on code to insert its `#include` / `import` / `require` line; images dropped on HTML or CSS become `<img>` / `url()`. Dragging selected text shows where it lands; hold Alt to copy instead of move. A tab dragged onto the terminal types its path, onto Finder / Explorer it copies the file. Text dragged onto an explorer folder becomes a new file.
- **Color codes** (`#e53935`, `rgb()`, `hsl()`) show a small swatch in front; click it to pick a color and the code follows, in the same notation (*Editor › Color Swatches*).

## Finding your way

- Ctrl+F with several lines selected searches only inside them (≡). The find bar shows `3 / 27`, the scroll bar marks matches and problems, and hovering the scroll bar previews the code there. The find bar can be dragged and keeps its options per file. Escape twice clears the highlights.
- After going to a definition, `← file:line` in the status bar takes you back; click `Ln, Col` to go to a line. F8 / Shift+F8 show the problem under its line. Alt+F3 / Shift+Alt+F3 jump to the next / previous use of the word.
- Ctrl+P lists recent files first and understands `main.cpp:42` and `main.cpp@run`, or folder pieces like `ui/main`. In Go to Symbol (Ctrl+Shift+O), `:` groups by kind. Ctrl+Shift+; puts the keyboard in the breadcrumbs. A click on a sticky-scroll line goes to the end of that block, Ctrl+click to its start.
- Search (Ctrl+Shift+F) has chips for open files, changed files and the current folder; double-click a result to change that line in place. Lines you changed since opening the file have a thin mark in the gutter.

## Files

- In the explorer, type to jump to a name (Korean initial consonants too) and press **Space** for a preview without a tab. New files suggest the folder's usual extension; renaming selects the name without the extension. Right-click: *Duplicate*, *Expand / Collapse All*, *Add to Favorites*, *Convert* line endings or encoding. The header buttons collapse folders, show hidden and excluded files, follow the active file and change the sort order (also by size). Select several files for a bar with Copy, Compare, Stage and Trash. Files changed in the last minutes get a dot.
- Renaming a file offers to update the import lines that name it. Opening a file outside the workspace offers to add its folder. Large files can open read-only. Read-only files show 🔒 and save with *Save As*. If a file changes on disk while you have unsaved edits, a bar offers Compare, Keep Mine and Use Disk Version. Saving recreates a deleted folder.

## More editing helpers

- **Ctrl+Alt+'** cycles the quotes of the string at the cursor (' → " → `), fixing the escapes. *Change Surrounding Brackets or Quotes…* swaps `( )` for `[ ]`, `" "` and so on; *Remove Surrounding Brackets or Quotes* takes them away. **Ctrl+Alt+I** selects inside the nearest brackets or quotes, and again takes the brackets too.
- **Ctrl+Alt+T** (*Toggle Value*) flips the value at the cursor: `true` ↔ `false`, `on` ↔ `off`, `left` ↔ `right`, `==` ↔ `!=`, `&&` ↔ `||` … (add your own in *Editor › Own Values to Toggle*). *Duplicate and Comment Out* keeps a commented copy of the lines above them. *Surround With…* wraps the selected lines in `if`, `for`, `try`, a region or a tag for the file's language.
- **Macros**: Ctrl+Alt+R starts and stops recording what you type in the editor (the status bar shows ● while recording), Ctrl+Alt+P plays it back as one undo step.
- Moving: Ctrl+Alt+← / → (⌃⌥ on macOS) move by parts of camelCase and snake_case words, with Shift to select and Backspace / Delete to delete. Ctrl+↑ / ↓ (⌃PageUp / ⌃PageDown on macOS) scroll one line without moving the cursor. Ctrl+K L puts the cursor line in the center, then at the top, then at the bottom. Go to Line (Ctrl+G) also takes `50%`, `+10`, `-5` and `$`.
- Folding: Ctrl+K Ctrl+1 … 5 fold that level, Ctrl+K Ctrl+/ folds block comments, Ctrl+K Ctrl+- folds everything except around the cursor, Ctrl+K Ctrl+L toggles the fold at the cursor. Ctrl+K Ctrl+P goes to the line that opens the enclosing block.
- Go: Alt+F5 / Shift+Alt+F5 to the next / previous changed lines (Git), Ctrl+F8 / Ctrl+Shift+F8 to the next / previous error only, **Alt+O** switches between a C/C++ header and its source, *Go to Test or Implementation File* between `foo.ts` and `foo.test.ts`, `util.py` and `test_util.py` …
- Settings: *Move Down After Commenting*, *Format on Paste*, *Trim Only Lines You Changed*, *Number Conversions on Hover* (hex, binary, octal and character of a number), *Focus Mode* (dims all but the block around the cursor).

## Numbered items, mosaic and code screenshots

- **Numbered items** (*Tools › Numbered Items*, on the selected lines or the whole file): *Renumber from 1* fixes a list after an item was deleted or moved (1. 3. 4. becomes 1. 2. 3., and a list that starts at 123 starts at 1); *Renumber Keeping the First Number* counts on from where the list starts. Nested lists count on their own. *Check Numbering* lists skipped, repeated and out-of-order numbers without changing anything; *Change Style…* switches between 1. 1) (1) a. A. i. I. 가. ① 1번; *Reverse Order* turns the items (with the lines under them) around. Markdown and plain text use every line; in code only comments and the text of a string such as `print("2. …")` change, so code is never touched. Dates like `2024. 3. 15.`, headings, fenced code and single items are left alone.
- **Mosaic** (*Mosaic Selection* in the editor's right-click menu or the palette): covers the selected code on screen for screenshots, streams and screen sharing. The text stays in the file and can be edited; the mosaic follows edits. Right-click it again for *Remove Mosaic*, or use *Remove All Mosaics*.
- **Code screenshots** (*Code Screenshot…*): the selected lines (or the file) as a picture with their colours, line numbers and a window frame. Draw on it with pencil, pen, brush, highlighter, rectangle, ellipse, arrow and text, and drag a mosaic over anything to hide; Ctrl+Z undoes. Mosaics and hidden secrets from the editor stay hidden in the picture. **Copy** puts it on the clipboard, **Save PNG…** saves it.

## Archives and programs

- **Converting sound and video** (*Designer Studio: Convert Audio or Video…*, or *Convert…* on files and folders in the explorer): drop or add many files, choose the format — MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V or GIF — and the quality, then **Convert**. *Keep the streams* re-packs MP4 / MOV / MKV / M4V without encoding again (fast, no loss). Existing files are never overwritten; double-click a finished one to show it. It uses ffmpeg when installed (every format) and picks the encoders that ffmpeg has; without ffmpeg, sound converts through RYTE's own codec.
- **Archives** (.zip, .7z, .rar, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .iso, .cab, .xar, .cpio, .lzh, .deb, .rpm) open as a list of their files: **Extract All…**, **Extract Selected…**, and double-click to open a file in RYTE. In the explorer, right-click an archive for *Extract Here* or *Extract To…*, and any files or folders for *Compress…* (ZIP, 7z, tar.gz, tar.xz, tar.bz2, tar or ISO). ZIP files can have a password: **AES-256** (7-Zip, WinZip, Keka and RYTE open it) or **ZipCrypto** (weak, but every unzip tool opens it). RYTE asks for the password when a ZIP needs one. Extraction never writes outside the chosen folder. Formats other than ZIP use bsdtar, which macOS and Windows 10 and later include; on Linux install libarchive-tools.
- **Run and Open With**: right-click a program or installer in the explorer for **Run** (.app, .pkg, .dmg on macOS; .exe, .msi, .bat on Windows; .AppImage, .deb, .run and executables on Linux; scripts; a Windows program through Wine when it is installed). RYTE asks before it starts anything. **Open With…** (explorer, or the palette for the open file) opens the file in another program; *Run Program…* picks one to run.
- **Package a program**: *Package Program as App or Installer…* (or right-click a program or its folder › **Package as App or Installer…**) makes a macOS **.app** and **.dmg**, a Debian/Ubuntu **.deb**, an Arch **.pkg.tar.zst** or a Windows installer **.exe** from a built program. Choose the file, or the folder and the program in it to start, then the name, version, identifier, description, maintainer and an optional PNG icon. Linux packages install into `/opt/<name>` with a command in `/usr/bin` and a menu entry. The .dmg needs macOS (hdiutil), the .pkg.tar.zst needs zstd, and the .exe needs NSIS (`makensis`). A program only runs on the system it was built for.

## Files, terminal and Git, more

- File menu: *New File from Clipboard* (the language is guessed), *New File Next to Active File…*, *Reopen Closed Editor…* (a list), *Open with Default Application*, *Copy File Contents* (also on tabs and in the Explorer), *Compare Selection with Clipboard*, *Print…* and *Export as HTML…*. Saving an untitled file suggests a name from its first heading, class or line.
- Edit › *Copy Code as Image* / *Save Code as Image…* draw the selection (or a short file) with its colors. View › *Toggle Always on Top*, *Toggle Maximized Panel* (or double-click a panel tab).
- In the terminal, **Ctrl+F** finds in the output, scrollback included. *Terminal: Open Output in Editor*, *Save Output As…* and *Insert Active File Path* are in the Terminal menu.
- The status bar shows who last changed the cursor's line and when (click it for the commit). Git menu: *Show Commit of Current Line*, *Copy Commit Hash of Current Line*, *Stage / Unstage Current File*, *Discard Changes in Current File*, *Stage Selected Lines* (only the changes touching the selection), *Compare File with Branch…*. Edit › *Fix All* asks the language server for its automatic fixes.

## Status bar, palette and panels

- Selecting a word shows how often it appears in the file. *Focus Timer: Start / Stop* counts down 25 minutes of focus, then a break (lengths in *Workbench*); click the time for options.
- In the command palette, `=` and a calculation (`=1920/3`) shows the result; Enter copies it.
- Find (Ctrl+F): **Alt+Enter** puts a cursor on every match; ⋯ copies the matches or the matching lines. The Problems panel has a filter, an errors-only button and *Copy All Problems*; the Output panel's right-click menu opens it in an editor, copies it all, wraps lines or clears it.
- *Go › Name This Bookmark…* gives a bookmark a name that the bookmark list shows.

# Data, HTTP, Tests and Sessions

## Tables, JSON trees, bytes and databases

- *View › Open as Table (CSV / TSV)* shows the active file as a table next to it. Sort by clicking a header (numbers sort as numbers), filter all or one column, change the delimiter and whether the first row is a header. Editing a cell changes only that field in the file; the status shows the sum and average of selected numbers. *Copy as TSV* and *Show Row in the Source* are in the right-click menu.
- *View › Open as Tree (JSON)* shows JSON (comments and trailing commas allowed) as a tree. Search with next / previous, copy the path (`$.items[0].name`), value or key, edit a value, or jump to it in the source. While the text is invalid the last good tree stays and the error is shown.
- Binary files open in the **hex editor** (also *Open in Hex Editor* on any file). Type hex digits or, after **Tab**, text; changed bytes are colored until saved. Ctrl+F finds hex or text, Ctrl+G goes to an offset; the inspector reads the bytes at the cursor as integers, floats and UTF-8 in little or big endian. Files over 512 MB open read-only.
- Executables and libraries (**ELF**, **PE** .exe / .dll, **Mach-O** including universal files) open in the **binary inspector**: format, architecture, entry point and SHA-256 at the top, then tabs for sections (with entropy; red above 7.2 means packed, compressed or encrypted), symbols, imports, exports, linked libraries and strings (ASCII and UTF-16). Every tab has a filter, sorts by any column and copies selected rows; double-click a row to see its bytes in the hex editor. *Open for Reversing…* at the top opens it in the reversing workspace (below).
- `.db`, `.sqlite` and `.sqlite3` files open as a **database**: tables, views and indexes with row counts; the Data tab filters with a WHERE clause and edits rows (*Save Changes* / *Revert*), Structure shows the columns and SQL, and the SQL tab runs the statement at the cursor with **Ctrl+Enter**.

## Jupyter notebooks

- `.ipynb` files open as a **notebook**: code, Markdown and raw cells, each with its own editor. An empty `.ipynb` file becomes a new notebook with one code cell.
- **Shift+Enter** runs the cell and moves to the next one (adding a cell at the end), **Ctrl+Enter** runs it and stays, **Alt+Enter** runs it and adds a cell below. *Run All*, *Interrupt*, *Restart* and *Clear Outputs* are at the top; ▶ ↑ ↓ and the bin on each cell run, move and delete it, and the menu changes its type.
- Cells run in one Python process that keeps its variables, with the interpreter chosen by *Python: Select Interpreter*. RYTE brings its own small kernel, so Jupyter does not need to be installed; only Python notebooks run.
- Under each cell: printed text, errors with the cell's line, results (HTML tables such as pandas', Markdown, PNG / JPEG / SVG pictures) and matplotlib figures. `input()` asks in a dialog, `display()` shows more than one result. Outputs are saved in the file in Jupyter's format.
- Markdown cells show rendered after Shift+Enter or Escape; double-click to edit them again.

## Database client

- *Tools › Database: Open Database Client* opens a **Database** tab for **PostgreSQL** and **MySQL / MariaDB** servers. *New Connection…* asks for the host, port, user, password and database; the password goes in the system keychain (macOS Keychain, Windows Credential Manager, Secret Service), the rest in `databases.json` in RYTE's data folder.
- RYTE talks to the server through its own command-line client, `psql` or `mysql` / `mariadb`, so their sign-in methods (SCRAM, TLS, `~/.pgpass`, option files) work. Install the client tools if they are missing (on macOS: `brew install libpq` or `brew install mysql-client`).
- The left side lists schemas, tables (views have an eye) and columns with their types; double-click a table to show its first 1000 rows.
- The SQL editor has highlighting; **Ctrl+Enter** runs the statement at the cursor or the selection (`;` inside strings, comments and `$$` bodies is understood). Results show up to 10,000 rows; NULL is shown in italics. *Export CSV…* saves the grid.
- Rows of a table with a primary key can be edited: double-click a cell, or right-click › *Set to NULL*; changed cells are highlighted, and *Save Changes* (Ctrl+S) writes them in one transaction (*Revert* undoes them).

## Docker

- *Tools › Docker: Open Containers and Images* opens a **Docker** tab. It uses the `docker` command, so whatever it is set up for works: Docker Desktop, OrbStack, Colima, a remote `DOCKER_HOST` or a context.
- **Containers** lists every container with its image, status and ports, grouped under its Compose project; running ones have a green play mark. Select one or more to *Start*, *Stop*, *Restart* or *Remove* them (removing asks first). *Logs* follows the log in a terminal, *Shell* (or a double-click) opens bash, or sh, inside a running container.
- **Images** lists images with their size; *Remove* deletes the selected ones.
- *Compose Up* (`up -d --build`) and *Compose Down* run in a terminal with the workspace's `compose.yaml` / `docker-compose.yml`.
- The lists refresh every 3 seconds while the tab is visible.

## Packet captures

- Opening a `.pcap` or `.pcapng` file (from tcpdump or Wireshark) shows its packets: time, source, destination, protocol, length and a summary. RYTE decodes Ethernet, VLAN, loopback and Linux cooked frames, IPv4, IPv6, ARP, TCP, UDP, ICMP, DNS questions and answers, HTTP request and status lines, and the server name in a TLS Client Hello.
- The filter takes words that must all match: a protocol (`tcp`, `dns`, `tls` …), `ip.addr==`, `ip.src==`, `ip.dst==`, `tcp.port==`, `udp.port==`, `port==`, or any text; `!` in front negates a word (`tcp !http`).
- Selecting a packet shows its layers and fields; selecting a field highlights its bytes in the hex dump.
- **Follow TCP Stream** shows the selected packet's TCP conversation as text, both directions in order, with retransmissions left out. RYTE reads captures; it doesn't capture.

## Ports, environment profiles, logs and more

- **Ports**: *Ports: Show Listening Ports and Processes* lists the TCP ports programs on this computer listen on (3000, 8080 …) with the process, PID and user, refreshed every 3 seconds. Filter by port, process or PID; **Stop Process** asks the program to quit, **Force Quit** stops it at once (both ask first). Use it when a port is "already in use".
- **Environment profiles**: put `.env.dev`, `.env.staging`, `.env.prod` … in the project folder and choose one with *Environment: Switch Profile…* or the `env:` item in the status bar. Terminals, builds, tests and debugging started afterwards get `.env` plus the chosen file; AI tools and Git do not. A profile named prod, production or live shows in red and asks before you switch to it. `{{$dotenv NAME}}` in .http requests uses the chosen profile too.
- **Filtered logs**: *View › Open as Filtered Log* shows a log or any big text file read-only with only the lines you want: words to show and to hide (comma-separated), or errors and warnings only, which are coloured. Double-click a line to open it in the editor. The file is not changed.
- **Pinned clipboard items**: *Pin a Clipboard Item…* keeps a copied snippet at the top of *Paste from Clipboard History* (Ctrl+Alt+V), across restarts; *Unpin a Clipboard Item…* removes it.
- **Leftovers before a commit**: when the staged lines add TODO / FIXME notes or debug output (console.log, debugger, print(, dbg!, var_dump, breakpoint()), RYTE lists them and asks before committing. Turn it off with `git.checkLeftovers`.
- **WebSocket**: in the API Workbench choose *WebSocket* (or type a `ws://` / `wss://` address and press Load), connect, write a message in Body and press Send; sent and received messages are listed with the time.
- **The box button** at the right end of the top bar opens all of these in one menu, with *Check Commits for Leftovers* to switch the commit check on or off.

## Lab: plot sandbox, time travel and 3D calls

The lightning button at the right end of the top bar opens these, plus *Collaborate* for pair programming.

- **Plot Sandbox** (*Plot: Open Plot Sandbox*): write one formula of x per line (`y = a*sin(k*x - w*t)`). Every other name becomes a slider from -10 to 10, and ▶ makes `t` count seconds so the curve moves. Drag to pan, wheel to zoom around the mouse, double-click to reset. Trig works in radians.
- **Time travel for Python** (*Time Travel: Record This Python File*): runs the open `.py` file and records every line it runs with its local variables. The tab opens below the code; drag the slider or use the arrows to go forwards and backwards, and the editor follows the line. Changed values are coloured; double-click a variable to jump to the line that last changed it; ↑ goes back to where the function was called. If the program crashed, it starts at the line that raised. *Save Trace…* keeps the run as a `.trace` file, *Time Travel: Open Trace…* opens it again. Only your own files are recorded (not libraries), values are shown as text (`repr`), and recording stops after 100,000 lines.
- **Calls in 3D** (a tab of the **Code Map**): the 300 most connected functions as a cloud; functions that call each other sit close together and the colour is the file. Drag to turn, wheel to zoom, click a function to see what it calls (orange) and what calls it (blue), double-click to open it.

## HTTP requests

- In a `.http` or `.rest` file, write `METHOD URL`, headers, a blank line and a body; separate requests with `###`. `@name = value` defines a variable used as `{{name}}`; `{{$uuid}}`, `{{$timestamp}}`, `{{$randomInt}}`, `{{$processEnv NAME}}` and `{{$dotenv NAME}}` are built in, and `< file.json` sends a file as the body.
- Press ▶ in the top-right of the editor or **Ctrl+Alt+Enter** to send the request at the cursor. The response opens beside it with status, time and size; JSON is formatted and images are shown. *Copy Request as curl* and *Paste curl as Request* convert both ways.

## Git graph and interactive rebase

- *Git › Show Graph* draws the branches as lanes with branch and tag labels. Search, show all branches or only the current one, and pick a commit to see its message and changed files (double-click a file for its diff). Right-click a commit to check it out, create a branch or tag, cherry-pick, revert, reset (soft / mixed / hard) or start a rebase from it.
- *Git › Interactive Rebase…* lists the commits after the chosen base. Change each action (pick, reword, squash, fixup, drop) with the combo box or the keys p r s f d, and move commits with **Alt+↑ / ↓**. Uncommitted changes are put aside and brought back. When a conflict stops the rebase, resolve it and use *Continue Rebase*, *Skip Commit in Rebase* or *Abort Rebase*.

## Scripts and tests

- The Explorer's **SCRIPTS** section lists the scripts of package.json (run with npm, pnpm, yarn or bun, matching the lock file), Makefile, justfile, Taskfile, composer.json and deno.json, plus cargo and go commands. Double-click to run in the terminal; *Run Script…* picks one from the palette.
- The **Testing** panel finds pytest, Go, Rust, Jest / Vitest and CTest tests. Run all, a file or one test, *Run Failed Tests* again, and select a test to see its output. When a run ends, a notification gives the counts.
- **Java and Kotlin:** the Testing panel also finds JUnit tests (`@Test`, `@ParameterizedTest`) and runs them with the project's Gradle wrapper or Maven, per module; results come from the JUnit XML reports. Maven and Kotlin compiler errors go to the Problems panel. *Java: Gradle or Maven Tasks…* lists the project's tasks or goals to run, and *Java: Show Dependency Tree* prints the dependencies in a terminal.

## Sessions

- *File › Sessions › Save Tabs As…* saves the open tabs and layout under a name; *Switch…* closes the tabs and opens the session's, *Delete…* removes one.
- With *Tabs Follow the Git Branch* (on by default), switching branches remembers the tabs of the branch you leave and reopens the ones you had on the other branch.

# Debugging, Security and GitHub

## Breakpoints, logpoints and inline values

- Right-click the breakpoint margin (left of the line numbers) for *Add Conditional Breakpoint…*, *Add Logpoint…*, *Edit*, *Disable* and *Remove*. A condition stops only when an expression is true, a hit count only on certain hits (`5`, `>= 10`, `% 3`), and a logpoint prints its message to the Debug Console instead of stopping, with `{expressions}` filled in. Logpoints are drawn as diamonds, conditional breakpoints with a bar, disabled ones hollow.
- While paused, the values of local variables are shown after the lines of the current function that use them (setting *Inline Values*).

## Code coverage

- *Run › Coverage: Load Report…* reads the coverage report your tests wrote: **LCOV** (`lcov.info`: lcov, `llvm-cov export -format=lcov`, gcovr, Jest, c8, nyc, cargo llvm-cov), **Cobertura XML** (`coverage.xml`: pytest-cov, coverage.py, gcovr, .NET coverlet) or a **Go** profile (`go test -coverprofile=coverage.out`). Reports found in the workspace are offered newest first.
- *Coverage: Run Current Python File* and *Coverage: Run Python Tests (pytest)* run Python with RYTE's own line tracer, so nothing needs to be installed. Only files in the workspace are counted, not virtual environments or site-packages.
- The **Coverage** tab lists every file with its percentage, covered lines and code lines (sortable, with a filter); double-click a file to open it at its first line that never ran. In the editors, lines that ran are tinted green and lines that never ran red; *Show in editors* turns this off, closing the tab removes it.
- The report file is watched: run the tests again in the terminal and the tab and the editors update.

## Profiling

- *Run › Profile Current Python File* runs the open `.py` file with RYTE's sampler, which records the stack about every millisecond (Python's lock between threads makes it fewer); nothing needs to be installed. *Run › Profile Program…* asks for a program and its arguments and samples it with `/usr/bin/sample` on macOS or `perf` on Linux; build it with debug information (`-g`) to see file names and lines.
- The result opens in a tab. **Flame Graph**: each box is a function, as wide as its share of the samples, with what it called below it. Click a box to zoom in, click it again or press Escape (or *Reset Zoom*) to zoom out, double-click to open the source; the tooltip shows the samples in it and in itself. **Functions** lists every function by time in itself (*Self*) and including what it called (*Total*); double-click a row to open it. **Output** shows what the program printed.
- *Find a function* highlights matching boxes and filters the list. *Stop* ends the program and shows what was sampled until then. Native programs cannot be profiled on Windows.

## launch.json

- *Run › Debug: Select and Start Debugging…* lists the configurations of `.vscode/launch.json`: `debugpy` / `python`, `lldb-dap` / `cppdbg` / `gdb` and `coreclr`, with `launch` or `attach`, per-OS overrides and variables such as `${workspaceFolder}` and `${file}`. A `preLaunchTask` from tasks.json runs first, and debugging starts when it succeeds. F5 starts the configuration picked last in the folder; pick *Current File* to go back.
- *Debug: Open launch.json* creates one for the language of the active file.

## GitHub

- *Git › GitHub › Pull Requests…* and *Issues…* list the open ones of the `origin` repository. A tab shows the description, comments, branches and labels, with *Open in Browser*, *Check Out* (into a local `pr-N` branch) and *Copy Link*. *Create Pull Request…* pushes the branch when needed and opens GitHub's compare page.
- Public repositories need nothing. For private ones set `GH_TOKEN` (or `GITHUB_TOKEN`) or log in with the GitHub CLI (`gh auth login`); RYTE never stores the token.

## Security

- **Secrets**: API keys, tokens, private keys and passwords in code are marked as warnings and drawn as dots until the cursor or mouse is on their line. Before a commit the staged lines are checked and RYTE asks before a secret goes into the history. *Tools › Security › Move Secret to .env* rewrites the line to read an environment variable and adds `.env` to `.gitignore`; *Scan Workspace* and *Scan Git History* look further. Mark a false alarm with `ryte:ignore-secret` or list paths in `.ryte/secrets-ignore`.
- **Risky code**: built-in rules flag SQL built from strings, `eval`, `pickle`, `yaml.load`, `shell=True`, `innerHTML`, `strcpy`, fast password hashes and disabled certificate checks, each with the risk and a safe example. With Semgrep installed, *Run Semgrep* checks more (setting *Semgrep Rules*). Add `ryte:ignore-security` to a line to skip it.
- **Dependencies**: *Check Dependencies for Vulnerabilities* reads the lock files (npm, pnpm, yarn, pip, Poetry, Pipenv, Cargo, Go, Composer) and looks the exact versions up on OSV.dev. The report groups the advisories by severity with the fixed versions; the menu runs the upgrade in the terminal. Only package names and versions are sent.

## Terminal edition (ryte)

`ryte` is RYTE in the terminal, for SSH sessions, servers and anyone who never wants to reach for the mouse. `ryte` or `ryte file:line` opens a keyboard-only IDE: explorer, search in files, Git, outline, tabs, split editors, find and replace, an integrated terminal, syntax colors and the same settings.json as this app. Images are drawn with colored character cells, or described in words.

**F1** shows every command, **F10** opens the menus, **Ctrl+P** goes to a file, **F6** moves between side bar, editor and panel, **Ctrl+J** shows the terminal. Sizes change from the keyboard too: Alt+Shift+←/→ for the side bar, Ctrl+Alt+↑/↓ for the panel.

With a subcommand it is a command-line toolbox for scripts: `ryte settings get/set`, `hex`, `inspect` (ELF / PE / Mach-O), `strings`, `hash`, `json`, `csv`, `search --replace`, `diff`, `git`, `image`, `run`, `tasks` and more. `ryte --help` lists them; `ryte --list-args` shows all 298 arguments.

Getting it: the Windows installer can put it on PATH; the Debian package installs `ryte` and `ryte-gui`; on macOS run *Help › Shell Command: Install 'ryte' Command in PATH*. `ryte --gui` opens this app.

## AI chat

The ✦ button in the activity bar (**Ctrl+Alt+A**, menu **AI**) opens a chat with the AI service you choose: Anthropic (Claude), OpenAI, Google AI Studio (Gemini), OpenRouter, NVIDIA NIM, xAI (Grok), Ollama on this computer, or any OpenAI-compatible server added in *Settings › AI › AI Providers*. Type the model name yourself or press the list button to ask the service which models it has. *AI: Set API Key…* keeps keys in the system keychain (macOS Keychain, Windows Credential Manager, Secret Service on Linux), never in settings.json; the provider's environment variable works too.

Answers stream in. The AI may read, list and search files in the open folder, load skills and call MCP tools; it asks before writing a file or running a command, and reading outside the folder asks too. Chats are saved and come back from the history (clock button). *AI: Explain the Selection* and *AI: Fix the Selection* send the selected code.

**/** lists commands: /new, /history, /model, /provider, /system (the system prompt in Settings › AI), /skills, /mcp, /key, /export and /help. Your own commands and skills use Claude Code's layout, so existing ones work as they are: commands are Markdown files in `.claude/commands` (or *AI: Open Commands Folder*) where `$ARGUMENTS` is replaced; skills are folders with a `SKILL.md` in `.claude/skills`, `~/.claude/skills` or *AI: Open Skills Folder*. MCP servers go in *Settings › AI › MCP Servers* in the same form as Claude Desktop.

*AI: Open Claude Code / Gemini CLI / Codex CLI in Terminal* starts those tools in the open folder and offers to install them (with npm) when they are missing. *Settings › AI › AI Features* turns every AI feature off.

**What the AI may do.** The shield button sets, separately for writing files, editing files, deleting files and running commands: **Ask every time** (the default), **Let RYTE judge the risk** (files in the open folder and read-only, build and test commands run; files outside the folder, keys, settings, Git data, deletes of files the AI did not create and risky commands still ask) or **Allow all** (a warning asks you to confirm). The same settings are in *Settings › AI › Permissions*.

**RYTE's tools for the AI.** Besides files and commands, the AI can run RYTE's text tools (Base64, Hex, URL and JWT decoding, hashes, JSON / CSV / YAML conversions…), read executables (format, sections, imports, strings, disassembly), convert audio and video with ffmpeg into a new file next to the original, and record RYTE's own window (never other apps) for up to two minutes into a GIF or MP4. Converting follows the permission for writing files; recording has its own, *Record RYTE's window*, which asks unless you allow it. **⋯ › Permissions › Give the AI Full Access…** allows everything at once after one warning, and **Ask Before Everything** takes it back; every conversion and recording also goes to the Log Center.

**What the AI changed.** The split button lists every file the AI wrote, edited or deleted and every command it ran, for this chat or all chats. Double-click a change for a side-by-side diff; right-click to undo one change, everything from that message on, or the whole chat (a file you changed since asks before it is overwritten), or to go to the chat. The terminal button shows the commands of the chat, running and finished, with their live output and a Stop button. The save button exports the chat as Markdown or JSON, including its changes and commands.

- **The AI works in every Studio**: with a document, sheet, slide deck, 3D scene, drawing, sound, video or picture open, the AI reads it (`studio_state`) and changes it (`studio_apply`) — it can draw pixel art pixel by pixel, fill a sheet, write slides or edit a sound. It can also create a new one (`studio_create`). The chat shows when it connects to an editor and what it applied; you see the operations first (Settings › AI › Permission: Edit Files), and one change is one undo step.
- **SSH from the AI chat**: with SSH hosts saved (Tools › Remote Machines), the AI can run commands on them (`ssh_run`), using your SSH login. Each connection shows in the chat, and *Permission: Run Commands on SSH Hosts* decides whether it asks every time, lets RYTE judge (read-only commands such as `uptime`, `df` or `systemctl status` run, others ask) or allows all.
- **Questions with answers to pick**: when a choice is yours to make, the AI asks with buttons above the input box. Click one, or type your own answer and press Enter; *Stop* tells the AI there was no answer. Replies are shown as formatted Markdown.

## AI coding CLIs

*AI CLI: Start Agent…* starts Claude Code, Codex CLI, Gemini CLI, OpenCode, Aider, Cursor CLI, GitHub Copilot CLI, Goose, Kimi Code CLI, Kiro CLI, Cline CLI or Continue CLI in a terminal of its own, named after it. Because it is the CLI itself, everything it offers works as usual — its skills, MCP servers, slash commands, settings and sign-in. CLIs that are not installed show their install command (**Install in a Terminal** runs it after asking).

- **Several agents at once**: tick *Work in its own Git worktree* and the agent gets a separate folder (next to the project, in `<project>-agents/`) and branch (`ryte/<cli>-<time>`), so two agents never edit the same files. RYTE suggests it when another agent already works in the folder, and asks before starting a second one there without it.
- **Review and merge**: *AI CLI: Agents and Worktrees…* lists every agent branch with the files it changed (double-click opens the agent's version). **Merge into Current Branch…** commits what the agent left uncommitted and merges it; conflicts stay for the merge editor. **Remove…** deletes the folder and branch, and asks first when work would be lost.
- **AI Workspace changes**: before agents that may edit files start (*AI: Open Agent Workspace*), RYTE saves a project snapshot. When they finish, the **Changes** tab lists every file that differs from it (your own edits in the folder included). **Review** opens a file in the diff editor, where **Revert This Change** undoes one change at a time; **Revert File** and **Revert All** put files back (files the agents created go to the trash); **Keep All** accepts the changes. Reverts first save the current state in the Recovery Center.
- **Send code**: *AI CLI: Send Selection to Agent* types the selection, with its file and lines, into a running agent; add your question and press Enter.

## Operating system development

*Tools › OS Dev* has what kernel work needs:

- **Run in QEMU…**: pick the machine (i386, x86_64, aarch64, riscv64, arm), a kernel (`-kernel`), a disk image or an ISO, memory and the kernel command line. The serial port appears in a terminal of its own, so `printf` to COM1 shows there; options stop on a triple fault instead of rebooting and log interrupts.
- **Debug in QEMU…**: QEMU waits on its GDB stub (port 1234) and gdb — or lldb when gdb isn't installed — attaches with the kernel's symbols and every breakpoint you set in the editor (F9), then continues.
- **Check Multiboot Header…**: finds a Multiboot 1 or 2 header and checks it the way GRUB and QEMU do — position and alignment, checksum, flags or tags, address fields — and says what a loader would refuse.
- **Decode GDT or IDT Entry…**: paste descriptors as 64-bit values, `dw` words or a memory dump and read base, limit, type, privilege and flags, or a gate's handler, selector and IST.
- **New Kernel Project…**: a Multiboot kernel that boots — `boot.S`, `kernel.c` (screen and serial output), `linker.ld`, a `Makefile` with `run`, `debug` and `iso`, and `grub.cfg`. It builds with i686-elf-gcc, or clang with ld.lld.

## Remote machines: SSH, SFTP and FTP

*Tools › Remote Machines › Remote: SSH, SFTP and FTP Hosts…* keeps your hosts (name, `user@host:port`, an optional SSH key, the folder to start in) and browses their files.

- **Terminal** opens an SSH session with the system's OpenSSH, so colours, keys from `~/.ssh`, the SSH agent and `~/.ssh/config` all work. Type the password there: RYTE never stores SSH passwords. On macOS and Linux that one login is shared with the file list for ten minutes.
- **Files**: browse (double-click a folder), **Download…**, **Upload…**, **New Folder…**, **Rename…**, **Delete…**. Double-click a file to open a copy in RYTE; saving it uploads it again.
- **FTP and FTPS** use curl; the password is asked when needed and can be remembered in the system keychain. It reaches curl through a private temporary file, never the command line.
- **Keys**: *Remote: Generate SSH Key…* makes an ed25519 key (the passphrase is typed in the terminal), and *Remote: Copy SSH Key to Host…* installs it with ssh-copy-id, so later logins need no password.

## Remote folders over SSH

- *Tools › Remote Machines › Remote: Open Remote Folder over SSH…* picks a saved SSH host and a folder on it. RYTE keeps a copy of the folder on this computer (in its data folder) and opens it as the workspace, so the explorer, search, editing and language servers work at local speed.
- Changes are synced both ways with `rsync` over the same OpenSSH login as the terminal: what you change, add or delete here is sent within a few seconds; the server's changes come back every 15 seconds and when you return to RYTE. *Remote: Sync Remote Folder Now* syncs at once. A file changed on both sides keeps the newer copy; files changed here and not sent yet are never overwritten.
- `.git`, `node_modules`, virtual environments and caches are not copied: run git, builds and tests on the server with *Remote: Open Terminal in Remote Folder*, which opens a shell there in the folder.
- The server needs `rsync` (most Linux distributions have it). Logins never wait for a password: use an SSH key, or sign in once with *Remote: SSH, SFTP and FTP Hosts…* › *Terminal* (the login is shared for 10 minutes).
- **Tools run on the server**: language servers, tasks (*Run Task*, build, test) and run commands start on the host in the remote folder, where the project's compilers and libraries are, and their file paths are mapped to the local copy (errors in Problems open the right file). The files you just saved are sent first. The host needs the language server installed (for example `clangd`, `pyright-langserver`, `rust-analyzer`); Java stays on this computer. *Settings › Run & Build › Run Tools Where the Code Lives* turns this off.

## Dev containers

- A folder with `.devcontainer/devcontainer.json` (or `.devcontainer.json`) opens in its container with *Dev Container: Reopen in Container*: RYTE builds the Dockerfile or pulls the image, starts the container with the folder mounted at `workspaceFolder` (default `/workspaces/<folder>`), runs `postCreateCommand` once, and from then on language servers, tasks and runs work inside it. *Dev Container: Open Terminal in Container* opens a shell there. Docker's messages go to Output.
- Supported keys: `image`, `build` (`dockerfile`, `context`, `args`), `workspaceFolder`, `remoteUser` / `containerUser`, `containerEnv`, `remoteEnv`, `forwardPorts` (published on 127.0.0.1), `runArgs`, `postCreateCommand`, `overrideCommand`, and `${localWorkspaceFolder}`, `${containerWorkspaceFolder}`, `${localEnv:NAME}`. Docker Compose configurations and Dev Container Features are not supported.
- *Dev Container: Rebuild Container* removes the container and creates it again; *Dev Container: Reopen Locally* stops it and runs everything on this computer again. When the folder opens and its container is already running, RYTE uses it again. Docker Desktop, OrbStack or Colima must be installed.

## Co-editing

- *Tools › Collaborate: Host a Session…* shares the open folder: it shows this computer's address, a port and a session code. Others choose *Collaborate: Join a Session…*, enter the address and the code, and you let each one in.
- Everyone types in the same file at once; edits merge as they arrive and nobody's typing is lost. Each person's cursor and selection show in their color, with the name on hover.
- Files the host has open are shared at once; a guest opens others with *Collaborate: Open a Shared File…*. Saving on a guest (Ctrl+S) saves the host's file. *Collaborate: Leave Session* ends it; a guest keeps the files as copies.
- The connection is not encrypted and works on the local network. Over the internet, use an SSH tunnel or a VPN.

## Reversing

*File › Reverse: Open for Reversing…* (or **Reverse** in Hackable Studio, or the button in the binary inspector) asks for a file and the CPU: x86 (16, 32, 64-bit), ARM, Thumb, ARM64, MIPS, RISC-V or PowerPC. The architecture in the header is preselected; files without headers (firmware, shellcode) are read as raw code from offset 0.

- **Functions** on the left list every function found in the binary, as in IDA: name, segment, start address, length, basic blocks and attributes (E entry, X exported, S symbol, L leaf, T thunk, N no return, R loops). Besides the entry point, symbols and exports, RYTE follows calls and scans for function starts in the background. Filter by name, address or segment, sort by any column, and **double-click** (or Enter) a function to go to its code.
- **Disassembly** (Capstone) shows each basic block. Double-click a jump or call to follow it, **Esc** goes back, **G** goes to an address or name.
- **Graph** (**Space**) draws the control flow: green is the branch taken, red the fall-through. Drag to move, Ctrl+wheel to zoom.
- **Decompile (F5)** turns the function into C with Ghidra's decompiler. It runs as a separate program (`ryte-decompile`), so it can take a moment on big functions and cannot crash RYTE. Types and names are guesses (`param_1`, `uVar1`), as in Ghidra.
- **Strings** lists the text in the file's sections with the number of places that use each one; double-click goes to the code that uses it (or lists the places when there are several). The disassembly shows the string, or the name, an instruction points at: `; "access denied"`, also when ARM64 builds the address with `adrp` + `add`.
- **X** lists the cross-references to what is under the cursor: who calls a function, jumps to a label, or reads a string or global. Enter goes there; **Esc** comes back.
- **N** renames a function, label or data address, **;** adds a comment to the line, **Y** sets a function's C prototype (`int check(const char *key)`) and **Shift+F1** edits C types (structs, enums, typedefs) for prototypes. Names appear in the function list, the disassembly, the graph and the decompiled C; a prototype gives the decompiled C its parameter names and types. Standard C types (`int`, `unsigned long`, `size_t`, `double`, `uint32_t` …) are translated for Ghidra; a struct that points at itself (`struct node *next` inside `struct node`) is not supported by Ghidra's parser, and anything it can't use shows as a `// Not applied` comment above the C. The same actions are in *Go › Reversing* and the command palette.
- Names, comments, prototypes, types and the CPU you picked are saved as you go in `<file>.ryteidb` beside the binary (JSON, fine to keep in Git), or in RYTE's data folder when that folder can't be written. A database that can't be read is never overwritten.
- **Memory Scanner** (*Reverse: Memory Scanner*): find a value in a running program's memory and narrow it down — pick a type (Int32/Int64/Float/Double), enter the value, a start address and a size, **First Scan**, then **Next Scan** keeps the addresses whose value *equals / increased / decreased / changed / unchanged*. Double-click a result to set a new value, or tick **Freeze** to keep writing it. It reads and writes through the debugger, so run the program with RYTE's debugger and pause it first (no extra OS permission).
- **Info** is the binary inspector; **Run** starts the file in the terminal, **Debug** opens it in lldb or gdb, **Hex** shows the function's bytes.
- **Emulate (Shift+F9)** runs the code from the cursor's instruction without running the program: x86-64 and ARM64 integer instructions over a copy of the file's memory and a stack of its own. Double-click a register in the panel to give the function its arguments, then use the debug keys: **F7** one instruction, **F8** over a call, **Ctrl+F7** to the return, **F9** to a breakpoint or the return, **Ctrl+F2** stops. The log shows what each instruction changed. Calls to imported functions are skipped and return 0; floating point, system calls and most vector instructions stop the emulation and say so.

*Reverse: Decompile JAR or Class…* decompiles `.jar`, `.war` and `.class` files with **Vineflower** or **CFR** (both included) and opens the Java sources as a folder in the workspace. It uses the Java installed on your computer (11 or newer); when there is none, RYTE offers to install it (Homebrew, winget, apt or dnf) or says where to get it.

Only reverse files you are allowed to analyze.

## Extensions, large files and updates

- Extensions can bring TextMate grammars (`.tmLanguage.json`) for languages RYTE has no definition for, and file icon themes: pick one with *View › Preferences: File Icon Theme…*.
- Lines longer than *Longest Line to Highlight* (20 000 characters) are not colored, and very large files are colored from the top while you already work, so minified and multi-megabyte files open quickly.
- *Help › Check for Updates…* looks for a newer release on GitHub (also once a day at startup; setting *Check for Updates*) and opens the download page. Nothing is installed automatically.

# Tools Menu

The **Tools** menu collects more than 200 utilities. Most of them work on the selection; without one they use the word, the line or the whole document as fits the tool. Every tool is also in the command palette (Ctrl+Shift+P) and can get a shortcut in Keyboard Shortcuts.

- **Text Case**: CONSTANT_CASE, dot.case, path/case, Train-Case, flatcase, sentence case, swap case, first letter upper or lower (the Edit › Transform menu has the common ones).
- **Encode / Decode**: Base64, URL, HTML entities, JSON strings, `\uXXXX`, hexadecimal, ROT13, regular-expression escaping and JWT decoding.
- **Hash**: MD5, SHA-1, SHA-256, SHA-512, SHA3-256 and CRC32 of the selection.
- **Insert**: UUID, date and time, Unix timestamps, random numbers, strings and passwords, Lorem Ipsum, sequence numbers (one per cursor), the file name or path, comment banners; timestamp ↔ date conversion.
- **Lines**: sort (ignoring case, naturally with numbers, by length), shuffle, remove empty lines, number lines, add a prefix or suffix, join or split with a separator, keep or delete lines containing text, delete debug statements (`console.log`, `print`…), count duplicates, align on `=` or any text, reverse, sort words, wrap or unwrap paragraphs at the ruler.
- **Whitespace & Unicode**: trim, collapse spaces, NFC normalization, remove accents or invisible characters, full-width ↔ half-width, straight quotes, character codes and selection statistics.
- **JSON / CSV / XML**: format, minify or sort JSON (key order kept when formatting), JSON → YAML, CSV ↔ JSON, CSV → Markdown table, TSV ↔ CSV, format or minify XML and CSS, uppercase SQL keywords, query string → JSON.
- **Numbers & Units**: evaluate a math expression (`2*(3+4)` or `sqrt(2)`), sum and average, decimal ↔ hexadecimal / binary / octal, px ↔ rem, hex color ↔ rgb().
- **Markdown**: bold, italic, strikethrough and code toggles, links, images, headings, lists, task lists, quotes, tables (insert and format) and a table of contents.
- **Editing**: increment or decrement the number at the cursor (Ctrl+Alt+= / Ctrl+Alt+-), add cursors to line ends (Shift+Alt+I), cursor undo (Ctrl+U), select word or paragraph, delete all left or right, transpose characters, insert a documentation comment for the function below (Ctrl+Alt+D), pick a color, **paste from clipboard history** (Ctrl+Alt+V), paste as a JSON string and insert a symbol.
- **Bookmarks**: toggle (Ctrl+Alt+K), next (Ctrl+Alt+L), previous (Ctrl+Alt+J), list all and clear. Bookmarks show as a ribbon in the gutter and move with the text.
- **HTML & Emmet**: wrap the selection with an abbreviation (`ul>li*` wraps each line), remove a tag, go to the matching tag and rename a tag pair. Typing `>` closes the tag and renaming an opening tag renames its closing tag as you type.
- **Navigation**: Go Back / Go Forward (Alt+Left / Alt+Right) through the places you jumped to, the last edit location (Ctrl+K Ctrl+Q), find the next / previous occurrence of the selection (Ctrl+F3 / Ctrl+Shift+F3), open the path or link at the cursor and find TODO / FIXME comments.
- **Editor Tabs**: close editors to the right or left, pin a tab (pinned tabs stay when others are closed), move tabs, maximize the editor.
- **Files**: duplicate, rename or delete the active file, a new file from the selection or with a language, save without formatting (Ctrl+K S), copy the file name, a line reference (`path:line`) or a Markdown code block, file statistics.
- **Git**: copy the branch name, copy or open the file's URL on GitHub / GitLab, stage, unstage or discard all, undo or amend the last commit, sync, fetch and prune, create, delete and push tags, merge, rebase, delete or rename branches, add to `.gitignore`, the commit graph and a file's history.
- **Toggles**: quickly switch whitespace, line numbers, inlay hints, auto save, sticky scroll, bracket colors, inline suggestions, code lens, semantic highlighting, indent guides, color decorators, trailing-whitespace and TODO highlighting, typewriter scrolling, format on save, auto closing tags, linked tag editing, the word count and read-only mode.

**Decorations** (Settings › Editor): `#hex` and `rgb()` colors are underlined in their color, TODO / FIXME / NOTE in comments are highlighted, trailing whitespace can be shaded, indent guides can be rainbow-colored and typewriter scrolling keeps the cursor line in the middle.

# Developer Kits

The buttons right of `</>` at the top open these tabs. Each also has a command in the command palette.

- **API Workbench**: open an OpenAPI / Swagger file (YAML or JSON; the open file is used when it is one), a GraphQL endpoint (its schema is fetched by introspection) or a gRPC server (through `grpcurl`, by server reflection or a `.proto` file). Pick an operation: the method, URL, headers and an example body are filled in from the description. **Start Mock Server** answers every operation with its example response on `127.0.0.1` (port 4010 by default), so a front end can run before the back end exists.
- **Code Map**: classes with their base classes, a call list with callers and callees as a graph, file dependencies from includes and imports, function complexity (branches counted; over 10 is yellow, over 20 red) and functions that look unused. It reads the source text, so it is an estimate: functions with the same name are merged and calls through pointers or reflection are not seen. Double-click to jump to the code; Ctrl+wheel zooms a graph.
- **Load Test**: sends requests from 1–200 concurrent users for up to 10 minutes and draws requests per second, response time and errors live, then gives the median, 90% and 99% response times and the status codes. Servers outside this computer and your local network ask for confirmation first. Only test servers you run or have permission to test.
- **Translation Editor**: opens `.json`, `.arb`, `.po` and Qt `.ts` files as one table, with the other languages next to the file opened together. Missing translations are marked; **Only missing** hides the rest. **Fill Missing with AI** translates up to 40 missing strings of the selected column with the AI chat's model; check them, then save. Unchanged files are written back byte for byte.
- **Scheduled Jobs**: type a cron expression to read it in words and see the next five runs. Edit the crontab of this computer or of an SSH host (Tools › Remote Machines) as a table and save it, and list systemd timers (Linux) and open their unit files.
- **Dependencies**: lists the packages of `package.json` (with the lock file), `requirements.txt`, `pyproject.toml`, `Cargo.toml`, `go.mod`, `vcpkg.json` and CMake `FetchContent`. **Check Online** asks the package registries for licenses and newest versions and osv.dev for known vulnerabilities (only names and versions are sent); vulnerable packages turn red and outdated ones yellow. **Export SBOM…** saves a CycloneDX 1.5 JSON file.
- **Screen recording**: records RYTE's window or the editor area at 10 frames a second for up to 2 minutes; press the button again to stop and save it as GIF or MP4. It needs `ffmpeg`. Only RYTE's own window is captured, not other apps.

# Comparing Files

The diff editor shows two versions side by side with changed lines and characters highlighted; F7 and Shift+F7 go to the next and previous change. The right side is editable when it is a file. Open it from:

- File › **Compare**: the active file with its saved version (Ctrl+K D), with the clipboard (Ctrl+K C) or with another file.
- Source Control: click a changed file (working tree or staged).
- Explorer: *Select for Compare* and *Compare with '…'*; Timeline entries.

*Diff Editor › Ignore Leading/Trailing Whitespace* hides whitespace-only changes.

# Keyboard Shortcuts

**Ctrl+K Ctrl+S** opens the Keyboard Shortcuts editor. Search by command name or key, or click **Record Keys** and press a combination to find what uses it. Double-click a command (or right-click › Change Keybinding) and press up to two chords such as Ctrl+K Ctrl+X; conflicts are shown before you accept. Right-click to add, remove or reset a keybinding, or copy the command ID. Your keybindings are saved in `keybindings.json` (*Open Keyboard Shortcuts (JSON)*), in the same format as VS Code; a `-` before the command removes a built-in key.

# Local History

Every time you save, RYTE keeps a copy of the file. The TIMELINE section in the Explorer lists these copies with the Git commits of the file: click one to compare, right-click to restore it or delete the history. The number of copies and the largest file kept are in Settings › Files (*Local History*).

# Code Intelligence

RYTE starts a language server for the languages it knows and downloads it the first time it is needed:

| Language | Server |
|---|---|
| C, C++, Objective-C | clangd |
| Python | basedpyright |
| C# | csharp-ls |
| Java | Eclipse JDT LS (needs a JDK) |
| Kotlin | Kotlin Language Server |

With a running server you get:

- **Completion** while typing and with Ctrl+Space, including snippets.
- **Signature help** while typing function arguments.
- **Hover** information when the mouse rests on code.
- **Diagnostics**: errors and warnings are underlined, marked in the gutter and listed in the Problems panel (Ctrl+Shift+M). F8 jumps to the next problem.
- **Go to Definition** (F12 or Ctrl+click), **Find All References** (Shift+F12), **Rename Symbol** (F2) and **Quick Fix** (Ctrl+.).
- **Outline** and **breadcrumbs** (the path and symbol bar above the editor).

The status bar shows each server's state. *Run › Restart Language Server* restarts it. In Settings › Language Servers you can turn servers off, point to your own executable or pass extra arguments. Without a server, RYTE still offers words from the document and keywords as completions.

- **Go to Declaration**, **Go to Type Definition** and **Go to Implementations** (Ctrl+F12) are in the Go menu and the editor's context menu.

**Semantic highlighting, inlay hints and code lens**: with a language server, names are colored by what they are (types, functions, macros, deprecated symbols struck through), parameter names and inferred types appear inside the code as small gray hints, and code lenses (references, implementations, run) appear after declarations — click one to use it. **Call and type hierarchy**: *Go › Show Call Hierarchy* (Shift+Alt+H) lists the callers of the function under the cursor in the *Hierarchy* panel; the button switches to the calls it makes. *Show Type Hierarchy* does the same for supertypes and subtypes. *Go to Symbol in Workspace…* (Ctrl+T) searches every symbol the language server knows. Each can be turned off in Settings › Editor.

## IntelliSense

The suggestion list opens while you type (or with Ctrl+Space) and **matches loosely**: type the letters of a name in order — `gEBI` finds `getElementById`, `calT` finds `calculateTotal`. Matched letters are highlighted and the best match comes first.

- An icon shows what each suggestion is: **m** method, **f** function, **v** variable, **C** class, **I** interface, **k** keyword, **s** snippet, **p** property and so on.
- The panel next to the list shows the signature and documentation of the selected item; Ctrl+Space shows or hides it.
- **Tab** or **Enter** inserts the selection; Escape closes the list. Characters the language server names (such as `.` or `(`) insert it too and are typed after it.
- Suggestions that need an import add the import line as well (auto-import).
- The rest of the selected suggestion is shown in gray in the editor (*Preview Suggestion*); *Suggestion Selection* can pick the one you used most recently.
- Inside a string that looks like a path (`"./"`, `"../src/"`), the files and folders there are suggested.
- Without a language server, RYTE suggests names from the open files of the same language, guessing whether each is a function, class, variable or property; after `.` members come first.

Language servers are now available for JavaScript and TypeScript (typescript-language-server), HTML, CSS / SCSS and JSON (vscode-langservers-extracted), Bash, YAML, PHP (Intelephense) and Dockerfile — these need Node.js — plus Go (gopls, needs Go), Rust (rust-analyzer), Lua (lua-language-server), and Swift, Dart and Zig when their tools are installed. Like the others they are found on PATH or downloaded on first use.

**Peek Definition** (Alt+F12) shows the definition in a box under the line without leaving the file; Enter opens it, Escape closes the box. **Format Selection** (Ctrl+K Ctrl+F) and **Organize Imports** (Shift+Alt+O) use the language server.

## Inline suggestions

While you type, RYTE shows what probably comes next as **gray ghost text** after the cursor:

- **Tab** accepts it, **Ctrl+Right** accepts the next word, **Escape** hides it.
- **Alt+]** and **Alt+[** switch between suggestions when there are several (shown as 1/3); **Alt+\\** asks for a suggestion right away.
- Typing the same characters keeps the rest of the suggestion.

The suggestions come from the code itself — no internet needed: a line that repeats a nearby pattern with the names changed (`user.age = 4;` above, typing `user.email =` suggests ` 4;`), whole blocks that repeat, and a small model learned from the open files. Language servers that offer inline completions are asked too.

**AI suggestions (optional)**: *AI: Choose Inline Suggestion Model…* (also in the AI chat's ⋯ menu) picks the provider and model AI suggestions use, separately from the chat: any provider of the AI chat (Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI, Ollama or one you added), with its model list loaded from the provider. A small, fast model works best. The code around the cursor is sent to that provider; Ollama runs on your computer, and code models that fill in the middle also get the code after the cursor. AI suggestions appear after a short pause and are listed first.

**Autocomplete on or off**: *Settings › Editor: Suggestions › Autocomplete* (or *Toggle Autocomplete* in the command palette, or the check boxes in the same dialog) turns the suggestion list while typing, ghost text and Tab completion off at once; Ctrl+Space and Alt+\\ still ask when you want.

## Offline completion engine

Without a language server — and alongside one — RYTE's own completion engine analyzes the code: the scopes around the cursor, declared and inferred types, the members of classes and of standard containers, and the declarations of every file in the folder (indexed in the background and cached between sessions). It runs offline, uses no AI and no GPU, and is made for ordinary laptops.

- **Suggestion list**: visible variables, parameters and members first, names whose type fits where the cursor is (`int total = |` prefers int variables), project declarations, keywords. After `.`, `->` or `::` only members are offered.
- **Ghost text** (Tab accepts): the next line of a sequence (`to.x = from.x;` `to.y = from.y;` → `to.z = from.z;`), a line written like an earlier one with the names exchanged, lines from the project that start the same way, and generated code: loops over collections (`for` → `for (const auto &item : items) {`), checks after nullable values and Go errors (`if err != nil { return 0, err }`), `switch` over all enum values, the value to `return`, `try` blocks, getters, setters, constructors, the next field assignment in a constructor, and C++ method bodies declared in the header but not yet defined (type `Class::`).
- **Tab** after a word completes it with the engine's best name when no language server runs.
- **Hover**: without a language server, resting the mouse on a name shows its declaration, inferred type and doc comment; problems at that spot are shown at the top.
- It learns which suggestions you accept and dismiss (stored only on this computer, never text that looks like a key or password). *Completion: Clear Learned Suggestions* forgets it, *Completion: Show Engine Status* shows the profile, the index and latency, *Completion: Rebuild Project Index* starts the index over.
- **Settings › Editor: Completion Engine**: on/off for the list, ghost text, code generation, line prediction, project code and learning; the minimum confidence of ghost text; files to leave out of the index; and the performance profile (Auto picks Eco, Balanced or Full from the computer's memory and steps down when completions get slow).

Languages: C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP, JavaScript, TypeScript, Python and Rust are analyzed with types; Go, Lua and Ruby with declarations only; other languages get word completion.

## Languages and snippets

Syntax highlighting covers more than 350 languages. Change the language of the current file with Ctrl+K M or by clicking the language in the status bar. Snippets for common constructs are offered in the completion list and expand with Tab.

After a snippet is inserted, **Tab** and **Shift+Tab** move between its placeholders (`$1`, `$2` … `$0`) and **Escape** leaves it; a placeholder used several times changes everywhere at once, and `${1|a,b|}` choices open a list. Snippets can use variables such as `$TM_FILENAME`, `$TM_SELECTED_TEXT`, `$CLIPBOARD`, `$CURRENT_YEAR` and `$UUID`.

**Tab completion**: with no suggestion list open, Tab after a word inserts the best match — an exact snippet prefix, else a language-server suggestion, a nearby word in the file or a keyword (*Editor › Tab Completion*: best match / snippets only / off).

**Your own snippets**: put VS Code snippet files in the `snippets` folder next to `settings.json` — `<language>.json`, or `*.code-snippets` with an optional `"scope": "cpp,python"` — or in the project's `.vscode` folder. Changes are picked up within a few seconds. *File › Configure User Snippets* opens or creates these files: one per language, a global `.code-snippets` file or one for the project.

RYTE ships about 470 snippets for some 40 languages — C, C++, C#, Java, Kotlin, Python, JavaScript, TypeScript, React (JSX / TSX), Go, Rust, Swift, Dart, Lua, Ruby, PHP, shell, PowerShell, HTML, CSS, SCSS, SQL, Markdown, Dockerfile, CMake, YAML, Vue and more. Common prefixes: `for`, `forr`, `while`, `if`, `ifelse`, `switch`, `try`, `fn` / `def` / `func`, `class`, `main`, `import`, `log` / `print`, `test`. Type the prefix and press Tab, then Tab through the placeholders.

# Running and Building

- **F5** starts debugging (or continues when paused). **Ctrl+F5** runs without debugging. **Ctrl+Shift+B** builds the project.
- RYTE detects the build system of the open folder: CMake (with Ninja when available), Gradle (Groovy and Kotlin DSL), Maven, .NET and Python projects. The **Project** view in the activity bar shows the detected tools and Gradle tasks.
- **Run Current File** compiles and runs a single file: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust and more.
- Output appears in the terminal. Build type, build folder, extra CMake/Gradle arguments, the C++ standard and compiler flags for single files are in Settings › Run & Build.

- **Tasks**: Terminal › Run Task… runs a task from `.vscode/tasks.json` (VS Code format: `command`, `args`, `options.cwd`, `env`, per-OS settings, `${workspaceFolder}`-style variables and `dependsOn`). The default build task runs with Ctrl+Shift+B and the default test task with *Run Test Task*. *Configure Tasks…* creates the file. A task's `problemMatcher` (`$gcc`, `$msCompile`, `$tsc`, `$eslint-stylish`, `$rustc`, `$python`, `$javac`, `$kotlinc`, `$go`, `$cmake` or your own `pattern` regexps, multi-line with `loop`) turns its output into problems: they appear in the Problems panel, as squiggles in the editor and as red / yellow file names. Without a matcher, the output of Run, build and tasks is still checked for common compiler errors (*Problems › Problems from Output*).
- **Errors explained**: every error found in the output of Run, build and tasks gets lines under it in the Problems panel (and in the tooltip of its underline): **Package** (your project's CMake target, Cargo / npm / Python / Go package, or the library: site-packages, node_modules, Qt module, Homebrew, Cargo registry, the SDK), **Where** it happened, and **Fix**. An error raised inside a library is underlined on the line of your code that led there (the last traceback frame or stack frame of yours, the `#include` or template use). A missing Python / npm / Rust / Go / Java package, Qt header or CMake package says what to install or add (`pip install`, `npm install`, `cargo add`, `go get`, `find_package` / `target_link_libraries`). Undefined symbols at link time are underlined on the target's `add_executable` / `add_library` line in CMakeLists.txt. Node.js stack traces are read too.

# Debugging

1. Click in the left margin of a line, or press F9, to set a **breakpoint**. Right-click a breakpoint to add a condition.
2. Press **F5**. RYTE builds if needed and starts the debugger for the file's language: lldb-dap or GDB for C/C++, debugpy for Python, netcoredbg for C#, java-debug for Java and kotlin-debug-adapter for Kotlin. Missing debuggers are downloaded automatically when possible.
3. When execution stops, the line is highlighted. Use the floating toolbar or the keys: Continue F5, Pause F6, Step Over F10, Step Into F11, Step Out Shift+F11, Restart Ctrl+Shift+F5, Stop Shift+F5.
4. The **Run and Debug** view (Ctrl+Shift+D) shows the call stack, variables and watch expressions. Hover a variable in the editor to see its value. The **Debug Console** (Ctrl+Shift+Y) evaluates expressions while paused.

# Python

- **Python: Select Interpreter** (or click the Python version in the status bar) lists the virtual environments in your folder (`.venv`, `venv`, `env`…), conda environments, pyenv versions, installations registered with the `py` launcher and Python on PATH. The choice is remembered per folder.
- The selected interpreter is used everywhere: Run, Debug, the language server (basedpyright) and the terminal, where its environment is put first on PATH so `python` and `pip` use it.
- **Python: Create Environment** creates `.venv` in the folder, installs `requirements.txt` if present and selects it.
- **Python: Start REPL** opens an interactive Python in the terminal.
- **Shift+Enter** in a Python file runs the selection in the REPL. Without a selection it sends the current line — or the whole block when the line ends with `:` — and moves to the next line.
- Type checking strictness, diagnostics scope, extra import paths and inlay hints are in Settings › Language Servers.

# Terminal

The terminal (Ctrl+`) is a real terminal: a pseudo console (ConPTY) on Windows and a pseudo terminal on macOS, running your shell — PowerShell on Windows and your login shell (zsh) on macOS by default, or any shell set in *Terminal › Shell*. Full-screen programs (vim, htop, less), colors, mouse, Korean input (IME) and wide characters work as in a normal terminal. Select to copy (Ctrl+Shift+C / ⌘C), paste with Ctrl+Shift+V / ⌘V, and Ctrl/⌘+click a file path (`src/main.cpp:12:5`) or web address to open it. With shell integration (zsh, bash, PowerShell) RYTE follows the current folder and knows when commands finish. *Terminal › Terminal Type* switches back to the simple command runner.

Open several terminals with **Ctrl+Shift+`** (New Terminal) and split one with **Ctrl+Shift+5**. The list on the right switches between terminals; right-click to rename or kill one. Run, build and tasks never type into your shell: each runs in a terminal of its own, shows the exit code when it finishes, and that terminal is reused by the next run (press a key in it to open a shell instead).

# Source Control (Git)

The Source Control view (Ctrl+Shift+G) shows staged changes and changes:

- Click a file to see its diff. Right-click to stage, unstage or discard.
- Type a message and press Ctrl+Enter or **Commit**. With nothing staged, *Commit All* stages everything first (smart commit).
- Branch menu: switch branches or create one. Pull, Push and Fetch are in the view's header; remotes can be added or changed.
- Clone a repository with File › Clone Git Repository…
- Changed lines are marked in the editor gutter: added, modified and deleted.

Auto fetch, pull with rebase, commit message length warnings and more are in Settings › Git.

- **Blame**: the line with the cursor shows who changed it last, when, and the commit message (*Git › Blame Annotations*, toggled with *Git: Toggle Blame Annotations*).
- **Stash**: Git menu › Stash, Stash (Include Untracked), Pop Latest Stash, and Apply / Pop / Drop Stash… to pick one. *Git: Checkout to…* switches to a branch or creates a new one.
- **Merge conflicts**: conflict blocks are highlighted with *Accept Current Change | Accept Incoming Change | Accept Both Changes | Compare Changes* above them. The Git menu also accepts all of one side and goes to the next or previous conflict.
- Click a changed file to open it in the diff editor.
- Click the branch (for example `main*`) in the status bar to see the changed files with their added and removed lines; click one to open its diff.

# Search

Search (Ctrl+Shift+F) looks through every file in the folder. Toggle match case and regular expressions, and limit the search to files such as `*.cpp, *.h`. Results are grouped by file; click a result to open it at that line. Excluded folders (node_modules, build…), the maximum number of results and the largest file to search are in Settings › Search.

Click the arrow to the left of the search box (or press Ctrl+Shift+H) to **replace in files**. Regular expressions can use `$1` groups. Replace one result, all in a file or everything; open files are changed in the editor (one undo step) and unsaved text is searched too. *Match Whole Word* and a *files to exclude* field narrow the search.

**Search editor**: *Open in Editor* (the button next to the SEARCH title) or *View › New Search Editor* (Ctrl+Shift+J) shows results in an editor tab with lines of context around each match. Change the query, files to include and context there and press Enter to search again; double-click, Enter or F12 on a line opens it. Save the tab as a `.code-search` file to keep the search and run it again later. Right-click a folder in the explorer › *Find in Folder…* limits a search to that folder (`./src/**` style include patterns work everywhere).

# Image Viewer

- **Mouse wheel** zooms toward the mouse, smoothly. **Click** zooms in, **Alt+click** zooms out.
- **Space + drag** (or middle-drag, or a plain drag) moves the image.
- At high zoom the pixels stay sharp and a pixel grid appears, so single pixels can be inspected. The bar at the bottom shows the size, the zoom and the position and color of the pixel under the mouse.
- Keys: + and − zoom, 0 fits the window, 1 shows the actual size, arrow keys move.
- Right-click: Copy Image, Copy Color, zoom commands, Copy Path, Save a Copy As… and Reveal in File Explorer.
- Animated GIF, WebP and APNG images play. Space (a tap, not a drag) or K pauses, comma and period step one frame, and the button at the bottom left plays and pauses. *Settings › Image Viewer › Play Animations*.

# PDF Viewer

PDF files open in RYTE's PDF viewer.

- The bar has page thumbnails, previous/next page, a page number field (type a number or a printed label such as `iv`), zoom (Fit Width, Fit Page or a percentage) and find in document.
- Ctrl+wheel or Ctrl+= / Ctrl+- zoom, Ctrl+0 fits the width. Ctrl+F finds; Enter and Shift+Enter go to the next and previous match.
- Password-protected documents ask for the password.
- Right-click: Copy Page Text, zoom, **Dark Pages** (inverts the pages with a dark theme) and the file actions.
- Initial zoom, thumbnails, dark pages and the page gap are in Settings › PDF Viewer.

# Font Viewer

Opening a font file shows its family, style and details, and four tabs:

- **Type tester**: type directly in the font. Pick a sample text and the size.
- **Waterfall**: the sample at many sizes.
- **Glyphs**: every character in the font. Filter by characters or a code point such as `U+AC00`; click a glyph for its details and copy it.
- **Info**: all names, version, license and other metadata.

Right-click for Copy character, Copy Font Family Name, Copy Preview as Image and the file actions.

# Audio and Video

Audio and video files play inside RYTE.

- Space (or K) plays and pauses, Left/Right seek, Up/Down change the volume, M mutes, L loops, Home goes to the start.
- The bar has play/pause, a seek bar (click anywhere to jump), time, loop, playback speed (0.25× to 2×), mute and volume.
- Video: click the picture to play or pause, double-click or F for full screen, Escape to leave it. Right-click to copy or save the current frame.
- Audio shows the cover art, title, artist, album, duration and bit rate when the file contains them.
- Autoplay, loop, starting volume and the seek step are in Settings › Audio & Video.

# Markdown Preview

With a Markdown file open, Ctrl+Shift+V opens a live preview beside it. Font, size and margins are in Settings › Markdown. Paste a screenshot or drop image files into a Markdown file to save them in an `assets/` folder next to it and insert `![](assets/…)` links (*Markdown › Image Folder*).

# HTML Preview

With an HTML file open, Ctrl+Shift+V (or *Open Preview* in the explorer's right-click menu) shows the page rendered by Chromium beside the code.

- **Live**: the preview reloads when the HTML file or the CSS, JavaScript and images it links change. Turn it off to pause the link; Reload (Ctrl+R) updates by hand.
- Unsaved edits show up while you type (*Settings › HTML Preview › Update While Typing*).
- **JS** turns JavaScript on or off. `console.log` messages appear in the Output panel.
- **Developer Tools** (F12) opens Chromium's DevTools beside the page: elements, styles, console, network.
- Open the page in the RYTE browser or in the system browser from the toolbar.

# Web Browser

The globe in the activity bar (or *Web Browser* in the Command Palette) opens a browser tab in RYTE's style. Type words to search with Google, or an address to open it.

- Back/Forward (Alt+Left/Right), Reload (Ctrl+R), Home, address bar (Ctrl+L), find in page (Ctrl+F), DevTools (F12).
- The page runs on the system's web engine — Microsoft Edge WebView2 on Windows, Safari's WebKit on macOS — so sites such as Google work as in a normal browser. On Windows, DevTools open in their own window.
- Select text in the editor and right-click › **Search on the Web**, or use *Search the Web…* (Ctrl+K Ctrl+W).
- Pages use RYTE's font, scrollbars and dark mode. The search engine, home page, zoom, JavaScript and styling are in Settings › Web Browser.

# Opening Files from File Explorer

On Windows, *File › File Associations…* lets RYTE open file types such as .py, .js and .ts from File Explorer, like VS Code. Pick the types, optionally add **Open with RYTE** to the right-click menu, and Apply. RYTE is added to *Open with*; the first time, Windows asks which app to use. **Remove All** undoes everything. Only your user account is changed.

Files opened this way go to the RYTE window that is already open (*Settings › Window › Open Files in the Running Window*).

# Fonts

The interface uses the bundled Pretendard font. In the code editor and terminal, Korean (Hangul) characters use the bundled D2Coding font while Latin text keeps the editor font. Change it in *Settings › Editor › Hangul Font*.

# Theme Studio

The Theme Studio (palette icon in the activity bar, or Ctrl+K Ctrl+T) edits every part of RYTE's look and previews changes live:

- Every color of the interface, the editor and syntax highlighting.
- Corner radius, border width, gaps between panels, window and panel opacity.
- A background image with its opacity and placement.
- Icon size and any icon replaced with your own SVG or PNG.
- Fonts and animation speed.
- **Syntax colors per language**: give one language its own keyword, string, comment… colors; every other language keeps the general ones.
- **Language pack** (*Edit Texts…*, or *Preferences: Edit Language Pack…*): change any text of RYTE's interface in your language. Your wording is kept in its own file, so updates never overwrite it; export or import it to share.

Save a theme to keep it, import or export it as a JSON file to share. Color Theme… (Ctrl+K Ctrl+Shift+T) switches themes quickly. Clicking a color swatch opens RYTE's color picker: drag in the square for saturation and brightness, use the strips for hue and opacity, type a hex value or RGBA numbers, pick from the theme's colors or recent colors, or take a color from anywhere on screen with the eyedropper.

# Settings

Settings (Ctrl+,) lists every option by category. Type in the search box to find one by name, key or description; type `@modified` to see only what you changed. Each changed setting has a dot and a reset button.

- **Language scope**: choose a language at the top to override settings only for that language (for example a different tab size for Python).
- **settings.json**: every setting is stored in a JSON file you can edit directly (*Open settings.json*); changes are applied as soon as the file is saved.
- The mouse wheel scrolls the page instead of changing number boxes, sliders and drop-downs (*Wheel Changes Values* turns that back on).
- **Display language**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский and Português (Brasil). RYTE restarts to apply it.

The complete list of settings with descriptions and default values is at the end of this help.

**Workspace settings**: a folder can have its own `.vscode/settings.json` (and a `.code-workspace` file its `"settings"` block), like in VS Code. Values there override your user settings for that folder, including `"[python]": { … }` language blocks. *File › Open Workspace Settings (JSON)* creates the file.

# Installing and Updating

- **Windows**: run `RYTE-Setup-<version>-x64.exe`. RYTE installs for your user account without administrator rights (to `%LOCALAPPDATA%\Programs\RYTE`); Options chooses the folder, Start menu and desktop shortcuts, opening code files from File Explorer and adding RYTE to PATH. Running a newer setup updates RYTE and keeps your settings. Uninstall from *Settings › Apps* or with *Uninstall RYTE.exe*; settings are removed only if you tick that box. `--silent` installs without questions.
- **macOS**: open `RYTE-macOS-universal.dmg` and drag RYTE onto Applications.

# Files and Folders on Disk

- Settings: `settings.json` in RYTE's application data folder (*Open Settings (JSON)* opens it).
- Downloaded language servers and debuggers: the `servers` folder next to it.
- Your themes: the `themes` folder next to it.

# Troubleshooting

- **No completions or errors**: check the language server in the status bar. If it says *not installed* or *install failed*, check your internet connection or set the executable in Settings › Language Servers, then use *Restart Language Server*. Java needs a JDK; set *Java: JDK* if it is not on PATH.
- **Python not found**: install Python or choose it with *Python: Select Interpreter*.
- **Nothing happens on Run**: open a folder with a build file, or use *Run Current File* for single files. Read the terminal for the compiler's messages.
- **A file opened as unreadable text**: close it and reopen; binary files show a notice instead. Use **Open Anyway** only for text files in an unusual encoding.
- **Everything looks too small or too large**: change *Interface Font Size* in Settings › Appearance or the zoom in Settings › Window.

# Extensions

Extensions add commands, key bindings, menus, settings, color themes, snippets, languages, language servers, side bar views, status bar items and web pages to RYTE. They use the same format and API names as VS Code extensions. **RYTE comes with no extensions**: the Extensions view (Ctrl+Shift+X) stays empty until you add your own.

- **Install**: in the Extensions view or the *Extensions* menu, *Install from File* (.rytex or .vsix), *Install from Folder* or *Install from Download Link* (a .rytex you published, e.g. on GitHub). From a script: `RYTE --install-extension file.rytex`, `--uninstall-extension publisher.name`, `--list-extensions`.
- **Manage**: the gear next to an extension enables or disables it, reloads it, uninstalls it or opens its settings. Click an extension for its page: README, what it contributes, changelog and its log.
- **Make your own**: *Extensions › New Extension…* creates a ready-to-run extension from a template (command, color theme, snippets, language support, webview panel, tree view, language features, language server). It is loaded from its folder and reloads every time you save; errors appear as notifications and in *Output › Extension Host*. `types/ryte.d.ts` gives suggestions for the whole API while you type.
- **Share**: *Extensions › Package Extension…* makes a `.rytex` file that others install with *Install from File*.
- **Code**: extensions run in a separate process (`ryte-exthost`), so a broken extension cannot freeze RYTE. `require('ryte')` (or `require('vscode')`) gives the API; modern JavaScript works, Node.js modules other than `path`, `os` and `events` do not.
- **Studio editors**: `ryte.studio` lets an extension read and change the open document, sheet, slides, 3D scene, drawing, sound, video or picture as JSON operations (one undo step each), add spreadsheet functions written in JavaScript (`registerSheetFunction`), add tools that appear in *Studio: Run Extension Tool…* (`registerProcessor`), watch changes (`onDidChange`), create and open files, switch Studios, and add style sheet rules or a title to the RYTE window. Everything an extension added goes away when it stops. See `docs/EXTENSION-STUDIO-API.md`.
- **Permissions**: before an extension connects to the internet, runs a program or touches files outside the workspace, RYTE asks you. Settings › Extensions turns running extensions off or changes this. *Settings › Extensions › Full Access for Extensions* lets every extension do all of this without asking — only for extensions you fully trust.

## Advanced workflows

- **Game nodes**: in **Logic Graph**, add events, conditions and actions. Drag an output to another node; true/false ports branch. Double-click edits fields, dragging to blank disconnects. Graphs are saved with the scene and run in editor, HTML and desktop exports.
- **Native debugging**: **Native: Record Program…** records a program with Linux rr. Replay opens its directory; Step Back sends `reverse-stepi`. Export packs it into a native `.trace`; Import extracts and replays it. A compatible rr/CPU/kernel is required; this is different from Python’s JSON trace.
- **Native: Hot Swap Function…**: open replacement C/C++/Rust source, enter PID, exported symbol (`image!symbol` for a library) and compiler flags. Saving rebuilds and patches it through LLDB. Active calls, short entry regions and incompatible layouts are rejected. Declared POD migration uses `.ryte/hot-reload-state.json`; unknown aliases/pointer fields are unsupported. C# uses `dotnet watch`. **Native: Stop Hot Reload** stops watching. OS debugger permissions apply.
- **Plot: Plot Selection** opens a floating plot: `vec3(r*cos(x),r*sin(x),h*x)`, `ray(0,0,0,dx,dy,dz)` and component-wise `bezier(u,a,b,c,d)` work. Coefficients become sliders; drag orbits 3D. `x` spans −10…10, `u` 0…1; trig uses radians. `length3`, `dot3`, `raySphere` and `rayPlane` provide scalar math/intersection results.
- **GPU: Capture Source Profile…** needs NVIDIA Nsight Compute, Python bindings and kernel line info. Choose the executable, arguments and SDK module folder. Source-correlated measurements become a heatmap on matching open files. CSV import also accepts File/Line/Metric/Unit/Value. Samples and cycles keep their units; they are not invented nanoseconds. This capture backend covers CUDA, not every graphics API.
- **Compiler AST** in Code Map uses Clang and `compile_commands.json`. The 3D view highlights transitive callers and data readers; dashed links represent data use. Dynamic aliases remain a static-analysis limit. Large passes report truncation.
- **View collaboration**: host **Collaborate: Share Editor or Debugger…**, guest **Collaborate: Open Shared View**. Request control requires separate host approval for pointer/wheel and debugger controls. Stop sharing revokes it. Frames run up to 10 fps; this is not zero-latency desktop control.
- **Data**: **SQL Sandbox** runs selected SQLite queries live, read-only, with Python 3, 1,000-row/five-second limits. Open Database selects your file. In API Workbench, paste a schema into Body and press **Mock JSON Schema** to start a loopback example endpoint using the chosen method/path. Complex constraints need examples/defaults.
- **Projects**: **Workspace: Run Command in Every Folder…** runs one terminal per folder; **Workspace: Stop Group Terminals** stops that group. **Terminal: Command Favourites…** saves command chains (one per line, stop on failure). **Files: Recently Changed…** lists recently modified files; Sessions saves tab sets. Symbol search combines ready language servers across configured folders.
- **Update and Test** in Dependencies reviews a package-manager command, backs up manifests/locks and runs detected tests after a successful update; no tests means compatibility is unverified. **Check Before Saving** optionally reviews errors, leftovers and masked secrets before saving. **Change Project Port…** updates matching `.env` PORT variables; restart the server afterwards.

Details, contracts and limits: `docs/ADVANCED-TOOLS.md`, `docs/GAME-ENGINE.md` and `docs/COLLABORATION.md`.

You can also choose **Collaborate: Leave Session** in the top Lab menu. **Leave Session** in the WebRTC window or hosting confirmation stops the connection/hosting and revokes shared-view control. After connecting, **Close** only closes the window.

- **Leave Session** — macOS: **⌘⌥⇧E** · Windows/Linux: **Ctrl+Alt+Shift+E**

## Update completion checks

- **Memory Scanner:** Int64 input and edits preserve the full signed 64-bit range. Values are little-endian; the paused debug adapter must advertise memory read/write support. Scan up to 1 MiB per region. Unreadable trailing bytes are excluded. Reset, a type change or ending the debugger clears frozen writes; resuming pauses them. Writes are batched to avoid flooding the adapter.
- **Shader:** opening `.ryshader` uses the Dev editor, and shader files appear under project Assets. Delete removes selected nodes and their wires; drag an input port into empty space to disconnect. Undo/Redo restore edits, moves and connections. Invalid graphs clear the generated-code export; malformed files are protected from overwrite. Preview needs an available compatible OpenGL context; graph editing and GLSL export remain usable without GPU preview.
- **AI Debate (CLI):** In an active collaboration session, open **Collaborate: AI Debate…** from Tools, Lab or the command palette. Choose Claude Code, Codex CLI or Gemini CLI and a model (leave **CLI default model** selected to use its own default). **Connect Account** opens the official CLI sign-in terminal; an already signed-in CLI reuses its own account. The host enters a topic and starts; partners select their own CLI and press **Join with My AI**. Everyone must approve. Each computer runs its own CLI and shares actual replies; login credentials are never exchanged. RYTE does not require an API key here. Account eligibility, quotas and billing follow the CLI’s authentication and provider rules. The current file is optional, off by default, up to 6000 characters. Participants and their chosen CLI providers receive the topic, selected context and replies. CLI requests run in an empty temporary folder with plan/read-only settings; existing CLI account configuration still applies. Stop, decline, close, disable AI or disconnect cancels the debate and local CLI process. File collaboration remains active. Supports 2–6 participants (WebRTC: two), at most 12 turns, 2-minute approval and 5-minute turn deadlines. CLI versions and model access must support non-interactive streaming. Detailed setup: `docs/COLLABORATION.md`.

CLI discovery briefly reuses previous results. After installing a CLI, use Connect Account or Check Connection to refresh immediately. Bursts of output are grouped to keep the interface responsive; final output is included before a request finishes.

## Unity collaboration (macOS and Windows)

Use the same Unity Editor version and close Unity for initial synchronization. Host a session from the project folder; both people open **Collaborate: Unity Project…**. Host: **Connect Project**. Guest: choose an empty folder or existing copy, then **Connect Project → Synchronize**. Assets, Packages, ProjectSettings and .meta files transfer; Library/Temp stay local. C# uses live co-editing. For scenes/prefabs/images: **Reserve → edit/save → Publish Selected**. Resolve conflicts with **Use Host Copy** or **Keep Local Copy**. Reservations protect publication, not Unity Inspector operations. Recovery copies remain in `.ryte-unity/recovery`. Closing the window keeps sync running; Stop Sync or Leave Session ends it. Limits: 10,000 files, 64 MiB per file, 2 GiB total. Live scene-object editing is not included. Details: `docs/UNITY-COLLABORATION.md`.


## Collaboration settings

Hosting/joining opens one settings window. In Connection choose General Code, Unity or Unreal Engine, Host/Join, TCP/WebRTC, your name and project folder. TCP guests also enter the address and code. After admission, Project Sync connects the chosen engine profile; guests click Synchronize to download. Unity preserves .meta files; Unreal shares .uproject, Config, Content, Source, Plugins, Build and Shaders, excluding generated caches. Use matching engine versions/associations and reserve scenes/maps/binary assets before publishing. AI Debate in the same window selects your signed-in CLI and model; each person explicitly joins with their own AI. Closing the window cancels local AI participation but keeps an established session. Leave Session ends it. Unreal Editor interaction and a real Mac/Windows Unreal pair have not been validated.
