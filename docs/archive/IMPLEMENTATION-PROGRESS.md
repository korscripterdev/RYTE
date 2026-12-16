# Advanced tools implementation

> Historical development notes. For current usage, see the [documentation index](../README.md).

Requested on 2026-12-12. Existing implementations remain intact. Checkboxes below record implemented workflows with UI/help. Platform-specific integration
checks are listed separately and are not implied by an implementation checkbox.

- [x] Native recording/reverse debugging and portable recording archives
- [x] Runtime hot reload with state migration and explicit target contracts
- [x] Vector/curve 3D plotting from selected code
- [x] Measured shader source profiling and editor heatmaps
- [x] P2P shared debugging/asset views and explicit remote-control approval
- [x] Compiler-backed call/data dependencies and transitive impact view
- [x] Node-based game event logic with executable graph validation
- [x] SQL selection sandbox and read-only live queries
- [x] JSON Schema mock generation
- [x] Dependency update actions and compatibility checks, including NuGet
- [x] Workspace terminal groups and command favourites/chains
- [x] Save/commit checklist integration
- [x] Port replacement workflow
- [x] Nine translation catalogs and ten help languages
- [x] Full rebuilt test suite and documented platform integration results

Universal native struct migration requires declared layouts and a stopped/cooperating target.
GPU line timings require hardware-profiler measurements. Native reverse execution needs a
recorder supporting the target OS/CPU. These must be exposed as actual backend prerequisites,
not represented by invented results or silently replaced by a text log.

## Verification on the current host

- macOS ARM64 / Qt 6.11.2: full application and test build succeeded.
- All nine non-English catalogs have zero missing translations; all ten catalogs have zero unfinished messages and placeholder mismatches.
- All ten help languages include the new workflows. README, changelog, game and collaboration docs link the detailed contracts.
- Actual owned-process LLDB replacement passed twice in succession, preserving POD fields and zero-initializing additions.
- Linux rr recording/replay and NVIDIA Nsight hardware capture remain unverified on this Mac. Their platform requirements are explicit; archive/parser/backend contract tests are separate from hardware tests.
- Final full build succeeded after the media changes. `ctest --test-dir build/Darwin/release --output-on-failure -j 3`: **44/44 passed**, zero failed, 23.80 seconds on 2026-12-12 (Asia/Seoul).
- `tst_media` passed in 1.48 seconds: audio format round trips, MP4 stream metadata, seeking and 50 sequential frames, GIF/PNG/audio export, end-of-stream behaviour and destination preservation on cancellation/encoder failure.
- The installed Qt has only the native AVFoundation plugin. The application now uses installed FFmpeg/ffprobe for export, stream metadata and video frame reading when Qt's FFmpeg plugin is absent. Decoded video uses bounded loopback buffering; combined A/V export spools sound to temporary disk. Completed output is committed atomically.
- Three optional subcases were skipped because no external inputs/services were configured: `TestMedia::realMediaSamples` (`RYTE_MEDIA_SAMPLES`), `TestOffice::legacySamples` (`RYTE_LEGACY_SAMPLES`), and `TestDbClient::livePostgres` (`RYTE_TEST_PG` plus psql/server). Generated media round trips and database parser tests did run; external sample/server integration is not implied.
- CPU sampling and live debugger attachment run serially to avoid interference from the parallel suite. The profiler assertions remain unchanged.

## Collaboration leave follow-up

Added Leave Session to the top Lab menu, WebRTC connection window and hosting confirmation.
Leaving or closing the transport revokes shared-view control, clears cursors and disconnects old
document callbacks. Closing an old document after rehosting no longer unshares the new document.

- Full build succeeded; Korean UI smoke verified the Leave Session button closes the connection window.
- Full CTest rerun: **44/44 passed**, zero failed, 23.23 seconds. `TestCollab::leaveAndRehost`, WebRTC cancellation and encrypted-channel disconnection passed.
- Nine translation dictionaries have zero missing messages; all ten catalogs have zero unfinished messages/placeholder mismatches. Ten help languages describe the leave action.
- The same three optional sample/server subcases remain unconfigured as described above.

## 2026-12-14 update completion

Completed the concrete gaps found in the newer memory scanner, shader editor and AI Debate:

- Memory scanning preserves full signed Int64 values, checks numeric bounds and absolute alignment, rejects unreadable/shifted DAP responses and detects partial writes. Widget callbacks are guarded against deletion or a changed pause/session. Reset/type change/debugger end removes frozen values; resuming pauses writes, with at most 64 requests in flight per batch. It requires a little-endian target and an adapter advertising memory access. Reply rules follow the [DAP specification](https://github.com/microsoft/debug-adapter-protocol/blob/main/specification.md#readmemory-request).
- `.ryshader` routes to the Dev editor and project Assets. Added deletion, disconnection, zoom, undo/redo and clean-state tracking; rejected malformed file overwrite and stale code export. Validated IDs, links, finite values and cycles, corrected scalar/vector mixing and generated unique GLSL variable names.
- Fixed a reproduced shader-tab shutdown crash: the node preview class collided with the existing web `ShaderPreview` class. It now has a distinct type. Replaced missing `inputBackground` palette keys in shader/game graphs with the existing surface color and kept text readable on color nodes.
- AI Debate has Stop and cancels on dialog/session closure, AI disabling or the last peer leaving. Its state no longer retains itself; inactive dialogs cannot stop another shared view. Controls lock while running and the host provider/key are explicitly identified. External AI-provider requests were not invoked during verification.
- Recovered 44 existing translated phrases into all nine dictionaries, added 11 new phrases, and fixed three English plurals. All ten catalogs have zero unfinished messages/placeholder mismatches; applying translations is byte-for-byte idempotent and preserves Qt formatting. Ten help languages, README and changelog include the completed workflows and backend requirements.

Verification: full application/test build succeeded on macOS ARM64. Full CTest: **47/47 passed**, zero failed, **35.83 s**. Extended `e2e_agent_screen` exercises real node creation/save/undo/redo/disconnection/deletion/corrupt-file protection and editor destruction through the hidden RYTE. Unit tests cover exact 64-bit values and DAP responses; generated GLSL also compiles with glslangValidator. A separate Cocoa OpenGL context compiled and rendered the generated shader without a visible window: the expected RGBA pixel was **51,128,255,255**. The ordinary offscreen Qt platform has no OpenGL context, so its editor test checks the unavailable-preview state instead. Windows/Linux graphics and a live debugger memory session were not exercised here; native memory logic and DAP reply validation were tested independently.

The three optional external-input/server subcases remain skipped: media samples, legacy Office samples and live PostgreSQL, as listed above. No user changes were reverted or committed.

## 2026-12-14 participant-owned AI debate

Replaced the earlier host-only debate described above with independent participant execution.
The host proposes a topic and coordinates turns; every invited participant explicitly selects and
approves their own API provider/model. Each computer generates only its own turn, using its local
key. Authenticated collaboration messages carry public model labels, optional shared context and
actual replies; no API key or provider URL is exchanged. File context is opt-in and visible before
approval. Guests can decline or stop, and stopping the debate preserves file collaboration.

The protocol validates session IDs, sender identity, turn order, readiness, response sizes and
history limits. Approval and turn deadlines prevent indefinite waiting. Session closure, a roster
member leaving, AI disabling, closing the dialog or a provider error cancels outstanding work.
Late responses cannot resume a stopped debate. A newly admitted editor receives none of an ongoing
debate's packets and waits for the next invitation. Host metadata cannot authorize another user's
local model execution. Tools, Lab and the command palette expose the same dialog.

Verification on macOS ARM64 / Qt 6.11.2:

- Full application/test build succeeded. Full CTest: **48/48 passed**, zero failed, **43.77 s**.
- `tst_collabdebate`: seven test cases plus setup/cleanup passed. Real local sockets connect two
  or three independent controllers, checking local consent, different model identities, actual
  preceding replies in prompts, spoofed/duplicate/stale messages, live partials, stopping, timeouts,
  disconnects, size limits, pending peers and exclusion of a late joiner.
- Hidden real RYTE UI joined a local fixture host, displayed the invitation/context, and required
  **Join with My AI**. The actual `Ai::Client` sent an HTTP streaming request to the selected local
  mock provider with the guest model ID and preceding host response; the resulting text returned
  through the collaboration socket and appeared in the completed shared transcript. No paid cloud
  provider was called. Cross-network provider/network availability was not tested.
- Added 24 phrases in nine language dictionaries and updated all ten help languages, README,
  changelog and collaboration setup documentation. Translation checks: zero missing entries;
  **87,653** translated forms checked with zero unfinished entries or placeholder mismatches.
- The same three optional external media/legacy-Office/live-PostgreSQL subcases remain unconfigured.
  This feature uses configured API providers; website logins and CLI subscriptions are not linked.

## 2026-12-14 CLI account correction

This replaces the API execution described in the preceding participant-debate entry. The user
intended to use locally signed-in official CLI accounts. The debate dialog now selects Claude Code,
Codex CLI or Gemini CLI and an optional model override; a blank/default choice uses that CLI's
configured default. Connect Account opens the official login command in RYTE's terminal, reusing an
existing login without copying credentials. Missing CLIs offer documentation and a user-triggered
installation command. Authentication errors can reopen the sign-in dialog; no automatic account
switch, cookie extraction or API-key fallback is implemented.

`CollabCliAgent` reuses `AgentWork::Runner` and its three JSON-stream parsers. Each approved turn
runs on its owner's computer, receives the shared prompt over stdin and exchanges only public model
labels and actual responses over collaboration. Requests use a temporary empty working directory,
plan/read-only settings and no RYTE app-control integration. Claude's built-in and MCP tools are
disabled; existing global CLI configuration still applies to other backends. Model IDs are validated
and argument lists are passed directly to QProcess. Codex's temporary non-repository requests use
`--skip-git-repo-check` and `--ephemeral`; there is no write/bypass permission escalation. Stopping,
closing (including Escape/reject), disabling AI or losing the session cancels the CLI process tree.
Account eligibility, quotas and billing are governed by each CLI's own authentication/provider.

Verification:

- Full application/test build succeeded on macOS ARM64 / Qt 6.11.2. The installed CLI help and linked
  official documentation were checked for supported invocation flags.
- Expanded `tst_collabdebate` starts actual mock Claude/Codex/Gemini subprocesses through the
  production adapter, exchanges preceding replies across real local collaboration sockets, checks
  requested model arguments/defaults and verifies that stopping the debate kills a running CLI.
  Existing Agent Workspace tests passed unchanged.
- A hidden real RYTE opened Connect Account and invoked a mock `claude auth login`, then executed
  the selected model through the CLI adapter. Its stdout response reached the collaboration host
  and appeared in the transcript. A new invitation cancelled by Escape sent a decline packet and
  closed the dialog. No real account login or paid provider request was performed.
- Added seven new phrases in nine translation dictionaries; updated all ten help languages,
  README, changelog and collaboration setup. Catalog checks have zero missing translations;
  87,761 translated forms have no unfinished entries or placeholder mismatches.
- The first full run passed 47/48 targets: existing `tst_native_live` timed out in LLDB. A standalone
  rerun passed in 1.64 seconds without code changes. Full rerun results are recorded below.
- Final full rerun: **48/48 passed**, zero failed, **35.11 seconds**. The same native test passed in
  1.58 seconds during the full run. No native-test expectations or production hot-swap code were
  changed. The three optional external media/legacy-Office/live-PostgreSQL subcases remain skipped
  because their external inputs/services were not configured.

## 2026-12-14 CLI invocation optimization

Optimized shared local invocation overhead without changing CLI accounts, models or permissions.
`AiCli` now caches executable discovery with bounded entries, short miss expiry, file checks and
invalidation on PATH/relative working-directory changes, installation completion and explicit
connection refresh. `AgentWork::Stream` scans only new fragments, borrowing complete lines through
QByteArrayView and failing bounded oversized events. The shared asynchronous runner coalesces
small stdout bursts over 16 ms, yields between 64 KiB normal reads and drains final output before
completion/reuse. It still starts a separate CLI process for each request; no provider request is
pre-warmed and no persistent CLI-server protocol is implied.

Added regression tests for missing-tool expiry, priority changes after refresh, deletion, changed
PATH/current directory, fragmented UTF-8 and large events, the event-size boundary, burst output,
final-byte delivery and runner reuse. Focused AI/Agent Workspace/debate targets passed. The hidden
real RYTE with mock Claude reverified Connect Account, model invocation, collaboration delivery and
Escape cancellation. No paid model call or real account change was made.

Five-run median microbenchmarks on macOS ARM64, same PATH and `clang++ -O2`: 500 missing-CLI
lookups 110.878 → 1.4652 ms; 500 installed-Claude lookups 12.8066 → 5.9173 ms; three 512 KiB events
in 32-byte fragments 197.824 → 3.4055 ms. These isolate discovery/parser overhead, not model or
end-to-end chat latency. `tests/bench_cli.cpp` and `docs/CLI-PERFORMANCE.md` preserve the workload,
measurement limits and reproduction instructions. README, changelog and all ten help languages
were updated; no new UI strings were needed and translation checks remain clean.

Final application/resource build succeeded. Full CTest: **48/48 passed**, zero failed,
**35.38 seconds**. The same three optional external sample/server subcases remained unconfigured.

## 2026-12-14 Unity project collaboration

Added **Collaborate: Unity Project…** to Tools, Lab and the command palette. The host shares its
current Unity root; guests explicitly choose an empty folder or same-version copy. This provides
portable project-file collaboration across macOS/Windows and existing C# live co-editing, not Unity
Editor scene-object replication. Assets, Packages, ProjectSettings and metadata transfer over the
existing admitted TCP/WebRTC session. Generated caches remain local. Version mismatches, unsafe or
nonportable paths, missing Assets metadata, case collisions and local package-file dependencies
are rejected. Guest publication is explicit; clean copies can automatically pull host saves.

Transfers use 32 KiB paced/acknowledged chunks, SHA-256, expected-base hashes, local private staging,
asset/metadata grouping and atomic per-file commits. Replaced/deleted files have local recovery
copies outside Assets, with rollback attempts on write errors. The group is not crash-atomic, and
external Unity applications are not forcibly locked. Non-C# publication requires a host-coordinated
reservation with renewal, release, timeout/disconnect cleanup and human-readable owner names.
A guest's own reservation also prevents an upstream save from silently advancing the baseline of
an unsaved Unity scene. C# live editing cannot replace unpublished local code, and the old text
channel is filtered so it cannot bypass asset/scene publication checks. Destination-generation
nonces prevent old traffic from applying after a local folder change.

Limits and workflow are documented in `docs/UNITY-COLLABORATION.md`: same exact Editor version,
initial sync with Unity closed, 10,000 files, 64 MiB per file, 2 GiB total, no live scene transforms,
no automatic scene merge, local recovery retention and explicit conflict controls. Added 28 source
phrases to nine dictionaries and workflows to ten help languages, README and changelog. Translation
checks have no missing messages; 88,049 translated forms have no unfinished entries/placeholders.

Verification on macOS ARM64 / Qt 6.11.2:

- Two actual local sessions exercise binary/metadata and bidirectional C# transfer, existing-copy
  startup, conflicts/explicit replacement/recovery, reservation cleanup, a reserved unsaved-scene
  scenario, version rejection, unsolicited traffic and the live-text/scene boundary. The final
  additional case checks case-only filename differences between two existing copies.
- Hidden Korean RYTE verified the real project window, project connection, file/status table,
  reservation/release and Stop Sync controls. No user project or desktop UI was used.
- Installed Unity **6000.6.8f1** batch-imported an owned minimal project successfully. The new
  protocol then mirrored **25 real Unity files** to another temporary folder with identical hashes.
  Unity batch-imported that mirrored project with exit code 0, preserving the script's original
  `.meta` GUID. No Unity Editor bridge/plugin is required for this file-based workflow.
- A complete application/resource build succeeded. An initial full CTest run passed **49/49**
  targets in **36.59 s**. A final case-only cross-copy guard was then added and is revalidated below.
- Real Windows execution and a live macOS-to-Windows pair were not available; portability checks
  and local protocol tests are not a claim of observed Windows runtime success. Scenes in the
  protocol test are byte fixtures; the actual Unity import check covers the mirrored real project.

Final follow-up: added mixed case-only path rejection across existing host/guest copies (including
folder prefixes), and a regression ensuring package metadata cannot bypass validation of the actual
package manifest. Reserved-asset protection is also checked again at commit; only the guest's local
explicit Use Host Copy action can override its own reservation. No new provider/network authority
is granted by a remote packet. Final application build and translation/whitespace checks succeeded.

**Latest full run: 47/49 targets passed, 2 failed** (`/tmp/ryte-unity-isolated-final-tests.log`).
All Unity cases and existing collaboration/CLI/media/GUI checks passed. `tst_profiler` found only
46 self samples in the native fixture (the unchanged assertion requires at least 100);
`tst_native_live` timed out in LLDB. An earlier follow-up overlapped a build and also failed those
targets; rerunning after builds finished reproduced them. A separate non-RYTE `/usr/bin/sample`
probe on an owned C fixture produced just 53 leaf samples in 1.5 seconds, and an isolated unchanged
LLDB test again timed out. These results supersede the earlier successful full-run result for the
latest state. Native implementation/test thresholds were not changed or weakened to obtain a pass.
The initial 49/49 run above remains a historical verification result, not the final reported status.
The same three optional external media/legacy-Office/live-PostgreSQL subcases were unconfigured.

## 0.29.0 release verification — 2026-12-16

- macOS ARM64, Qt 6.11.2: release application and test build succeeded.
- CTest: 49/49 passed, 35.25 seconds, including keyboard/log/agent E2E, local
  collaboration, WebRTC, native sampling and live debugger replacement.
- Terminal edition: 24 Rust tests passed. All 274 CLI translation entries are complete.
- Nine desktop language dictionaries report zero missing entries; English plurals pass.
- Native tool tests pass on both system Python and Homebrew Python. SQLite extension
  availability and result-size checks work on older Python, and DB handles close
  before temporary directory cleanup on Windows.
- macOS development signing now signs embedded helper executables before the bundle.
  Distribution deployment uses a separate copy and preserves the development build.
- Windows/Linux runtime and cross-platform engine editor pairs are not implied by
  these local checks; platform builds run through the tagged release workflow.
