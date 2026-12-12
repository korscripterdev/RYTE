# Advanced development tools

Commands below are available in the command palette and Tools menu. They extend the native editor;
no provider account is needed for local analysis, recording, plotting or collaboration.

## Native recording and portable replay

**Native: Record Program…** chooses an executable and arguments, then runs `rr record` in a named
terminal. Recordings live in `.ryte/traces/<id>` beneath the project. **Native: Replay Recording…**
opens a recording directory in rr's interactive GDB session. **Native: Step Back Instruction** sends
`reverse-stepi` to that replay terminal. GDB also provides `reverse-next`, `reverse-continue`,
breakpoints, registers and memory inspection.

**Native: Export Recording…** first runs `rr pack`, then writes a gzip/tar recording archive with the
`.trace` extension. **Native: Import Recording Archive…** extracts it into a fresh directory and starts
replay. Import rejects absolute paths, traversal, links and device files, and limits an archive to
100,000 members and 32 GiB. Export follows file links after rr has packed its mapped files; directory
links are excluded. Export a completed recording, not one still being written.

This backend requires Linux, rr and a CPU/kernel configuration supported by rr. Record/replay is
bounded by rr's supported processes and devices; it is not a cross-OS memory snapshot or a promise
that every GPU/driver interaction can be replayed. Share compatible binaries/recordings and provide
source files when source-level debugging is needed. A recording may contain private process memory.
RYTE's Python `.trace` is a different, JSON-lines format: open it with **Time Travel: Open Trace…**;
it records line/variable history rather than restoring the Python process.

Reference: [rr usage](https://github.com/rr-debugger/rr/wiki/Usage).

## Native hot reload and declared state migration

Open the C, C++ or Rust source for a replacement, then choose **Native: Hot Swap Function…**. Enter
its target PID, exported function name and any compiler arguments. `library-name!function` selects a
function in a particular image; an unqualified function defaults to the executable. Accept the review
showing the compiler, source and target. Saving the source now compiles a new module and runs LLDB to
replace the entry point. Builds are serialized and changes during a build are queued. Filesystem
notifications are debounced for 350 ms, with a one-second polling fallback for filesystems that lose
notifications or replace files atomically. **Native: Stop Hot Reload** stops watching and cancels a
pending compile; a patch already in progress finishes its transaction.

- C/C++ uses Clang; Rust uses `rustc --crate-type cdylib`. Supply include paths and project flags for a
  translation unit that can build as a replacement module. Export a stable C ABI (for example,
  `extern "C"` in C++; an exported unmangled ABI in Rust). This is not a whole-project linker.
- LLDB must be able to attach, load the replacement image and write executable memory. System signing,
  sandbox and debugger permissions still apply. All threads are stopped for the operation. Active
  calls to the function, ambiguous names, unsupported architectures and short entry regions are
  rejected. A target built with a patchable entry region is easier to update.
- The stub uses an absolute indirect jump on x86-64 (18 bytes including ENDBR64) or ARM64 (24 bytes,
  including BTI). A fixed 0.1-second turnaround is not guaranteed: compilation and attaching dominate.
- On a C# file the command starts `dotnet watch` in its nearest project. Supported edits and state
  preservation follow that .NET runtime's Hot Reload rules. Its terminal and the Stop command can
  stop watching. Arbitrary managed layout changes are not implemented by the LLDB patcher.

For POD state, create `.ryte/hot-reload-state.json`:

```json
{
  "stateHandlesOnly": true,
  "state": [{
    "handle": "gameState",
    "before": {"size": 4, "fields": [{"name": "score", "offset": 0, "size": 4, "type": "i32"}]},
    "after": {"size": 8, "fields": [
      {"name": "score", "offset": 0, "size": 4, "type": "i32"},
      {"name": "lives", "offset": 4, "size": 4, "type": "i32"}
    ]}
  }]
}
```

`gameState` must be an exported global pointer. All access must go through registered handles, with
no cached aliases into the old allocation; `stateHandlesOnly` declares that contract. Field offsets,
sizes and type tags must match the actual compiled layouts. Fields with the same name/type/size are
copied even if reordered; new fields are zeroed. Type changes, pointer/reference fields and invalid
bounds are rejected. Supply updated before/after layouts for the next structural change. An identical
layout descriptor is migrated only once during a watcher session.

The patcher backs up entry bytes and pointer handles before writing. On failure it restores them;
if restoration fails, it leaves the target stopped for inspection. Replacement module constructors
may have side effects outside this rollback, so replacement modules should avoid such constructors.
Loaded modules and old allocations remain alive to avoid invalidating existing function/data pointers;
long sessions can grow memory. Use this on a controlled development target.

`tst_native_live` performs two real patches in an owned process on supported hosts, verifying preserved
state and new fields. `tst_hotreload` checks watcher sequencing, compiler failure and stopping using
fixture executables. `tst_native_tools` checks stub encoding, layout validation and archive safety.

## Formula and vector sandbox

**Plot: Open Plot Sandbox** accepts a scalar formula per line. **Plot: Plot Selection** opens selected
code in a floating plot. You can also drag selected text into the formula editor.

```text
y = a*sin(k*x - w*t)
vec3(r*cos(x), r*sin(x), h*x)
vec3(bezier(u,0,1,2,3), bezier(u,0,3,-1,2), bezier(u,0,1,1,0))
```

`Vector3(...)` and a leading assignment/`new` are accepted too. With vector formulas the canvas shows
3D axes and curves: drag to orbit and use the wheel to zoom. The parameter `x` runs from -10 to 10;
`u` runs from 0 to 1. Other names become coefficient sliders, while Play advances `t`. `bezier(t,a,b,c,d)`
is a cubic scalar component. Trigonometry uses radians. This evaluates formulas in the sandbox,
not arbitrary project statements or engine-specific `Vector3` methods.

## Source-correlated GPU measurements

**GPU: Capture Source Profile…** uses NVIDIA Nsight Compute (`ncu`) and its Python Report Interface.
Choose the program, arguments and SDK Python module folder (or cancel that folder dialog if the module
is already installed). RYTE probes the interface, collects a full report with source import enabled,
converts source-correlated instance metrics to CSV and offers a metric to display. Compile kernels
with line information. Raw `.ncu-rep` and converted `source.csv` stay in `.ryte/gpu-profiles/<id>`.
**GPU: Stop Capture** stops the profiler/converter; **GPU: Clear Source Heatmap** clears decorations.

An NVIDIA GPU/driver, compatible Nsight installation and profiling permissions are prerequisites.
This capture backend profiles CUDA compute; it is not a universal GLSL/HLSL per-line timer.
Actual hardware capture is only verifiable on a compatible NVIDIA machine.

**GPU: Import Source Profile…** also accepts exported CSV with columns `File,Line,Metric,Unit,Value`,
or wide numeric metric columns alongside `File,Line`. File paths are absolute or project-relative;
line numbers are one-based. Open the matching source files first. Higher measurements receive stronger
red backgrounds with the value/unit on hover. Duplicate samples on a line are aggregated. Units are
preserved: source stall samples/cycles are not relabeled as nanoseconds, and their sum is not necessarily
frame time. No synthetic timing is inferred from source text.

References: [Nsight Python interface](https://docs.nvidia.com/nsight-compute/PythonReportInterface/),
[profiling metrics](https://docs.nvidia.com/nsight-compute/ProfilingGuide/).

## Compiler graph and impact analysis

In **Code Map**, **Compiler AST** runs Clang's JSON AST with include/define/standard flags from
`compile_commands.json` (project root or a build subdirectory). Without a compilation database it
tries source files directly in the root. Compiler errors remain visible; it does not silently call
pattern matching a compiler result. This backend covers Clang C/C++/Objective-C declarations.

Functions retain stable compiler identities, qualified display names, references to global/field
data and calls. The 3D view includes call edges and dashed data-use edges. Selecting a function lights
up transitive callers and readers of data written by affected functions. Indirect/dynamic dispatch and
aliasing are not whole-program proofs; this is a conservative static view. The original multi-language
pattern analyzer remains available through Analyze.

An analysis pass is bounded to 100 translation units / roughly 60 seconds and reports truncation;
individual compiler invocations have a ten-second limit. The 3D view handles up to 10,000 nodes using
sampled repulsion for large layouts; per-variable display links are bounded to keep interaction usable.

## API mocks, SQL and project workflows

- In **API Workbench**, paste a schema object in Body, set the request method/path and press
  **Mock JSON Schema**. It generates an example response and starts a loopback mock endpoint on the
  selected port. References, examples/defaults/enums, object/array types and basic numeric/item bounds
  are supported. For complex regex/business constraints supply an explicit example/default; this is
  not a complete JSON Schema constraint solver. Stop Mock Server ends it.
- **SQL Sandbox** uses selected SQL, or a sample table. Editing re-runs after 400 ms; **Open Database…**
  selects a SQLite file opened read-only. Queries are limited to 1,000 rows and five seconds. Python 3's
  sqlite3 runs in a separate process, with a read-only authorizer and a hard process timeout; writes,
  attachments and extension loading are denied. PostgreSQL/MySQL remain in Database Client.
- **Workspace: Run Command in Every Folder…** starts one named terminal per workspace folder.
  **Workspace: Stop Group Terminals** stops that group, leaving unrelated terminals alone.
  **Terminal: Command Favourites…** saves names, folders and command chains. One nonempty line is one
  shell command; commands use `&&`, so a failure stops the rest. Shell/platform syntax still applies.
- **Files: Recently Changed…** lists the newest 200 files across workspace folders (bounded to 50,000
  inspected entries). **Sessions: Save Tabs As…** keeps reusable tab sets. Workspace symbol search
  combines all ready language servers, with workspace-folder notifications and duplicate removal.
  Each server's actual indexing/capabilities determine its results.
- Dependencies now scan NuGet `.csproj` references too. **Check Online**, select a package, then
  **Update and Test** reviews the exact package-manager command, backs up manifests/lock files under
  `.ryte/dependency-backups` and runs detected project tests after a successful update. No detected
  tests means compatibility is explicitly unverified. Python uses the selected workspace interpreter;
  simple requirements/pyproject version pins are edited, while unsupported manifests require a manual
  edit with the backup retained. NuGet central package management may require project-specific edits.
- **Check Before Saving** in Settings optionally reviews current errors, TODO/debug leftovers and
  suspected secrets before writing. It is off by default, including for auto-save. Secret values are
  masked in the checklist. The separate staged-line check still runs before commits.
- In Ports, select a listener and **Change Project Port…**. Choose an unused port and the relevant
  `.env` file. Matching PORT variables are changed and saved through the editor. Restart the server;
  changing configuration does not rebind a live socket or rewrite arbitrary application code.
