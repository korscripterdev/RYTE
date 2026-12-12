"""Single source of truth for RYTE's settings.

    python scripts/settings_schema.py

writes resources/settings/schema.json (read by the app) and
src/core/SettingsStrings.cpp (lets lupdate pick up titles/descriptions for translation).

To add a setting for a new feature: add one S(...) line in the right category,
re-run this script, and read it in code with Settings::value("key").
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

CATEGORIES = []


def category(name):
	CATEGORIES.append({"name": name, "settings": []})


def S(key, type_, default, title, description, **extra):
	entry = {"key": key, "type": type_, "default": default, "title": title, "description": description}
	if "options" in extra:
		opts = []
		for o in extra.pop("options"):
			opts.append({"value": o[0], "label": o[1]} if isinstance(o, tuple) else {"value": o, "label": o})
		entry["options"] = opts
	entry.update(extra)
	CATEGORIES[-1]["settings"].append(entry)


ON_OFF = [("on", "On"), ("off", "Off")]

# ---------------------------------------------------------------------------
category("Editor: Font & Display")
S("editor.fontFamily", "font", "", "Font Family", "Editor font. Empty uses the theme's editor font.")
S("editor.hangulFontFamily", "font", "D2Coding", "Hangul Font", "Font used only for Korean (Hangul) characters in the editor and terminal. Latin text keeps the editor font. Empty uses the system fallback.")
S("editor.fontSize", "int", 0, "Font Size", "Editor font size in pixels. 0 uses the theme's size.", min=0, max=72)
S("editor.fontWeight", "enum", "normal", "Font Weight", "Weight of the editor font.",
  options=[("light", "Light"), ("normal", "Normal"), ("medium", "Medium"), ("bold", "Bold")])
S("editor.letterSpacing", "double", 0.0, "Letter Spacing", "Extra space between characters, in pixels.", min=-2, max=10, step=0.1)
S("editor.fontLigatures", "bool", True, "Font Ligatures", "Use the font's programming ligatures (e.g. => and !=).")
S("editor.lineNumbers", "enum", "on", "Line Numbers", "How line numbers are shown.",
  options=[("on", "On"), ("off", "Off"), ("relative", "Relative"), ("interval", "Every 10 lines")])
S("editor.renderLineHighlight", "enum", "line", "Highlight Current Line", "How the current line is highlighted.",
  options=[("none", "None"), ("line", "Line"), ("gutter", "Gutter only"), ("all", "Line and gutter")])
S("editor.renderWhitespace", "enum", "none", "Render Whitespace", "Show spaces and tabs as visible marks.",
  options=[("none", "None"), ("all", "All")])
S("editor.renderControlCharacters", "bool", False, "Render Control Characters", "Show line and paragraph separators.")
S("editor.rulers", "list", [], "Rulers", "Columns at which to draw vertical rulers, e.g. 80, 120.")
S("editor.guides.indentation", "bool", True, "Indent Guides", "Draw vertical guides at each indentation level.", perLanguage=True)
S("editor.guides.rainbow", "bool", False, "Rainbow Indent Guides", "Give each indentation level's guide its own color.")
S("editor.colorDecorators", "bool", True, "Color Decorators", "Underline #hex and rgb() colors in their own color; Tools › Editing › Pick Color changes them.", perLanguage=True)
S("editor.colorSwatches", "bool", True, "Color Swatches", "Show a small color square in front of color codes (#rgb, rgb(), hsl()); click it to pick a new color and the code changes with it.", perLanguage=True)
S("editor.scrollbarPreview", "bool", True, "Scroll Bar Preview", "Hovering the scroll bar shows the code at that height.")
S("editor.sessionEditMarks", "bool", True, "Mark Lines Edited This Session", "A thin bar in the gutter marks the lines you changed since the file was opened (separate from the Git marks).")
S("editor.renderTrailingWhitespace", "bool", False, "Highlight Trailing Whitespace", "Shade spaces and tabs at the end of lines (not on the line being edited).", perLanguage=True)
S("editor.trailingWhitespace.ignoreBlankLines", "bool", True, "Ignore Blank Lines", "Lines with only whitespace are not shaded as trailing whitespace.")
S("editor.highlightTodo", "bool", True, "Highlight TODO Comments", "Highlight TODO, FIXME, HACK, XXX, BUG and NOTE in comments.", perLanguage=True)
S("editor.typewriterScrolling", "bool", False, "Typewriter Scrolling", "Keep the line with the cursor in the middle of the editor.")
S("editor.guides.highlightActiveIndentation", "bool", True, "Highlight Active Indent Guide", "Make the guide of the current block brighter.")
S("editor.glyphMargin", "bool", True, "Breakpoint Margin", "Show the margin used for breakpoints, git changes and problems.")
S("editor.folding", "bool", True, "Code Folding", "Allow collapsing code regions.", perLanguage=True)
S("editor.showFoldingControls", "enum", "mouseover", "Show Folding Controls", "When the fold arrows in the gutter are visible.",
  options=[("always", "Always"), ("mouseover", "On hover"), ("never", "Never")])
S("editor.foldingStrategy", "enum", "auto", "Folding Strategy", "How fold regions are found.",
  options=[("auto", "Language syntax"), ("indentation", "Indentation")], perLanguage=True)
S("editor.matchBrackets", "enum", "always", "Highlight Matching Brackets", "Highlight the bracket matching the one at the cursor.",
  options=[("always", "Always"), ("never", "Never")])
S("editor.occurrencesHighlight", "bool", True, "Highlight Occurrences", "Highlight other occurrences of the word under the cursor.")
S("editor.selectionHighlight", "bool", True, "Highlight Selection Matches", "Highlight other occurrences of the selected text.")
S("editor.wordWrap", "enum", "off", "Word Wrap", "How long lines are wrapped.",
  options=[("off", "Off"), ("on", "Wrap at window edge"), ("wordWrapColumn", "Wrap at column"), ("bounded", "Window edge or column")], perLanguage=True)
S("editor.wordWrapColumn", "int", 80, "Word Wrap Column", "Column used by the column-based word wrap modes.", min=20, max=400, perLanguage=True)
S("editor.padding.top", "int", 4, "Top Padding", "Space above the first line, in pixels.", min=0, max=100)
S("editor.breadcrumbs", "bool", True, "Breadcrumbs", "Show the path and symbol bar above the editor.")
S("editor.breadcrumbs.symbols", "bool", True, "Breadcrumb Symbols", "Include the symbol under the cursor in the breadcrumbs.")
S("editor.breadcrumbs.icons", "bool", True, "Breadcrumb Icons", "Show icons in the breadcrumbs.")
S("editor.diagnostics.underline", "bool", True, "Squiggly Underlines", "Underline problems reported by language servers.")
S("editor.diagnostics.gutter", "bool", True, "Problem Dots in Gutter", "Mark lines with problems in the gutter.")
S("editor.gitDecorations", "bool", True, "Git Change Bars", "Show added, modified and deleted lines in the gutter.")
S("editor.semanticHighlighting.enabled", "bool", True, "Semantic Highlighting", "Color code with the language server's knowledge of each name (types, functions, parameters, macros, deprecated symbols).")
S("editor.semanticHighlighting.italicParameters", "bool", False, "Italic Parameters", "Show function parameters in italics (semantic highlighting).")
S("editor.inlayHints.enabled", "enum", "on", "Inlay Hints", "Show parameter names and inferred types from the language server inside the code.",
  options=[("on", "On"), ("off", "Off")])
S("editor.inlayHints.parameterNames", "bool", True, "Inlay Hints: Parameter Names", "Show parameter names before call arguments.")
S("editor.inlayHints.types", "bool", True, "Inlay Hints: Types", "Show inferred types of variables and return values.")
S("editor.codeLens", "bool", True, "Code Lens", "Show actionable information from the language server (references, implementations, run / debug) at the end of declarations.")

# ---------------------------------------------------------------------------
category("Editor: Cursor & Selection")
S("editor.cursorStyle", "enum", "line", "Cursor Style", "Shape of the text cursor.",
  options=[("line", "Line"), ("line-thin", "Thin line"), ("block", "Block"), ("underline", "Underline")])
S("editor.cursorWidth", "int", 2, "Cursor Width", "Width of the line cursor in pixels.", min=1, max=8)
S("editor.cursorBlinking", "enum", "smooth", "Cursor Blinking", "How the cursor blinks.",
  options=[("blink", "Blink"), ("smooth", "Smooth fade"), ("solid", "Solid")])
S("editor.cursorBlinkInterval", "int", 530, "Cursor Blink Interval", "Milliseconds between blinks.", min=200, max=2000)
S("editor.cursorSmoothCaretAnimation", "enum", "theme", "Smooth Caret Animation", "Animate the cursor when it moves.",
  options=[("theme", "Use theme"), ("on", "On"), ("off", "Off")])
S("editor.cursorSurroundingLines", "int", 0, "Cursor Surrounding Lines", "Minimum number of lines kept visible above and below the cursor.", min=0, max=30)
S("editor.multiCursorModifier", "enum", "alt", "Multi-Cursor Modifier", "Modifier key held while clicking to add a cursor.",
  options=[("alt", "Alt"), ("ctrlCmd", "Ctrl / Cmd")])
S("editor.multiCursorMergeOverlapping", "bool", True, "Merge Overlapping Cursors", "Combine cursors that end up at the same place.")
S("editor.columnSelection", "bool", True, "Column Selection", "Alt+Shift+drag selects a rectangular block.")
S("editor.emptySelectionClipboard", "bool", True, "Copy Line Without Selection", "Copy or cut the whole line when nothing is selected.")
S("editor.copyWithSyntaxHighlighting", "bool", True, "Copy with Syntax Colors", "Copied code also carries its syntax colors, so it keeps them when pasted into documents and mail.")
S("editor.copyFlash", "bool", True, "Flash Copied Line", "Briefly highlight what Ctrl+C copied when nothing was selected.")
S("editor.pasteOptions", "bool", True, "Paste Options Button", "After pasting, show a small button to paste again as plain text, with adjusted indentation, as a string or (for JSON) as types.")
S("editor.warnSecretPaste", "bool", True, "Warn When Pasting Secrets", "Show a warning when pasted text looks like a password, API key or private key.")
S("editor.selectionClipboard", "bool", False, "Select to Copy", "Copy selected text to the clipboard automatically.")
S("editor.doubleClickSelectsWord", "bool", True, "Double-Click Selects Word", "Double-clicking selects the word under the mouse.")
S("editor.hangulWordStops", "bool", True, "Stop Before Korean Particles", "Ctrl+← / Ctrl+→ (⌥ on macOS) stop between a Korean word and its particle: 파일|을, 폴더|에서.")
S("editor.hangulDoubleClickWithoutParticle", "bool", False, "Double-Click Korean Word Without Particle", "Double-clicking 파일을 selects only 파일.")
S("editor.commitCompositionOnShortcut", "bool", True, "Finish Composing Before Shortcuts", "When a Korean (or other) syllable is being composed, Ctrl+S, Ctrl+Z and other shortcuts finish it first, so it is saved or undone too.")
S("editor.recommendHangulFont", "bool", True, "Suggest a Hangul Coding Font", "On the first start in Korean, suggest coding fonts with Hangul that are installed on this computer.")

# ---------------------------------------------------------------------------
category("Editor: Editing")
S("editor.tabSize", "int", 4, "Tab Size", "Number of spaces a tab is equal to.", min=1, max=16, perLanguage=True)
S("editor.insertSpaces", "bool", True, "Insert Spaces", "Insert spaces when pressing Tab.", perLanguage=True)
S("editor.detectIndentation", "bool", True, "Detect Indentation", "Use the indentation style found in the opened file.", perLanguage=True)
S("editor.autoIndent", "bool", True, "Auto Indent", "Keep and adjust indentation when pressing Enter.", perLanguage=True)
S("editor.autoClosingBrackets", "enum", "always", "Auto Close Brackets", "Insert the closing bracket automatically.",
  options=[("always", "Always"), ("beforeWhitespace", "Before whitespace"), ("never", "Never")], perLanguage=True)
S("editor.autoClosingQuotes", "enum", "always", "Auto Close Quotes", "Insert the closing quote automatically.",
  options=[("always", "Always"), ("beforeWhitespace", "Before whitespace"), ("never", "Never")], perLanguage=True)
S("editor.autoClosingOvertype", "bool", True, "Type Over Closing Characters", "Typing a closing character steps over an auto-inserted one.")
S("editor.autoClosingDelete", "bool", True, "Delete Pairs Together", "Backspace between a pair removes both characters.")
S("editor.autoSurround", "bool", True, "Surround Selection", "Typing a bracket or quote with a selection wraps it.")
S("editor.fadeAutoClosed", "bool", True, "Fade Auto-Closed Characters", "Show closing brackets and quotes typed for you faded until you type past them.")
S("editor.trimAutoWhitespace", "bool", True, "Trim Whitespace-Only Lines", "Remove the indentation left on a blank line when the cursor moves away.")
S("editor.undoGrouping", "enum", "auto", "Undo Steps", "How much one Undo takes back while typing.",
  options=[("auto", "Everything typed in a row"), ("word", "One word at a time"), ("pause", "Until a pause of a second")])
S("editor.splitStrings", "bool", True, "Split Strings on Enter", "Enter inside a string closes it and continues on the next line the way the language joins strings.")
S("editor.continueComments", "bool", True, "Continue Comments on Enter", "Enter at the end of a line comment or doc comment starts the next line as a comment.")
S("editor.autoCorrect", "bool", True, "Fix Common Typos", "Correct well-known typos (teh → the, fucntion → function) when a word ends. Undo keeps what you typed.")
S("editor.autoCorrectWords", "list", [], "Own Typo Corrections", "More corrections as typo=word, one per entry (for example 'cosnole=console').")
S("editor.commentMovesDown", "bool", False, "Move Down After Commenting", "Toggle Line Comment without a selection moves the cursor to the next line, so pressing Ctrl+/ again comments the lines one after another.")
S("editor.formatOnPaste", "bool", False, "Format on Paste", "Format pasted code with the language server (when it can format a range).", perLanguage=True)
S("editor.toggleValues", "list", [], "Own Values to Toggle", "More values for Toggle Value (Ctrl+Alt+T), each entry a cycle like 'dev,staging,prod'. Built in: true/false, on/off, left/right, == / != and more.")
S("editor.focusMode", "bool", False, "Focus Mode", "Dim everything except the block (or paragraph) the cursor is in.")
S("editor.focusMode.dimming", "double", 0.6, "Focus Mode Dimming", "How much the rest of the code fades in focus mode (0.1 faint – 0.9 almost hidden).", min=0.1, max=0.9, step=0.05)
S("editor.outdentOnCloseBrace", "bool", True, "Outdent Closing Brace", "Move a closing brace back to the block's indentation.")
S("editor.smartBackspace", "bool", True, "Smart Backspace", "Backspace in leading whitespace removes a whole indentation level.")
S("editor.checkBeforeSave", "bool", False, "Check Before Saving", "Before saving, review TODO notes, debug output and possible secrets.", perLanguage=True)
S("editor.formatOnSave", "bool", False, "Format On Save", "Format the document with its language server when saving.", perLanguage=True)
S("editor.formatOnSaveTimeout", "int", 1500, "Format On Save Timeout", "Milliseconds to wait for the formatter before saving anyway.", min=200, max=10000)
S("emmet.triggerExpansionOnTab", "bool", True, "Emmet: Expand on Tab", "Expand Emmet abbreviations (ul>li*3, .box, m10…) with Tab in HTML, CSS and similar files.", perLanguage=True)
S("editor.snippets", "bool", True, "Snippets", "Expand snippet prefixes with Tab and offer snippets in suggestions.", perLanguage=True)
S("editor.tabCompletion", "enum", "on", "Tab Completion", "What Tab does after a word when no suggestion list is open.",
  options=[("on", "Insert the best matching suggestion"), ("onlySnippets", "Expand snippet prefixes only"), ("off", "Insert a tab")])
S("editor.snippets.highlightPlaceholders", "bool", True, "Highlight Snippet Placeholders", "Shade the placeholders of an inserted snippet; Tab and Shift+Tab move between them, Escape leaves the snippet.")
S("editor.commentAddSpace", "bool", True, "Space After Comment Marker", "Insert a space after the comment marker when commenting lines.")
S("editor.find.seedSearchStringFromSelection", "bool", True, "Find Uses Selection", "Fill the find box with the selected text.")
S("editor.find.caseSensitive", "bool", False, "Find: Match Case by Default", "Start the find bar with Match Case enabled.")
S("editor.find.regex", "bool", False, "Find: Regex by Default", "Start the find bar with regular expressions enabled.")
S("editor.find.highlightAll", "bool", True, "Find: Highlight All Matches", "Highlight every match while the find bar is open.")
S("editor.find.loop", "bool", True, "Find: Wrap Around", "Continue from the start after the last match.")
S("editor.find.autoFindInSelection", "bool", True, "Find in Selection Automatically", "With several lines selected, Ctrl+F searches only inside them.")
S("editor.find.preserveCase", "bool", False, "Replace: Preserve Case", "Replacing keeps the case of what was found: foo → bar, Foo → Bar, FOO → BAR.")

# ---------------------------------------------------------------------------
category("Editor: Suggestions")
S("editor.autocomplete.enabled", "bool", True, "Autocomplete", "Turn automatic completion on or off as a whole: the suggestion list while typing, ghost text (local, engine, language server, extension and AI) and Tab completion. When off, Ctrl+Space and Alt+\\ still ask on request, and Tab only expands snippets.")
S("editor.quickSuggestions", "bool", True, "Suggest While Typing", "Show completions automatically while typing.", perLanguage=True)
S("editor.quickSuggestionsDelay", "int", 10, "Suggestion Delay", "Milliseconds to wait before showing completions.", min=0, max=2000)
S("editor.quickSuggestionsMinChars", "int", 2, "Minimum Characters", "Characters to type before completions appear.", min=1, max=10)
S("editor.suggestOnTriggerCharacters", "bool", True, "Suggest on Trigger Characters", "Show completions after '.', '->' and '::'.")
S("editor.acceptSuggestionOnEnter", "bool", True, "Accept Suggestion With Enter", "Enter accepts the highlighted completion (Tab always does).")
S("editor.suggest.maxVisible", "int", 12, "Visible Suggestions", "Number of completion items shown at once.", min=3, max=40)
S("editor.suggest.showIcons", "bool", True, "Suggestion Icons", "Show kind icons next to completion items.")
S("editor.suggest.filter", "enum", "prefix", "Suggestion Filtering", "How typed text filters completion items.",
  options=[("prefix", "Starts with"), ("contains", "Contains")])
S("editor.snippetSuggestions", "enum", "top", "Snippet Suggestions", "Where snippets appear in the suggestion list.",
  options=[("top", "Top"), ("bottom", "Bottom"), ("none", "Hidden")])
S("editor.wordBasedSuggestions", "bool", True, "Word-Based Suggestions", "Suggest words from the document when no language server is running.")
S("editor.wordBasedSuggestionsMode", "enum", "matchingDocuments", "Word Suggestions From", "Which open documents word-based suggestions come from.",
  options=[("currentDocument", "The current document"), ("matchingDocuments", "Open documents of the same language"), ("allDocuments", "All open documents")])
S("editor.suggestSelection", "enum", "first", "Suggestion Selection", "Which suggestion is selected when the list opens.",
  options=[("first", "The best match"), ("recentlyUsed", "The most recently used"), ("recentlyUsedByPrefix", "The one last used for the same typed text")])
S("editor.suggest.preview", "bool", True, "Preview Suggestion", "Show the rest of the selected suggestion as ghost text in the editor.")
S("editor.suggest.showInlineDetails", "bool", False, "Details on Every Row", "Show the type or signature on every suggestion row, not only the selected one.")
S("editor.suggest.insertMode", "enum", "insert", "Suggestion Insert Mode", "What accepting a suggestion in the middle of a word does.",
  options=[("insert", "Insert, keeping the text after the caret"), ("replace", "Replace the rest of the word")])
S("editor.acceptSuggestionOnCommitCharacter", "bool", True, "Accept on Commit Characters", "Characters the language server names (such as '.' or '(') accept the selected suggestion and are typed after it.")
S("editor.suggest.paths", "bool", True, "Path Suggestions", "Inside a string that looks like a path (./, ../, folder/), suggest the files and folders there.")
S("editor.suggest.localityBonus", "bool", True, "Nearby Words First", "Rank words that appear close to the caret higher.")
S("editor.suggest.hangulWords", "bool", True, "Korean Words in Suggestions", "Typing Korean opens word suggestions too, with Korean words from comments and strings (파일을 also offers 파일). Off leaves Korean words out.")
S("editor.inlineSuggest.enabled", "bool", True, "Inline Suggestions", "Show what probably comes next as grey ghost text; Tab accepts, Ctrl+Right accepts one word, Escape hides it, Alt+] and Alt+[ show other suggestions, Alt+\\ asks for one.")
S("editor.inlineSuggest.delay", "int", 250, "Inline Suggestion Delay", "Milliseconds after typing before an inline suggestion appears.", min=0, max=3000)
S("editor.inlineSuggest.local", "bool", True, "Local Inline Suggestions", "Suggest from patterns in the open files (repeated lines with the names changed, and a model of the code you write). Works offline.")
S("editor.inlineSuggest.languageServer", "bool", True, "Language Server Inline Suggestions", "Ask the language server for inline completions when it offers them.")
S("editor.inlineSuggest.maxLines", "int", 8, "Inline Suggestion Lines", "The most lines an inline suggestion shows.", min=1, max=40)
S("editor.parameterHints.enabled", "bool", True, "Parameter Hints", "Show function signatures while typing arguments.")
S("editor.hover.enabled", "bool", True, "Hover", "Show information when the mouse rests on code.")
S("editor.hover.delay", "int", 450, "Hover Delay", "Milliseconds before the hover appears.", min=0, max=3000)
S("editor.hover.numbers", "bool", True, "Number Conversions on Hover", "Hovering a number shows it in decimal, hex, binary and octal, and the character it stands for.")
S("editor.hover.engine", "bool", True, "Offline Hover Information", "Without a language server, hovering a name shows its declaration, inferred type and doc comment from the offline completion engine.")
S("editor.hover.problems", "bool", True, "Problems on Hover", "Hovering code with an error or warning shows the message at the top of the hover.")
S("editor.hover.summary", "bool", True, "Short Documentation on Hover", "Show only the first paragraph of the documentation; the rest is cut.")
S("editor.hover.maxDocumentation", "int", 1200, "Hover Documentation Length", "The most characters of documentation a hover shows.", min=80, max=20000)
S("editor.gotoDefinitionWithCtrlClick", "bool", True, "Ctrl+Click Goes to Definition", "Ctrl/Cmd+click a symbol to jump to its definition.")

# ---------------------------------------------------------------------------
category("Editor: Completion Engine")
S("completion.engine.enabled", "bool", True, "Offline Completion Engine", "Complete names, members and whole lines from an analysis of the code (scopes, types, the project's declarations). Works offline, without AI or a language server.")
S("completion.engine.list", "bool", True, "Engine Suggestions in the List", "Add the engine's names, members and generated code to the suggestion list.")
S("completion.engine.inline", "bool", True, "Engine Ghost Text", "Show the engine's predictions of the rest of the line or the next lines as ghost text.")
S("completion.engine.performance", "enum", "auto", "Performance Profile", "How much work each completion may do. Auto picks from the computer's memory and lowers itself when completions get slow.",
  options=[("auto", "Auto"), ("eco", "Eco"), ("balanced", "Balanced"), ("full", "Full")])
S("completion.engine.minimumConfidence", "double", 0.5, "Ghost Text Confidence", "Predictions less certain than this are not shown as ghost text.", min=0.1, max=0.95, step=0.05)
S("completion.engine.synthesis", "bool", True, "Generate Code", "Loops over collections, checks after nullable values and errors, switch cases, getters, setters, constructors and missing method bodies.")
S("completion.engine.prediction", "bool", True, "Predict Lines", "Predict a line written like an earlier one, and the next line of a sequence (fields, parameters, enum members).")
S("completion.engine.retrieval", "bool", True, "Similar Project Code", "Complete a line from lines in the project that start the same way.")
S("completion.engine.projectIndex", "bool", True, "Index the Project", "Read the declarations of every source file in the folder in the background, so names from other files complete. Kept in a cache between sessions.")
S("completion.engine.exclude", "list", [], "Excluded from the Index", "Glob patterns of files and folders the index skips, e.g. *.generated.cpp, third_party. Build folders, node_modules and hidden folders are always skipped.")
S("completion.engine.tab", "bool", True, "Tab Uses the Engine", "Without a language server, Tab after a word completes it with the engine's best name.")
S("completion.engine.learning", "bool", True, "Learn from Choices", "Rank higher what you accept and lower what you dismiss. Stored only on this computer; text that looks like a key or password is never stored.")

category("AI")
S("ai.enabled", "bool", True, "AI Features", "Turn every AI feature on or off: the AI chat, AI inline suggestions, MCP servers and the AI command-line tools.")
S("ai.providers", "json", [], "AI Providers", "Services the AI chat can use: id, name, kind (\"openai\" for any OpenAI-compatible API, or \"anthropic\"), baseUrl, model, keyEnv. Empty uses the built-in list: Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI and Ollama. API keys are kept in the system keychain (AI: Set API Key…), not here.")
S("ai.chat.provider", "string", "anthropic", "Chat Provider", "Id of the provider the AI chat uses (see AI Providers).")
S("ai.chat.systemPrompt", "string", "You are the coding assistant inside RYTE, a code editor. Answer briefly and precisely, show code in fenced blocks with the language, and use the tools to read the user's files instead of guessing.", "System Prompt", "Instructions given to the model before every chat. RYTE adds the folder, the open file and the available skills after it.")
S("ai.chat.temperature", "double", -1.0, "Temperature", "Randomness of answers from 0 to 2. -1 leaves it to the model (some models only accept their default).", min=-1, max=2, step=0.1)
S("ai.chat.maxTokens", "int", 8192, "Maximum Answer Length", "The most tokens one answer may use.", min=256, max=200000)
S("ai.chat.includeActiveFile", "bool", True, "Include the Open File", "Tell the model which file is open and what is selected in it.")
S("ai.chat.tools", "bool", True, "Let the AI Use Tools", "The model may read files in the folder, list and search them, write, edit and delete files, run commands, load skills and call MCP tools. What it may do without asking is set by the permissions below.")
S("ai.permissions.writeFile", "enum", "ask", "Permission: Write Files", "Whether the AI chat asks before creating or overwriting a file. Let RYTE judge: files in the open folder are written, files outside it or holding keys, settings or Git data still ask. Every change can be undone from the chat's Changes page.",
  options=[("ask", "Ask every time"), ("auto", "Let RYTE judge the risk"), ("allow", "Allow all")])
S("ai.permissions.editFile", "enum", "ask", "Permission: Edit Files", "Whether the AI chat asks before changing part of a file. Let RYTE judge works as for writing files.",
  options=[("ask", "Ask every time"), ("auto", "Let RYTE judge the risk"), ("allow", "Allow all")])
S("ai.permissions.deleteFile", "enum", "ask", "Permission: Delete Files", "Whether the AI chat asks before deleting a file. Let RYTE judge deletes only files the AI created in the same chat.",
  options=[("ask", "Ask every time"), ("auto", "Let RYTE judge the risk"), ("allow", "Allow all")])
S("ai.permissions.runCommand", "enum", "ask", "Permission: Run Commands", "Whether the AI chat asks before running a command. Let RYTE judge runs read-only, build and test commands (git status, ls, cmake --build, npm test …) and asks for everything else; commands cannot be undone.",
  options=[("ask", "Ask every time"), ("auto", "Let RYTE judge the risk"), ("allow", "Allow all")])
S("ai.permissions.ssh", "enum", "ask", "Permission: Run Commands on SSH Hosts", "Whether the AI chat asks before running a command on one of your SSH hosts (Tools › Remote Machines). Every connection is shown in the chat. Let RYTE judge runs read-only commands (ls, cat, df, systemctl status …) and asks for everything else; remote commands cannot be undone.",
  options=[("ask", "Ask every time"), ("auto", "Let RYTE judge the risk"), ("allow", "Allow all")])
S("ai.permissions.record", "enum", "ask", "Permission: Record RYTE's Window", "Whether the AI chat asks before recording RYTE's window to a GIF or MP4 (up to 2 minutes). Only RYTE's own window is recorded, never other apps, but it can show code or keys that are on screen.",
  options=[("ask", "Ask every time"), ("allow", "Allow all")])
S("ai.permissions.studio", "enum", "ask", "Permission: Change Studio Editors", "What the AI chat may do to the open game scene, UI design, picture, document or other Studio editor. Read only: it can look but not change anything. Ask every time: you see each change before it is applied. Allow all: changes are applied at once; each one is still a single undo step in the editor.",
  options=[("readOnly", "Read only"), ("ask", "Ask every time"), ("allow", "Allow all")])
S("ai.chat.commandTimeout", "int", 600, "Command Time Limit", "Seconds a command the AI runs may take before it is stopped.", min=10, max=86400)
S("ai.chat.saveHistory", "bool", True, "Save Chat History", "Keep chats in RYTE's data folder so they can be reopened from the history.")
S("ai.skills.folders", "list", [], "Extra Skill Folders", "More folders with skills (each skill a folder with SKILL.md). The workspace's .claude/skills and .ryte/skills, ~/.claude/skills and RYTE's own skills folder are always read.")
S("ai.mcp.servers", "json", {}, "MCP Servers", "Model Context Protocol servers, as in Claude Desktop: { \"name\": { \"command\": \"npx\", \"args\": [\"-y\", \"@modelcontextprotocol/server-filesystem\", \"/path\"], \"env\": {} } }. Their tools are offered to the model.")
S("ai.cli.tools", "json", [
  {"name": "Claude Code", "command": "claude", "install": "npm install -g @anthropic-ai/claude-code"},
  {"name": "Gemini CLI", "command": "gemini", "install": "npm install -g @google/gemini-cli"},
  {"name": "Codex CLI", "command": "codex", "install": "npm install -g @openai/codex"},
], "AI Command-Line Tools", "AI tools that run in the terminal (AI: Open … in Terminal): name, command, and the command that installs it.")
S("ai.inlineSuggest.provider", "enum", "off", "AI Inline Suggestions", "Ask an AI model for inline suggestions (ghost text) as well, with any provider the AI chat can use, including your own in AI Providers. The code around the caret is sent to that provider; Ollama runs on this computer. AI: Choose Inline Suggestion Model… picks the provider and model from a list.",
  options=[("off", "Off"), ("chat", "Same provider as the AI chat"), ("anthropic", "Anthropic (Claude)"), ("openai", "OpenAI"), ("google", "Google AI Studio (Gemini)"),
           ("openrouter", "OpenRouter"), ("nvidia", "NVIDIA NIM"), ("xai", "xAI (Grok)"), ("ollama", "Ollama (this computer)")])
S("ai.inlineSuggest.model", "string", "", "AI Suggestion Model", "Model id for AI inline suggestions, separate from the chat's model (a small, fast model works best). Empty uses the model chosen for that provider in the AI chat.")
S("ai.anthropic.model", "string", "", "Claude Model (Older Setting)", "Used for Claude inline suggestions when AI Suggestion Model is empty.")
S("ai.ollama.url", "string", "http://localhost:11434", "Ollama Address", "Where the Ollama server runs.")
S("ai.ollama.model", "string", "qwen2.5-coder:1.5b", "Ollama Model", "Ollama model for inline suggestions when AI Suggestion Model is empty. Code models that support fill-in-the-middle get the code after the caret too; other models are asked like a chat.")
S("ai.inlineSuggest.delay", "int", 700, "AI Suggestion Delay", "Milliseconds after typing before the AI model is asked.", min=100, max=5000)
S("ai.inlineSuggest.contextLines", "int", 150, "AI Context Lines", "Lines before the caret sent to the model (40 lines after it are sent too).", min=10, max=2000)

# ---------------------------------------------------------------------------
S("reverse.maxFunctions", "int", 20000, "Reversing: Most Functions", "The most functions the reversing view finds in one binary.", min=100, max=200000)

category("Text Tools")
S("textTools.dateFormat", "string", "yyyy-MM-dd", "Date Format", "Format of Insert Date (yyyy year, MM month, dd day, ddd weekday).")
S("textTools.timeFormat", "string", "HH:mm:ss", "Time Format", "Format of Insert Time (HH hours, mm minutes, ss seconds, AP am/pm).")
S("textTools.uuidUppercase", "bool", False, "Uppercase UUIDs", "Insert UUID writes uppercase letters.")
S("textTools.randomMin", "int", 1, "Random Number From", "Smallest number Insert Random Number writes.", min=-1000000000, max=1000000000)
S("textTools.randomMax", "int", 100, "Random Number To", "Largest number Insert Random Number writes.", min=-1000000000, max=1000000000)
S("textTools.randomLength", "int", 16, "Random String Length", "Length of Insert Random String and Insert Strong Password.", min=1, max=512)
S("textTools.remBase", "double", 16.0, "rem Size in Pixels", "Root font size used by Pixels to rem and rem to Pixels.", min=1, max=100, step=1)

# ---------------------------------------------------------------------------
category("Editor: Minimap & Scrolling")
S("editor.stickyScroll.enabled", "bool", True, "Sticky Scroll", "Keep the lines that open the current scopes (class, function, block) at the top while scrolling.", perLanguage=True)
S("editor.stickyScroll.maxLineCount", "int", 5, "Sticky Scroll Lines", "The most lines sticky scroll shows.", min=1, max=20)
S("editor.maxTokenizationLineLength", "int", 20000, "Longest Line to Highlight", "Lines longer than this many characters are not syntax highlighted, so minified files stay fast to open and scroll (0: highlight every line).", min=0, max=1000000)
S("editor.bracketPairColorization.enabled", "bool", True, "Bracket Pair Colorization", "Color (), [] and {} by how deeply they are nested; unmatched closing brackets are shown as errors.", perLanguage=True)
S("html.autoClosingTags", "bool", True, "Auto Closing Tags", "Typing '>' after an opening tag adds its closing tag, and '</' finishes the closing tag (HTML, XML, JSX, Vue, PHP).", perLanguage=True)
S("editor.linkedEditing", "bool", True, "Linked Tag Editing", "Renaming an opening HTML/XML tag renames its closing tag as you type.", perLanguage=True)
S("editor.clipboardHistorySize", "int", 30, "Clipboard History Size", "How many copied texts Paste from Clipboard History (Ctrl+Alt+V) remembers.", min=1, max=200)
S("editor.minimap.enabled", "bool", True, "Minimap", "Show the zoomed-out document map.")
S("editor.minimap.width", "int", 96, "Minimap Width", "Width of the minimap in pixels.", min=40, max=240)
S("editor.minimap.scale", "int", 2, "Minimap Line Height", "Pixel height of one line in the minimap.", min=1, max=4)
S("editor.minimap.showSlider", "enum", "always", "Minimap Slider", "When to show the visible-area slider.",
  options=[("always", "Always"), ("mouseover", "On hover")])
S("editor.minimap.opacity", "int", 75, "Minimap Opacity", "Opacity of the minimap text, in percent.", min=10, max=100)
S("editor.smoothScrolling", "enum", "theme", "Smooth Scrolling", "Animate scrolling with the mouse wheel.",
  options=[("theme", "Use theme"), ("on", "On"), ("off", "Off")])
S("editor.mouseWheelScrollSensitivity", "double", 1.0, "Scroll Sensitivity", "Multiplier for mouse wheel scrolling.", min=0.1, max=5, step=0.1)
S("editor.fastScrollSensitivity", "double", 5.0, "Fast Scroll Sensitivity", "Multiplier when holding Alt while scrolling.", min=1, max=20, step=0.5)
S("editor.mouseWheelZoom", "bool", True, "Ctrl+Wheel Zoom", "Change the editor font size with Ctrl/Cmd and the mouse wheel.")
S("editor.scrollBeyondLastLine", "bool", True, "Scroll Beyond Last Line", "Allow scrolling so the last line can reach the top.")
S("editor.horizontalScrollbar", "enum", "auto", "Horizontal Scrollbar", "When the horizontal scrollbar is shown.",
  options=[("auto", "When needed"), ("visible", "Always"), ("hidden", "Never")])
S("editor.verticalScrollbar", "enum", "auto", "Vertical Scrollbar", "When the vertical scrollbar is shown.",
  options=[("auto", "When needed"), ("visible", "Always"), ("hidden", "Never")])

# ---------------------------------------------------------------------------
category("Files")
S("files.autoSave", "enum", "off", "Auto Save", "When modified files are saved automatically.",
  options=[("off", "Off"), ("afterDelay", "After a delay"), ("onFocusChange", "When focus changes"), ("onWindowChange", "When the window loses focus")])
S("files.autoSaveDelay", "int", 1000, "Auto Save Delay", "Milliseconds after the last edit before saving.", min=100, max=60000)
S("files.trimTrailingWhitespace", "bool", True, "Trim Trailing Whitespace", "Remove spaces at the ends of lines when saving.", perLanguage=True)
S("files.insertFinalNewline", "bool", False, "Insert Final Newline", "Make sure the file ends with a newline when saving.", perLanguage=True)
S("files.trimTrailingWhitespaceModifiedOnly", "bool", False, "Trim Only Lines You Changed", "With Trim Trailing Whitespace on, remove trailing spaces only on the lines you edited since opening the file, so diffs stay small.", perLanguage=True)
S("files.suggestNameFromContent", "bool", True, "Name Untitled Files From Their Text", "Saving an untitled file suggests a name from its first heading, class or line, with the language's extension.")
S("files.trimFinalNewlines", "bool", False, "Trim Final Newlines", "Remove extra empty lines at the end when saving.", perLanguage=True)
S("files.eol", "enum", "auto", "End of Line", "Line endings for new files and saving.",
  options=[("auto", "Keep the file's"), ("lf", "LF (\\n)"), ("crlf", "CRLF (\\r\\n)")])
S("workbench.localHistory.enabled", "bool", True, "Local History", "Keep a copy of a file every time it is saved, shown in the Timeline.")
S("workbench.localHistory.maxFileEntries", "int", 50, "Local History Entries", "The most saved copies kept per file.", min=1, max=1000)
S("workbench.localHistory.maxFileSize", "int", 256, "Local History File Size", "Files larger than this (KB) are not kept in Local History.", min=1, max=10240)
S("files.editorConfig", "bool", True, "EditorConfig", "Follow .editorconfig files: indentation, line endings, charset, trailing whitespace and final newline.")
S("files.encoding", "enum", "utf8", "Default Encoding", "Encoding used for files without a byte order mark that are not valid UTF-8.",
  options=[("utf8", "UTF-8"), ("windows1252", "Western (Windows 1252)"), ("iso88591", "Western (ISO 8859-1)"), ("cp949", "Korean (EUC-KR / CP949)"),
           ("shiftjis", "Japanese (Shift JIS)"), ("eucjp", "Japanese (EUC-JP)"), ("gbk", "Simplified Chinese (GBK)"), ("gb18030", "Simplified Chinese (GB 18030)"),
           ("big5", "Traditional Chinese (Big5)"), ("windows1251", "Cyrillic (Windows 1251)"), ("koi8r", "Cyrillic (KOI8-R)"), ("windows1250", "Central European (Windows 1250)")])
S("files.autoGuessEncoding", "bool", True, "Guess Encoding", "Open files that are not valid UTF-8 in the legacy encoding their bytes fit best (EUC-KR / CP949, Shift JIS, GBK, Big5, Windows 1252 …).")
S("files.notifyGuessedEncoding", "bool", True, "Tell When an Encoding Was Guessed", "Show a notice when a file opens in a guessed legacy encoding.")
S("files.saveFeedback", "enum", "none", "When Saving", "What Save (Ctrl+S) shows.",
  options=[("none", "Nothing"), ("flash", "Flash the tab"), ("sound", "Short sound")])
S("files.hotExit", "enum", "onExit", "Hot Exit", "Close without asking about unsaved changes and bring them back on the next start, like VS Code.",
  options=[("onExit", "Keep unsaved changes"), ("off", "Ask to save")])
S("files.encodingBom", "enum", "auto", "UTF-8 BOM", "Whether saved files start with a byte order mark.",
  options=[("auto", "Keep the file's"), ("never", "Never"), ("always", "Always")])
S("files.maxSizeMB", "int", 50, "Largest File to Open", "Files larger than this (MB) are not opened in the editor.", min=1, max=2048)
S("files.largeFileWarningMB", "int", 10, "Large File Warning", "Before opening a text file larger than this (MB), offer to open it read-only.", min=1, max=2048)
S("files.updateImportsOnRename", "enum", "ask", "Update Imports on Rename", "After renaming a file in the explorer, change the import / include lines that name it.",
  options=[("ask", "Ask"), ("always", "Always"), ("never", "Never")])
S("files.offerOutsideFolder", "bool", True, "Offer to Add Outside Folders", "When a file outside the open folders is opened, offer once to add its folder to the workspace.")
S("files.reloadOnExternalChange", "bool", True, "Reload Changed Files", "Reload files changed outside RYTE when they have no unsaved edits.")
S("files.defaultLanguage", "string", "", "Default Language", "Language mode for new untitled files (e.g. python). Empty means plain text.")
S("files.svgOpenMode", "enum", "ask", "Open SVG Files", "How SVG files are opened.",
  options=[("ask", "Ask every time"), ("image", "As an image"), ("code", "As code")])
S("files.confirmDelete", "bool", False, "Confirm Delete", "Ask before moving files to the trash. When off, a notification offers Undo instead.")
S("explorer.expandAllExclude", "list", ["node_modules", ".git", "build", "dist", "out", "target", ".venv", "venv", "__pycache__", "Pods", "DerivedData"], "Keep Closed by Expand All", "Folders Expand All leaves closed: names (wildcards allowed) or full paths. Right-click a folder > Exclude from Expand All adds its path.")
S("explorer.screenshotHide", "list", [], "Hidden in Screenshot Mode", "Files and folders (full paths or names) hidden from the explorer while screenshot mode is on. Right-click > Hide in Screenshot Mode adds one.")
S("explorer.screenshotMode", "bool", False, "Screenshot Mode", "Hide the entries listed in Hidden in Screenshot Mode, for screenshots and screen sharing.")
S("files.exclude", "list", [".git", ".DS_Store", "Thumbs.db", "__pycache__"], "Exclude", "File and folder names hidden from the explorer and quick open (wildcards allowed).")

# ---------------------------------------------------------------------------
category("Security")
S("security.secrets.enabled", "bool", True, "Find Secrets in Code", "Mark API keys, tokens, private keys and passwords written into files as warnings. A line with ryte:ignore-secret is skipped, and .ryte/secrets-ignore lists paths to skip.")
S("security.secrets.checkCommits", "bool", True, "Check Commits for Secrets", "Before committing, look for secrets in the staged lines and ask before they go into the history.")
S("security.secrets.mask", "bool", True, "Hide Secrets on Screen", "Draw found secrets as •••• until the cursor or mouse is on their line (for screen sharing and streams).")
S("security.dependencies.checkOnOpen", "bool", False, "Check Dependencies When a Folder Opens", "Look up the packages in lock files on OSV.dev when a folder opens and when a lock file changes. Package names and versions are sent to osv.dev.")
S("security.codeRules.enabled", "bool", True, "Built-in Security Rules", "Warn about risky code such as SQL built from strings, eval, shell=True, innerHTML and disabled TLS checks.")
S("security.disabledRules", "list", [], "Turned-off Security Rules", "Ids of built-in security rules not to report, e.g. python-shell-true.")
S("security.semgrep.onSave", "bool", False, "Run Semgrep on Save", "Run Semgrep on a file when it is saved (Semgrep must be installed).")
S("security.semgrep.config", "string", "p/security-audit", "Semgrep Rules", "The --config passed to Semgrep: a registry ruleset such as p/owasp-top-ten, or a rules file of the project.")

# ---------------------------------------------------------------------------
category("Explorer")
S("explorer.openOnSingleClick", "bool", True, "Open on Single Click", "Open files with one click instead of a double click.")
S("explorer.showHiddenFiles", "bool", True, "Show Hidden Files", "Show files and folders whose names start with a dot.")
S("explorer.autoReveal", "bool", True, "Auto Reveal", "Select the active file in the explorer.")
S("explorer.naturalSort", "bool", True, "Natural Sort", "Sort names naturally: file2 before file10, Korean names in 가나다 order (also in Quick Open).")
S("explorer.openEditors.visible", "bool", True, "Open Editors", "Show the OPEN EDITORS section above the folder.")
S("explorer.timeline.visible", "bool", True, "Timeline", "Show the TIMELINE section (Local History and Git commits of the active file) below the folder.")
S("explorer.sortOrder", "enum", "default", "Sort Order", "How files and folders are ordered.",
  options=[("default", "Folders first, by name"), ("mixed", "By name"), ("type", "By type"), ("modified", "By date modified"), ("size", "By size")])
S("explorer.applyExcludes", "bool", True, "Hide Excluded Files", "Hide the files matched by Files › Exclude in the explorer (the eye button shows them).")
S("explorer.recentChangeMinutes", "int", 3, "Mark Recently Changed Files", "Files changed on disk in the last this many minutes get a dot in the explorer (0 turns it off).", min=0, max=120)
S("explorer.decorations.colors", "bool", True, "Git Colors", "Color file names by their git status.")
S("explorer.decorations.badges", "bool", True, "Decoration Badges", "Show a letter after changed file names (M modified, U untracked, A added, D deleted, ! conflict) and the number of problems.")
S("explorer.fileIcons", "bool", True, "File Icons", "Show icons next to file names.")
S("explorer.confirmDragAndDrop", "bool", True, "Confirm Drag and Drop", "Ask before moving files by dragging.")
S("explorer.dragAndDrop", "bool", True, "Drag and Drop", "Move files and folders by dragging them.")
S("workbench.tree.indent", "int", 14, "Tree Indent", "Indentation of nested items in trees, in pixels.", min=6, max=40)
S("workbench.tree.animateArrows", "bool", True, "Animated Folder Arrows", "Rotate the folder arrow when opening and closing folders.")
S("workbench.tree.rowHeight", "int", 0, "Tree Row Spacing", "Extra vertical padding for tree rows, in pixels.", min=0, max=12)

# ---------------------------------------------------------------------------
category("Search")
S("search.exclude", "list", ["node_modules", "build", "out", ".gradle", ".idea", "bin", "obj", "__pycache__", ".venv", "venv", "target", "_deps"],
  "Exclude Folders", "Folder names skipped by search in files and quick open.")
S("search.maxResults", "int", 5000, "Maximum Results", "Stop searching after this many matches.", min=100, max=100000)
S("search.maxFileSizeKB", "int", 2048, "Largest File to Search", "Files larger than this (KB) are skipped.", min=16, max=102400)
S("search.caseSensitive", "bool", False, "Match Case by Default", "Start search with Match Case enabled.")
S("search.useRegex", "bool", False, "Regex by Default", "Start search with regular expressions enabled.")
S("search.searchEditor.defaultContextLines", "int", 1, "Search Editor Context Lines", "Lines of context shown around each result in a new search editor.", min=0, max=20)
S("search.smartCase", "bool", False, "Smart Case", "Match case only when the query contains capital letters.")
S("search.followSymlinks", "bool", True, "Follow Symlinks", "Search inside symbolic links.")
S("search.searchOnType", "bool", True, "Search While Typing", "Run the search as you type.")
S("search.searchOnTypeDelay", "int", 300, "Search Delay", "Milliseconds after typing before searching.", min=0, max=3000)
S("search.collapseResults", "bool", False, "Collapse Results", "Show results collapsed per file.")
S("quickOpen.maxFiles", "int", 30000, "Quick Open File Limit", "Maximum number of files listed by Quick Open.", min=1000, max=500000)

# ---------------------------------------------------------------------------
category("Workbench")
S("snapshots.auto", "bool", True, "Automatic Snapshots", "When a .ryproj project opens, save a snapshot for the Recovery Center (at most once an hour). Snapshots live in the project's .ryte/snapshots folder, which is kept out of Git.")
S("snapshots.keepAutomatic", "int", 20, "Automatic Snapshots to Keep", "Older automatic snapshots are removed; checkpoints you made are never removed.", min=1, max=1000)
S("snapshots.maxFileMB", "int", 200, "Largest File in a Snapshot (MB)", "Bigger files are left out of snapshots.", min=1, max=100000)
S("snapshots.maxProjectMB", "int", 2048, "Largest Project for Snapshots (MB)", "A project bigger than this is not snapshotted.", min=1, max=1000000)
S("snapshots.backupFolder", "string", "", "Snapshot Backup Folder", "After each automatic snapshot, new snapshots are copied here (a cloud-synced folder such as iCloud Drive, Dropbox or OneDrive, a network share or a disk). Empty: no backup. Recovery Center › Back Up… chooses it.")
S("workbench.studioFollowsFile", "bool", True, "Studio Follows the File", "Opening a picture, font, sound, video, 3D model or drawing switches to the Designer Studio, and a UI design or flow to the Dev Studio. Off: everything opens in the Code Studio.")
S("workbench.singleFileMode", "bool", True, "Single-File Mode", "Opening one file while no folder is open makes the window an undefined project: only that file can be edited there, and opening or dropping other files is refused until you leave the mode (File › Leave Single-File Mode).")
S("workbench.startupEditor", "enum", "welcomePage", "Startup", "What RYTE shows when it starts without files. Workspace Home is the start page (new project, open, recent projects); Last Project reopens the last folder and files even when Restore Session is off; Code Studio starts in an empty editor; Chosen Project opens Startup Project.",
  options=[("welcomePage", "Workspace Home"), ("lastProject", "Last Project"), ("none", "Code Studio"), ("newUntitledFile", "New untitled file"), ("project", "Chosen Project")])
S("workbench.startupProject", "string", "", "Startup Project", "The .ryproj file, folder or .code-workspace that Startup › Chosen Project opens.")
S("workbench.restoreSession", "bool", True, "Restore Session", "Reopen the last folder and files on start.")
S("workbench.editor.showTabs", "bool", True, "Show Tabs", "Show the tab bar above editors.")
S("workbench.editor.tabCloseButton", "enum", "right", "Tab Close Button", "Where the close button appears on tabs.",
  options=[("right", "Right"), ("off", "Hidden")])
S("workbench.editor.showIcons", "bool", True, "Tab Icons", "Show file icons on tabs.")
S("workbench.editor.highlightModifiedTabs", "bool", True, "Mark Modified Tabs", "Put a dot in front of tabs with unsaved changes.")
S("workbench.editor.tabsMovable", "bool", True, "Reorder Tabs", "Drag tabs to reorder them.")
S("workbench.editor.closeOnFileDelete", "bool", False, "Close Deleted Files", "Close editors whose file was deleted on disk.")
S("workbench.editor.maxGroups", "int", 4, "Maximum Editor Groups", "Maximum number of editor groups. Drag a tab or file to an edge of an editor to split it.", min=1, max=8)
S("workbench.input.englishInput", "enum", "auto", "Switch to English Input", "Switch the input method to English while recording a shortcut or typing in the command palette, and back afterwards.",
  options=[("auto", "Shortcuts, and the command palette when the UI is not Korean"), ("always", "Shortcuts and the command palette"), ("off", "Never")])
S("workbench.editor.focusRecentOnClose", "bool", True, "Focus Recent Tab on Close", "Activate the most recently used tab after closing one.")
S("workbench.editor.decorations.colors", "bool", True, "Tab Decoration Colors", "Color editor tab titles by problems and git status, like the explorer.")
S("workbench.editor.decorations.badges", "bool", False, "Tab Decoration Badges", "Show the M / U letter and problem count on editor tabs.")
S("workbench.editor.enablePreview", "bool", True, "Preview Tabs", "A click in the explorer opens the file in a preview tab (in italics) that the next click reuses. Double-click or edit to keep it.")
S("workbench.editor.wrapTabs", "bool", False, "Wrap Tabs", "Show tabs on several rows instead of scrolling them.")
S("workbench.editor.tabSizing", "enum", "fit", "Tab Width", "How wide editor tabs are. With more tabs than fit, the tab bar scrolls (mouse wheel or the arrows); Shrink makes tabs narrower first.",
  options=[("fit", "Fit the title"), ("shrink", "Shrink when crowded"), ("fixed", "All the same width")])
S("workbench.editor.compactPinnedTabs", "bool", True, "Compact Pinned Tabs", "Pinned tabs show only their icon, at the front of the tab bar.")
S("workbench.editor.hoverPreview", "bool", True, "Tab Hover Preview", "Hovering a tab shows the first lines of the file.")
S("workbench.editor.limit.enabled", "bool", False, "Limit Open Editors", "Close the saved tab you used longest ago when a group has more tabs than the limit. Pinned and unsaved tabs stay.")
S("workbench.editor.limit.value", "int", 10, "Open Editor Limit", "How many tabs a group keeps when the limit is on.", min=1, max=100)
S("workbench.editor.enlargeActiveGroup", "bool", False, "Enlarge Active Group", "The editor group you work in takes more room than the others.")
S("workbench.editor.numberKeys", "enum", "tabs", "Ctrl+1…9", "What Ctrl+1 to Ctrl+9 go to (9 is the last tab).",
  options=[("tabs", "Tabs of the group"), ("groups", "Editor groups")])
S("workbench.statusBar.visible", "bool", True, "Status Bar", "Show the status bar.")
S("workbench.activityBar.visible", "bool", True, "Activity Bar", "Show the activity bar.")
S("workbench.sideBar.location", "enum", "left", "Primary Side Bar Position", "Side of the window for the primary side bar.",
  options=[("left", "Left"), ("right", "Right")])
S("workbench.panel.defaultLocation", "enum", "bottom", "Panel Position", "Where the terminal / output panel sits.",
  options=[("bottom", "Bottom"), ("left", "Left"), ("right", "Right")])
S("workbench.panel.openOnStart", "bool", True, "Show Panel on Start", "Show the terminal panel when RYTE starts.")
S("workbench.commandCenter", "bool", True, "Command Center", "Show the search box at the top of the window.")
S("workbench.layoutControl", "bool", True, "Layout Buttons", "Show the layout buttons in the top-right corner.")
S("workbench.statusBar.showTheme", "bool", True, "Theme in Status Bar", "Show the active theme in the status bar.")
S("workbench.statusBar.showLanguageServer", "bool", True, "Language Server in Status Bar", "Show the language server state in the status bar.")
S("workbench.statusBar.showEncoding", "bool", True, "Encoding in Status Bar", "Show the file encoding in the status bar.")
S("workbench.statusBar.showAutoClose", "bool", True, "Auto-Close Toggle in Status Bar", "Show the { } button that turns auto-closing brackets and quotes on and off.")
S("workbench.statusBar.showIndentation", "bool", True, "Indentation in Status Bar", "Show the indentation setting in the status bar.")
S("workbench.statusBar.showCursorPosition", "bool", True, "Cursor Position in Status Bar", "Show line and column in the status bar.")
S("workbench.statusBar.showWordCount", "bool", True, "Word Count in Status Bar", "Show the number of words for Markdown and plain text files.")
S("workbench.statusBar.koreanCharacterCount", "bool", True, "Character Count for Korean", "For Korean documents, show the number of characters next to the words (the tooltip adds characters without spaces and 200-character manuscript pages).")
S("workbench.statusBar.showSelectionSum", "bool", True, "Sum of Selected Numbers", "When the selection holds several numbers, show their sum and average (the tooltip adds count, min and max).")
S("workbench.statusBar.showFileSize", "bool", False, "File Size and Lines", "Show the file's size on disk and its number of lines.")
S("workbench.statusBar.warnIndentationMismatch", "bool", True, "Indentation Mismatch Warning", "Show the indentation item in yellow when the file is indented with tabs but new lines get spaces (or the other way).")
S("workbench.statusBar.showInputMethod", "enum", "auto", "Input Method in Status Bar", "Show whether the keyboard types Korean (한) or English (A). Click it to switch.",
  options=[("auto", "After a non-Latin input method is used"), ("on", "Always"), ("off", "Never")])
S("workbench.statusBar.showLineBlame", "bool", True, "Blame of the Current Line", "Show who last changed the cursor's line and when (Git), unless blame annotations are on. Click it to see the commit.")
S("workbench.statusBar.showMatchCount", "bool", True, "Occurrences of the Selection", "When a word or phrase is selected, show how many times it appears in the file.")
S("workbench.focusTimer.minutes", "int", 25, "Focus Timer Length", "Minutes of a focus session of Focus Timer: Start / Stop.", min=1, max=240)
S("workbench.focusTimer.breakMinutes", "int", 5, "Focus Timer Break", "Minutes of the break that follows a focus session.", min=1, max=120)
S("workbench.sessions.followBranch", "bool", False, "Tabs Follow the Git Branch", "Switching branches keeps the open tabs of the branch you leave and opens the ones you had on the branch you switch to.")
S("workbench.statusBar.showNotifications", "bool", True, "Notification Bell", "Show the bell with notifications you may have missed.")
S("workbench.statusBar.showProgress", "bool", True, "Progress of Long Jobs", "Show language server downloads, cloning and Git operations as a progress bar.")
S("workbench.statusBar.showOffline", "bool", True, "Offline Sign", "Show a sign when the network is down, with what doesn't work meanwhile.")
S("workbench.statusBar.showRunning", "bool", True, "Running Commands", "Show how many commands run in terminals; click to show or stop them.")
S("workbench.statusBar.hiddenItems", "list", [], "Hidden Status Bar Items", "Status bar items hidden with right-click (branch, problems, cursor, indent, encoding, eol, language, theme …).")
S("workbench.commandPalette.keyboardLayoutTypos", "bool", True, "Find Text Typed in the Wrong Layout", "In the command palette and Quick Open, vkdlf finds 파일 and ㅐㅔ두 finds open.")
S("workbench.commandPalette.calculator", "bool", True, "Calculator", "Type = and a calculation in the command palette (=1920/3) to see the result; Enter copies it.")
S("workbench.keyboard.koreanLabels", "bool", False, "Korean Keyboard Labels", "Show the backslash key as ₩ in shortcuts, as printed on Korean keyboards.")
S("workbench.keyboard.vsCodeHints", "bool", True, "VS Code Shortcut Hints", "Pressing a VS Code shortcut that RYTE has on another key tells you the RYTE key (and can add it).")
S("workbench.settings.undoNotification", "bool", True, "Undo After Changing a Setting", "After a setting is changed in Settings or the command palette, a notification offers Undo for 5 seconds.")
S("workbench.welcome.showTips", "bool", True, "Tips on Welcome", "Show a tip a day on the welcome page about a feature you haven't used yet.")
S("workbench.tips.firstUse", "bool", True, "Notes on First Use", "The first time you use a feature such as split editors or scratch tabs, a short note explains it.")
S("workbench.tips.versionTour", "bool", True, "What's New Tour", "After an update, show the new features in a few short cards.")
S("workbench.suggestProjectSetup", "bool", True, "Suggest Project Setup", "When a Python project is opened for the first time, offer to create a virtual environment, pick an interpreter and install the requirements.")
S("workbench.issueReportUrl", "string", "", "Issue Page", "Web page Help › Report a Problem opens (the report is copied first). Empty hides the button.")
S("workbench.commandPalette.recentFirst", "bool", True, "Recent Commands First", "List the commands you ran recently at the top of the command palette.")
S("workbench.welcome.showRecent", "int", 8, "Recent Folders on Welcome", "Number of recent folders on the welcome page.", min=0, max=30)
S("workbench.recentLimit", "int", 12, "Recent Folder History", "Number of folders remembered in Open Recent.", min=1, max=50)
S("workbench.wheelChangesValues", "bool", False, "Wheel Changes Values", "Let the mouse wheel change number boxes, sliders and lists. When off the wheel scrolls the page instead.")
S("workbench.commandPalette.maxItems", "int", 400, "Palette Results", "Maximum number of items listed in the command palette.", min=20, max=5000)
S("notifications.enabled", "bool", True, "Notifications", "Show notification toasts.")
S("notifications.duration", "int", 3800, "Notification Duration", "Milliseconds a notification stays visible.", min=1000, max=30000)
S("notifications.position", "enum", "bottomRight", "Notification Position", "Corner where notifications appear.",
  options=[("bottomRight", "Bottom right"), ("bottomLeft", "Bottom left"), ("topRight", "Top right")])
S("notifications.doNotDisturb", "bool", False, "Do Not Disturb", "Only errors pop up; other notifications wait in the bell of the status bar.")
S("notifications.quietInZenMode", "bool", True, "Quiet in Zen Mode", "Hold notifications (except errors) in Zen mode and show how many arrived afterwards.")
S("outline.followCursor", "bool", True, "Outline Follows Cursor", "Select the symbol under the cursor in the outline.")
S("outline.showDetails", "bool", True, "Outline Details", "Show symbol details (types, signatures) in the outline.")
S("outline.sortOrder", "enum", "position", "Outline Sort Order", "Order of symbols in the outline.",
  options=[("position", "Position"), ("name", "Name"), ("kind", "Kind")])
S("problems.showInStatusBar", "bool", True, "Problems in Status Bar", "Show error and warning counts in the status bar.")
S("problems.autoReveal", "bool", False, "Reveal Problems Panel", "Open the Problems panel when errors appear.")
S("problems.detectInOutput", "bool", True, "Problems from Output", "Read errors and warnings from the output of Run, build and tasks without a problemMatcher (gcc, clang, MSVC, tsc, rustc, Python, javac, kotlinc, go, CMake).")
S("problems.decorations.enabled", "bool", True, "Problems on File Names", "Color files with errors red and files with warnings yellow in the explorer, open editors and tabs. Folders take the color of what they contain.")
S("problems.statusBarClick", "enum", "panel", "Clicking the Problem Count", "What clicking the error and warning count in the status bar does.",
  options=[("panel", "Open the Problems panel"), ("next", "Go to the next problem")])
S("problems.revealInTerminal", "bool", True, "Show Problems in the Terminal", "Clicking a problem also scrolls the terminal to where the build printed it and highlights the line.")
S("problems.showSearchLink", "bool", True, "Search Link for Errors", "The problem box under a line (F8) has a link to search the web for the error.")
S("problems.searchUrl", "string", "https://www.google.com/search?q=%s", "Error Search Address", "Web address for \"Search the web\" on errors; %s is the error message.")

# ---------------------------------------------------------------------------
category("Window")
S("window.title", "string", "${folder} — RYTE", "Window Title", "Window title. Variables: ${folder}, ${file}, ${dirty} (● when unsaved).")
S("window.showUnsavedInTitle", "bool", True, "Unsaved Sign on the Window", "When any file has unsaved changes, show the dot in the macOS close button or * in the title (and the taskbar on Windows).")
S("window.zoomLevel", "double", 1.0, "Zoom", "Scale of the whole interface (1.0 = 100%).", min=0.5, max=3.0, step=0.05, restart=True)
S("window.restoreFullscreen", "bool", False, "Restore Full Screen", "Start in full screen if RYTE was closed in full screen.")
S("window.confirmBeforeClose", "bool", False, "Confirm Before Closing", "Ask before closing the window even without unsaved changes.")
S("window.nativeTitleBar", "bool", True, "Dark Title Bar", "Tint the system title bar to match dark themes (Windows).")
S("window.menuBarVisibility", "enum", "visible", "Menu Bar", "Visibility of the menu bar (Windows).",
  options=[("visible", "Visible"), ("hidden", "Hidden")])
S("window.singleInstance", "bool", True, "Open Files in the Running Window", "Files opened from File Explorer, Finder or the command line go to the RYTE window that is already open.")
S("window.alwaysOnTop", "bool", False, "Always on Top", "Keep the RYTE window above other windows.")

# ---------------------------------------------------------------------------
category("Appearance")
S("workbench.colorTheme", "string", "", "Color Theme", "Theme id to use. Empty keeps the theme chosen in the Theme Studio.")
S("workbench.uiFontFamily", "font", "", "Interface Font", "Font for menus and panels. Empty uses the theme's.")
S("workbench.uiFontSize", "int", 0, "Interface Font Size", "Font size for menus and panels in pixels. 0 uses the theme's.", min=0, max=32)
S("workbench.radius.small", "int", -1, "Small Corner Radius", "Corner radius of buttons and inputs. -1 uses the theme's.", min=-1, max=30)
S("workbench.radius.medium", "int", -1, "Medium Corner Radius", "Corner radius of tabs and cards. -1 uses the theme's.", min=-1, max=40)
S("workbench.radius.large", "int", -1, "Large Corner Radius", "Corner radius of panels and popups. -1 uses the theme's.", min=-1, max=50)
S("workbench.borderWidth", "int", -1, "Border Width", "Width of panel borders. -1 uses the theme's.", min=-1, max=4)
S("workbench.panelGap", "int", -1, "Panel Gap", "Space between panels. -1 uses the theme's.", min=-1, max=24)
S("workbench.windowOpacity", "int", 0, "Window Opacity", "Window opacity in percent. 0 uses the theme's.", min=0, max=100)
S("workbench.panelOpacity", "int", -1, "Panel Opacity", "Panel background opacity in percent. -1 uses the theme's.", min=-1, max=100)
S("workbench.backgroundImage", "string", "", "Background Image", "Image shown behind the panels. Empty uses the theme's.")
S("workbench.backgroundOpacity", "int", -1, "Background Image Opacity", "Opacity of the background image in percent. -1 uses the theme's.", min=-1, max=100)
S("workbench.iconSize", "int", 0, "Activity Bar Icon Size", "Size of activity bar icons. 0 uses the theme's.", min=0, max=40)
S("update.checkOnStartup", "bool", True, "Check for Updates", "Once a day at startup, look up the latest RYTE release on GitHub and tell when a newer one is out. Only public release data is read; nothing is installed.")
S("workbench.fileIconTheme", "string", "", "File Icon Theme", "The id of a file icon theme from an extension; empty uses RYTE's own icons. Pick one with Preferences: File Icon Theme….")
S("workbench.iconTheme", "enum", "theme", "Icon Colors", "Color icons by file type or keep them monochrome.",
  options=[("theme", "By file type"), ("mono", "Monochrome")])

# ---------------------------------------------------------------------------
category("Animations")
S("workbench.motion.enabled", "enum", "theme", "Animations", "Turn interface animations on or off.",
  options=[("theme", "Use theme"), ("on", "On"), ("off", "Off")])
S("workbench.motion.speed", "double", 1.0, "Animation Speed", "Multiplier for all animation durations (lower is faster).", min=0.25, max=3.0, step=0.05)
S("animation.sideBar", "bool", True, "Side Bar Slide", "Animate showing and hiding side bars.")
S("animation.panel", "bool", True, "Panel Slide", "Animate showing and hiding the panel.")
S("animation.tabs", "bool", True, "Tab Fade", "Fade in editors when switching tabs.")
S("animation.palette", "bool", True, "Popup Pop-In", "Animate the command palette, find bar and other popups.")
S("animation.notifications", "bool", True, "Notification Slide", "Slide notifications in and out.")
S("animation.activityIndicator", "bool", True, "Activity Indicator Glide", "Glide the active marker in the activity bar.")
S("animation.welcome", "bool", True, "Welcome Fade", "Fade in the welcome page.")
S("animation.debugToolbar", "bool", True, "Debug Toolbar Pop-In", "Animate the debug toolbar.")

# ---------------------------------------------------------------------------
category("Terminal")
S("terminal.integrated.mode", "enum", "pty", "Terminal Type", "How the terminal runs programs.",
  options=[("pty", "Real terminal (pseudo console)"), ("simple", "Simple command runner")], restart=True)
S("terminal.integrated.shell", "string", "", "Shell", "Shell program. Empty uses PowerShell for new terminals and cmd.exe for commands on Windows, and your login shell on macOS.")
S("terminal.integrated.shellArgs", "list", [], "Shell Arguments", "Extra arguments passed to the shell.")
S("terminal.integrated.cwd", "string", "", "Starting Folder", "Folder new terminals start in. Empty uses the open folder.")
S("terminal.integrated.fontFamily", "font", "", "Font Family", "Terminal font. Empty uses the editor font.")
S("terminal.integrated.fontSize", "int", 0, "Font Size", "Terminal font size. 0 is one pixel smaller than the editor's.", min=0, max=48)
S("terminal.integrated.scrollback", "int", 20000, "Scrollback", "Maximum number of lines kept in the terminal.", min=500, max=500000)
S("terminal.integrated.env", "list", [], "Environment", "Extra environment variables as NAME=value.")
S("terminal.integrated.forceColor", "bool", True, "Force Colors", "Ask programs to print colored output.")
S("terminal.integrated.showExitCode", "bool", True, "Show Exit Code", "Print the exit code and duration after each command.")
S("terminal.integrated.utf8", "bool", True, "UTF-8 Code Page", "Switch the Windows console to UTF-8 before each command.")
S("terminal.integrated.copyOnSelection", "bool", False, "Copy on Selection", "Copy terminal text to the clipboard when selected.")
S("terminal.integrated.confirmOnStop", "bool", False, "Confirm Stop", "Ask before stopping a running command.")
S("terminal.integrated.historySize", "int", 500, "Command History", "Number of commands remembered for the Up/Down keys.", min=10, max=10000)
S("terminal.integrated.ansiColors", "bool", True, "ANSI Colors", "Show colors and bold text from program output.")
S("terminal.integrated.shellIntegration.enabled", "bool", True, "Shell Integration", "Let zsh, bash and PowerShell tell RYTE the current folder, when commands start and finish, and their exit codes.")
S("terminal.integrated.loginShell", "bool", False, "Login Shell", "Start new terminals as login shells on Linux (always on macOS).")
S("terminal.integrated.cursorStyle", "enum", "block", "Cursor Style", "Shape of the terminal cursor (programs can change it).",
  options=[("block", "Block"), ("line", "Line"), ("underline", "Underline")])
S("terminal.integrated.lineHeight", "double", 1.0, "Line Height", "Height of terminal lines relative to the font.", min=0.8, max=3.0, step=0.05)
S("terminal.integrated.drawBoldTextInBrightColors", "bool", True, "Bold in Bright Colors", "Show bold text in the bright variant of its color.")
S("terminal.integrated.macOptionIsMeta", "bool", False, "Option Key as Meta", "On macOS, send Option+key as Esc+key (Meta) instead of typing special characters.")
S("terminal.integrated.sendKeybindingsToShell", "bool", False, "Send Shortcuts to Shell", "Give every key to the terminal, including RYTE's shortcuts such as Ctrl+P.")
S("terminal.integrated.rightClickBehavior", "enum", "menu", "Right Click", "What right-clicking the terminal does.",
  options=[("menu", "Show a menu"), ("copyPaste", "Copy the selection, or paste")])
S("terminal.integrated.openLinksWithoutModifier", "bool", False, "Open Links Without Modifier", "Open file paths and web addresses with a plain click instead of Ctrl/Cmd+click.")
S("terminal.integrated.mouseWheelScrollSensitivity", "double", 1.0, "Wheel Sensitivity", "Multiplier for scrolling the terminal with the mouse wheel.", min=0.1, max=10, step=0.1)
S("terminal.integrated.scrollOnInput", "bool", True, "Scroll on Input", "Jump to the bottom when typing.")
S("terminal.integrated.enableBell", "bool", False, "Bell", "Play the system sound when a program rings the bell.")
S("terminal.integrated.shellIntegration.decorations", "bool", True, "Command Marks", "A dot left of each command (green: succeeded, red: failed); click it to copy the command or its output, or to run it again.")
S("terminal.integrated.showCommandDuration", "bool", True, "Command Duration", "Show how long each command took at the right end of its line.")
S("terminal.integrated.confirmMultilinePaste", "bool", True, "Confirm Multi-Line Paste", "Ask before pasting several lines, which may run as several commands.")
S("terminal.integrated.confirmDangerousCommands", "bool", True, "Confirm Dangerous Commands", "Ask before running commands like rm -rf /, git push --force or git reset --hard.")
S("terminal.integrated.detectServers", "bool", True, "Announce Servers", "When a program prints a local address (localhost:3000), show a notification with Open in Browser.")
S("terminal.integrated.autoNames", "bool", True, "Automatic Terminal Names", "Name terminals after the running program and folder (npm — web) unless you renamed them.")
S("terminal.integrated.suggestCd", "bool", True, "Offer cd to the File's Folder", "When the active file is in another folder than the idle shell, show a cd button in the terminal panel.")
S("terminal.integrated.mouseWheelZoom", "bool", True, "Ctrl+Wheel Zoom", "Ctrl+wheel changes the terminal font size (only the terminal's).")
S("terminal.integrated.zoomWithKeys", "bool", True, "⌘+ / ⌘- Zoom", "On macOS, ⌘+ and ⌘- in the terminal change the terminal font size.")
S("terminal.integrated.notifyAfterSeconds", "int", 20, "Notify When a Long Command Ends", "A command that took at least this many seconds and ends while RYTE is in the background plays a sound and asks for attention. 0 turns it off.", min=0, max=3600)
S("terminal.integrated.soundWhenDone", "bool", True, "Sound When a Long Command Ends", "Play the system sound for the notification above.")

# ---------------------------------------------------------------------------
category("Git")
S("git.enabled", "bool", True, "Git", "Enable Git integration.")
S("git.path", "string", "", "Git Executable", "Path to git. Empty finds it on PATH.")
S("git.blame.editorDecoration.enabled", "bool", True, "Blame Annotations", "Show who last changed the line with the cursor, when, and the commit message, after the line.")
S("git.autofetch", "bool", False, "Auto Fetch", "Fetch from the remote periodically.")
S("git.autofetchPeriod", "int", 180, "Auto Fetch Period", "Seconds between automatic fetches.", min=30, max=3600)
S("git.autoRefresh", "bool", True, "Auto Refresh", "Refresh git status when files change.")
S("git.enableSmartCommit", "bool", True, "Smart Commit", "Commit all changes when nothing is staged.")
S("git.confirmSmartCommit", "bool", True, "Choose Files When Nothing Is Staged", "When nothing is staged, show the changed files to pick from (all checked) instead of committing everything right away.")
S("git.postCommitCommand", "enum", "none", "After Commit", "Run a command after committing.",
  options=[("none", "Nothing"), ("push", "Push"), ("sync", "Pull and push")])
S("git.checkLeftovers", "bool", True, "Check Commits for Leftovers", "Before committing, look in the staged lines for TODO / FIXME notes and debug output (console.log, debugger, print(, dbg!, var_dump, breakpoint()) and ask before committing them.")
S("git.pullRebase", "bool", False, "Pull With Rebase", "Rebase instead of fast-forward only when pulling.")
S("git.confirmDiscard", "bool", True, "Confirm Discard", "Ask before discarding changes.")
S("git.inputValidationLength", "int", 72, "Subject Length Warning", "Warn when the first line of a commit message is longer than this.", min=0, max=200)
S("git.defaultCloneDirectory", "string", "", "Clone Directory", "Default folder for Clone Repository. Empty uses your home folder.")
S("git.openAfterClone", "bool", True, "Open After Clone", "Open the folder after cloning.")
S("git.untrackedChanges", "enum", "mixed", "Untracked Files", "How untracked files are shown.",
  options=[("mixed", "With changes"), ("hidden", "Hidden")])
S("git.commitGuides", "bool", True, "Commit Message Guides", "Show the 50-column subject and 72-column body guides and the subject length in the commit message box.")
S("git.commitPrefixes", "list", [], "Commit Prefixes", "Prefixes offered by the ⌄ button of the commit box. Empty uses feat:, fix:, docs: … (기능:, 수정:, 문서: … in Korean).")
S("git.sortBranchesByRecentUse", "bool", True, "Recent Branches First", "List the branches you switched to lately first in branch pickers.")
S("git.showPushSummary", "bool", True, "Show What Push Sends", "Before pushing, list the commits that will go up.")
S("git.suggestAfterCommit", "bool", True, "Offer Push After Commit", "After a commit, show Push and Sync buttons (when After Commit is None).")
S("git.warnUncommittedFiles", "int", 20, "Warn About Uncommitted Changes", "When closing RYTE with at least this many changed files and no commit for a day, ask first. 0 turns it off.", min=0, max=10000)

# ---------------------------------------------------------------------------
category("Language Servers")
S("languageServers.autoInstall", "bool", True, "Download Automatically", "Download language servers on first use.")
for sid, name in (("clangd", "clangd (C/C++)"), ("python", "basedpyright (Python)"), ("csharp", "csharp-ls (C#)"),
				  ("java", "JDT LS (Java)"), ("kotlin", "Kotlin LS"), ("typescript", "TypeScript LS (JS/TS)"), ("html", "HTML LS"),
				  ("css", "CSS LS"), ("json", "JSON LS"), ("bash", "Bash LS"), ("yaml", "YAML LS"), ("php", "Intelephense (PHP)"),
				  ("dockerfile", "Dockerfile LS"), ("go", "gopls (Go)"), ("rust", "rust-analyzer (Rust)"), ("lua", "Lua LS"),
				  ("swift", "SourceKit-LSP (Swift)"), ("dart", "Dart LS"), ("zig", "ZLS (Zig)")):
	S(f"languageServers.{sid}.enabled", "bool", True, f"{name}: Enabled", f"Start {name} for matching files.")
	S(f"languageServers.{sid}.path", "string", "", f"{name}: Executable", f"Path to {name}. Empty finds or downloads it.")
	S(f"languageServers.{sid}.args", "list", [], f"{name}: Extra Arguments", f"Additional command-line arguments for {name}.")
S("clangd.backgroundIndex", "bool", True, "clangd: Background Index", "Index the whole project in the background.")
S("clangd.clangTidy", "bool", True, "clangd: clang-tidy", "Show clang-tidy diagnostics.")
S("clangd.completionStyle", "enum", "detailed", "clangd: Completion Style", "How overloads appear in completions.",
  options=[("detailed", "One item per overload"), ("bundled", "Bundled")])
S("clangd.headerInsertion", "enum", "iwyu", "clangd: Header Insertion", "Insert #include lines for completed symbols.",
  options=[("iwyu", "Include what you use"), ("never", "Never")])
S("clangd.compileCommandsDir", "string", "", "clangd: compile_commands.json Folder", "Folder with compile_commands.json. Empty searches build/.")
S("python.analysis.typeCheckingMode", "enum", "standard", "Python: Type Checking", "Strictness of type checking.",
  options=[("off", "Off"), ("basic", "Basic"), ("standard", "Standard"), ("strict", "Strict"), ("all", "All")])
S("python.analysis.diagnosticMode", "enum", "openFilesOnly", "Python: Diagnostics Scope", "Which files are analyzed.",
  options=[("openFilesOnly", "Open files"), ("workspace", "Whole workspace")])
S("python.analysis.autoImportCompletions", "bool", True, "Python: Auto-Import Completions", "Offer completions that add imports.")
S("python.analysis.inlayHints", "bool", False, "Python: Inlay Hints", "Ask the server for inline type hints.")
S("python.analysis.extraPaths", "list", [], "Python: Extra Paths", "Additional import search paths.")
S("java.format.enabled", "bool", True, "Java: Formatter", "Enable the Java formatter.")
S("java.import.gradle.enabled", "bool", True, "Java: Import Gradle Projects", "Import Gradle builds.")
S("java.import.maven.enabled", "bool", True, "Java: Import Maven Projects", "Import Maven builds.")
S("java.memory", "int", 1024, "Java: Server Memory (MB)", "Maximum heap for the Java language server.", min=256, max=16384)
S("java.home", "string", "", "Java: JDK", "JDK used to run the Java language server and programs. Empty uses JAVA_HOME / PATH.")

# ---------------------------------------------------------------------------
category("Extensions")
S("extensions.enabled", "bool", True, "Run Extensions", "Run the JavaScript code of extensions (in a separate process). Off keeps only declarative contributions such as themes, snippets and languages.")
S("extensions.autoReload", "bool", True, "Reload Development Extensions", "Reload an extension from a development folder as soon as one of its files changes.")
S("extensions.developmentFolders", "list", [], "Development Folders", "Extension folders loaded from source (extensions you are writing). One folder per line.")
S("extensions.allowWorkspaceExtensions", "bool", False, "Workspace Extensions", "Load extensions from the .ryte/extensions folder of the open workspace. Only turn this on for projects you trust.")
S("extensions.confirmPermissions", "bool", True, "Ask Before Granting Permissions", "Ask before an extension uses the network, runs programs or touches files outside the workspace. Off grants the permissions an extension declares.")
S("extensions.fullAccess", "bool", False, "Full Access for Extensions", "Let every installed extension use the network, run programs and read or write any file without asking. Only for extensions you fully trust: a harmful one could do anything your account can.")

# ---------------------------------------------------------------------------
category("Logging")
LOG_LEVELS = [("trace", "Trace"), ("debug", "Debug"), ("verbose", "Verbose"), ("info", "Info"), ("notice", "Notice"), ("warning", "Warning"), ("error", "Error"), ("critical", "Critical"), ("fatal", "Fatal")]
S("logging.files", "bool", True, "Save Log Files", "Write RYTE's log to files in the logs folder. Off: the Log Center still shows this session's events, nothing is written. Logs never leave this computer unless you export them.")
S("logging.folder", "string", "", "Logs Folder", "Where log files go. Empty: the logs folder in RYTE's data folder (Log Center › Open Folder shows it).")
S("logging.level", "enum", "info", "Log Level", "Events below this level are not recorded. Lower levels (Debug, Trace) help find problems but write much more.", options=LOG_LEVELS)
S("logging.privateLog", "bool", False, "Private Full Log", "Also keep the private full log: user name, full paths, project names, connection details and full stack traces, readable only by your account. Old private logs are archived encrypted with a key in the system keychain. Turning it on from the Log Center asks for your consent first.")
S("logging.generalLog", "bool", True, "General Full Log", "Keep the general log: the same events with the user name, paths, IP addresses and project names masked and request contents removed, safe to share when you choose to.")
S("logging.disabledCategories", "list", [], "Muted Categories", "Categories whose events are not recorded (Critical and Fatal still are), e.g. Network, Input. Log Center › Categories lists them.")
S("logging.categoryLevels", "json", {}, "Category Levels", "A level for single categories, overriding Log Level: { \"Network\": \"debug\", \"Input\": \"warning\" }.")
S("logging.moduleLevels", "json", {}, "Module Levels", "A level for single modules (the source folder, such as editor or ai, or an extension id), overriding Log Level: { \"ai\": \"trace\" }.")
S("logging.format", "enum", "both", "Log File Format", "Text (.log) to read in any editor, JSON Lines (.jsonl) for the Log Center and tools, or both. The Log Center reads only .jsonl.",
  options=[("both", "Text and JSON Lines"), ("text", "Text only"), ("jsonl", "JSON Lines only")])
S("logging.timestampFormat", "string", "iso", "Time Format", "How times appear in .log files: iso (local time with offset), utc, local, or a pattern such as yyyy-MM-dd HH:mm:ss.zzz.")
S("logging.categoryFiles", "bool", True, "Files per Category", "Also write each category's events to categories/<category>/<date>.log (general log only).")
S("logging.projectFiles", "bool", True, "Files per Project", "Also write each project's and workspace's events to projects/ and workspaces/ (general log only).")
S("logging.maxFileSizeMB", "int", 20, "Largest Log File (MB)", "A log file this big is closed and a new part started.", min=1, max=4096)
S("logging.maxTotalSizeMB", "int", 1024, "Logs Folder Limit (MB)", "When the logs folder grows past this, the oldest finished logs are removed.", min=16, max=1048576)
S("logging.retentionDays", "int", 30, "Keep Logs (Days)", "Finished logs older than this are removed.", min=1, max=3650)
S("logging.compress", "bool", True, "Compress Old Logs", "Finished sessions are packed into .zip archives (the private log's archives encrypted).")
S("logging.autoClean", "bool", True, "Clean Up Automatically", "Remove logs past Keep Logs and Logs Folder Limit in the background. Off: only Log Center › Clean Up removes them.")
S("logging.flushIntervalMs", "int", 1000, "Write Interval (ms)", "How often waiting events are written to disk. Errors are written at once.", min=50, max=60000)
S("logging.queueSize", "int", 20000, "Queue Size (Events)", "Events that can wait for the writer. When more arrive, Trace, Debug and Verbose events are dropped first (the Log Center counts them).", min=256, max=1000000)
S("logging.memoryEvents", "int", 50000, "Events in Memory", "Events of this session the Log Center keeps in memory for the live view. Older ones are read from the files.", min=1000, max=2000000)
S("logging.redaction", "list", [], "Extra Masking Rules", "Regular expressions; every match is replaced by *** in the general log, e.g. a customer code pattern.")
S("logging.detailedDiagnostics", "bool", False, "Detailed Diagnostics", "Record memory and CPU use every 30 seconds and a stack trace with every error. For finding a problem; writes more.")
S("logging.stderr", "bool", False, "Copy to Standard Error", "Also print each event to standard error (when RYTE is started from a terminal).")
S("logging.view.autoScroll", "bool", True, "Log Center: Follow New Events", "The live view scrolls to new events while it is at the bottom.")
S("logging.view.showSource", "bool", False, "Log Center: Source Column", "Show the source file and line of each event in the list.")
S("logging.view.colorLevels", "bool", True, "Log Center: Color by Level", "Warnings, errors and worse are colored in the list.")

# ---------------------------------------------------------------------------
category("Python")
S("python.defaultInterpreterPath", "string", "", "Interpreter", "Python interpreter for running, debugging and analysis. Empty picks one automatically (workspace venv first).")
S("python.venvFolders", "list", [".venv", "venv", "env", ".env"], "Virtual Environment Folders", "Folder names searched for virtual environments in the workspace.")
S("python.searchConda", "bool", True, "Find Conda Environments", "List conda environments in the interpreter picker.")
S("python.terminal.activateEnvironment", "bool", True, "Use Interpreter in Terminal", "Put the selected environment first on PATH for terminal commands.")
S("python.terminal.launchArgs", "list", ["-u"], "Run Arguments", "Arguments passed to Python when running a file.")
S("python.repl.startupCommand", "string", "", "REPL Startup Code", "Python code executed when the REPL starts.")
S("python.showInterpreterInStatusBar", "bool", True, "Interpreter in Status Bar", "Show the selected interpreter in the status bar.")
S("python.terminal.activateInShell", "bool", True, "Activate Environment in Terminals", "New terminals run the virtual environment's activate script after your shell's own files, so (.venv) shows and its python comes first even when the profile changes PATH.")

# ---------------------------------------------------------------------------
category("Run & Build")
S("run.saveBeforeRun", "bool", True, "Save Before Run", "Save all files before running or building.")
S("run.clearTerminal", "bool", False, "Clear Terminal Before Run", "Clear the terminal before each run.")
S("run.focusTerminal", "bool", True, "Show Terminal on Run", "Show the terminal panel when a run starts.")
S("run.cmake.generator", "enum", "auto", "CMake Generator", "Build system generator used for CMake projects.",
  options=[("auto", "Ninja if available"), ("ninja", "Ninja"), ("default", "CMake default")])
S("run.cmake.buildType", "enum", "Debug", "CMake Build Type", "Build configuration for CMake projects.",
  options=["Debug", "Release", "RelWithDebInfo", "MinSizeRel"])
S("run.cmake.buildDirectory", "string", "build", "CMake Build Folder", "Build folder relative to the project.")
S("run.cmake.configureArgs", "list", [], "CMake Configure Arguments", "Extra arguments for the CMake configure step.")
S("run.gradle.useWrapper", "bool", True, "Use Gradle Wrapper", "Prefer ./gradlew over a global gradle.")
S("run.gradle.extraArgs", "list", [], "Gradle Arguments", "Extra arguments for Gradle commands.")
S("run.dotnet.configuration", "enum", "Debug", ".NET Configuration", "Configuration used by dotnet build and run.",
  options=["Debug", "Release"])
S("run.cpp.standard", "enum", "c++20", "C++ Standard (single file)", "Language standard when compiling a single C++ file.",
  options=["c++17", "c++20", "c++23"])
S("run.cpp.extraFlags", "list", [], "Compiler Flags (single file)", "Extra flags when compiling a single C/C++ file.")
S("run.notifyOnFinish", "bool", True, "Notify When Finished", "Show a notification when a build or run fails.")
S("run.onRemoteHost", "bool", True, "Run Tools Where the Code Lives", "In a remote folder (SSH) or a dev container, language servers, tasks and run commands start on the server or in the container, where the project's compilers and libraries are. Off runs them on this computer, on the local copy.")

# ---------------------------------------------------------------------------
category("Debug")
S("debug.saveBeforeStart", "bool", True, "Save Before Debugging", "Save all files before starting a debug session.")
S("debug.openDebugConsole", "bool", True, "Open Debug Console", "Show the Debug Console when a session starts.")
S("debug.openDebugView", "bool", True, "Open Run and Debug View", "Show the Run and Debug view when a session starts.")
S("debug.toolbarLocation", "enum", "floating", "Debug Toolbar", "Where the debug controls appear.",
  options=[("floating", "Floating"), ("hidden", "Hidden")])
S("debug.focusWindowOnBreak", "bool", True, "Focus on Break", "Bring RYTE to the front when execution stops.")
S("debug.showInStatusBar", "bool", True, "Status Bar Indicator", "Show the debug state in the status bar.")
S("debug.hoverEvaluation", "bool", True, "Evaluate on Hover", "Show variable values when hovering while paused.")
S("debug.stopOnEntry", "bool", False, "Stop on Entry", "Pause at the first line of the program.")
S("debug.justMyCode", "bool", True, "Just My Code (Python)", "Step only through your own code with debugpy.")
S("debug.inlineValues", "bool", True, "Inline Values", "While paused, show the values of local variables at the end of the lines that use them.")
S("debug.console.fontSize", "int", 0, "Console Font Size", "Debug Console font size. 0 follows the editor.", min=0, max=48)
S("debug.console.historySize", "int", 200, "Console History", "Number of evaluated expressions remembered.", min=10, max=5000)
S("debug.stackFrames", "int", 64, "Stack Depth", "Number of stack frames loaded when paused.", min=8, max=1000)

# ---------------------------------------------------------------------------
category("Font Viewer")
S("fontViewer.defaultSize", "int", 48, "Default Size", "Preview size when a font is opened.", min=8, max=240)
S("fontViewer.sampleText", "string", "", "Sample Text", "Text shown in the type tester and waterfall. Empty uses the preset.")
S("fontViewer.waterfallSizes", "list", ["10", "12", "14", "16", "20", "24", "32", "40", "48", "64", "80", "96", "128"], "Waterfall Sizes", "Pixel sizes shown in the waterfall.")
S("fontViewer.glyphCellSize", "int", 72, "Glyph Cell Size", "Size of each cell in the glyph grid.", min=40, max=200)
S("fontViewer.showCodepoints", "bool", True, "Show Code Points", "Label glyph cells with their code point.")
S("fontViewer.defaultTab", "enum", "tester", "Default Tab", "Tab shown when a font is opened.",
  options=[("tester", "Type tester"), ("waterfall", "Waterfall"), ("glyphs", "Glyphs"), ("info", "Info")])

# ---------------------------------------------------------------------------
category("Markdown")
S("markdown.preview.fontSize", "int", 15, "Preview Font Size", "Font size in the Markdown preview.", min=8, max=40)
S("markdown.preview.fontFamily", "font", "", "Preview Font", "Font for the Markdown preview. Empty uses the interface font.")
S("markdown.preview.padding", "int", 40, "Preview Margins", "Horizontal margins in the preview, in pixels.", min=0, max=200)
S("markdown.preview.openToSide", "bool", True, "Open Preview to the Side", "Open the preview in a new editor group.")
S("markdown.pasteImages", "bool", True, "Paste and Drop Images", "Pasting a screenshot or dropping image files into a Markdown file saves them in the image folder and inserts a link.")
S("markdown.imageFolder", "string", "assets", "Image Folder", "Folder next to the Markdown file for pasted and dropped images.")
S("markdown.askImageName", "bool", True, "Name Pasted Images", "After pasting a screenshot into Markdown, show a small field to rename the image file.")
S("markdown.smartPaste", "bool", True, "Smart Paste", "In Markdown, pasting a link over selected text makes [text](link), spreadsheet cells become a table and formatted web text becomes Markdown.")
S("markdown.smartPunctuation", "bool", False, "Typographic Punctuation", "In Markdown text (not code), ... becomes … and straight quotes become “ ” ‘ ’ as you type.")

# ---------------------------------------------------------------------------
category("Image Viewer")
S("imageViewer.checkerboard", "bool", True, "Transparency Grid", "Show a checkerboard behind transparent images.")
S("imageViewer.smoothScaling", "bool", True, "Smooth Scaling", "Smooth images when zoomed.")
S("imageViewer.fitOnOpen", "bool", True, "Fit on Open", "Fit large images to the window when opened.")
S("imageViewer.pixelatedZoom", "int", 300, "Pixel View From", "Zoom level (%) from which pixels are shown sharp instead of smoothed.", min=100, max=3200)
S("imageViewer.pixelGrid", "bool", True, "Pixel Grid", "Draw a grid between pixels when zoomed in far.")
S("imageViewer.pixelGridZoom", "int", 800, "Pixel Grid From", "Zoom level (%) from which the pixel grid appears.", min=200, max=6400)
S("imageViewer.animateZoom", "bool", True, "Smooth Zoom", "Animate zooming in and out.")
S("imageViewer.clickToZoom", "bool", True, "Click to Zoom", "Click zooms in, Alt+click zooms out.")
S("imageViewer.playAnimations", "bool", True, "Play Animations", "Play animated GIF, WebP and APNG images. Space or K pauses, comma and period step through frames.")

# ---------------------------------------------------------------------------
category("Assets")
S("assets.checks", "bool", True, "Check Assets", "Report images and sounds in the open folder that are too big for mobile and the web, or textures whose sides are not a power of two, in Problems (with a Compress button).")
S("assets.maxImageKB", "int", 1024, "Largest Image (KB)", "Images bigger than this are reported. 0 turns the size check off.", min=0, max=1048576)
S("assets.maxAudioKB", "int", 5120, "Largest Sound (KB)", "Sounds bigger than this are reported. 0 turns the size check off.", min=0, max=1048576)
S("assets.maxTextureSize", "int", 2048, "Largest Image Side (Pixels)", "Images wider or taller than this are reported, and Compress scales them down to it. 0 turns it off.", min=0, max=65536)
S("assets.powerOfTwo", "enum", "auto", "Power-of-Two Textures", "Report images whose sides are not a power of two (256, 512, 1024 …). Game Projects checks Unity, Godot and Unreal projects and textures / sprites folders.",
  options=[("auto", "Game Projects"), ("always", "Every Image"), ("off", "Off")])

category("PDF Viewer")
S("pdf.zoomMode", "enum", "fitWidth", "Initial Zoom", "How PDF pages are sized when a document opens.",
  options=[("fitWidth", "Fit Width"), ("fitPage", "Fit Page"), ("actual", "Actual Size")])
S("pdf.showThumbnails", "bool", True, "Page Thumbnails", "Show page thumbnails beside the document.")
S("pdf.darkPages", "bool", False, "Dark Pages", "Invert page colors when a dark theme is active, for reading at night.")
S("pdf.pageGap", "int", 14, "Page Gap", "Space between pages in pixels.", min=0, max=80)

# ---------------------------------------------------------------------------
category("Audio & Video")
S("media.autoplay", "bool", False, "Autoplay", "Start playing audio and video files when they are opened.")
S("media.loop", "bool", False, "Loop", "Repeat audio and video from the start when they end.")
S("media.volume", "int", 80, "Volume", "Initial playback volume in percent.", min=0, max=100)
S("media.seekStep", "int", 5, "Seek Step", "Seconds skipped with the Left/Right arrow keys.", min=1, max=60)
S("audio.openInEditor", "bool", True, "Open Sound in the Audio Editor", "Sound files (WAV, MP3, FLAC, OGG…) open in the waveform and spectral editor. Off: they open in the simple player. Every format is read inside RYTE.")

# ---------------------------------------------------------------------------
category("Office, 3D & CAD")
S("office.openInEditor", "bool", True, "Edit Documents, Sheets, Slides, 3D and CAD", "Word, Excel, PowerPoint, Hancom, OpenDocument, 3D model and CAD files open in Designer Studio's editors. Off: they open read-only in the viewers.")
S("cad.dwgConverter", "string", "", "DWG Converter", "Path of the ODA File Converter or LibreDWG's dwg2dxf, used to open and save DWG drawings. Empty looks for them on the PATH and in the usual install folders.")

# ---------------------------------------------------------------------------
category("Diff Editor")
S("diffEditor.ignoreTrimWhitespace", "bool", False, "Ignore Leading/Trailing Whitespace", "Lines that differ only in leading or trailing whitespace count as unchanged.")

# ---------------------------------------------------------------------------
category("HTML Preview")
S("htmlPreview.liveReload", "bool", True, "Live Reload", "Reload the preview when the HTML file or its CSS, JavaScript and images change.")
S("htmlPreview.liveReloadDelay", "int", 300, "Live Reload Delay", "Milliseconds to wait after a change before reloading.", min=0, max=5000)
S("htmlPreview.updateWhileTyping", "bool", True, "Update While Typing", "Show unsaved edits of the open HTML file in the preview.")
S("htmlPreview.javascript", "bool", True, "JavaScript", "Run JavaScript in the HTML preview.")
S("htmlPreview.openToSide", "bool", True, "Open Preview to the Side", "Open the HTML preview in a new editor group.")

# ---------------------------------------------------------------------------
category("Web Browser")
S("browser.searchUrl", "string", "https://www.google.com/search?q=%s", "Search URL", "Address used for web searches; %s is replaced by the search terms.")
S("browser.homePage", "string", "", "Home Page", "Page opened by the Home button and new browser tabs. Empty shows the RYTE start page.")
S("browser.forceDarkMode", "bool", True, "Dark Web Pages", "Show web pages in dark mode when a dark RYTE theme is active.")
S("browser.themeStyle", "bool", True, "RYTE Style for Pages", "Use RYTE's interface font, scrollbars and selection color on web pages.")
S("browser.javascript", "bool", True, "JavaScript", "Run JavaScript on web pages.")
S("browser.zoom", "int", 100, "Page Zoom", "Default zoom of web pages in percent.", min=25, max=500)
S("browser.openLinksInRyte", "bool", True, "Open Links in RYTE", "Open links that would open a new window in a new RYTE browser tab.")

# Theme color overrides (one per color in the theme schema).
category("Theme Colors")
COLOR_KEYS = [
	("background", "Window background"), ("surface", "Panels"), ("surfaceAlt", "Inputs & wells"), ("elevated", "Popups & menus"),
	("border", "Borders"), ("hover", "Hover"), ("text", "Text"), ("textMuted", "Muted text"), ("accent", "Accent"),
	("accentText", "Text on accent"), ("selection", "Selection"), ("activityBar", "Activity bar"), ("statusBar", "Status bar"),
	("statusBarText", "Status bar text"), ("tabActive", "Active tab"), ("tabInactive", "Inactive tab"), ("scrollbar", "Scrollbar"),
	("scrollbarHover", "Scrollbar (hover)"), ("icon", "Icons"), ("iconActive", "Icons (active)"),
	("editorBackground", "Editor background"), ("editorText", "Editor text"), ("editorLineHighlight", "Current line"),
	("editorLineNumber", "Line numbers"), ("editorLineNumberActive", "Active line number"), ("editorCursor", "Cursor"),
	("editorSelection", "Selection"), ("editorBracketMatch", "Bracket match"), ("editorFindMatch", "Find match"),
	("syntaxKeyword", "Keywords"), ("syntaxType", "Types"), ("syntaxFunction", "Functions"), ("syntaxString", "Strings"),
	("syntaxNumber", "Numbers"), ("syntaxComment", "Comments"), ("syntaxPreprocessor", "Preprocessor"), ("syntaxOperator", "Operators"),
	("syntaxConstant", "Constants"), ("syntaxAnnotation", "Annotations"), ("syntaxTag", "Tags / keys"),
	("error", "Error"), ("warning", "Warning"), ("info", "Info"), ("success", "Success"), ("gitAdded", "Git added"),
	("gitModified", "Git modified"), ("gitDeleted", "Git deleted"), ("gitUntracked", "Git untracked"),
	("debugBreakpoint", "Breakpoint"), ("debugCurrentLine", "Debug current line"),
]
for key, label in COLOR_KEYS:
	S(f"workbench.colors.{key}", "color", "", label, "Overrides this theme color. Empty uses the theme.")


def main():
	total = sum(len(c["settings"]) for c in CATEGORIES)
	out = os.path.join(ROOT, "resources", "settings")
	os.makedirs(out, exist_ok=True)
	with open(os.path.join(out, "schema.json"), "w", encoding="utf-8", newline="\n") as f:
		json.dump({"version": 1, "categories": CATEGORIES}, f, ensure_ascii=False, indent="\t")
		f.write("\n")

	strings = []
	for c in CATEGORIES:
		strings.append(c["name"])
		for s in c["settings"]:
			strings += [s["title"], s["description"]]
			strings += [o["label"] for o in s.get("options", [])]
	seen = []
	for s in strings:
		if s not in seen:
			seen.append(s)

	def cstr(s):
		return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

	lines = ["// Generated by scripts/settings_schema.py — do not edit.",
			 "// Lists every setting title, description and option label so lupdate can translate them.",
			 "#include <QtGlobal>", "", "[[maybe_unused]] static const char *const kSettingsStrings[] = {"]
	lines += [f"\tQT_TRANSLATE_NOOP(\"Settings\", {cstr(s)})," for s in seen]
	lines += ["};", ""]
	with open(os.path.join(ROOT, "src", "core", "SettingsStrings.cpp"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(lines))
	print(f"{total} settings in {len(CATEGORIES)} categories, {len(seen)} strings")


if __name__ == "__main__":
	main()
