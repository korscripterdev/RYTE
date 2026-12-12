# Advanced tools implementation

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
