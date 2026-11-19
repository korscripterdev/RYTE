# The offline completion engine

`src/completion/` is RYTE's own code completion: suggestion-list candidates, ghost text and hover
information computed from an analysis of the code, without a language server, AI or GPU. It is a
static library (`ryte_completion`) that needs only Qt Core, so the GUI, the unit tests and other
front ends (the terminal IDE, through a C interface) use the same engine.

Language servers, extension providers and AI suggestions are separate and keep working; the editor
merges the engine's candidates with theirs (a language server's item wins over the engine's item of
the same name) and never mixes AI suggestions into the engine's ranking or learning.

## Modules

| Folder | Files | What it does |
|---|---|---|
| `core/` | `Types`, `Cancellation`, `SymbolSource` | Data shared by every stage (`Symbol`, `Candidate`, `Request`, `Result`, origins), cancellation with a deadline, the interface of symbol sources outside the file |
| `syntax/` | `LanguageRules`, `Lexer` | One table entry per language (comments, keywords, type keywords, block style, member access, family, analysis depth); a forgiving tokenizer for half-typed code |
| `semantic/` | `DeclParser`, `PatternTools`, `DeclHeaders`, `DeclStatements`, `DeclScripts`, `FileModel`, `ScopeQuery`, `TypeSystem`, `TypeResolver`, `BuiltinMembers`, `CursorContext` | Declarations and scopes (braces or indentation, with recovery from missing `;`), access labels, doc comments; what is visible at the caret; types of expressions (`items[0].name`, range-for elements, `auto`, literals, constructors), members with bases and standard containers; the caret's place, receiver, expected type and call argument |
| `project/` | `ProjectIndex`, `IndexScanner`, `IndexCache` | Declarations of every source file in the folder: breadth-first scan with excluded folders (build, node_modules, hidden …) and user globs, size / binary / file-count limits, a memory budget, change detection by size and time, a binary cache per project, prefix lookups, members by class, code lines for retrieval |
| `synthesis/` | `Synthesis.h`, `Template`, `RuleEngine`, `ControlRules`, `MemberRules` | Code generation rules (for-each, null / error checks, switch over enums, return values, try, getters, setters, constructors, missing C++ method bodies, constructor field assignments), templates in each language's style, variable choice by type constraints, validation (balanced brackets, no duplicate of the following code, line limit) |
| `prediction/` | `ListSources`, `Analogy`, `Retrieval` | List candidates (scope, members, keywords, project, words); line analogy with name exchange, sequence continuation over ordered lists (fields, parameters, enum members); project line retrieval |
| `ranking/` | `CandidateRanker`, `LearningStore`, `QualityStats` | Scores from prefix match, scope distance, expected type, place, origin and learning; dedupe; calibrated confidence for ghost text (blocks need more); local learning with a secret filter and LRU trimming; shown / accepted / rejected counts and latency percentiles |
| `runtime/` | `Performance`, `LruCache`, `Sources`, `CompletionEngine`, `CompletionService` | Eco / Balanced / Full profiles from physical memory, adaptive step-down on slow P95; LRU caches; whole-file outlines for large files; the synchronous engine; the asynchronous two-pass service with cancellation and stale-result dropping |
| `integration/` | `ryte_completion_c.h`, `CApi.cpp` | A stable C interface with JSON requests and results |

The editor side is `src/editor/CompletionBridge.*` (the service configured from settings, the
folder and saves) and `src/editor/CodeEditorEngine.cpp` (list merge, ghost text, Tab, hover).

## A request

1. **Window.** Only the text around the caret is analyzed (Eco 60 000 characters before, Balanced
   200 000, Full 600 000), starting at a top-level line so scopes read correctly. Declarations
   outside the window come from a cached outline of the whole file (refreshed every few hundred
   versions; files over the profile's outline limit get none).
2. **Lex and parse** the window, then **analyze the caret**: prefix, receiver and its type, the
   keyword before, expected type, enclosing function, class and return type.
3. **Generate.** List mode: members after `.`/`->`/`::`, otherwise visible names, keywords and
   (full pass) project declarations and synthesis. Inline mode: sequence and analogy predictions
   (quick pass), plus synthesis and project retrieval (full pass), plus the rest of a name when one
   list candidate clearly wins.
4. **Validate and rank**; inline candidates below the minimum confidence (blocks: +0.08) are dropped.

The service runs each request twice: a **quick pass** limited to the profile's first-pass time
(local names only, about 100 ms at most) and the **full pass** within the budget (1000 ms at most).
Each pass returns what it has when its deadline passes. A newer request for the same document and
mode cancels the older one, and the editor ignores answers whose document version or caret
position no longer match.

## Memory

The whole engine stays within **96 MB**: the project index has a budget per profile (16 / 48 /
64 MB, counted from the strings it keeps; over budget, code lines are dropped first, then files are
skipped and the index reports `truncated`), outlines share 8 MB, results are a 128-entry LRU, and
learning keeps at most 20 000 entries. `Completion: Show Engine Status` shows the estimate.

## Learning and privacy

`LearningStore` counts accepted and dismissed candidates per language and context (receiver type,
keyword before, expected type, or place) and, for generated or predicted code, per rule. It is
stored in the app data folder (`completion-learning.json`) and never leaves the computer. Text that
looks like a secret (API keys, tokens, private keys, `password = "…"`, long random strings) is
never stored, and loading skips such entries. It can be turned off and cleared from settings and
the command palette.

## Settings

`completion.engine.enabled`, `.list`, `.inline`, `.tab`, `.performance` (auto / eco / balanced /
full), `.minimumConfidence`, `.synthesis`, `.prediction`, `.retrieval`, `.projectIndex`, `.exclude`,
`.learning`, and `editor.hover.engine`.

`editor.autocomplete.enabled` turns every automatic completion off at once (the list while typing,
ghost text from every source, Tab completion); explicit requests (Ctrl+Space, Alt+\) still work.
AI inline suggestions are separate from the engine: `ai.inlineSuggest.provider` (any AI chat provider)
and `ai.inlineSuggest.model`, chosen with *AI: Choose Inline Suggestion Model…*.

## Adding a language

Add an entry in `syntax/LanguageRules.cpp` (family, depth, comments, keywords, type keywords,
whether types come before names) and its extensions in `languageForFile`. Languages of an existing
family get declarations, types and synthesis at once; a new family needs its statement patterns in
`semantic/DeclStatements.cpp` or `DeclScripts.cpp`. Standard library members go in
`semantic/BuiltinMembers.cpp`.

## The C interface

`ryte_completion_c.h`: create an engine with JSON options, index a folder, complete and describe
with JSON requests, send feedback, report saved files, free returned strings. The engine is
synchronous there; call it from a worker thread. The interface version is
`ryte_completion_api_version()`.

## Tests and measurements

`tests/tst_completion.cpp` covers the lexer, the parsers (C++, Python, JavaScript, TypeScript, Java,
Go, Rust), visibility, types and members, expected-type ranking, every synthesis rule, analogy and
sequence prediction, the validator, the project index (exclusions, change detection, cache, memory
budget, missing method bodies, hover from another file), learning and the secret filter,
cancellation, the C interface, and latency percentiles on generated C++ files of 1 000, 10 000 and
100 000 lines. Run them with `ctest --test-dir build/<os>/<preset> -R tst_completion -V`.
