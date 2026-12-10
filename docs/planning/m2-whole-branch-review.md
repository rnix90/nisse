# Milestone 2 whole-branch review (N-812)

Two reviewers on the most capable model read the milestone (main..daily), 2026-12-09 and 2026-12-10. The first read the import, the
boot and update packaging, the polkit and sudoers files, the snapshot scripts, the choices engine and the setup fork's helper. The
second read the rest of the daemon, the screen service, the tools, the guard, the audit log and the panel's secret handling.
Every finding was checked against the code before it was acted on.

## First review (14 findings)

Findings 1-6 and 9-14 were fixed with a failing test first (import reworked; the first-login handoff; the boot menu snapshot
rows; the update rule limited to one command; the dnf cache retry; and the rest, each in its own commit). Finding 7 (the limited
sudo timestamp) is kept and documented in docs/sudo.md (Bert: "Keep and say so"). Finding 8 became N-518f (the boot menu
password), proven on a real GRUB.

## Second review

| # | Finding | Result |
|---|---|---|
| C1 | The AI runs as the person, so it can call the person-only methods itself | Fixed: a caller that cannot be identified is refused (it used to be let through: `dbus-send` without a reply exits first); the guard holds `systemd-run`, `systemctl --user` changes, direct calls to org.nisse.Daemon1 and writes to nisse's state files. NOT fixed, and cannot be inside the daemon: any process under the person's account can leave the AI's cgroup, so the cgroup test is a net, not a wall. Filed as N-812a (needs Bert's decision). |
| I1 | The guard never held overwrites or deletes in the home when the working folder is the home | Fixed: a working folder that is the home, or holds it, frees nothing. |
| I2 | The secret rule missed Read/Grep/Edit, relative paths, links, `~/.ssh/*`, the key folder | Fixed: all judged by where the path leads; the key folder and globs over it are secret. |
| I3 | `run_in_container` and the git tool were free but could do what the shell holds | Fixed: judged like the same command in the shell; git `-c alias.*` and friends held. |
| I4 | "Type a saved password" types where the focus is, with no check that it is a password field | Not changed: design N-621 section 7 makes it free on purpose (the person saved it). The missing focus check is filed as N-812b. |
| I5 | The kill switch missed processes the AI detached (setsid, double fork) | Fixed for the daemon's own unit (every process in the unit that is not the daemon's tree is killed). `systemd-run` is held by the guard (C1). |
| I6 | A message starting with a dash was read as a CLI option; the message sat on the command line | Fixed: the prompt is last, after `--` (checked on the real CLI). The command-line exposure itself remains for the autonomous one-shot path (host mode already uses stdin); filed as N-812c. |
| I7 | Secrets reached the audit log (any value with `$ ( [ { < %`) and approvals.json | Fixed: only a whole-value placeholder is left in place; approvals are sanitized before they are saved or shown. |
| M1 | An unreadable kill switch file started the switch off | Fixed: only a missing file means released; save failures reach the journal. |
| M2 | Nested Claude runs are neither audited nor guarded | Filed as N-812c. |
| M3 | ListSecrets hung on a named pipe in ~/.ssh | Fixed: regular files only, first 80 bytes. |
| M4 | RunSetup was not person-only; a same-name secret ask replaces the wallet item silently | RunSetup fixed; the replace-without-asking is filed as N-812c. |
| M5 | The KWin script was written to a predictable /tmp path, following links | Fixed: the runtime folder, an unguessable name, create_new. |
| M6 | display-manager and user@ were not protected services | Fixed. |
| M7 | A counter could wrap and switch the hung watchdog off | Fixed. |

Not reached by the second reviewer: nisse-screen eye/frame/keymap, nisse-tools jobs, nisse-proto, nisse-extras catalog, most of the
panel, the setup fork's QML and C++ modules (the import, tpm and choices pages were covered by the first review and the VM
checks), packaging scripts and hw/. Filed as N-812d for a later pass.

## Third review (N-812d, 2026-12-10)

Three reviewers on the most capable model read what the second did not reach, after N-812a (the password confirmation) was
built: (S) nisse-screen's other modules, nisse-tools, nisse-jobs, nisse-proto, nisse-mcp-core; (P) the rest of the panel and the
setup fork's nisse modules; (K) the packaging scripts, the extras catalog, the build scripts and hw/. Totals: 1 Critical, 17
Important, 33 Minor. The Result column is filled in as each is fixed (a failing test first) or decided.

| # | Finding | Result |
|---|---|---|
| S1 (Critical) | The AI can answer the polkit box with a saved password through the `nisse-screen act password` command line (and `run_with_secret` piping to `act type`); the box and focus checks live only in the MCP server and pass when AT-SPI errors | Fixed: the screen service refuses every act while polkit's password helper runs (and stops one in progress); the command line refuses saved passwords; the guard holds `nisse-screen act` in the shell and in run_with_secret; Settings says plainly that a saved login password can answer password boxes (Bert's call: allow, warn) |
| P1 | The tray's dbusmenu answers anyone on the session bus: Event(3) while paused made the panel release the kill switch with its kept password | Fixed: Resume in the menu opens the sidebar; only the banner's button resumes |
| P2 | Within the password's keep minutes the AI's screen tools can work the panel's person-only controls (Save, Remote Access, Pair) | Fixed: a press marks the screen as in use, and the daemon refuses a confirmed method while the mark is fresh |
| P3 | A confirmed call blocks the panel's GUI thread for up to 120 s and the sidebar can cover the password box; Undo's worst case is longer than 120 s | Fixed: the call waits with the event loop running, the sidebar steps behind the box while it is up, and Undo waits 10 minutes |
| P4 | A secret is saved to the wallet before AnswerSecret's box is answered; a cancelled box leaves it saved | Fixed: the box is answered first; the secret is saved only after the yes |
| P5 | The setup helper kills a choice apply after 130 s (extras promise an hour) and leaves the engine's process group running | Fixed: the helper waits longer than the engine's longest apply (2 h), and the engine stops its own process group |
| K1 | A browser picked in setup (Firefox, Chrome) is removed at the next boot by the extras retry (`apply ""`) | Fixed: what the browser choice installed is marked kept; the extras answer never removes a kept entry |
| K2 | nisse-extras-retry and nisse-hwroute are oneshot WantedBy multi-user: a slow retry delays the targets past the update watchdog's 600 s and rolls back a good update | Fixed: both are Type=exec (the retry with RuntimeMaxSec), so they no longer hold the boot targets |
| K3 | `nisse-extras ensure` removes options whose post step is not done (an NVIDIA driver whose akmods failed) | Fixed: ensure only installs and keeps; it removes nothing |
| K4 | The full Sunshine build replaces the package that owns sunshine.xml (the firewalld service) | Fixed: nisse-streaming ships sunshine.xml itself, so the firewalld service survives the swap |
| K5 | nisse-fetch-claude.service retries real failures (exit 1, 73) every 2 minutes forever | Fixed: RestartPreventExitStatus=1 73 |
| S2 | The path classifier drops `..` before following links, and treats a path with `:` as absolute (files.rs and the guard's resolve) | Fixed: paths are resolved part by part in the kernel's order (links before `..`), and a colon makes no path absolute; the guard uses the same function |
| S3 | move_path lets a home folder leave the home with no hold | Fixed: moving something from the home to outside it is held as a delete |
| S4 | write_file as root deadlocks over about 136 KB (stdin written before stdout is read) and leaves a cut file | Fixed: stdin is written from its own thread while the output is read |
| S5 | change_service in user scope undoes the Bash hold on `systemctl --user` | Fixed: every change in user scope is held |
| S6 | A job is judged in the session's working folder but runs in the home | Fixed: a job's and run_with_secret's command is judged in the home, where it runs |
| S7 | A job's command is read again at every run, and Edit/Write to nisse's state files is not held | Fixed: Write, Edit, NotebookEdit and the file tools are held on ~/.config/nisse, ~/.local/state/nisse and ~/.config/systemd/user |
| S8 | observe does not re-check the active session after capturing; the card fallback can read another person's screen | Fixed: observe gives no picture when the session changed during the capture |

Minor (all fixed, each with a failing test first where it can be tested): P6 duplicate chat bubbles after a failed send; P7 audit time filters anchored to panel start;
P8 Clear leaves two filter boxes showing; P9 tray pause/resume failures only logged; P10 setup pages show a refused answer as
selected and block without a busy sign; P11 a stale idle file can look idle; P12 windowed mode: no single instance, dead tray
click; P13 a clicked approval notice does not hand the sidebar the keyboard; P14 pw-dump and the chip status run on the GUI
thread; P15 the devices help text is wrong; P16 "click to change" is not headline case; P17 stale comments (Sidebar.h,
choiceset.h); P18 audit export ignores write failures. K6 a failed board family is never retried; K7 turning SSH on does not
restart a running sshd; K8 nisse-ollama.service not stopped on removal; K9 nisse-fetch-board's comment claims more pinning than
ESP-IDF's pip step has; K10 RPM Fusion's release RPM installed by URL on pre-T2 Macs; K11 build-all.sh does not build
moonlight-qt and sunshine; K12 a truncated Sunshine tarball can be reused. S9 read_file reads the whole file first (devices,
pipes); S10 the serial check accepts /dev/pts; S11 type_password keeps a trailing newline; S12 protected units can be gone around
through targets; S13 one accept() error ends the screen service; S14 the eye's "this computer" check misses names; S15 the card
fallback leaks and ignores offsets[0]; S16 restore_kde_setting writes shipped defaults into the person's file; S17 window_action
reports success on -1; S18 SystemRunner zombies and false failures; S19 connect_wifi adds duplicate profiles; S20 jobs run on
after a damaged kill switch file; S21 flash_board's file skips the secret rule.
