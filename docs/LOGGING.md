# RYTE Log Center

One logging system for all of RYTE: Workspace, Code / Dev / Designer Studio, the editors, the extension host and
extensions. Events go to a bounded queue and a writer thread puts them in files and in memory. The **Log Center**
(*File › Workspace: Log Center*, Ctrl+Alt+Shift+L, or `COMMAND.LOG.OPEN`) shows them live or from earlier sessions.

Logs stay on this computer. RYTE never sends them anywhere. A file you can share exists only when you export one.

User help: *Help › RYTE Help › Log Center* (`resources/help/*.md`).

## Pieces

| File | What it does |
|------|--------------|
| `src/log/Log.h`, `Log.cpp` | The public API: `RYTE_LOG_*` macros, `Log::write`, spans, context, categories, listeners, sinks. Modules include only this. |
| `src/log/LogTypes.*` | Levels, the `Event` record, its JSON line (written directly, no `QJsonDocument`), text line and fast ISO time. |
| `src/log/LogCategories.*` | The category registry: built-in categories, module and extension categories, mutes, levels per category. |
| `src/log/LogEngine.*` | Queue, writer thread, batching, priority dropping, memory for the Log Center, crash ring, listeners and sinks. |
| `src/log/LogStorage.*` | The folder layout, rotation, compression, retention, size limit, disk checks, fallback folder, checksums, repair. |
| `src/log/LogRedactor.*` | Turns each private event into its general (de-identified) copy. |
| `src/log/LogReader.*` | Paged reading with stored line indexes, filters, parallel search, statistics. |
| `src/log/LogExport.*` | TXT, LOG, JSONL, JSON, CSV, HTML and ZIP (with a diagnostics report), streamed. |
| `src/log/CrashHandler.*`, `StackTrace.*` | Crash reports written without locks or allocation, then symbolized. Sessions that ended without quitting are reported at the next start. |
| `src/log/LogDiagnostics.*` | System and process details, and the memory/CPU sampler. |
| `src/log/LogQtBridge.*` | Qt's own messages (`qWarning` and the rest) go into the log. |
| `src/log/LogSetup.*` | Start and stop, settings applied live, consent to the private log. |
| `src/log/center/*` | The Log Center tab: table, filters, details, statistics, toolbar. |
| `src/ui/CommandBuiltinsLog.cpp` | `COMMAND.LOG.*`. |
| `src/ui/MainWindowLog.cpp` | Opening the Log Center and the studio and project every event carries. |
| `src/extensions/ExtensionLog.*` | `ryte.log` for extensions. |

## Levels and categories

Levels from lowest to highest: `TRACE`, `DEBUG`, `VERBOSE`, `INFO`, `NOTICE`, `WARNING`, `ERROR`, `CRITICAL`, `FATAL`.
`CRITICAL` and above are written before the call returns, and they are recorded even in muted categories.

Built-in categories: System, Core, Startup, Shutdown, Debug, Error, Crash, Build, Compiler, Runtime, GUI, Command, Plugin
(built-in add-ons), Extension, Network, Performance, Memory, CPU, GPU, Filesystem, Workspace, Project, Collaboration,
Recovery, AI, Security, Authentication, Database, Configuration, Terminal, Process, Thread, Rendering, Input, Audio,
Video, Export, Import, Logging. A module can register its own with `Log::registerCategory`. Extensions register theirs
with `ryte.log.registerCategory`, and those go away when the extension stops. A name that is written to without being
registered first is registered for you, with the owner `runtime`.

## Every event

`id` (increasing within the session; the private and general copies share it), `session`, `time` (UTC, ISO 8601),
`utcOffset`, `mono` (nanoseconds since the session started; never goes back), `level`, `category`, `module` (the
source folder, such as `editor` or `ai`, or an extension id), `studio`, `project`, `workspace`, `pid`, `thread`,
`threadName`, `file`, `line`, `function`, `message`, `data` (structured fields), `error` (an error code), `stack`,
`trace` / `span` / `parentSpan`, and `related` (an earlier event this one follows from).

## Private and general logs

- **General log** (on by default): the same events, de-identified. The user name, home folder and paths become
  `<path:hash>`, and IP addresses, e-mail addresses, URLs with credentials, tokens and keys are masked. Project and
  workspace names become `<project:hash>`. Request bodies are removed. Patterns you add in `logging.redaction` are
  masked too. It is the log you can share.
- **Private log** (off by default): everything as it happened. It needs your consent, asked the first time it is
  turned on (Settings, the Log Center's Private button, or `COMMAND.LOG.PRIVATE.OPEN`). It is readable only by your
  account: a protected DACL with only you on Windows, mode 0600 on macOS and Linux. Old parts are archived as AES-256
  ZIPs, with the key in the system key store (Windows Credential Manager, macOS Keychain, Secret Service). Passwords
  and keys are never written in either log, only their length and form (`Log::describeSecret`).

Extensions only ever get the general log.

## Files

Default root: `<app data>/logs` (setting `logging.folder`; the environment variable `RYTE_LOG_DIR` overrides it).

```
full/private/  latest.log latest.jsonl sessions/ archives/   everything, this computer only
full/general/  latest.log latest.jsonl sessions/ archives/   the same events, de-identified
categories/<Category>/<date>.log     projects/<id>/<date>.log     workspaces/<id>/<date>.log
performance/<date>.jsonl   recovery/<date>.log   crashes/   diagnostics/   exports/
metadata/  latest.json  running/  unclean.json  index/  checksums.json  quarantine/  bookmarks.json  logging-errors.txt
```

- **Writing:** a batch (at most 4096 events) at a time, flushed every `logging.flushIntervalMs`, and at once for
  `CRITICAL` and above. On quit the queue is drained and the files are flushed.
- **Rotation:** at `logging.maxFileSizeMB`, on a new day, and on request (`COMMAND.LOG.FILE.ROTATE`). The old part moves
  to `sessions/<session>-p<n>.jsonl`. At the next start, `latest.*` of the previous session moves there too.
- **Compression:** finished sessions become one ZIP each in `archives/`, with all their parts. The private ZIPs are
  encrypted. The originals are removed only after the archive reads back. The session that is running is never
  compressed, so the Log Center can still read it.
- **Cleanup:** sessions older than `logging.retentionDays`, then the oldest, until the folder is under
  `logging.maxTotalSizeMB`. It runs automatically (`logging.autoClean`) or with `COMMAND.LOG.ARCHIVE.CLEAN [ALL]`.
- **Integrity:** finished files get a SHA-256 in `metadata/checksums.json`. *Check and Repair Logs* verifies them and
  moves damaged lines to `.bad` files. Readers skip lines that don't parse.
- **Index:** `metadata/index/*.idx` holds line offsets. A 300,000-event file opens in a few milliseconds and rebuilds
  its index in about 0.1 s when the index is missing.
- **Low disk space:** below 64 MB only the full logs are written. Below 8 MB nothing is written until space comes back.
  The events are counted as dropped.
- **Write failures:** the logs move to `<temp>/RYTE-logs-fallback`, the failed batch is written again there, and the
  failure is noted in `metadata/logging-errors.txt`.
- **Crashes:** a crash report goes to `crashes/<session>-crash.txt`. It has the exception or signal, thread, memory,
  studio, project, activity, active extensions, raw addresses and the last 160 events, all kept ready in memory. Only
  then does it symbolize the addresses and write out whatever is still queued. A session that was killed is found at
  the next start (`metadata/running/`), and `crashes/<session>-ended.txt` gets its last 200 events.

## The Log Center

- **Live view** of this session, which keeps following new events (`logging.view.autoScroll`). **Pause** and resume
  it. **Clear** empties the view, while the files keep everything.
- **Filters:** levels, categories, studio, project, time range, and bookmarked only. **Search:** text or regular
  expression, matching case or not, with matches highlighted. Ctrl+F goes to the search box. Filtering runs off the UI
  thread, over blocks of the file in parallel.
- **Sessions:** the session list opens earlier sessions, archives included. *Open Log File…* opens any `.jsonl` or
  `.zip`. **General / Private** switches the log. *Compare Private and General* shows one event side by side.
- **Details:** fields, a JSON tree of `data`, the stack trace (double-click a frame to open the source), related events
  (same trace, the event it follows from, nearby errors), Copy / Copy as JSON, bookmarks (F2), and Open Source (F4).
- **Statistics:** counts by level, category and module, and events per minute. Click a bar to filter.
- **Large logs:** the table reads 256-event pages on demand. Millions of events scroll without loading them all.
- **More (⋯):** open the current log in an editor, crash reports, diagnostics report, write waiting events now, start
  a new log file, compress, clean up, check and repair, and settings. **Export** writes what the filters keep. It
  warns before exporting the private log.

## Settings (*Settings › Logging*, applied without restarting)

| Key | Default | What it does |
|-----|---------|--------------|
| `logging.files` | on | Write log files. Off: the Log Center still shows this session. |
| `logging.folder` | empty | The logs folder (empty: `<app data>/logs`). |
| `logging.level` | `info` | Lowest level recorded. |
| `logging.privateLog` | off | The private full log (asks for consent). |
| `logging.generalLog` | on | The general (de-identified) log. |
| `logging.disabledCategories` | `[]` | Muted categories (CRITICAL and FATAL still recorded). |
| `logging.categoryLevels` | `{}` | `{ "Network": "debug" }` |
| `logging.moduleLevels` | `{}` | `{ "ai": "trace", "publisher.extension": "debug" }` |
| `logging.format` | `both` | `text` (.log), `jsonl`, or both. The Log Center reads .jsonl. |
| `logging.timestampFormat` | `iso` | `iso`, `utc`, `local` or a Qt date format, for .log files. |
| `logging.categoryFiles` / `logging.projectFiles` | on | The split files under `categories/`, `projects/`, `workspaces/`. |
| `logging.maxFileSizeMB` | 20 | Rotation size. |
| `logging.maxTotalSizeMB` | 1024 | Folder limit for cleanup. |
| `logging.retentionDays` | 30 | Age limit for cleanup. |
| `logging.compress` | on | Compress finished sessions. |
| `logging.autoClean` | on | Clean up at start and every hour. |
| `logging.flushIntervalMs` | 1000 | How often waiting events are written. |
| `logging.queueSize` | 20000 | Events waiting at most. Beyond it TRACE/DEBUG/VERBOSE are dropped first, WARNING and above may use twice the room, and errors wait up to 2 s for room. Drops are counted. |
| `logging.memoryEvents` | 50000 | Events kept in memory for the live view. |
| `logging.redaction` | `[]` | Extra regular expressions masked in the general log. |
| `logging.detailedDiagnostics` | off | Memory and CPU samples every 30 s, and stack traces with errors. |
| `logging.stderr` | off | Copy events to standard error (also `RYTE_LOG_STDERR=1`). |
| `logging.view.autoScroll`, `logging.view.showSource`, `logging.view.colorLevels` | on, off, on | Log Center view. |

## Commands

All of them work from the Command Console (Ctrl+Alt+;) and in macros. `COMMAND.LOG.HELP` lists them, and
`COMMAND.HELP LOG.EXPORT` shows one in detail.

| Command | What it does |
|---------|--------------|
| `LOG.OPEN` / `LOG.CLOSE` | Open the Log Center live / close it (logging goes on). |
| `LOG.PAUSE` / `LOG.RESUME` / `LOG.CLEAR` | The live view. |
| `LOG.SEARCH [text] [regex=true] [case=true]` | Search what is shown. Without text, clear the search. Answers "n of m events". |
| `LOG.FILTER [level] [category=A,B] [minutes=N]`, `LOG.FILTER RESET` | Filter the view. |
| `LOG.LEVEL [level] [VIEW\|FILES]` | Show from a level up, or record from that level up (`logging.level`). Without a level: the recorded level. |
| `LOG.CATEGORY [names] [ONLY\|MUTE\|UNMUTE]` | List the categories, show only some (`ALL` for every one), or mute and unmute them in the files. |
| `LOG.PRIVATE.OPEN` / `LOG.GENERAL.OPEN` | Switch the log shown. The consent question comes after the command returns, so macros aren't held. |
| `LOG.COMPARE [id]` | Private and general side by side (the selected event by default). |
| `LOG.FILE.OPEN [path]` | A `.jsonl` or `.zip` in the Log Center. Without a path, the current `latest.log` in an editor. |
| `LOG.FILE.LOCATION` | Show the logs folder in the file manager. |
| `LOG.FILE.FLUSH` / `LOG.FILE.ROTATE` / `LOG.FILE.COMPRESS` | Write now / start a new file / compress finished sessions. |
| `LOG.SESSION.LIST` / `LOG.SESSION.OPEN [id\|LIVE\|CURRENT\|PREVIOUS]` | Sessions with logs; open one. |
| `LOG.ARCHIVE.OPEN [path]` / `LOG.ARCHIVE.CLEAN [OLD\|ALL]` | The newest archive, or one by path / clean up. |
| `LOG.CRASH.OPEN [n\|LIST]` | Open a crash report (1 = newest) or list them. |
| `LOG.DIAGNOSTICS` | Write a diagnostics report and open it. |
| `LOG.STATISTICS` | Statistics of what the filters keep. |
| `LOG.EXPORT path [TXT\|LOG\|JSONL\|JSON\|CSV\|HTML\|ZIP]` | Export what the filters keep (format from the extension when left out; relative paths go to `exports/`). |
| `LOG.SETTINGS` / `LOG.HELP` | The logging settings / this list. |

Every command run from the console, a macro or a menu name also goes into the log, in the Command category, with the
same arguments hidden as in `command-log.txt` (typed text, setting values, secrets).

## Developer API (C++)

```cpp
#include "log/Log.h"

RYTE_LOG_INFO("Build") << "Built " << target << " in " << ms << " ms";
RYTE_LOG(Warning, "Network").field("status", 404).error("HTTP404") << "Not found: " << url;
RYTE_LOG_ERROR("Export").withStack() << "Could not write " << path;   // with this thread's stack

Log::Span span("Export", QStringLiteral("export pdf"));   // trace/span ids for everything inside; ends with its time
Log::setStudio("designer");  Log::setProject(id, name, folder);  Log::setActivity("exporting");

Log::registerCategory("Pixel", QStringLiteral("Pixel Studio"), QStringLiteral("pixel"));
if (Log::enabled(Log::Level::Debug, "Pixel")) { /* build an expensive message */ }
Log::Level l = Log::levelFor("Network");

int id = Log::subscribe([](const Log::Event &e) { /* on the writer thread; keep it short */ },
                        { Log::Level::Warning, { "Build" }, /*generalOnly*/ true });
Log::unsubscribe(id);

class MySink : public Log::Sink { /* name(), write(private, general), flush() */ };
int sink = Log::addSink(std::make_shared<MySink>());
```

- The level check comes first. A filtered-out call costs one comparison (about 3.5 ns) and builds no string.
- Writing never blocks on disk, except for `CRITICAL` and above.
- Logging from a listener, a sink, or the logger itself is counted as recursive and dropped. It never deadlocks.
- Qt's messages are already bridged, so existing `qWarning()` and similar calls show up as Core or GUI events.

## Extension API (`ryte.log`)

```js
const ryte = require('ryte');
ryte.log.registerCategory('MyTool', 'What my tool does');            // false if taken; removed when the extension stops
ryte.log.info('Indexed', { files: 120 });                               // category Extension, module = the extension id
ryte.log.write('warning', 'Slow index', { category: 'MyTool', code: 'SLOW', data: { ms: 900 } });
ryte.log.error(new Error('boom'));                                      // message and stack
ryte.log.getLevel('MyTool');                                            // 'info'
const sub = ryte.log.onDidLog((e) => { /* e.id, time, level, category, module, message, data, code */ },
                              { minimum: 'warning', categories: ['Build'] });
const out = ryte.window.createOutputChannel('My Tool', { log: true });  // its trace/debug/info/warn/error go to the log too
```

Listeners get the general log in batches (at most 2000 waiting; the rest are counted as dropped). They don't get
events their own extension wrote. Events written from inside a listener are not passed to listeners again, so two
listening extensions can't feed each other. `console.log` from extensions also lands in the Extension category. Types:
`resources/extension-templates/_common/types/ryte.d.ts`.

## What is logged

Start and quit, Qt messages, every command (Command), studio switches and workspaces opened (Workspace), settings
changed (Configuration: the key only, never the value), project build/run/test/clean (Build), file saves and failed
saves (Filesystem), AI requests (AI: provider, model, sizes, status, time, never the conversation), API key checks
(Authentication: length and form only), extension network requests (Network: method, host, status, time, never headers
or bodies), extension host messages (Extension), snapshots and restores (Recovery), memory and CPU samples
(Memory/CPU/Performance, with detailed diagnostics), crashes (Crash).

## Performance (Windows, release build, measured by `tst_logging`)

| Measurement | Result |
|-------------|--------|
| A filtered-out log call | 3.5 ns |
| Cost on the calling thread | about 1.2 µs per event |
| End to end, private + general + split files | 70,000 to 85,000 events/s |
| 8 threads × 25,000 events | 1.9 s, none lost |
| Storage alone | over 200,000 events/s |
| 300,000-event file: open with index / rebuild index | 3 ms / 0.12 s |
| 300,000 events: level filter, text search, regex, statistics | 40 ms, 40 ms, 0.6 s, 0.5 s |
| Queue of 256 under 80,000 events | TRACE dropped, no errors lost |

## Tests

- `tests/tst_logging.cpp` (`ctest -R tst_logging`): levels, categories, JSON round trip and times, masking,
  private/general id match and private-file permissions, every level and category, early filtering, 8-thread writes,
  queue saturation, listeners/sinks/recursion, spans and context, rotation and compression, retention and size
  limit, low disk, permission errors, write failure fallback, damaged files, crash and killed sessions (child
  processes), search/filter/statistics on 300,000 events, every export format, throughput, a deadlock stress test,
  and bounded memory.
- `tests/e2e/log-center.rytetest` (`ctest -R e2e_log_center`): the real app, offscreen, driven by the Command Console
  through every `COMMAND.LOG.*` group. A test extension uses `ryte.log` (writing, its own category, an Error, a log
  output channel, a listener). `tests/e2e/log-center.cmake` then checks the files: commands and extension events in
  the general log, no user name in it, no private files without consent, rotation, exports and the diagnostics
  report.

## Limits

- On macOS and Linux, crash reports name functions only for exported symbols (`backtrace_symbols`). The raw addresses
  are always in the report, for `atos` or `addr2line`.
- A crash inside the log writer itself writes the crash report, but the events still waiting in the queue may be lost.
- Listener batches to extensions are capped at 2000 waiting events.
