# Panel notes

Facts about the panel app that were checked on a real system, with how.

## Is a microphone in use? (verified 2026-11-14, PipeWire 1.6.10 and WirePlumber 0.5.18 in the Fedora 44 build VM, ledger N-205)

The panel holds back its desktop notice for a waiting approval while a microphone is in use (a call is not interrupted).
"In use" is read from PipeWire with `pw-dump` (package `pipewire-utils`, required by the `nisse-panel` RPM).

Private PipeWire plus WirePlumber, a null source named `fakemic` (a virtual microphone) and a null sink `fakespk`, and
`pw-record` as the recording app. Node objects from `pw-dump`:

| Case | The capture node | Result |
|---|---|---|
| nothing recording | none | no `Stream/Input/Audio` node |
| `pw-record --target fakemic` | `media.class` `Stream/Input/Audio`, state `running` | in use |
| `pw-record --target fakespk -P stream.capture.sink=true` (records what the speakers play) | same class, state `running`, props `stream.capture.sink` true | not a microphone |
| a recorder frozen with SIGSTOP | seen once as `suspended`, once as `running` | unreliable; not used as a case |

Rule in `panel/src/MicWatcher.cpp`: a node of type `PipeWire:Interface:Node`, state `running`, `media.class`
`Stream/Input/Audio` and `stream.capture.sink` not true (boolean or the text `true`). Anything unreadable (pw-dump
missing, an error, bad JSON, over 2 seconds) counts as "not in use", so a notice is never lost to a failed check.
Real captures are the test fixtures in `panel/tests/fixtures/pwdump_*.json` (Node objects only).

Not verified: a real microphone with a real call app (Teams, Zoom, a browser) on hardware; a camera-only call; apps
that keep a capture stream `running` while muted (they would count as in use).

## Notification policy

- Panel window in the foreground: no notice (the Approvals tab already shows it).
- Panel in the background, microphone free: one notice, "nisse needs you", with the summary. Clicking it opens the
  panel on the Approvals tab.
- Microphone in use: the notice is held back; a timer looks again every 10 seconds. When the microphone is free and
  the panel is still in the background, one notice covers everything held ("3 approvals are waiting", or the summary
  when there is one). If the panel was opened meanwhile, or the approval was decided, nothing is sent.
- The notice goes out through `org.freedesktop.Notifications` (Plasma's notification service). The end-to-end test
  watches the bus for the `Notify` call; what Plasma then draws on screen is not checked until GATE 2.

## Tabs (N-206)

- The daemon owns the session list (`ListSessions`, `RenameSession`, `CloseSession`, signal `SessionsChanged`); the
  panel never makes up an id, an order or a name, so a second client sees the same tabs. Order is creation order.
- A tab with no name shows its creation date and time (for example "Nov 14, 14:32"); renaming (double-click) stores a
  name in the daemon, and an empty name goes back to the date and time. Names are at most 60 characters.
- Only the selected tab shows its transcript. A background tab shows its title and one status dot: red needs you (an
  approval is waiting on that session), amber working, green finished while you were elsewhere. Its text is kept and
  appears when the tab is selected.
- Closing a tab stops its running turn (one done signal), drops its queued messages, denies the approvals still waiting
  on it (decided by `daemon`, so a late answer is refused) and forgets the session.
- After a panel restart the tabs come back from the daemon with their names, but earlier messages are not shown (the
  tab says so). That needs the event replay of N-220.
- The panel's `needsYouCount` (approvals waiting) and `unreadCount` are what the taskbar badges (N-207) will show.

## Taskbar badge (N-207, verified 2026-11-14 in a live Plasma 6.6.4 session from the gate-1 image)

Decision (Bert): native badge only.

- Plasma's task manager listens for the Unity launcher-entry update (`com.canonical.Unity.LauncherEntry`, signal
  `Update(s app_uri, a{sv} props)`, properties `count`, `count-visible`, `urgent`) and draws a count badge on the matching
  pinned or running launcher. Seen with Konsole and with the panel launcher (`docs/look-spike/n207-native-badge.jpg`,
  `docs/look-spike/n207-real-badge.jpg`). The badge is a small dark circle with an Ember ring and the number at the icon's
  top-right; with `urgent` the whole task button takes an amber highlight. One style only: Plasma does not let an app pick a
  red or a green badge.
- Tried and rejected: painting the count into the window icon. For an app that matches a pinned launcher the task
  button keeps the launcher's icon and ignores the window icon; only an unpinned app shows it
  (`docs/look-spike/n207-painted-icon.jpg`).
- So the badge shows the number of approvals waiting (`DaemonClient::pendingCount`), urgent while any wait, and goes away at
  zero or when the panel exits (`panel/src/LauncherBadge.cpp`). Unread completions are shown only inside the panel's tabs
  (green dot, `SessionTabs.qml`).
- Checked: the message is built as above (`tst_badge`); only changes are sent; the end-to-end test watches the bus for the
  badge going 1 then 0 while an approval is requested and decided; a live Plasma showed the real `LauncherBadge` code's
  "3" on the pinned panel launcher and the badge gone after the app exited (`tools/vm/badge_spike.py --real`,
  `tools/vm/badge_probe.cpp`). Not verified: the font of the digit (it is the system font, which the nisse look sets to
  Nunito); a badge from the full panel app in a session with the daemon (GATE 2).

## After a reboot: three levels (N-208)

Decision (Bert): three levels, default "keep in library".

- Each session has a `keep` level: `always` (comes back as an open tab), `library` (the default: comes back in the
  library, not as a tab, to be reopened from the Library button) and `drop` (forgotten). It is picked under Chat Options, the three dots
  at the end of the tab bar (Keep in the Library, Keep Open, Delete; N-901r); the daemon stores it, so every client sees the same choice.
- "After a reboot" means a daemon start (the daemon starts with the user session): `Daemon::with_state_file` applies the
  levels once, saves the result, and audits `sessions-at-boot` (kept open, moved to the library, dropped). A closed tab is
  still removed for good (Close, or Delete in the library).
- A library session is still known to the daemon: opening it, or sending it a message from any client, makes it a tab
  again. Its Claude Code conversation files are never touched (only the daemon's list forgets a dropped session), and
  its earlier messages are not shown until N-220 adds event replay.

## Remote access switch (N-209)

- One per-machine switch (panel tab "Remote", default off). On, the daemon runs `claude remote-control` (name
  `nisse-<host>`, in the home folder, the machine's settings file when installed, the permission mode of the authority
  switch read at each start: autonomous `bypassPermissions`, supervised `default`), restarts it with a wait of 5 seconds
  growing to 5 minutes when it dies, and stops it and everything it started when the switch goes off or the daemon exits.
  The switch stays on across a daemon restart (`remote.json` beside `sessions.json`).
- nisse records the one-time conditions: the home folder is marked trusted in `~/.claude.json` (only that key changes; a
  file that is not valid JSON is left alone and the server is not started) and the consent question is answered `y`.
- The sessions the server starts belong to Claude's own server: not tabs, and their approvals are not in the nisse
  approvals list. In supervised mode the phone asks. The panel says so next to the switch.
- Deviation from the ledger wording: the server is a child supervised by the daemon (itself a user service), not a second
  systemd unit; one less moving part, and it dies with the daemon.
- Not verified: a message from the phone or claude.ai into the server, and the guardrail hook on its sessions. In
  autonomous mode a phone session therefore has `bypassPermissions` and no confirmed guardrail: this is the first thing
  to check at GATE 2 with the phone.

## A session on its own backend (N-211)

- Each session can be pointed at one of the configured backends (`docs/backends-config.md`) under Chat Options
  ("The Usual One (Claude)" or an AI's name with where it is; N-901r). The daemon
  stores the choice with the session (`SetSessionBackend`, `ListBackends`), so it survives a restart and every client
  sees it. Its next turn goes there: the daemon gives the CLI that backend's environment for that turn.
- With no choice, a session uses the default for chat: the `chat` route, or `main` when there is none.
- A session pointed at a backend that has left the configuration is never sent anywhere else: the turn fails with a plain
  message ("not in the configuration any more; pick another backend"), because choosing a local backend usually means
  keeping the work off the cloud. A note above the chat says the same.
- A conversation that already started continues on the new backend (the CLI resumes it from its own file); a smaller local
  model may cope less well with a long one.
- What happens when a remote backend is away is N-212 and N-213, not here.

## Usage in the status bar (N-214)

- The top row reads "Claude acts by itself, 54% of the week used" (N-901r): which AI answers, how free it is, and the fuller of
  the account's two windows (five hours, seven days) from the daemon's `GetUsage` JSON. Amber from 80%, red from 95%. A window
  whose reset time has passed since it was read is left out (the number would be stale); nothing known, nothing said. Settings,
  Your AI, shows the whole of it.
- Hover for the detail: each window with its reset in words ("resets in 2 h 1 min"), how old the reading is when it is
  over half an hour old, and the tokens used today per backend ("here: 12.3k, max: 41.6k"; cached tokens included), so a
  local backend's use is counted too. Clicking the bar reads the limits again.
- The numbers come from Claude Code itself (see `docs/claude-cli-notes.md`): the `rate_limit_event` of each turn and the
  `/usage` report (`RefreshUsage`, no model call). The daemon keeps them in `usage.json` beside the sessions file, and the
  token counts for 30 days. They are only as new as the last turn or refresh; a Max account used from another computer
  moves the real numbers in between.
- Not shown: the per-model weekly limits (the daemon keeps them under `others`), and any cost (the CLI's cost is a list-price
  estimate, and a subscription is not billed per token).

## Kill switch (N-215)

- "Stop All AI" is at the right end of the top row of every page, drawn by the panel in Ember (the desktop's button style ignores a
  color asked for, so until N-901r it was gray). Clicking it, or any paired device calling `EngageKillSwitch(by,
  reason)` on D-Bus, stops everything at once: every running turn and everything it started (the whole process tree), queued
  messages, approvals waiting for an answer (denied, by the device that stopped it), and the remote access server.
  New sends are refused with a line saying who stopped it and why, and nothing new can start until `ReleaseKillSwitch`.
  Nothing is rolled back: what the AI already did stays done.
- While it is on, the bar shows a red banner ("AI activity is paused: stopped by phone (reason). Nothing was rolled back.")
  with a Resume button. Resume brings the remote access server back if its switch is on; it does not restart what was
  stopped.
- The state survives a daemon restart (`killswitch.json`), so a reboot does not quietly turn the AI back on. A file that
  cannot be read starts the switch ON (fail closed) and one click turns it off.
- It is a plain daemon method with a device name and no panel-only state (the pairing in N-221 will decide who may call it).
- Root actions (the privileged helper, N-602) do not exist yet; when they do they must stop and clean up under this switch
  too (a ledger note on N-602 says so).

## Settings tab (N-216)

- It opens on eight groups, each with what is chosen in it (N-901r): Your AI (the AIs, which does which work, usage), What It May
  Do, Undo System Changes, Devices and Sync, Passwords and Keys, This Computer, Automatic Jobs, Move or Rebuild. A row opens its
  group, Back or a second press of the Settings button returns. The daemon and the file say backend; the panel says AI
  (`panel/qml/Words.js` holds every such word).
- It edits a copy and sends it back; Save is in reach in the groups it belongs to and wherever something is not saved yet, off until something changed, Revert goes back to what the daemon has, and a refusal
  from the daemon (for example a main backend that does not exist) shows in words and keeps the edits.
- A settings file that cannot be used is said at the top of every group (the reason, and that saving replaces it and keeps the old
  one as .bak). A missing one is normal on a new computer and is only mentioned beside the file's place, at the end of Your AI.
- Plain words about terminal sessions: Claude Code sessions started in a terminal are recorded in the local audit log (marked
  terminal) and snapshotted before each message (N-306b) but never limited, and deleting `/etc/claude-code/managed-settings.json`
  (which holds only nisse's audit and snapshot hooks) stops both. Checked against the RPM test (N-226, N-306b).

## Answering the AI (N-205, N-901p, N-901r)

- A request is asked and answered in the chat it belongs to (`AnswerCard.qml`): what the AI wants by the guard's category, the
  command or file, the reason, whether it can be taken back where that is known, Allow, Don't Allow, and Details with room for a
  word to the AI. The Approvals page shows the same cards for every chat, and what was answered before.
- After an answer in the chat the next request takes no press for 0.6 seconds, so a double click cannot allow two things.
- What a card says about undoing comes from the category alone. Where nisse does not know, it says nothing.

## Audit view (N-217)

- The Audit tab searches everything the AI said and did on this computer: text (what was said or run, any case; never the
  names of fields), source (daemon sessions or terminal sessions, N-223 and N-226), session, tool, kind and time range, newest
  first, 100 at a time with Newer and Older, and a count ("Showing 101-200 of 4,321"). Clicking a record shows its full
  detail. Export writes every match (up to 50,000) as JSON lines to a file in the Documents folder and says where.
- The daemon does the searching (`SearchAudit`, `ExportAudit` on D-Bus; the code is `nisse_audit::search` and `export_jsonl`),
  so any client asks the same way. Records keep the log's own format (`ts`, `session`, `actor`, `kind`, `source`, `detail`):
  that is the audit record type N-220 will move into the shared protocol crate; the export is already in it.
- A record with no source counts as the daemon's. A line in the log that is not a record is skipped, not fatal.
- Speed: a 10,000-record fixture is searched in well under the stated bound of 1.5 seconds in a debug build (the whole test,
  fixture included, runs in about 0.4 s; 0.1 s in a release build). The log is read once per search, so a log of millions of
  records would be slower: a rotation or an index is not part of this task.

## Offline and daemon-down states (N-218)

- The panel never freezes on a missing daemon. It watches the daemon's name on the session bus: before it has ever seen the
  daemon it says "Waiting for connection to the nisse daemon." (and keeps asking, which also lets D-Bus start the daemon); if
  the daemon was there and went away it says "The nisse daemon is restarting. This usually takes a few seconds." While it is
  away every call answers at once with a plain error instead of waiting, and every call has a 5 second limit as a safety net.
  When the daemon is back the banner goes by itself and the views (chat tabs, approvals, settings, audit, remote access) read
  their data again.
- Claude Code itself: the first-boot fetch (`nisse-fetch-claude`) writes its state to `claude-fetch.status`; the daemon reports
  it (`GetSetupStatus`: installed, waiting-for-network, failed, not-started, unknown) and the panel shows "Claude Code is not
  installed yet: waiting for a network connection. nisse tries again every 2 minutes." (or the failed line) until it is
  installed, looking again every 30 seconds. Nothing shows for "not-started", which is also what a live session reports (the
  fetch skips live media).
- The first-boot fetch already keeps retrying (verified by `tests/shell/test_fetch_claude.sh`: `Restart=on-failure`, exit 75
  forces a retry, `RestartSec=120`, `StartLimitIntervalSec=0` so it never gives up); nothing needed changing there.
- What this does not cover: the network dropping in the middle of a turn (the CLI's own error is shown in the chat as before),
  and a Max account that cannot be reached for reasons the CLI does not name.

## Earlier messages, catching up, and a cut-off reply (N-220)

- A tab that comes back after a panel restart now shows what the daemon kept of that conversation (the person's messages, the
  replies as whole bubbles, errors), replacing the old "earlier messages are not shown yet" note. A session made before the
  log existed says "Earlier messages are not available."; one whose oldest events were dropped says "Older messages are no
  longer kept." before what is left.
- The panel follows each session through its numbered events (`SessionEvent`), so every event reaches it exactly once, and the
  older per-kind signals are ignored for those sessions. A message another client sent into a session shows up as a message
  bubble in its tab; the panel's own sends are not shown twice.
- After the daemon was away and is back, every tab asks for the events it missed (each once, in order) and adds them. A reply
  that was running when the daemon restarted was cut off (its process died with the daemon): the tab stops waiting for it and
  says so, instead of staying locked.
- The contract itself is in `docs/daemon-protocol.md`.

## Paired devices (N-221)

- The Settings tab has a Paired devices section: type a name, optionally tick "Approving Only", press Pair a device, and a
  one-time code appears in groups of four ("1234 5678") with how long it has left (5 minutes). Enter it on the device; the
  code works once and five wrong tries cancel it. When the device completes the pairing the code goes away and the device
  appears in the list with its access in words (full access or approving only), when it was paired and last used; Revoke
  stops it at once.
- Decision (Bert, 2026-11-14): a new device gets Full by default (everything the desktop panel can do except pairing and
  revoking devices, which stay on this computer); "Approving Only" is the limited alternative chosen at pairing time. A lost
  phone with Full access could change the settings, including the authority switch: revoke it here, and know that the
  daemon only checks that a call comes from a paired key, not what it asks for.
- The daemon side and the signed-call rules are in `docs/daemon-protocol.md`. No network listener exists yet (N-D08).

## Undo System Changes (N-311)

- The Settings tab has a System history section (decided with Bert, 2026-11-21: a section in Settings, not a tab of its own, and
  rows labeled with the chat's title and the time). It lists the changes nisse made to the system, newest first and grouped by
  day (Today, Yesterday, then the date): each AI turn (the chat's title, or "Untitled Chat", and "AI Turn"), each Update ("System
  Update") and each package change ("Package Change"). A turn that only read things has no row (its snapshot was removed at
  once) and a turn still running has none yet.
- Each row has an Undo button. It is disabled, with the reason in words, while a chat is working (the restart would cut it off)
  and for a change whose snapshot cannot boot any more (its kernel has left /boot).
- Undo asks first, in place of the list: "Go back to before ..."; it says that every change made after that point is undone too
  (and lists up to six of them, then "and N more"), that the files in the home folder and the data are not covered, and that the
  computer restarts right away, so save your work first. The buttons are Cancel and Undo and restart (Bert: restart at once, no
  second question, because the swap leaves the running system without its snapshot list until the restart).
- The list is read when the page is shown, when the daemon comes back and when a turn ends while the page is showing; a daemon
  that is away, or a tool that fails, shows its words instead of an empty list.
- The daemon does the work (`ListUndo`, `Undo` in `docs/daemon-protocol.md`; `nisse-rollback` underneath, `docs/safe-apply.md`).
  The AI cannot run `nisse-rollback` itself: the guardrail holds it for approval, and a paired phone cannot call either method.
- Tests: `panel/tests/tst_undo.qml` (the view against a stand-in daemon, mutation-checked), `services/crates/nisse-daemon/tests/undo.rs`,
  `tests/e2e/test_undo.sh` (a real package install undone on a real installed disk). The look in the real sidebar is a GATE 3 hand check.
- **What has been undone (N-311a).** Found in the hand test of 2026-12-04: after an undo the list looked exactly as before, because
  the snapshots stay. Decided with Bert: an undone change stays in the list, dimmed, marked "Undone" where its Undo button was, and
  every undo has a row of its own at the time it was made: "Undo" (or "Automatic Undo" when nisse undid a failed update itself) and
  how many changes it undid ("2 Changes Undone", "1 Change Undone"). How it is known: `nisse-rollback run` keeps a history of its
  rollbacks (`/var/lib/nisse/update/rollbacks`, one line each: when, the snapshot it went back to, the newest snapshot there was, and
  why; the last 20), carried into the restored system like the state record, because the state record holds only the last rollback;
  `nisse-rollback list` prints it after the rows (`undo;AT;SNAPSHOT;UPTO;REASON`). The daemon marks a change undone when its before
  snapshot is from SNAPSHOT to UPTO and it was made before the undo (the time guards against a number snapper gives out again after a
  cleanup); a change two undos covered counts for the first. `ListUndo` gives the change `undone_at` and lists each undo as a line of
  its own (`kind` `undo`, `at`, `to`, `count`, `automatic`); `Undo` refuses a change that was undone already, and the confirmation's
  "This also undoes N later changes" counts only the ones not undone yet.
