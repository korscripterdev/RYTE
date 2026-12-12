# Pair programming

RYTE offers two transports for the same file collaboration protocol: TCP for LAN / SSH / VPN, and
WebRTC for an encrypted connection between two people. Both retain host approval, operational
transformation for concurrent edits, shared-file browsing/saving and remote cursors/selections.
They do not share terminals, audio or video. Editor/debugger view sharing is described below.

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
