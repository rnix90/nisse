# Screen control (nisse-screen)

An administrator's AI can see the computer's screen and use its pointer and keyboard, including on the first-boot, login
and lock screens. The design is `docs/superpowers/specs/2026-12-04-nisse-screen-design.md`.

## Parts

- `nisse-screen.socket` listens on `/run/nisse-screen/sock`. `nisse-screen.service` starts when something first asks
  (on a computer where a person is signed in that is at once: nisse's daemon tells it how the kill switch stands).
- The service runs as root: it takes pictures with Spectacle as the owner of whatever is on the screen (reading the
  graphics card directly if that fails) and drives its own virtual pointer and keyboard.
- `nisse-screen` is also the command line that asks it.
- `nisse-screen-mcp` offers the same to Claude Code as tools.

## The AI's tools

| Tool | Does |
|---|---|
| `observe` | wait for the screen to stop changing, return a picture of all of it and the active window's controls by name |
| `look` | a picture, or one region of the last one, to read it more closely |
| `act` | click, double click, right click, move, type, press a key, scroll, drag, wait, press a control by name |

Pictures are shrunk to at most 1568 pixels on the longer edge, and positions are pixels of the last picture. `act`'s
description tells the AI to ask the person before anything that would Send, Buy or Delete; nothing enforces that.

## Controls by name

`observe` also lists the active window's controls (buttons, boxes, menu entries, tabs, links; at most 60, as "role: name"),
read from the accessibility tree (AT-SPI), and `act` with `kind: press` and `control: NAME` presses one. The screen service is
asked first, like any act: the kill switch, a waiting approval and the person at the keyboard stop it, and the journal line
names the control. Only on its yes do the screen tools, the person's own process, press the control through its accessibility
action, so a press does not depend on where the control is drawn (on Wayland the tree's positions are relative to the
window). A name is matched without case and without its keyboard accelerator mark, exactly first, else as the one control
whose name contains it; two that fit are named back. Accessibility is off on a fresh session; the screen tools turn it on the
first time the AI observes, and it stays on for that session. The active window is the one the tree calls active that has a
title (the on-screen keyboard's surface calls itself active too), the newest app's if several do. A window that shows nothing to the tree lists no controls, and
pictures and clicks still work. The command line does not press controls.

Every Claude Code session on the computer has them (terminal, nisse's panel, remote access): the machine-wide settings
(`/etc/claude-code/managed-settings.json`) turn on a plugin in `/usr/share/nisse/claude-plugins`. Claude Code calls
them `mcp__plugin_nisse_screen__observe`, `...look` and `...act`. A person's own servers and plugins are untouched.
In Supervised mode each use is asked about, like any tool.

## Command line

```
nisse-screen observe [--region x,y,w,h]
nisse-screen read NAME
nisse-screen act click 640 400
nisse-screen act key --key ctrl+a
printf '%s' "hello" | nisse-screen act type --text-stdin
nisse-screen act drag 10 10 200 200 --mod ctrl
nisse-screen stop on
```

Every command prints one line of JSON and exits 1 on a refusal. Positions are pixels of the last picture, so observe
first. Pictures are in `/run/nisse-screen/pictures/<your uid>/`, readable by you alone, the last 20 for at most ten
minutes. Text to type is read from standard input, never taken as an argument.

## Saved passwords

A saved password is one of nisse's secrets (N-706): it lives in the person's wallet, with every other secret, and can be
typed by its name. The AI's screen tools (`act password`) look the value up in the wallet as the person and send it with
the act, once they have seen that a password field has the focus (N-812b); the command line refuses a password act, since
it cannot check the focus (review N-812d); the service types it where the cursor is and presses Return in
one step, and keeps nothing. Save one under Passwords and Keys in nisse's settings (or `nisse-secrets store NAME`, the value on
standard input); Settings lists the names and removes one. Names are 1 to 40 of a to z, digits and hyphens. The service
refuses a password act whose name is not a name (it may be a value put in the wrong place), and records only the name.

**The AI can read a saved password.** No screen can be trusted to hide one: the login screen's "Other..." Username box
is plain text, and its show-password button reveals the box after a failed login. So there is no screen limit, and
Settings says so beside the box.

Until 2026-12-09 the service kept the values itself, root-only under `/var/lib/nisse-screen/passwords/`; that store is
gone (Bert, 2026-12-09: one ledger of every secret). Ruling: nothing is moved from it, since every machine so far is a
fresh test install.

## The eye

Which model looks is the "Eye" row of nisse's settings (the `vision` route; `docs/backends-config.md`). With Claude as
the eye, `observe` hands the session the picture. With a local model, `observe` returns its description, `locate "the
Next button"` returns a position and a crop to check it, and `look` still returns the picture, unless "Never Send
Pictures to Claude" is on.

"Never Send Pictures to Claude" governs the AI's tools only. The `nisse-screen` command still gives pictures to whoever
may use screen control, and an AI that can run commands can use it and open the picture.

First-boot setup asks: **Claude** (preselected) or **Local Model**. Local Model first shows its terms with Accept, because
Ollama's build carries NVIDIA's CUDA libraries (proprietary; Bert, 2026-12-05). After Accept, setup carries on and
`nisse-eye-install.service` does the install in the background:

1. `nisse-fetch-ollama` puts Ollama's own build in `/opt/ollama`, pinned by version and sha256 in
   `extras.d/ollama.pins` (the AMD add-on only with an AMD card).
2. It starts `nisse-ollama.service` (its own account, this computer only) and fetches `qwen3-vl:8b-instruct` into
   `/opt/ollama-models`.
3. Only then, and only if that service is what answers on its port, does `/etc/nisse/eye.toml` name it as the system's
   eye, and the person gets a notice.

An Ollama that nisse did not put in those two folders is never replaced or removed: the install says it is there.

While it has not succeeded it runs again at each start. Until then the eye is Claude. About 8 GB of downloads.

Choosing Claude stops the local model and keeps what was downloaded. While it is kept and Claude is the eye, Settings
shows **Remove Local Model** under Eye: after a yes and an administrator's password, `nisse-eye-setup remove` deletes
nisse's two folders (polkit action `org.nisse.eye.remove`). Setup and Settings both offer the Eye choice; at a command
line, `sudo nisse-choices set eye local && sudo nisse-choices apply --id eye` asks for nothing.

Fedora's `ollama` package is not used: 0.12.11 drives AMD cards or the CPU only and cannot load this model.

Measured 2026-12-05 in a virtual machine, CPU only (8 cores), on a 1280x800 screen of nisse: six known buttons all
found; about 80 s for a new screen, under 10 s for a further question about the same one; about 8 GB of memory while the
model is loaded. Not measured on a graphics card.

Once nisse has put its model server on a computer, the tools ask this computer's port 11434 only while the service's own
account is the one listening there, and look again before they believe the answer (Bert, 2026-12-05). Otherwise the eye
does not answer, and says whether the service is stopped or another program is there. Any name for this computer at that
port counts. An eye on another port or another computer is not checked.

## Who may use it

| Caller | May |
|---|---|
| An administrator (`wheel`) at the computer | see and use their own session, and the first-boot and login screens |
| The same through a remote login | nothing, unless Remote Screen Control is on |
| Another person's session on the screen | nothing |
| Anyone with a person's account, or root | engage the stop |
| Root | release every stop |
| nisse's daemon | release its person's stop; say whether an approval is waiting |

**Remote Screen Control** is an install choice, off unless chosen, and can be changed later:
`sudo nisse-choices set screen-remote true`, then `sudo nisse-choices apply --id screen-remote`. It
only writes or removes `/etc/nisse-screen/remote`. Remote use goes over SSH, which is its own choice; nisse adds no
network listener. The socket can be forwarded over SSH like any local socket (`ssh -L`).

A caller counts as remote when it is inside a remote login, or, outside any login session (a user service), while its
person has a remote login open.

While a stop is engaged nothing is seen or pressed, and an action already running presses nothing more. While one of
nisse's approvals is waiting, the AI can look but not act, and an action already running presses nothing more.

One account can hold 8 connections. Past that, only a kill switch or a waiting approval is still taken.

## The kill switch

nisse's daemon tells the service when the switch is turned on or off, and how it stands when the daemon starts. While it
is on, the service refuses to look and to act. The service keeps its own record, so it stays stopped across a restart of
the computer. If the daemon cannot tell the service, the audit log says so (`screen-stop`) and the daemon keeps saying it
until it is taken. A stop set with `nisse-screen stop on` lasts until the nisse daemon next starts or the switch is
released.

## The person comes first

Input on a real keyboard, mouse, touchpad or touchscreen pauses the AI: for 3 seconds after it, nothing is clicked or
typed (`person_active`), and an action already running presses nothing more. Looking goes on. The service's own virtual
devices do not count.

## The indicator

While an AI clicks or types, the service touches `/run/nisse-screen/active/<uid>` for whose screen it is. That person's
nisse daemon reports it (`GetScreenUse`, `ScreenUseChanged`) for 5 seconds after the last touch, and the panel shows
"AI Is Using the Screen": in the tray (which turns to its busy icon) and beside Stop All AI. The service puts the mark
up before it takes the picture an action is judged against, so the indicator itself is not taken for the action's effect.

![The indicator in the sidebar](screenshots/n-621-indicator.png)

## Approvals

The daemon tells the service while one of its approvals is waiting, and says "none" when it starts, so that a daemon that
died does not leave the AI's hands tied. A daemon that is stopped (as at sign-out) says "none" too.

## What is recorded

One journal line for every request (`journalctl -u nisse-screen`): the account, what was asked, positions, and for
typing only the number of characters. A saved password is recorded by name, never by value or length. A pressed control is
recorded by its name (printable ASCII, at most 60 characters).

nisse's audit log records each use of the tools as it does any tool, but what was typed only as its length (a single
key only as `<char>`) and no pictures. In Supervised mode the approval for typing shows the length too, not the text,
because approvals are saved and logged.

## Limits

- The forwarded socket (`ssh -L`) works because Fedora 44 only logs, and does not block, what its `sshd-session`
  SELinux domain does. If Fedora starts enforcing it, forwarding stops working; running the commands over SSH
  (`ssh host nisse-screen ...`) does not depend on it. The machine check notices.
- "The person comes first" sees input devices. A remote desktop that puts input straight into the desktop is not seen.
- The indicator needs the daemon and the panel of the person whose screen it is: nothing shows it on the login screen or
  during the first-boot setup.
- Approvals that are not nisse's (password boxes, a terminal Claude's own questions) do not stop the AI's hands.
- The checks stop mistakes and casual misuse. They are not a wall against software running as you: such a program can
  imitate nisse's daemon, and a remote login that holds your account can reach the screen by way of your own services
  or by asking your AI.
- A password stopped partway (the person, the kill switch) leaves what was typed so far in the box, without Return.
- Typing needs the keyboard layout to be known and Caps Lock to be off, and refuses text the layout cannot produce. The
  keys come from the keymap the desktop on the screen is using (`xkbcli`, run as its owner), variants and options
  included. Only Shift and AltGr are used, so characters that need a dead key or another level are refused.
- The fallback that reads the graphics card works only for untiled pictures.
- With keyboard navigation turned on for the on-screen keyboard, text with capitals or shifted signs can arrive wrong,
  because the keyboard then takes the physical keys and passes them on. It is off unless someone turns it on.
- Fedora's `plasma-keyboard` takes those keys always. With it, a login screen that followed a sign-out refused a typed
  password in 1 of 5 tries (30 ms waits). nisse ships a rebuild (`packaging/rpm/plasma-keyboard`): 12 of 12 logins with
  no waits, and its on-screen keyboard still appears on touch and types into the password box (virtual touchscreen).
- The local model answers any program on this computer, so such a program can replace the model; its model files are
  not pinned: Ollama checks them against its registry.
- The check of who holds the model's port looks before and after each question, not at the connection itself: a program
  that took over in between and had left again before the answer was read would go unnoticed.
- A newer pinned version does not reinstall by itself: choose Claude, then Local Model again.
- The local eye was installed from start to finish only on a virtual machine with SELinux permissive (no denials
  recorded). The installer's check of who answers its port was added later and tried on its own with the same Ollama.
- Tested on a virtual machine with one screen. Real graphics cards and several screens are not proven yet.
- Text typed through the command line in a shell command is part of that command, which the audit log records. Claude
  Code also keeps what its tools were given in its own transcripts.

## Checking it

- Unit tests: `cargo test -p nisse-screen` (in the build VM).
- Package: `tools/rpm/build-rpm.sh nisse-screen && bash tests/rpm/test_nisse_screen.sh`.
- The local eye's installer: `bash tests/rpm/test_fetch_ollama.sh`.
- The patched keyboard: `tools/rpm/mock-build.sh plasma-keyboard && bash tests/rpm/test_plasma_keyboard.sh`.
- A real machine: `tools/vm/screen_check.py` walks the first-boot setup, logs in, unlocks, reads back typed text and
  kills the service while a key is held, lets a second mouse stand in for the person, unlocks with a saved password, tries a
  stranger on the local model's port, and reads the tray's indicator
  (see its docstring).
