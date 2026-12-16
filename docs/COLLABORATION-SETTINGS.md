# Collaboration settings

**Collaborate: Host a Session…**, **Join a Session…**, and their WebRTC variants open the same
settings window. It has Connection, Project Sync and AI Debate tabs. Reopening a command while
connected returns to the running session; it does not replace it.

1. Select **General Code**, **Unity**, **Unreal Engine** or **Godot**. Choose Host/Join, TCP/WebRTC and your name.
   A host chooses the project folder to share. Engine guests choose an empty destination or a
   compatible existing project. A general-code guest uses the existing local collaboration cache.
2. TCP guests enter the host address (optionally `host:port` or `[IPv6]:port`) and code. Hosts can
   copy the invitation. WebRTC opens token/ICE controls within the Connection tab; exchange tokens
   privately, connect, and wait for the host to approve the guest. TCP is plaintext.
3. The selected engine profile connects after hosting/admission. Guests explicitly click
   **Synchronize** in Project Sync to download. A connection error stays visible so the folder can
   be corrected. Engine choice is fixed while connected; leave to change it. Both peers must choose
   the same engine profile. General Code does not enable project-file synchronization.
4. In **AI Debate**, each participant selects their own Claude Code, Codex or Gemini CLI and model.
   **Connect Account** invokes that CLI's sign-in flow. The host enters the topic and starts the
   invitation; every participant must explicitly **Join with My AI** before their CLI runs. The
   transcript uses actual CLI responses. Credentials are never sent to the partner. AI must be
   enabled in Settings. See [collaboration](COLLABORATION.md) for consent and cancellation details.
5. **Leave Session** or the existing leave-session shortcut stops collaboration and synchronization.
   Closing the settings window keeps an established collaboration session alive, but cancels local
   AI participation. Closing during incomplete WebRTC pairing cancels that pairing. Reopen a
   collaboration command to manage the session again.

## Unity

The existing [Unity protocol](UNITY-COLLABORATION.md) shares Assets/Packages/ProjectSettings, preserves
`.meta` GUIDs, checks exact editor versions, and supports C# live co-editing. Scenes and other assets
use file reservations and explicit guest publication.

## Unreal Engine

The Unreal profile shares exactly one root `.uproject` plus **Config, Content, Source, Plugins,
Build and Shaders**. **Binaries, Intermediate, Saved and DerivedDataCache**, including nested plugin
copies, remain local. Source plugins must be rebuilt separately on each OS; binary-only plugins
require separately obtained compatible builds. Engine installs, platform SDKs and native compiler
chains are not transferred. Mac/Windows path safety uses the same portable-name checks as Unity.

The `.uproject` **EngineAssociation** must be nonempty and equal. This is an association check, not
a hash of engine binaries or a guarantee that custom builds are identical. Use equivalent engine
builds and plugin versions. External dependencies and machine-specific paths in configuration must
be made portable by the project owner. Close Unreal for initial synchronization.

Maps (`.umap`) and assets (`.uasset`) are grouped with `.uexp`, `.ubulk` and `.uptnl` sidecars (at most
four files per group). The tree shows the common stem as a single reservable item. Sidecars are
installed before the main file; removal installs the reverse order. Publication still requires a
reservation. Source/header/build/shader text under Source, Plugins and Shaders can use the existing
live code channel. The protocol does not replicate Blueprint graph operations, level actors,
play mode, editor UI or Unreal Multi-User Editing sessions.

Transfers retain hash checks, staged writes, conflict choices and file recovery; Unreal recovery is
`.ryte-unreal/recovery`. Limits remain 10,000 files, 64 MiB/file and 2 GiB/project. Multiple file writes
are not one crash-atomic filesystem operation. Use version control for durable history and large
projects. This is project-file synchronization, not an embedded Unity/Unreal editor.

Validation includes real local socket transfers of an Unreal fixture with a map and sidecars,
bidirectional reserved publication, generated-folder exclusion and engine-profile mismatch rejection.
An actual Mac/Windows Unreal Editor pair has not been exercised in this environment.

Directory choices follow Epic's [directory structure](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-directory-structure)
and [plugin layout](https://dev.epicgames.com/documentation/en-us/unreal-engine/plugins-in-unreal-engine).

## Godot

Use the same Godot version on both computers. The Godot profile shares `project.godot`,
scenes, scripts and resources, including `.import` sidecars; the generated `.godot` cache
stays local. The compatibility check compares the project file’s `config_version`; it does not
verify the installed Godot executable version. Scenes use file reservations. This transfers project files; it does not
replicate live scene-object operations in the Godot editor.
