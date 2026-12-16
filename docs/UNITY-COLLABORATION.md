# Unity collaboration across macOS and Windows

RYTE synchronizes portable Unity project files over an admitted collaboration session. Each person
opens their own local copy in Unity. This is project-file collaboration and C# co-editing, not
simultaneous manipulation of scene objects inside Unity Editor and not Unity Version Control.

## Start

1. Install the **same exact Unity Editor version** on both computers. Close Unity for the initial
   synchronization. Save or close modified RYTE tabs before accepting a replacement file.
2. Open a collaboration hosting/joining command. In **Collaboration Settings → Connection**, select
   **Unity**, Host/Join and TCP/WebRTC. The host chooses the project root; the guest chooses an
   **empty folder** or an existing copy with the same editor version. Start/connect and admit the
   partner. Use WebRTC, an SSH tunnel or VPN over untrusted networks; TCP remains plaintext.
3. The Unity layer connects automatically after the session starts/admission succeeds.
   **Collaborate: Unity Project…** reopens the settings window at **Project Sync**.
4. The host source must contain `ProjectSettings/ProjectVersion.txt`. Saved changes are advertised
   after background scans. **Connect Project** can reconnect the project folder after a sync error.
5. Guest: click **Synchronize** in **Project Sync**. Differing existing files are treated as conflicts,
   not silently overwritten. Wait for the queue/scanning to complete before opening the local copy
   in Unity Hub/Editor. **Open Local Folder** opens Finder/Explorer, not another Unity process.
6. C# scripts can use **Collaborate: Open a Shared File…** and existing live co-editing. In Unity
   mode, that text channel is restricted to `.cs` files so it cannot bypass scene/asset reservations.
   It refuses to replace locally unpublished code or attach a script before its metadata is present.
7. For scenes, prefabs, textures and other non-C# changes: select the asset row and **Reserve**,
   edit/save locally in Unity, then **Publish Selected**. **Release** makes it available to others.
   Guest edits are explicitly published; they are not uploaded automatically. Guest Synchronize
   enables automatic pulling when local files still match their common baseline.
8. On conflict, preserve your work first. **Use Host Copy** explicitly replaces the local pair;
   **Keep Local Copy** publishes against the currently advertised host hash. Non-C# publication
   still requires your reservation. A newer concurrent change can reject either choice again.
   Unsaved RYTE tabs must be saved/closed before an incoming replacement is applied.

Closing this dialog leaves synchronization running. **Stop Sync** stops the Unity layer and
releases reservations while keeping the collaboration session. **Collaborate: Leave Session**
ends both. Files remain on disk. Newly reconnected copies do not retain a persisted common baseline;
matching hashes establish a baseline, otherwise use the conflict controls explicitly.

## What is transferred

Only files under `Assets`, `Packages` and `ProjectSettings`, including `.meta` files. Root-generated
`Library`, `Temp`, `Obj`, `Logs`, `UserSettings`, build folders, IDE files and Git metadata are not
part of this protocol. Each computer regenerates its import cache. `.meta` GUIDs and binary bytes
are preserved. Metadata is installed before new assets; asset removal precedes metadata removal.
Folder metadata with `folderAsset: yes` preserves empty folders. Native plugin compatibility remains
controlled by Unity's platform import settings; copying a Windows DLL does not make it run on macOS.

Paths use `/` and must be NFC Unicode, portable to Windows, at most 220 characters relative to the
project. Traversal, symbolic links, invalid/reserved Windows names, trailing dots/spaces, hidden path
components and case-colliding file/folder spellings are refused. Absolute local roots never identify
remote targets. Local `file:` package dependencies are rejected: embed packages under `Packages`
or use a registry/repository dependency that both machines can resolve. Use project version control
for durable history and broader workflows; this is not a replacement for Git/UVCS or a backup plan.

Limits: **10,000 files, 64 MiB per file, 2 GiB total scanned project content**, and two files per
asset/metadata transaction. Larger projects/assets need a separate version-control/LFS workflow.
Background scans reuse unchanged size/mtime hashes; explicit synchronization refreshes hashes.
Every incoming transaction validates current disk hashes again. Save temporary imports and metadata
in Unity before connecting; missing `.meta` files reject the manifest rather than generating new GUIDs.

## Conflicts, reservations and recovery

The host coordinates reservations with a two-minute lease, renewed by a connected participant.
Release, Stop Sync, disconnection and expiry clear them. The UI shows participant names. Reservations
enforce publication through this sync protocol; they do **not** make Unity Inspector read-only or
prevent another application from modifying files. Host disk changes outside RYTE can still conflict.
No automatic scene YAML merge, transform/object replication, undo replication or play-mode/network
multiplayer synchronization is implemented.

Data is transferred in 32 KiB acknowledged chunks, paced to keep the session responsive. Files stage
outside the project, with SHA-256 and expected-size checks. Asset and metadata bases are checked as
one group before replacement. `QSaveFile` commits individual files atomically; **a two-file group is
not a crash-atomic filesystem transaction**. A failed write attempts rollback. Replaced/deleted files
remain under `.ryte-unity/recovery/<transaction>/<relative path>`; its private `.gitignore` keeps
recovery contents out of ordinary Git adds. Recovery copies are not automatically purged. After an
interrupted commit, close Unity, inspect the reported recovery folder and restore both the asset and
its metadata together. Concurrent edits by an external application during filesystem commit remain
an optimistic-concurrency limitation; reservations and stopping edits before applying avoid that race.

Only admitted connections can access the Unity protocol. Project selection and Synchronize are
local opt-ins; unsolicited transfers cannot choose a destination. Per-configuration nonces reject
old transfers after a destination change. Source/target paths, hashes, group members, offsets,
chunk encoding, reservation ownership and transfer deadlines are checked. The Unity layer never
executes a remote command or launches Unity automatically. As with opening any shared Unity project,
review/trust its scripts before opening it in Unity.

## Verification

`tst_unitycollab` connects two actual local sessions, testing portable paths, generated-folder
exclusion, C#/binary/metadata transfer, bidirectional saves, explicit conflict resolution, recovery,
reservation/disconnect cleanup, version mismatches, unsolicited writes and the text-channel boundary.
The test executable also offers `--mirror SOURCE DESTINATION` for an owned-project integration check.
macOS Unity 6000.6.8f1 batch import is checked separately; actual Windows runtime validation is not
implied by local macOS tests. See [development verification history](archive/IMPLEMENTATION-PROGRESS.md) for the latest results.

The directory and metadata rules follow Unity's [project directory documentation](https://docs.unity.com/en-us/engine/6000.7/manual/get-started/project-configuration/default-directories)
and [project organization guide](https://unity.com/how-to/organizing-your-project).
