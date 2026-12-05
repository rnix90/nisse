# nisse-screen: eyes and hands for an agent - design

Date: 2026-12-04. Status: approved by Bert 2026-12-04 (the revision with passwords and the eye choice).
Plan: `../plans/2026-12-04-nisse-screen.md`.
Amends `2026-10-28-nisse-os-design.md` sections 6.6 and 9 (screen capture and input no longer go through KDE portals).

## 1. Intent

An agent can see a nisse screen and use its mouse and keyboard. Two uses: (1) builds can be tested without a person at
the machine, and (2) the AI inside nisse can operate any application, including one with no other interface.

## 2. Goals and non-goals

Goals:
- See and act on every screen of a running nisse system: first-boot setup, login, lock, desktop, live session.
- One small interface for both users (the local AI and a test run), with simple message shapes that a host-side tool
  outside the machine can also speak.
- Saved passwords the AI types by name.
- A choice of which model does the looking: Claude, or a local model on a graphics card.
- No permission pop-up and no new network listener of nisse's own.

Non-goals:
- A list of on-screen controls by name (accessibility tree). That stays task N-612, built later on this service.
- Boot menu and boot splash (no running system to host the service).
- Multi-monitor and real graphics cards: verified at the hardware stage, not here.
- Cloud eyes other than Claude (nisse has no other cloud backend).

Anti-goals: the AI approving its own requests; typed text or passwords in any log; screen control reachable from another
computer without the person having switched it on.

## 3. Decisions (Bert, 2026-12-04)

- nisse's own AI may look and click whenever it is working. Control from another computer is off until switched on.
- Input is virtual hardware (a virtual mouse and keyboard made by a root service), not KDE's remote desktop interface.
- It may be used on the lock and login screens too.
- Code may be borrowed from Bert's earlier screen-driving project where useful, with nothing secret; new code where that
  serves better.
- AI sessions driven from the phone or claude.ai run on the computer and count as nisse's own AI: they may look and click.
  The remote switch of section 8 covers remote logins (SSH).
- In the default autonomous mode a click is not gated: the AI is told to ask before clicking Send, Buy or Delete, and
  every action is recorded. Not enforced, like the root shell today. Supervised mode asks, as for every tool.
- Passwords are saved by the person and typed by name; the AI does not need to be told them.
- The eye (the model that looks) is its own selection, made during setup, pointed at a cloud model or a local GPU model.
- With a local eye it behaves like the earlier project (the local model does the routine looking, Claude may still ask
  for the picture), plus a switch that makes it strictly local.
- All of it is built as one piece of work, with no staged releases.

## 4. Approaches

- A, through KDE's own screen and input interfaces: no root and cannot reach lock or login; risks a permission pop-up.
- B, virtual hardware from a root service: works on every screen; only nisse's own rules limit it. **Chosen by Bert.**
- Outside the machine only (the test VM's screen and mouse): gives nisse no ability. Dropped.

## 5. What was proven (throwaway test, QEMU VM of the 2026-11-28 image, run as root from the serial console)

| Question | Result |
|----------|--------|
| See: raw read of the graphics card's picture | Worked on setup, login, desktop, lock (virtual card, linear picture) |
| See: KDE screenshot (Spectacle run as the session's user, real HOME) | Worked on setup, login, desktop, lock |
| Click: virtual absolute pointer, position taken from a screenshot | Exact at 100% and at 150% scale |
| Type: ask KDE for the live layout, find each key with libxkbcommon | "yzZY@23-_/?" arrived exactly on a German layout |
| First key after creating a virtual device | Lost once: the compositor had not noticed the device yet |
| Process killed while holding Shift | The key released; nothing stayed stuck |
| Layout file changed under a running session | KDE kept the old layout: only the live layout counts |

Not proven: real graphics cards (a raw read is expected to fail on tiled pictures), more than one monitor, running as a
confined SELinux service, characters that need compose or dead keys, the local eye with a real model on a real card
(NVIDIA and AMD alike: only a virtual machine's CPU has run it), asking KDE for the layout on the login and
setup screens.

## 6. The service

`nisse-screen`, a Rust service in `services/crates`, its own RPM, part of the image. It is a root system service, started
on demand by a Unix socket, so it works before anyone logs in and in the first-boot setup's account.

Verbs, JSON lines, keeping the names and shapes of that earlier project where they exist: `ping`, `observe` (whole screen
or a region, saves a PNG, returns its path and size), `read` (that picture's bytes, so a caller across a forwarded socket
needs no file access), `act` (click, double_click, right_click, move, drag, scroll, type, key, wait_settled, and a saved
password by name, with held modifiers), and the reply field `no_effect` when the picture did not change. A command line
tool, `nisse-screen`, offers the same verbs. Compatibility with the earlier project's host tool is a goal, not an
acceptance test.

- **See:** KDE screenshot of whoever owns the screen now (the person, the login screen, the setup), using Spectacle, which
  any program in a session may already run, so no new permission is created. If that fails, the raw read.
- **Point:** absolute positions in the pixels of the last picture, so scaling does not matter.
- **Type:** the live keyboard layout is asked of the session's KDE and each character mapped with libxkbcommon. A character
  the layout cannot produce is refused; nothing is typed partly.
- **Devices** exist only while in use, are given time to be noticed before the first event, and vanish if the service dies.

## 7. Saved passwords

- The person saves a password under a name (`nisse-screen password set NAME`, or "Saved Passwords" in nisse's settings),
  and removes or lists names the same way. Values are never shown again.
- Kept root-only on the computer, separately for each person.
- The AI asks for `password NAME`. The service types it where the cursor is and presses Return in one step, taking no
  picture in between. A character the layout cannot type is refused without naming it.
- **The AI can read a saved password** (Bert, 2026-12-05). A spike showed that no screen can be trusted to hide it: the
  login screen's "Other..." Username box is plain text, and its show-password button reveals the box after a failed
  login. So there is no screen limit and no "Also in Apps" mark. Saving says: "The AI could read it and approve
  administrator actions."
- What it still does: the value stays out of the AI's requests, the logs and the audit record, so it reaches a
  transcript only if the AI sets out to read it. Other people on the computer cannot use or read it. Under "All
  Passwordless" the AI has root and can read the store.

## 8. Who may use it, and when

- Local callers: root and members of `wheel`, checked from the socket's peer. A caller sees and drives only its own
  session, or the login and setup screens; root any of them.
- A caller inside a remote login (SSH) is refused unless **Remote Screen Control** is on: a new install choice, off by
  default, also settable later with `nisse-choices`. Remote use goes over SSH only (itself off by default); the socket can
  be forwarded, so no network listener is added. Its status check never asks for a password (N-306f).
  Limit: a program a remote login left running outside its login session counts as local.
- **Kill switch (N-215):** engaged, the service refuses every act and look and removes its devices. The service is
  machine-wide, so it keeps its own stop flag: any person's kill switch sets it. With no nisse daemon running (setup,
  tests) nothing is blocked. Only root and nisse's daemon may release the stop. Honest limit: the AI runs as the person
  and can ask the daemon to release it, as it can for the kill switch today.
- **The person comes first:** input on a real mouse or keyboard pauses the AI's input for a few seconds; the act is
  refused with `person_active`.
- **Indicator:** while the AI is using the screen, nisse shows that it is.
- **No self-approval:** while one of nisse's approval requests is waiting, the service refuses to click or type. This
  limits Bert's "may be used everywhere" and is the builder's proposal: without it the AI could press Approve on itself.
  It covers nisse's own approval requests only: password boxes, a terminal Claude's questions and nisse's settings are
  not blocked.
- **Audit:** every look and act is recorded in the system journal (kind, position, caller), and AI calls in nisse's audit
  log as for every tool. Typed text is recorded only as a length, passwords only by name. Claude's own conversation record
  does keep what the AI typed with `type`, and nisse cannot change that.
- Honest limit: under "All Passwordless" administrator rights, these are rules, not walls (design section 9 already
  says so). Under "Limited, Ask Me", any program running as the person gains the power to click and type for them.

## 9. The AI's tool and the eye

Answer (checked 2026-12-04, `docs/claude-cli-notes.md`): a plugin turned on by the managed settings does it, for every
kind of session, so there is no separate `--mcp-config` registration.

An MCP server, `nisse-screen-mcp`. Registered for the Claude sessions nisse starts, and for terminal sessions if Claude
Code offers a machine-wide way that does not stop the person adding their own servers (to be verified, not assumed).

**The eye** is the setting nisse already has for "looking at images" (the `vision` route in `backends.toml`, shown in
settings), renamed **Eye**. First-boot setup asks: **Claude** (preselected) or **Local Model**. Setup's answer is the
system default; each person can change it later, including to a model on another of their computers.

| | Eye is Claude | Eye is a local model |
|---|---|---|
| `observe` | the picture | the model's description, as text |
| `locate "the Next button"` | not offered: Claude looks | a point, and a cropped picture to check it |
| `look` | the picture | the picture |

- "Claude" means the session's own model sees the picture.
- **Never Send Pictures to Claude** (only with a local eye, off by default): no `look`, no crops; text and positions only.
  If the eye cannot be reached, the tool fails and does not fall back to Claude. Honest limit: this governs nisse's screen
  tool; an AI with a shell could take a screenshot itself.
- A local eye with the switch off that cannot be reached: `observe` says so, `look` still works.
- The local model is Ollama's own build plus a vision model (the earlier project's, `qwen3-vl:8b-instruct`), downloaded
  after setup like the other optional software, never part of the image, both parts of the program pinned by sha256.
  Setup says it needs a capable graphics card. (Bert, 2026-12-05, after a test: Fedora 44's `ollama` 0.12.11 uses only
  AMD cards or the CPU and cannot load this model.)
- Ollama's build carries NVIDIA's proprietary CUDA libraries, so choosing the local model shows terms with Accept first
  (Bert, 2026-12-05). The install runs in the background after setup's answer, with a notice, retried at each start.

## 10. Testing

The test VM calls the command line tool over its serial console, so tests need no network. First real use: a test that
walks the first-boot setup to the end by clicking, logs in, and locks and unlocks, including with a saved password. This
replaces the idea of fixing the test VM's own mouse for installed screens. The test VMs have no graphics card: the eye is
tested against a stand-in Ollama server.

Later, existing task: N-612 (controls by name, on this service). N-613 (screenshot and click through portals) is replaced
by this work.

## 11. Left to the builder

Idle time before devices are removed, the pause length, the picture folder and how long pictures are kept (short, readable
only by the caller), the exact indicator, the order of building, and which of the earlier project's code is worth
borrowing.
