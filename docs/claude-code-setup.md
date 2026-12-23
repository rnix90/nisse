# Claude Code setup: install, sign in, state (N-515b)

Decided with Bert on 2026-11-25. Bert's live run of 2026-11-15 could not tell when Claude Code was installed or where to sign in.

## Decision

A **separate small setup window** (not a panel page, not only a tour step). It opens

- at first login on an installed system when Claude Code is not yet installed or not signed in (the welcome tour of N-515 opens
  it as a step and does not duplicate it),
- from the live desktop's "Install Claude Code" launcher (N-515a),
- from the panel's status line when it shows that Claude Code is missing or signed out.

It does not depend on the nisse daemon or the panel, so it works when either is down (the reason for choosing a window).

The window has three steps and always shows where it is:

1. **Install**: runs the existing `nisse-fetch-claude` and shows the stage ("waiting for network", "downloading", "installing") and the
   result. A live session fetches into the running system (RAM), which is allowed there, with a plain note that it is gone at reboot.
2. **Sign in**: starts `claude auth login`, opens the sign-in page it prints, and gives a box to paste the code from that page.
3. **Ready**: shows "signed in" (or "signed out") and a Sign out button.

The signed-in or signed-out state stays visible afterwards (the window's reopen entry and the panel's status line both read it).

## Verified on 2026-11-25 (Claude Code 2.1.331 on the desktop; earlier notes cover the VM, docs/claude-cli-notes.md)

- `claude auth status --json` prints JSON with `loggedIn` (true or false), `authMethod` and, when signed in, the account fields;
  the exit code is 0 when signed in and 1 when not. With an empty config folder: `loggedIn: false`, `authMethod: none`, exit 1, text
  form "Not logged in. Run claude auth login to authenticate."
- `claude auth login` takes `--claudeai` (the default, a subscription), `--console` (API billing), `--sso` and `--email`; `claude auth
  logout` exists.
- Verified in the build VM earlier (docs/claude-cli-notes.md): `claude auth login` prints a URL, the code from the page is pasted on
  its stdin, and `claude auth status` then shows `loggedIn: true`.

## Not verified yet (the spike inside the build task)

- Whether the installer behind `curl -fsSL https://claude.ai/install.sh | bash` reports download progress. The fetch script pipes it,
  so today there is only a status file with `waiting-for-network`, `installed` or `failed`. If the installer gives nothing to measure, the
  window shows stages and an animated bar, not a percentage; it must not invent one.
- How `claude auth login` behaves with its output read by a program (does it print the URL when stdout is a pipe, how long it waits
  for the code, what it prints on a wrong code). Check in the build VM with a real sign-in before the window is built on it.
- The `--sso` and `--console` routes: the window offers the subscription sign-in first; whether to show the others is decided when
  the window is built, from what the CLI prints.

## Spike results (2026-11-28, build VM, Claude Code 2.1.332, `CLAUDE_CONFIG_DIR` pointed at an empty folder)

- **The installer gives stages and no numbers.** `curl -fsSL https://claude.ai/install.sh | bash` printed 22 lines in about 14 seconds:
  "Setting up Claude Code...", "Checking installation...", "Installing Claude Code native build latest...", "Setting up launcher and
  shell integration...", then a success note. No download percentage. The window therefore shows the stage as words and an animated
  bar, never a percentage. The binary arrived as `~/.local/bin/claude` (a link into `~/.local/share/claude/versions/`).
- **`claude auth login` read by a program.** With stdin and stdout both pipes it printed its first output within 0.2 s: "Opening
  browser to sign in...", then the sign-in link, then the prompt "Paste code here if prompted > " with no newline. It opens the
  browser itself (so the window does not open a second tab; it only shows the link as a fallback). It then waits.
- **A wrong code** prints "Invalid code. Please make sure the full code was copied." and the process stays alive and asks again; a
  second wrong code gives the same answer. So the wrong-code state is not terminal: the same process takes the next code.
- `claude auth status --json` while signed out: `loggedIn: false`, `authMethod: none`.
- **Not verified here:** a correct code (needs a real account, so it is a hand check: step 26 and 27 of
  `docs/gate3-hand-checks.md`), and the live session fetching into RAM (the install runs as the live user into its home folder, which
  is RAM there; to be seen on the new ISO).

## What was built (N-515c, N-515a)

`welcome/` (package `nisse-welcome`): a Qt Quick program, `nisse-welcome --claude`. `ClaudeSetup` is the logic (states: checking,
missing, no-network, no-room, installing, failed, signed-out, signing-in, wrong-code, signed-in; it runs `nisse-fetch-claude` and `claude`),
`ClaudeSetupView.qml` the window, `Policy` the rule for opening at login (`--auto`: never on live media, never twice, only while
missing or signed out; a marker `claude-setup-shown` in the state folder). The panel's Claude Code banner has an Open Setup button.
The live desktop gets an Install Claude Code icon from an autostart script. Tests: `welcome/tests` (3 programs, 31 checks),
`tests/e2e/test_welcome_window.sh` (the real program started the way the autostart starts it, and a picture of every state in
`docs/screenshots/n515c-claude-setup-states.png`), `tests/rpm/test_nisse_welcome.sh`, `tests/rpm/test_live_desktop.sh`.

## Room to install (N-515d)

Found in the hand test of 2026-12-04: in a live session with 6 GB the install stopped with "no space left on device". The live
session keeps the home folder on a memory disk of about a fifth of RAM (1.2 GB there).

Measured in the build VM on 2026-12-06 (Claude Code 2.1.337, linux-x64 binary 428,306,920 bytes, a 1.2 GB memory disk as the
home folder): Anthropic's installer keeps one copy in `~/.claude/downloads` and one in `~/.local/share/claude/versions`, and
stages a third in its cache, `~/.cache/claude/staging`. With the cache in `/tmp` (through `XDG_CACHE_HOME`, which the installer
honors) the install finished; the home folder peaked at 837 MB and `/tmp` at 418 MB, and the cache was empty afterwards. The
installer reads the binary's size from `https://downloads.claude.ai/claude-code-releases/<version>/manifest.json`.

What `nisse-fetch-claude` does (package `nisse-firstboot` 0.1-4):

- On live media (`rd.live.image`), the installer's cache is a fresh folder in `TMPDIR` (else `/tmp`), removed afterwards.
- Before downloading it reads the size from the same manifest (a fixed 428,306,920 bytes when it cannot) and checks the free
  space: twice the size plus 64 MB in the home folder and once the size plus 64 MB where the cache is, or three times the
  size plus 64 MB when both are on one disk. Too little: exit 73, status `no-room`, and one sentence as the last line, for
  example "Claude Code needs about 900 MB of free space, and only 310 MB is free."
- The window (state `no-room`, headline "Not enough free space.") shows that sentence and offers Try Again. On an installed
  system the user service tries again every 2 minutes, and the panel says Claude Code is not installed yet for lack of free
  space (the daemon reports `no-room`).

Tests: `tests/shell/test_fetch_claude.sh` (a fake installer and manifest), `welcome/tests` (the `no-room` state and view),
`panel/tests/tst_setuptext.cpp`, the daemon's `setup_status` tests, and on the live ISO `tools/vm/live_claude_check.py`
(`--expect fits` with 6 GB: installs by itself; `--expect small --mem 3072`: the sentence, exit 73, nothing downloaded).

## The card in the panel's empty Chat area (N-515h, Bert 2026-12-21)

While nothing has been said in a chat and the AI is not set up, the Chat area shows a card with a headline, a sentence and one big button that opens
this window (`nisse-welcome --claude`, the same window the banner's Open Setup button opens):

| state | headline | sentence | button |
|---|---|---|---|
| Claude Code not installed (`claude` not found) | Set Up Claude Code | the daemon's own sentence about the first-boot fetch when there is one (waiting for the network, failed, not enough room), else "Claude Code is not installed yet. Set it up to start chatting." | Set Up Claude Code |
| installed, signed out, and the main backend is `max` (the Claude account) | Sign In to Claude Code | Sign in with your Claude account to start chatting. | Sign In |
| installed and signed in; or signed out on another backend (a local model needs no account); or the status cannot be read | no card | | |

The panel asks `claude auth status --json` itself, as the person (`AiSetup` in `panel/src`), on start, whenever the panel comes out, every 30 seconds
while the card is up, and as soon as the setup window closes, so the card goes away by itself. The words and the provider (name, program, sign-in
question, window) are one entry of a table in `AiSetup.cpp`: another provider (N-920, N-921) is another entry, and nothing is guessed about those
today. Tests: `panel/tests/tst_aisetup.cpp` (the states, the words, the button, the re-check, with a fake `claude` and a fake opener),
`panel/tests/tst_setupcard.qml` (shown for each not-ready state, not once ready or once there is a message, the button, fits 300 px),
`tests/repo/test_panel_setup_card.sh` (the wiring). Pictures: `docs/screenshots/n515h-missing.png`, `n515h-signed-out.png`, `n515h-ready.png`.
Not yet seen: the card on a real installed system, and the button opening the window in the live session (needs the ISO rebuild).

## Other providers (N-921g)

The first-boot page "Your AI" (`choice-provider.toml` in nisse-firstboot) picks Claude, OpenAI, Google, xAI Grok Build, Other API Key or the Local Model. The pick
is applied as root by `nisse-provider-setup`, which copies the pick's template (`/usr/share/nisse/providers/NAME.toml`) to `/etc/nisse/backends.toml` and keeps the
pick in `/var/lib/nisse/provider`. Nothing is installed during setup: setup runs as a temporary user, so the install and the sign-in happen as the person, at the
first login (Bert's answer, 2026-12-23).

`nisse-welcome --claude` (the window the desktop icon, the tour and the login check open) reads that file. Claude keeps the window described above. Every other
pick opens "Set Up Your AI" (`ProviderSetup` and `ProviderSetupView`): the install runs `nisse-fetch-provider codex|grok`, and the sign-in opens a terminal window
(`konsole -e PROGRAM login --device-auth`). Neither Codex nor Grok has a status command that was confirmed, so a finished sign-in (exit 0) is remembered in
`~/.local/state/nisse/NAME-signed-in`, and a turn the daemon runs for a signed-out CLI says so in the chat. Google's Antigravity has no installer nisse knows
of: the window says to install it by hand and opens `agy` in a terminal for the sign-in once it is there. Other API Key has no window here: its address, model
and key go in Settings (N-921f). Every non-Claude template routes pictures of the screen to the local model, because the provider CLIs cannot look at them.
