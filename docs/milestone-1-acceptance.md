# Milestone 1 acceptance

**SUPERSEDED 2026-11-12 (ledger N-003).** Bert never ran this list; it is retired into the Milestone 2
acceptance (`docs/milestone-2-acceptance.md`, ledger N-813). Where each item went:

- Scripted later: the spoofed-Surface install, the hardware post-script log and the `kernel-surface` check (N-303,
  N-807, N-810); the `os-release` and `fc-match` lines (already in the ISO contents test); the start button
  (`tests/e2e/check_start_button.py`); the no-network panel error (N-806); the installer art (N-519).
- Manual, folded into N-813: sign in to the Max account and confirm the first-boot fetch reached `installed`; send
  "hello" in the panel and get a reply; run a prompt that makes the agent use a tool and confirm the audit view lists
  it; look at the About this System card by eye.

The text below is kept as history.

Milestone 1 is the thin slice from the design: a bootable branded ISO, a bare-bones panel, and hardware-based
kernel selection. Most of it is checked by scripts. A few things need a person, once.

## What the scripts already prove

| Check | How to run | What it proves |
|---|---|---|
| RPM tests | `tests/rpm/test_*.sh` in the build VM | each package has the files, units, presets and licenses it should |
| Hardware detection and routing | `cd hw && python -m pytest` | Surface, T2, pre-T2 and generic machines get the right profile and commands; offline runs retry |
| Services | `cd services && cargo test --workspace` | audit log, config, runner and D-Bus API |
| Panel | `ctest --test-dir panel/build`, `tests/e2e/panel_daemon.sh` | chat behavior, and panel plus daemon on a real bus |
| First-boot fetch | `tests/shell/test_fetch_claude.sh` | Claude Code is fetched, never bundled, and retried offline |
| ISO contents | `tests/iso/test_iso_contents.sh out/nisse-live.iso` | os-release says nisse, Nunito is there, our programs and the Anaconda post-script are in, the live-session units are enabled, Qt is 6.10, no `claude` file |
| Boot | `tools/vm/smoke-boot.sh ISO --screenshot ...` | the ISO boots to Plasma with "Welcome to nisse!" |
| Hardware in VMs | `tests/e2e/test_hw_in_vm.sh ISO` | spoofed Surface, T2, pre-T2 and plain QEMU print the expected profile and commands |

## Checklist for Bert (about 30 minutes, needs internet)

1. **Install with a spoofed Surface.** Open a VM that reports Surface hardware and boot the ISO in it:

       tools/vm/run-vm.sh /d/nisse-test.qcow2 --iso /d/nisse-build-vm/out/nisse-live.iso \
           --vendor "Microsoft Corporation" --product "Surface Go" --family Surface

   Run "Install to Hard Drive", finish, shut down, then boot the installed system with the same command
   without `--iso`.
   - [ ] `cat /var/lib/nisse/hw-profile.json` shows `"profile": "surface"` and a status of `done` or `pending`.
   - [ ] `cat /var/log/nisse-hwroute-install.log` exists. It proves the installer ran our post-script, which the
         kiwi-built image ships at `/usr/share/anaconda/post-scripts/90-nisse-hwroute.ks` (the ISO contents test checks
         the file; this is the end-to-end proof that Anaconda runs it from that image).
   - [ ] After network is up, `rpm -q kernel-surface` finds the package and `uname -r` after a reboot contains `surface`.
   On a real Surface, turn Secure Boot off in the firmware first. While it is on, `nisse-hwroute` installs nothing
   and `/var/lib/nisse/hw-profile.json` says `waiting-for-secure-boot-key` (`waiting-for-secure-boot-off` until 2026-12-24) (the linux-surface kernel is not trusted by
   the stock shim until its key is enrolled, and as the newest kernel it would become the default boot entry).
   The QEMU test VM has Secure Boot off, so this does not show up there.
   If the log file is missing, the first-boot service `nisse-hwroute.service` is the fallback: check
   `systemctl status nisse-hwroute`.
2. **First login.**
   - [ ] `cat ~/.local/state/nisse/claude-fetch.status` goes from `waiting-for-network` (if offline) to `installed`.
   - [ ] `claude --version` works. Run `claude` once to sign in to the Max account.
3. **Panel.**
   - [ ] Open "nisse" from the application menu. The status bar says `Backend: max`.
   - [ ] Send "hello". A reply appears and the input unlocks again.
   - [ ] Open the audit log view. It lists your message, and tool use if the agent ran any tool.
         (This is the first real test of the audit hook in `/usr/share/nisse/claude-settings.json`.)
   - [ ] With no network, send a message: the panel shows an error, not a hang.
4. **Look and feel.**
   - [ ] `fc-match Nunito` names the Nunito font.
   - [ ] `cat /etc/os-release` shows `NAME="nisse"`, `ID=nisse`, `LOGO=distributor-logo-nisse`, `VERSION="0.2"` and
         `PRETTY_NAME="nisse 0.2"` (`VERSION_ID` is 44 on purpose: it is the Fedora base that dnf needs).
   - [ ] The start button (bottom left) is the nisse tile, not Fedora's hot dog (the boot test checks this by script).
   - [ ] System Settings, About this System shows the nisse card (the lockup on an Ink card, from
         `/usr/share/pixmaps/system-logo-white.png`), the name "nisse 0.2" and the repository link. This one is checked
         by eye: the page cannot be driven by script.
   - [ ] The installer ("Install to Hard Drive") shows nisse art in its sidebar and header, no hot dog anywhere.

## Known gaps (planned for later plans)

- Secure Boot signing and MOK enrollment for the Surface kernel. Until then Secure Boot must be off on a Surface
  (nisse-hwroute waits for that), and T2 MacBooks need it off anyway.
- The FaceTime HD camera driver on pre-T2 MacBooks (no verified package source yet).
- The nisse repositories are placeholders (disabled) until the GitHub-hosted channels exist.
- Rollback and safe update (snapper), approvals queue, multiple tabs, Plasma widget, mediated root tools.
- The ISO is built with kiwi from Fedora's vendored live-image description (`build/kiwi/fedora/`, pinned commit in
  `VENDORED.md`) plus the nisse overlay; see `docs/build-host.md`. It uses Fedora's release repository only, so it is
  a frozen snapshot (Plasma 6.6, Qt 6.10); it stays that way by decision (N-907).
