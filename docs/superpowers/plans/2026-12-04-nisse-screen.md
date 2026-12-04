# nisse-screen Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an agent can see any screen of a running nisse system and use a virtual mouse and keyboard on it.

**Architecture:** a root, socket-activated Rust service (`nisse-screen`) with a JSON-lines protocol, a command line client,
and later an MCP server for Claude. It captures the screen of the active seat0 session and drives it through uinput.

**Tech Stack:** Rust (services workspace), libc uinput ioctls, `xkbcommon`, `png`, Spectacle, libdrm, systemd socket,
RPM, Python VM harness, Ollama (local eye).

**Spec:** `docs/superpowers/specs/2026-12-04-nisse-screen-design.md`

## Global Constraints

- "nisse" lowercase; ASCII only; SPDX `GPL-2.0-or-later` header on new files; American English; short on-screen text,
  headline case for short strings, full sentences punctuated.
- Public repo: no addresses, credentials or personal names of other projects. Borrowed code carries no secrets.
- TDD: failing test first. Ships as an RPM in the image (`build/build-all.sh`,
  `build/kiwi/nisse/components/nisse-live.xml`, `tests/iso/test_iso_contents.sh`, `tests/repo/test_tracked_files.sh`).
- No network listener of nisse's own. Typed text is never logged: only its length. Passwords only by name.
- One piece of work (ledger N-621): the task order below is the builder's, not a staged release.
- Rust tests run in the build VM (`tools/build/vm.sh sync`, then `cargo test -p nisse-screen`, `cargo clippy -D warnings`,
  `cargo fmt --check`).

## Review Focus

- The login screen's compositor keeps running after login: capture and input must follow the **active** session, never
  the first compositor found. (Task 4)
- A character the live layout cannot type: the whole `type` is refused, nothing is typed. (Task 2)
- The service fails or is killed mid-drag or with a modifier held: nothing stays pressed. (Tasks 3, 6)
- A blanked display: `observe` says `blank`, it does not pass a black picture off as the screen. (Task 4)
- The screen size changed since the last `observe`: coordinates are refused as `stale`, not clicked. (Task 3)

## Files

```
services/crates/nisse-screen/
  src/lib.rs      module list
  src/proto.rs    messages            src/policy.rs   who may do what
  src/keymap.rs   text -> keys        src/hands.rs    uinput devices and acting
  src/frame.rs    pictures, settle    src/eyes.rs     active session and capture
  src/handler.rs  ops                 src/server.rs   socket, peer, audit
  src/passwords.rs saved passwords    (Task 11)
  src/mcp.rs      the AI's tools      (Task 8)    src/eye.rs  the local eye (Task 12)
  src/bin/nisse-screen.rs             serve | observe | read | act | stop
  src/bin/nisse-screen-mcp.rs         (Task 8)
packaging/rpm/nisse-screen/           spec, .socket, .service, preset, choice and script (Task 10)
tests/rpm/test_nisse_screen.sh        tools/vm/screen_check.py (+ tools/vm/tests/test_screen_check.py)
```

---

## See and act

### Task 1: Messages and policy

**Files:** `proto.rs`, `policy.rs`, `Cargo.toml`.

**Interfaces - Produces:**
- `Request { id: u64, op: Op }` (flattened, `"op"` tag, snake_case); `Op::{Ping, Observe { region: Option<Rect> },
  Read { path: String }, Act(ActArgs), Stop { engaged: bool }, Approvals { waiting: bool }}`; `Response { id, ok, result, error: Option<WireError> }`.
- `ActArgs { kind, x, y, x2, y2, dx, dy: Option<i32>, text, key: Option<String>, modifiers: Vec<Modifier> }`;
  `ActKind::{Click, DoubleClick, RightClick, Move, Type, Key, Scroll, Drag, WaitSettled}`; `Modifier::{Ctrl, Shift, Alt}`.
  `Debug` of `ActArgs` prints text as `<N chars>`.
- `ErrorKind::{Stale, Timeout, Invalid, NotAllowed, Stopped, PersonActive, ApprovalWaiting}`.
- `ObserveResult { snapshot, settled, frame_change, width, height, screenshot_path, blank }`;
  `ActResult { resolved_x, resolved_y, settled, frame_change, no_effect, modifiers }`.
- `policy::decide(op: &Op, caller: &Caller, screen: &Screen, state: &State) -> Result<(), Refusal>` with
  `Caller { uid, wheel: bool, remote: bool, daemon: bool }` (`daemon`: the peer's `/proc/<pid>/exe` is
  `/usr/bin/nisse-daemon`), `Screen { uid, kind: Person | Login | Setup, session: String, user: String }` (this one type is
  used everywhere), `State { stopped: bool, approval_waiting: bool, remote_allowed: bool }`.
- Who may set and clear: `Stop { engaged: true }` any person (uid 1000 or more) or root. `Stop { engaged: false }` and
  `Approvals { .. }` only root or `daemon`. The AI runs as the person, so it must not clear either with the CLI.

- [ ] **Step 1: Failing tests**
  - `wire_shape_is_stable`: `{"id":7,"op":"ping"}`; an act round-trips with no `x2` key when unset.
  - `debug_never_shows_typed_text`.
  - `policy`: root always (unless stopped); wheel on own `Person` screen, on `Login`, on `Setup` allowed; another
    person's screen refused; not wheel and not root refused; `remote && !remote_allowed` refused even for root;
    `stopped` refuses every observe, read and act with `Stopped`.
  - a wheel caller that is not the daemon: `Stop` on allowed, `Stop` off refused, `Approvals` refused; the daemon and
    root: all three allowed; a non-wheel person may only `ping` and set `Stop` on.
- [ ] **Step 2:** `cargo test -p nisse-screen` fails to compile.
- [ ] **Step 3:** implement.
- [ ] **Step 4:** tests pass. **Step 5:** commit `N-621: nisse-screen messages and policy`.

### Task 2: Text to keys

**Files:** `keymap.rs`.

**Interfaces - Produces:**
- `Layout { layout: String, variant: String }`; `Stroke { mods: Vec<u16>, key: u16 }` (evdev codes; Shift 42, AltGr 100).
- `plan_text(l: &Layout, text: &str) -> Result<Vec<Stroke>, Vec<char>>` (Err lists every unreachable character once).
- `plan_key(l: &Layout, chord: &str) -> Result<Stroke, String>` for names like `Return`, `Tab`, `Escape`, `ctrl+a`, `alt+F4`.

- [ ] **Step 1: Failing tests**
  - `us`: `"aA1!"` -> `[30], [42]+30, [2], [42]+2`.
  - `de`: `"yz@"` -> `44, 21, [100]+16`.
  - `"a\n\t"` gives Enter (28) and Tab (15).
  - a snowman on `us` -> `Err(['\u{2603}'])` (write the escape, not the character: ASCII only).
  - `plan_key(us, "ctrl+a")` -> `[29]+30`; `de` `ctrl+z` uses the key that types z on German.
- [ ] Steps 2 to 5: fail, implement with `xkbcommon` (levels 0 to 3, lowest level wins), pass, commit.

### Task 3: Hands

**Files:** `hands.rs`, `frame.rs`.

**Interfaces - Produces:**
- `trait Device { fn emit(&mut self, e: Event) -> io::Result<()>; }`; `Uinput` implements it (one absolute pointer with
  wheel, one keyboard), created on first use and followed by a 1500 ms wait, destroyed after 30 s idle and on drop.
- `perform(dev: &mut dyn Device, args: &ActArgs, screen: (u32, u32), seen: (u32, u32), layout: &Layout) ->
  Result<(i32, i32), WireError>`; positions are pixels of the last picture, sent as `(v + 0.5) * 32767 / extent`.
- `frame::{Frame, changed_fraction, png_encode, is_blank, settle_loop}` (settle: change under 1 percent for 300 ms, 5 s cap).

- [ ] **Step 1: Failing tests** (a recording fake `Device`)
  - click at (640, 397) of 1280x800 emits ABS 16396, 16281 (rounded down), button down, button up.
  - drag releases the button even when the move in the middle fails.
  - ctrl+click releases ctrl after a failed button press; keys release in reverse order.
  - `seen != screen` -> `Stale` and nothing emitted; outside the screen -> `Invalid`.
  - a `type` with an unreachable character -> `Invalid` naming it, nothing emitted.
  - `type` over 500 characters -> `Invalid`.
  - `is_blank`: all black true, one lit pixel in 1280x800 area under 0.1 percent still true, a desktop frame false.
- [ ] Steps 2 to 5: fail, implement (borrow the press/release guards and settle loop), pass, commit.

### Task 4: Eyes

**Files:** `eyes.rs`.

**Interfaces - Produces:**
- `active_screen() -> Result<Screen, String>`: seat0's `ActiveSession` from logind; Task 1's `Screen`, with `Login`
  for the greeter session class and `Setup` for user `nisse-setup`.
- `live_layout(screen) -> Result<Layout, String>`: the session bus's `org.kde.keyboard /Layouts` `getLayoutsList` at index
  `getLayout`. If it cannot be asked, `type` and printable `key` chords are refused ("the keyboard layout is unknown");
  never a guess, since a mistyped password can lock an account. Named keys (Return, Tab, arrows) still work.
- `capture(screen) -> Result<Frame, String>`: `spectacle -b -n -f -o <file>` as that user with its real HOME,
  `XDG_RUNTIME_DIR`, `WAYLAND_DISPLAY`, 20 s limit; on failure the libdrm read (linear pictures only; others are an error
  that says so). Spectacle writes into `/run/nisse-screen/shot/<screen uid>/` (0700, the screen owner's). That folder is
  not trusted: root opens the file with `O_NOFOLLOW`, requires a regular file owned by the screen owner of at most 64 MiB,
  decodes it as PNG and deletes it.

- [ ] **Step 1: Failing tests** over a fake command runner and recorded `loginctl` / `busctl` output:
  - greeter and tester both listed, tester active -> tester; greeter active -> `Login`.
  - nisse-setup active -> `Setup`.
  - no active session -> error, never "first compositor".
  - two layouts `us,de` with `getLayout` 1 -> `de`.
  - spectacle exit 124 -> raw read is tried; raw read with a non-zero modifier -> error naming it.
  - the shot is a symlink to another file, or owned by another user -> error, nothing read.
  - no layout answer -> the error above.
- [ ] Steps 2 to 4: fail, implement, pass. Verify in a VM which logind sessions the setup and login screens have; if the
  setup has none on seat0, record it and use the owner of the seat's compositor. Verify on the setup and login screens
  that `org.kde.keyboard` answers with the layout in use (the spike proved it on a desktop only); if it does not, stop and
  take that to Bert, because typing there would be refused. **Step 5:** commit.

### Task 5: Service, command line, package

**Files:** `handler.rs`, `server.rs`, `bin/nisse-screen.rs`, `packaging/rpm/nisse-screen/`, `tests/rpm/test_nisse_screen.sh`,
the four image lists, `docs/nisse-screen.md`.

**Interfaces - Produces:**
- socket `/run/nisse-screen/sock`, mode 0666 (policy refuses by peer, so that any person's kill switch can reach it),
  socket-activated; peer from `SO_PEERCRED`; `remote` from the peer pid's logind session.
- pictures in `/run/nisse-screen/pictures/<caller uid>/snap-N.png`: the folder is root's (0711, so a caller cannot plant
  links), each file is created new, owned by the caller, 0400; last 20 and at most 10 minutes; `read` serves only those
  names from the caller's folder.
- `Stop` flags kept in `/var/lib/nisse-screen/stop/<uid of whoever set it>`; stopped while any exists; devices dropped
  when set. A release removes only the releasing daemon's own flag; root removes all.
- audit: one journal line per observe and act (`uid`, kind, position, `text_len`).
- CLI: `nisse-screen observe [--region x,y,w,h]`, `read NAME`, `act KIND [X Y [X2 Y2]] [--text-stdin] [--key K] [--mod M]`,
  `stop on|off` (`off` works as root only); prints the reply JSON; exit 1 on error. Text only from stdin, never an
  argument.

- [ ] **Step 1: Failing tests**: handler over fake eyes and device (`observe` then `act` gives `no_effect` when the frame
  is unchanged; `read` of `../x` refused; a stopped service refuses and drops devices; the audit line of a `type` holds
  `text_len=5` and not the text). `test_nisse_screen.sh`: builds the RPM, checks files, unit directives
  (`SocketMode=0666`), no `ListenStream` with a port.
- [ ] Steps 2 to 5: fail, implement, pass, commit.

### Task 6: First real use in a VM

**Files:** `tools/vm/screen_check.py`, `tools/vm/tests/test_screen_check.py`, `tests/repo/test_tracked_files.sh`,
`docs/superpowers/specs/2026-10-28-nisse-os-design.md` (amend 6.6 and 9).

- [ ] **Step 1: Failing unit tests** for the judge: given the recorded replies, each missing stage is named.
- [ ] **Step 2:** `screen_check.py --install-dir D --work W [--rpms F]` drives, over the serial console only:
  - the whole first-boot setup by clicking and typing, page by page, to the end (positions at the VM's 1280x800; each
    page's picture is saved). Passes when the new account exists and the setup is marked done.
  - the login screen: click, type that password by stdin; passes when logind shows the account's session.
  - lock, observe, type the password; passes on `LockedHint=no`.
  - typing is read back through `kdialog --inputbox` run in the session with its output in a file: the file must hold
    exactly the string sent.
  - held keys: after a first act (devices exist), start a one-second `drag --mod ctrl` in the background, `systemctl kill
    -s KILL nisse-screen` after 0.3 s, then type `a` into a new input box: the file must hold `a`.
- [ ] **Step 3:** run it on the 2026-11-28 install with the RPM: expected PASS; look at the saved pictures. Check SELinux
  denials (`ausearch -m avc`) are none.
- [ ] **Step 4:** commit; queue the check on GATE 3 in the ledger.

## The AI's tool and its manners

### Task 7: The kill switch reaches the service

**Files:** `services/crates/nisse-daemon/src/killswitch.rs` caller in `dbus.rs`/`lib.rs`.
- [ ] Failing daemon tests: engage and release send `Stop { engaged }` to a fake service; daemon start re-sends the saved
  state; an absent service is not an error. Implement, pass, commit.
- [ ] VM check in Task 8's run: engaging the switch stops `observe`; `nisse-screen stop off` run by the person is refused.

### Task 8: MCP server

**Files:** `bin/nisse-screen-mcp.rs`, `mcp.rs`, the daemon's runner arguments, `packaging/rpm/nisse-daemon/`,
`services/crates/nisse-audit`.
- Tools `observe`, `look { region? }` (returns an MCP image, long edge at most 1568 px), `act`; tool description tells the
  AI to ask before clicking Send, Buy or Delete. With the eye on Claude, `observe` returns the picture too. Task 12 adds the
  local eye.
- [ ] Failing tests: tool list; `look` returns image content; the audit hook records `text` of this tool as its length
  only and a password by name.
- [ ] Verify against the installed Claude Code how to register for terminal sessions without blocking the person's own
  MCP servers; record the answer; register for daemon sessions with `--mcp-config` in any case.
- [ ] VM check: a stub MCP client lists the tools and gets a picture in the person's session. Commit.

### Task 9: The person first, the indicator, no self-approval

- [ ] Failing tests: an event from a real input device within 3 s -> `PersonActive` (the service's own devices ignored);
  `Op::Approvals { waiting: bool }` sent by the daemon -> `ApprovalWaiting` on act, observe still allowed; the daemon
  sends `false` again when it starts.
- [ ] Indicator: while an act happened in the last 5 s the panel shows it (daemon signal from the service's state); short
  label "AI Is Using the Screen". Panel test plus screenshot.
- [ ] VM check with a second virtual device standing in for the person. Commit.

## Control from another computer

### Task 10: Remote Screen Control

**Files:** `packaging/rpm/nisse-screen/choice-screen-remote.toml`, `nisse-screen-remote` script, `policy.rs` caller.
- Choice `screen-remote`, title "Remote Screen Control", bool, default false, description at most two sentences.
- [ ] Failing tests: script `true|false|status` writes/removes `/etc/nisse-screen/remote`; `status` as non-root never
  asks for a password; policy reads the file; a remote-session caller is refused when off.
- [ ] VM check over a real SSH session (key made for the run): refused when off, picture when on; `ssh -L` to the socket
  works. First-boot setup page shows the choice (`test_nisse_setup_choices_page.sh`). Commit.

## Saved passwords

### Task 11: Store, typing, settings

**Files:** `passwords.rs`, `proto.rs`, `policy.rs`, the CLI, `panel/qml/ConfigView.qml` and the daemon's client for it,
`tools/vm/screen_check.py`.

**Interfaces - Produces:**
- `Op::{PasswordSet { name, value, apps: bool }, PasswordList, PasswordRemove { name }}`; `ActKind::Password` with
  `ActArgs.name`; `Debug` of the value prints `<secret>`; `ErrorKind::NotHere` (not a login or lock screen).
- store `/var/lib/nisse-screen/passwords/<caller uid>/<name>`, 0600 root; names `[a-z0-9-]{1,40}`; value 1 to 200 characters.
- CLI `password set NAME [--apps]` (hidden prompt, or stdin when not a terminal), `password list`, `password remove NAME`.
- Settings: "Saved Passwords" (add with name, password, "Also in Apps" and its warning "The AI can then read it and approve
  administrator actions."; remove).

- [ ] **Spike first:** pick the strongest lock screen check. `LockedHint` can be set by the person's own programs; compare
  it with the screen locker's own process and bus answer in a VM, and write down what each can be faked by.
- [ ] **Failing tests:** a list never holds values; another person's names are not visible; typing sends the strokes then
  Return with no capture between; an unreachable character -> `Invalid` that does not contain the character; on an unlocked
  desktop without `apps` -> `NotHere` and nothing emitted; on login, on lock, and with `apps` it types; the audit line
  holds the name only.
- [ ] Implement, pass; add the saved-password unlock to `screen_check.py`; panel test and screenshot. Commit.

## The eye

### Task 12: Which model looks

**Files:** `eye.rs`, `mcp.rs`, `services/crates/nisse-config`, `docs/backends-config.md`, `panel/qml/ConfigView.qml`,
`packaging/rpm/nisse-screen/choice-eye.toml` and its apply script, `packaging/rpm/nisse-extras/extras.d/items/`.

**Interfaces - Produces:**
- `Config::eye() -> Eye` where `Eye::{Claude, Model(Backend)}`: the `vision` route, else `/etc/nisse/eye.toml` (system
  default), else `Claude`. `eye_pictures = false` is Never Send Pictures to Claude (read only with a model eye). The eye
  never follows a backend's `fallback`.
- `eye::describe(&self, png) -> Result<String, String>`, `eye::locate(&self, png, w, h, what) -> Result<Located, LocateError>`
  over Ollama (borrow the earlier project's client and coordinate parsing).
- MCP: with a model eye `observe` returns the description, `locate` returns point plus crop, `look` the picture; with
  pictures off, `look` is refused, `locate` returns no crop, and no reply holds image content or a picture path.
- Choice `eye`, title "Eye", enum `claude` ("Claude", default) | `local` ("Local Model", "Needs a capable graphics card.");
  applying `local` writes `/etc/nisse/eye.toml` and asks nisse-extras for the item that installs Ollama and pulls the model.
- Settings: the "Looking at Images" row is renamed "Eye", with "Never Send Pictures to Claude" shown for a model eye.

- [ ] **Spike first:** on Fedora 44's `ollama` (0.12.11, ROCm build): does it run the vision model; what NVIDIA needs
  (the `ollama-vulkan` subpackage is the candidate); record both, and take it to Bert if the model does not run.
- [ ] **Failing tests** against a stand-in Ollama server: route and default resolution; each row of the design's table;
  pictures off gives no image content anywhere; unreachable eye with pictures off -> error and no Claude fallback; with
  pictures on -> `observe` says so and `look` works; the choice script; the extras item.
- [ ] Implement, pass; first-boot choices page test shows "Eye"; panel screenshot. Add the real-model check to the hardware
  stage in the ledger. Commit.
