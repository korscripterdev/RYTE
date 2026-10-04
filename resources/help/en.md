# Getting Started

RYTE is a native code editor. Everything is built in — there are no extensions to install.

- **Open a folder**: File › Open Folder… (Ctrl+K Ctrl+O), drag a folder onto the window, or pick one under *Recent* on the Welcome page. The folder becomes the workspace: the explorer, search, Git, language servers, build tools and the terminal all work inside it.
- **Open a file**: click it in the explorer, use Quick Open (Ctrl+P), File › Open File… (Ctrl+O), or drag it onto the window.
- **Find any command**: the Command Palette (Ctrl+Shift+P) lists every command with its shortcut. Type a few letters to filter.
- **Change anything**: Settings (Ctrl+,) holds every option. The Theme Studio changes how RYTE looks.
- RYTE remembers the open folder, files, layout and window size and restores them next time (*Settings › Workbench › Restore Session*).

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

# Workbench and Layout

The window is made of rounded panels:

- **Activity bar** (far left): Explorer, Search, Source Control, Project, Run and Debug, and at the bottom the Theme Studio and Settings. Click the active icon again to hide the side bar.
- **Primary side bar**: shows the view picked in the activity bar.
- **Editor area**: tabs of open files. Split it with Ctrl+\ to see files side by side; each split is an *editor group* (up to *Maximum Editor Groups*).
- **Secondary side bar**: the Outline of the current file.
- **Panel**: Terminal, Output, Problems, References and Debug Console.
- **Status bar**: Git branch, problems, cursor position, indentation, encoding, language, Python interpreter, language server state and theme. Click an item to act on it.

## Layout buttons

The four buttons at the top right toggle the primary side bar (Ctrl+B), the panel (Ctrl+J) and the secondary side bar (Ctrl+Alt+B). The first button opens **Customize Layout**: show or hide every part, move the side bar left or right, move the panel to the bottom, left or right, Zen Mode (Ctrl+K Z) and full screen (F11).

## Tabs

Drag tabs to reorder them. Right-click a tab for Close, Close Others, Split Right, Copy Path and Reveal in Explorer. A dot (●) marks unsaved changes. Ctrl+Tab and Ctrl+Shift+Tab switch tabs; Ctrl+W closes one.

Ctrl+K Ctrl+W closes all editors and Ctrl+K U closes the saved ones. **Ctrl+Shift+T** reopens the editor you closed last. **Ctrl+R** (Open Recent) lists recent folders and files; File › New Window (Ctrl+Shift+N) opens another window.

## Command Palette and Quick Open

- **Ctrl+P** — find a file by name. Type `:` followed by a number to jump to a line.
- **Ctrl+Shift+P** — run any command.
- **Ctrl+Shift+O** — jump to a symbol (function, class…) in the current file.
- **Ctrl+G** — go to a line.

The search box at the top of the window (the *command center*) opens Quick Open too.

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

- Click the encoding in the status bar to **Reopen with Encoding** or **Save with Encoding**: UTF-8, UTF-8 with BOM, UTF-16, EUC-KR/CP949, Shift JIS, GBK, Big5, Windows code pages and more. Files that are not valid UTF-8 open with the system's encoding when *Guess Encoding* is on.
- Click LF/CRLF to change the line endings and the indentation item to switch between tabs and spaces, change the size or detect it again.
- **.editorconfig** files are followed: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` and `insert_final_newline` (*Files › EditorConfig*).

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

**AI suggestions (optional)**: in Settings › AI, choose **Claude** (enter an Anthropic API key; the code around the cursor is sent to Anthropic) or **Ollama** (a code model running on your computer, nothing leaves it). AI suggestions appear after a short pause and are listed first.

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

With a Markdown file open, Ctrl+Shift+V opens a live preview beside it. Font, size and margins are in Settings › Markdown.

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
- **Permissions**: before an extension connects to the internet, runs a program or touches files outside the workspace, RYTE asks you. Settings › Extensions turns running extensions off or changes this.
