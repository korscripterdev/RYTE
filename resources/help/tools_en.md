# Developer Tools Guide

Start all nine tools from one place. Choose a tool in the contents or search help. **Click a command link to open its tool.** Check prerequisites before running code or connecting to a service. Shortcuts below use the labels shown in each tool.

| Task | Tool | Start here |
|---|---|---|
| Experiment with Python cells | Jupyter notebooks | Open an `.ipynb` file |
| Find slow functions | Profiler | `Profile Current Python File` |
| Find lines missed by tests | Code coverage | [Run Python Tests (pytest)](ryte-command:Coverage%3A%20Run%20Python%20Tests%20%28pytest%29) |
| Query and edit database rows | Database client | [Open Database Client](ryte-command:Database%3A%20Open%20Database%20Client) |
| Manage containers and images | Docker | [Open Containers and Images](ryte-command:Docker%3A%20Open%20Containers%20and%20Images) |
| Edit and sync server files | SSH remote folders | [Open Remote Folder over SSH](ryte-command:Remote%3A%20Open%20Remote%20Folder%20over%20SSH%E2%80%A6) |
| Edit with another person | Collaboration | [Host a Session](ryte-command:Collaborate%3A%20Host%20a%20Session%E2%80%A6) |
| Step through machine instructions | Reversing emulator | [Open for Reversing](ryte-command:Reverse%3A%20Open%20for%20Reversing%E2%80%A6) |
| Inspect saved network traffic | Packet analyzer | Open a `.pcap` or `.pcapng` file |

## Jupyter notebooks

**Requires:** Python. [Select Interpreter](ryte-command:Python%3A%20Select%20Interpreter) to choose the environment. Jupyter itself is not required; packages such as pandas and matplotlib must be installed in that environment if your code uses them.

1. [Open](ryte-command:Open%20File%E2%80%A6) an `.ipynb` file. Add cells with `Code` or `Markdown`.
2. Write code and press `Shift+Enter` to run and move forward. `Ctrl+Enter` runs the current cell; `Alt+Enter` runs and inserts a cell.
3. Read tables, figures and errors below the cell. Save the file to keep both code and outputs.

`Run All` runs from the top, `Interrupt` stops execution, and `Restart` clears all variables. Only Python notebooks can run; other notebook languages can be edited and saved.

## Profiler

**Requires:** A Python file and interpreter, or an executable. Native profiling uses macOS `sample` or Linux `perf`.

1. Open a `.py` file and `Profile Current Python File`, or use [Profile Program](ryte-command:Profile%20Program%E2%80%A6) to choose an executable and its arguments.
2. Let the program finish or select `Stop` to end recording.
3. In `Flame Graph`, inspect wide frames. Click to zoom; double-click to open source.
4. In `Functions`, compare `Self` (the function itself) and `Total` (including child calls). Read program output in `Output`.

Results come from stack sampling. Very short programs may finish before samples are collected. Debug information helps native samples resolve to source locations.

## Code coverage

**Requires:** A Python environment; pytest in that environment to run tests.

1. Open the project folder and [Run Python Tests (pytest)](ryte-command:Coverage%3A%20Run%20Python%20Tests%20%28pytest%29), or `Run Current Python File` for one file.
2. Read percentages and line counts in `Files`; inspect errors in `Output`.
3. Enable `Show in editors`: covered lines have green backgrounds and missed lines red backgrounds. Double-click a file to open its source.

For other languages, [Load Report](ryte-command:Coverage%3A%20Load%20Report%E2%80%A6) accepts **LCOV, Cobertura XML and Go coverage profiles**. Export llvm-cov or gcov results to a supported format first. Source paths must match the local project to display line colors.

## Database client

**Requires:** PostgreSQL or MySQL/MariaDB connection details and the local `psql` or `mysql` command.

1. [Open Database Client](ryte-command:Database%3A%20Open%20Database%20Client) and select `New Connection…`.
2. Enter type, host, port, user, password and database. Passwords are stored in the OS credential store (Keychain on macOS).
3. Double-click a table in the schema tree to view rows. Use `Run` or the displayed `Ctrl+Enter` shortcut to execute selected SQL or the statement at the cursor.
4. For a table with a primary key, double-click cells to edit, then select `Save Changes`. `Revert` discards edits; `Export CSV…` exports results.

Editing is supported for primary-key tables opened from the schema tree. Arbitrary SQL results are read-only. Opening a table queries its first 1,000 rows.

## Docker management

**Requires:** Docker CLI and a running Docker engine. Compose actions require a Compose file in the open project folder.

1. [Open Containers and Images](ryte-command:Docker%3A%20Open%20Containers%20and%20Images).
2. Select a container in `Containers`, then use `Start`, `Stop` or `Restart`.
3. Select `Logs` for live terminal output or `Shell` for a terminal inside the container.
4. Inspect images in `Images`. Use `Compose Up` / `Compose Down` for project services and `Refresh` to reload lists.

`Remove` deletes selected containers or images. Deleting a container loses its data outside volumes.

## SSH remote folders

**Requires:** An SSH host and `rsync` on both computers. If password authentication needs interaction, sign in through the host manager's terminal first, or set up an SSH key.

1. Register a host in [SSH, SFTP and FTP Hosts](ryte-command:Remote%3A%20SSH%2C%20SFTP%20and%20FTP%20Hosts%E2%80%A6).
2. [Open Remote Folder over SSH](ryte-command:Remote%3A%20Open%20Remote%20Folder%20over%20SSH%E2%80%A6) and select the host and path.
3. Edit the local copy. Changes sync in both directions automatically; [Sync Remote Folder Now](ryte-command:Remote%3A%20Sync%20Remote%20Folder%20Now) forces a sync.
4. Build, run and use Git on the server through [Open Terminal in Remote Folder](ryte-command:Remote%3A%20Open%20Terminal%20in%20Remote%20Folder).

This is **local editing with rsync synchronization**. Language servers and all execution do not move to the server. `.git`, `node_modules` and virtual environments stay on the server. Native Windows remote folders are unsupported; use WSL or the host manager's file browser.

## Real-time collaboration

**Requires:** A reachable network and RYTE on each computer. The host opens the project folder to share.

1. [Host a Session](ryte-command:Collaborate%3A%20Host%20a%20Session%E2%80%A6) and choose `Start Hosting`.
2. Use `Copy Invitation` to share the address, port and session code.
3. The other person selects [Join a Session](ryte-command:Collaborate%3A%20Join%20a%20Session%E2%80%A6) and enters those details. The host approves entry.
4. [Open a Shared File](ryte-command:Collaborate%3A%20Open%20a%20Shared%20File%E2%80%A6) to co-edit with visible peer cursors. Guest save requests update the host's file.
5. Select [Leave Session](ryte-command:Collaborate%3A%20Leave%20Session) when finished.

Joining currently uses an address and code; terminal sharing is not supported. Guests can open and edit files in the shared folder. Connections are unencrypted: use an SSH tunnel or VPN over the internet.

## Reversing emulator

**Requires:** An x86-64 or ARM64 binary. Stop any active debugging session first.

1. [Open for Reversing](ryte-command:Reverse%3A%20Open%20for%20Reversing%E2%80%A6) and select a binary.
2. Put the cursor on the function's starting instruction and select `Emulate from Here`.
3. Double-click registers to set arguments. ARM64 uses `x0, x1, x2…`; for x86-64 follow the argument registers listed in the panel.
4. Use `F7` to step, `F8` to step over, `F9` to continue to a breakpoint or return, and `Ctrl+F2` to stop. Inspect registers, stack and execution output.

This is a limited CPU emulator that does not launch the process. System calls and libraries do not run; imported calls are skipped and return 0. Unsupported instructions and invalid memory accesses stop emulation.

## Packet analyzer

**Requires:** A saved `.pcap` or `.pcapng` capture.

1. [Open](ryte-command:Open%20File%E2%80%A6) the capture file.
2. Select a packet and expand its protocol tree. Selecting a field highlights its bytes.
3. Filter with `dns`, `tcp.port==443`, `ip.addr==10.0.0.1` or `!arp`. Combine conditions with spaces.
4. Select a TCP packet and choose `Follow TCP Stream` to inspect its conversation. `Show Only This Stream` narrows the packet list.

Supported protocols include Ethernet, IP, TCP, UDP, DNS and HTTP. This tool reads saved captures; it does not capture live traffic or decrypt HTTPS payloads. Its filter supports a subset of Wireshark syntax. Files over 1 GB are rejected.
