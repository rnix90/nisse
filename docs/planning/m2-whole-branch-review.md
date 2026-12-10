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
