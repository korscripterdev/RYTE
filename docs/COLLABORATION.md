# Pair programming

RYTE offers two transports for the same file collaboration protocol: TCP for LAN / SSH / VPN, and
WebRTC for an encrypted connection between two people. Both retain host approval, operational
transformation for concurrent edits, shared-file browsing/saving and remote cursors/selections.
They do not share terminals, audio or video. Editor/debugger view sharing is described below.

Start with the [collaboration settings guide](COLLABORATION-SETTINGS.md) to choose a project profile, connect and manage synchronization or AI debate. The sections below describe the transports and protocol limits.

## WebRTC

Requires a build with Qt WebEngine. RYTE uses Chromium's `RTCPeerConnection` and a reliable, ordered
`RTCDataChannel` (SCTP over DTLS). It does not automate a browser account or require a cloud account.
The collaboration protocol connects to loopback-only TCP endpoints internally; remote traffic goes
through the encrypted data channel. The existing LAN listener is not exposed in WebRTC hosting mode.

1. Host: open the project folder. Choose **Collaborate: Host WebRTC Pair Programming…**, enter your
   name and start hosting. In the connection window, optionally configure an ICE server, then choose
   **Create Invitation**. Wait for the token and copy it privately to your partner.
2. Guest: choose **Collaborate: Join WebRTC Pair Programming…**. Enter your name, paste the invitation,
   optionally configure ICE, and choose **Create Answer**. Copy the answer back to the host; keep the
   window open while waiting.
3. Host: paste that answer into **Partner's answer**, then choose **Connect with Answer**. Approve
   the guest's request when the confirmation appears. Closing the connection window after it says
   connected leaves the session running. Closing it before connecting cancels pairing.
4. Edit shared files as usual. **Collaborate: Open a Shared File…** opens more files for the guest.
   Guest **Save** requests a save on the host; guest copies stay on disk after leaving.
5. **Collaborate: Leave Session** — **⌘⌥⇧E** on macOS, **Ctrl+Alt+Shift+E** on Windows/Linux — (Tools or the top Lab menu) stops the session or cancels an in-progress pairing. The WebRTC window and hosting confirmation also have a **Leave Session** button. Leaving revokes shared-view control and clears peer cursors; open guest files remain copies. After a failed
   or interrupted connection, close the window and create a new invitation; there is no reconnect.

The same commands are available from the lightning-shaped Lab menu and the Tools menu.

### ICE and privacy

No public STUN, TURN or signaling service is configured automatically. On the same reachable network,
local ICE candidates can connect without one. Across NAT or firewalls you may need your own STUN
(`stun:host:3478`) or TURN (`turn:host:3478`, `turns:host:5349`) server. Enter TURN username/password
in the dedicated fields before creating an invitation/answer. Each partner configures the servers
needed by their network. TURN can relay traffic when direct routes fail; a STUN server alone cannot
guarantee connectivity. No server is hosted by RYTE. ICE credentials are kept in memory, not settings.

Exchange tokens over a trusted private channel: they contain ICE addresses, the SDP fingerprint and
session access code. SDP authenticates the endpoint whose fingerprint you exchanged; publishing a
token can expose the shared folder to someone the host subsequently admits. Review the host approval
prompt. Only share folders whose files the guest may read and edit. Tokens expire with their session;
unfinished pairing times out after five minutes. Share fresh tokens after changing ICE settings.

### Limits and verification

One WebRTC tunnel pairs one host and one guest. The host remains the source of truth. There is no
terminal sharing, automatic invite link service, persistent session recovery or multi-guest WebRTC
room. Data is framed in small chunks with send-side backpressure and bounded local receive queues;
a stalled peer can end the connection instead of growing memory indefinitely.

`tst_rtc` creates two real Chromium peers, exchanges complete ICE offers/answers without external
servers, joins an actual `CollabSession`, tests concurrent edits, Unicode, a document spanning multiple
frames, invalid invitations and disconnect. This checks local transport, not cross-network NAT/TURN
compatibility. Run `ctest --test-dir build/Darwin/release -R tst_rtc --output-on-failure` after building.

## TCP

**Collaborate: Host a Session…** listens on the selected port (default 47711) on all interfaces.
**Collaborate: Join a Session…** takes an address, port and code. This transport is plaintext;
use an SSH tunnel or VPN over an untrusted network. WebRTC is a separate, explicitly selected mode.

## Editor, debugger and 3D view sharing

The host chooses **Collaborate: Share Editor or Debugger…**, then Current Editor or Debugger.
For a 3D asset or memory viewer, make it the current editor first. The guest opens **Collaborate:
Open Shared View**. RYTE sends bounded JPEG frames at up to ten frames per second over the existing
session transport (including encrypted WebRTC). It scales frames to at most 1280×960 and drops frames
when the transport is backlogged; this is screen sharing, not zero-latency model replication.

The initial view is read-only. **Request View Control** asks the host to approve that guest. A grant
allows pointer/wheel interactions with the shared widget and the supplied debugger step/continue
buttons; arbitrary command strings and keyboard injection are not part of this protocol. Requests
require session admission and are rate limited. **Collaborate: Stop Sharing View** revokes control,
stops frames and marks the receiver stopped. Closing the target or ending the session also stops it.

Only share a view whose contents the guest may see; debugger variables and the selected editor are
included. A peer's file-editing permission does not automatically grant screen/debugger control.
Rendering of native embedded surfaces depends on their widget's capture support. No audio, terminal
or operating-system desktop control is transmitted.

## Participant AI debate

Join a collaboration session first. Open **Collaborate: AI Debate…** from Tools, Lab or the command
palette. Choose **Claude Code**, **Codex CLI** or **Gemini CLI** on your own computer. Select
**CLI default model** to use that CLI’s configured default, or enter a model ID your account can
access. Claude also offers its `sonnet`, `opus` and `haiku` aliases. No model access is invented or
silently replaced with another backend.

**Connect Account** opens the chosen official CLI in RYTE’s terminal: `claude auth login`,
`codex login`, or Gemini’s interactive account chooser. Complete any browser sign-in yourself,
then close the login window. An existing CLI login is reused. If the CLI is missing, the connection
window offers its official installation command and documentation; installation requires clicking
**Install Official CLI**. Closing the login window stops its terminal process. RYTE does not collect,
copy or transmit passwords, OAuth tokens, account cookies or CLI authentication files. You do not
enter an API key in this debate dialog. The CLI’s own authentication, model eligibility, quotas and
billing apply; an API-key-configured CLI still follows its own configuration. A website login alone
does not authenticate a CLI. Install a CLI version supporting the requested non-interactive stream
and plan/read-only mode. Login is verified by the first successful CLI request; clicking **Done**
only closes the login window. An authentication failure ends the debate and opens sign-in when the
CLI error explicitly requests login; start a new debate after connecting.

The host enters a topic and presses **Start Debate**. Each admitted partner receives an invitation,
reviews the topic and optional shared file context, chooses their own local CLI/model, then presses
**Join with My AI**. No CLI turn runs until everyone agrees. Each computer executes only its own
approved turn; the host coordinates the order and relays actual replies, not simulated personas.
Public CLI names and requested model IDs are shared; `default` means the CLI resolves its own model,
not that RYTE has verified a particular underlying model. Executable paths, environment variables,
account data and local settings are never accepted from the network or sent to other participants.

The current file is excluded by default. The host may share up to 6000 characters; invitees see that
context before approval. Topic, selected context and preceding replies go to participants and the
providers used by their CLIs. Normal RYTE chat history and other project files are not attached.
Each CLI request starts in an empty temporary working directory, reuses the Agent Workspace runner,
and reads the prompt from standard input. Claude uses plan mode with built-in/MCP tools disabled;
Codex uses its read-only sandbox; Gemini uses plan mode. RYTE grants no edit or execution-bypass
permission and adds no RYTE app-control tools. Existing user/global CLI configuration still applies,
so this is not an operating-system isolation guarantee. Peers’ text is treated as untrusted context.
The CLIs may retain their own logs/history; Codex requests use `--ephemeral`. TCP remains plaintext;
use WebRTC, SSH tunnelling or a VPN when appropriate.

**Stop**, **Decline**, closing the dialog, disabling AI, an agent error, a participant leaving or lost
transport ends the debate and stops local CLI process trees. File collaboration stays active unless
you leave the session. Approval expires after two minutes; a turn after five minutes. Raw CLI errors
stay local; other participants receive only a generic failure. Reopening **AI Debate** shows the
session’s current or last transcript. Closing an active debate cancels it rather than hiding it.

TCP supports 2–6 participants; WebRTC still pairs one host and one guest. Rounds are capped at 12
total turns, each reply at 8192 UTF-8 bytes. Overflow ends the debate rather than silently truncating.
The roster is fixed at invitation time; new arrivals wait for the next debate and receive none of
the current debate’s packets. RYTE keeps the transcript in session memory, not a persistent shared
chat archive. Older clients without this feature cannot approve an invitation.

`tst_collabdebate` connects real local host/guest sockets and actual mock CLI subprocesses using the
production runner. It checks distinct backends/models, consent, preceding replies, all three stream
formats, sender/turn validation, process cancellation, timeouts, late replies, disconnects and limits.
It does not call paid providers or change a real account’s login. CLI flags were checked against
installed help and the [Claude CLI reference](https://code.claude.com/docs/en/cli-reference),
[Codex non-interactive guide](https://developers.openai.com/codex/noninteractive), and
[Gemini plan-mode guide](https://geminicli.com/docs/cli/plan-mode/).

### CLI call overhead

CLI discovery shares a bounded cache across the workspace and debate. Successful resolutions live
for at most three seconds, missing-tool results for one second. PATH changes, relative-PATH working
directory changes and deletion invalidate cached results. Connect Account, Check Connection and
install/login completion force a fresh discovery. Each debate turn still uses its own CLI process;
RYTE does not pre-start a paid request or reuse another participant’s account/session.

The common runner coalesces small output bursts over 16 ms and processes normal output in 64 KiB
batches so the event loop can continue. Process exit drains final output before finishing the request.
Long JSON lines are parsed incrementally without rescanning the accumulated prefix. The existing
2 MiB line and 100,000-character output limits still apply. These reduce local handling overhead,
not provider inference/network latency. See [reproducible measurements](CLI-PERFORMANCE.md).

Hosting and joining now start in [Collaboration Settings](COLLABORATION-SETTINGS.md). Select General Code, Unity or Unreal Engine in Connection, then use Project Sync and AI Debate in the same window. Each AI still uses its owner’s locally authenticated CLI and requires explicit participation.
