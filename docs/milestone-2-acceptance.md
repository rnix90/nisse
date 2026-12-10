# Milestone 2 acceptance

Milestone 2 is nisse as a daily driver run by the AI: the panel and its approvals, the rollback net, nisse's own look, the
AI's tools over the whole machine, the personal layer (jobs, secrets, updates, setup from a description, moving to a new
computer), and the proof of it (Stage 8). Almost all of it is checked by scripts; a few things need a person, once.

`ISO` is the built image (`D:/nisse-build-vm/out/nisse-live.iso`, pulled from the build VM's `out/nisse-live.iso`), `WIZ`
a fresh `install_disk.py --wizard` disk folder, `W` a local work folder (never on the T: share), `A` a folder with the
probe repositories (`probe-repos.tgz`, from `tests/e2e/data/make_probe_repos.sh` in the build VM). Commands in the build
VM run through `bash tools/build/vm.sh ssh '...'`; the VM checks run on the Windows host from Git Bash, one VM at a time,
and leave a throwaway overlay in `W` that can be deleted afterwards.

## What the scripts prove

### Packages and code (build VM, minutes)

| Check | How to run | What it proves |
|---|---|---|
| Services | `cd ~/nisse/services && cargo test --workspace && cargo clippy --workspace --all-targets` | the daemon, its protocol, the guard and the tools, jobs, secrets, choices, screen control, export and import |
| Panel | `cmake -S ~/nisse/panel -B /tmp/pb && cmake --build /tmp/pb && ctest --test-dir /tmp/pb` | chat, approvals, Settings' sections (secrets, setup, export, chip unlock), the tray and the badge |
| Setup | `cmake -S ~/nisse/forks/nisse-setup -B /tmp/fb -DBUILD_TESTING=ON && cmake --build /tmp/fb && ctest --test-dir /tmp/fb` | the wizard's root helper: choices, import, chip unlock |
| RPMs | `cd ~/nisse && for t in tests/rpm/test_*.sh; do bash $t; done` | every package has its files, units, presets, polkit rules and licenses |
| Shell tools | `cd ~/nisse && for t in tests/shell/test_*.sh; do bash $t; done` | the updater, the watchdog, the chip unlock helper and the other scripts, with stand-ins |
| Chip unlock | `cd ~/nisse && bash tests/e2e/test_tpm_unlock_swtpm.sh` | the helper against a real LUKS2 volume and a software TPM (the boot menu lock is a stand-in here; the real one is below) |
| Image | `cd ~/nisse && bash tests/iso/test_iso_contents.sh out/nisse-live.iso` | everything the image must carry, and nothing it must not |

### Repository (the host, seconds)

| Check | How to run | What it proves |
|---|---|---|
| Text rules | `for t in tests/repo/*.sh; do bash "$t"; done` | ASCII, lowercase nisse, headline case, punctuation, the fork's patch list, tracked files |
| Harnesses | `python -m pytest tools/vm/tests` | the VM checks judge what they say they judge |
| Ledger | `python tools/ledger/check.py` | the task ledger is well formed |

### Live ISO (QEMU on the host)

| Check | How to run | What it proves |
|---|---|---|
| Screenshots | `python tools/vm/regress.py run --iso ISO` | the desktop, panel, launcher and settings look as accepted |
| Boot screens | `python tools/vm/boot_box_check.py live --iso ISO --work W` (and `keys`, `handover`) | the boot menu, the splash and its handover to the desktop |
| Live wallet | `python tools/vm/wallet_live_check.py ISO W` | no wallet window in the live session |
| Claude Code in the live session | `python tools/vm/live_claude_check.py --iso ISO --work W --expect fits` (and `--expect small --mem 3072`) | it installs when there is room, and says so in words when there is not |
| Tray and notices | `python tools/vm/tray_check.py ISO W - -` and `python tools/vm/notify_check.py ISO W` | the panel's tray item and the watchdog's notice |

### Installed system (QEMU on the host)

| Check | How to run | What it proves |
|---|---|---|
| Install to disk | `python tools/vm/install_disk.py ISO --out DIR` | an unattended install boots; layout, hardware post-script, first boot, snapshots, look, SSH off and on, the panel after a graphical login (N-810) |
| First boot | `python tools/vm/firstboot_check.py --install-dir WIZ --work W` | the setup wizard loads every choice and asks for nothing it should not |
| Choices | `python tools/vm/choices_check.py --install-dir WIZ --work W` | Settings' choices change the system, with the password box |
| Screen control | `python tools/vm/screen_check.py --install-dir WIZ --work W` | the AI's mouse and keyboard, the kill switch, the person first, remote use only when allowed |
| Controls by name | `python tools/vm/controls_check.py --install-dir WIZ --work W` | a button pressed by its name |
| Wallet | `python tools/vm/wallet_check.py --install-dir WIZ --work W` | the wallet opens with the login and keeps its secrets |
| The AI's tools | `python tools/vm/tools_check.py --install-dir WIZ --work W` | every tool area does its work on a real machine |
| Tool scenario | `python tools/vm/scenario_check.py --install-dir WIZ --work W` | the real Claude Code through the daemon: audit, held deletes, secrets kept from the model, snapshots |
| Quiet updater | `python tools/vm/autoupdate_check.py --install-dir WIZ --work W --rpms FOLDER --repos A/probe-repos.tgz` | security updates only when idle, a broken one rolled back |
| Setup from a description | `python tools/vm/setup_check.py --install-dir WIZ --work W --rpms FOLDER` | a written description becomes a configured machine |
| Moving to a new computer | `python tools/vm/transfer_check.py --install-dir WIZ --work W` (and `--offline-first-login`) | export holds nothing in the clear; import brings apps, keys, logins and passwords; a failed app is tried again |
| Import through setup | `python tools/vm/setup_import_check.py --wizard-dir WIZ --file W/machine-a.nisse --work W2` | the import page of a fresh install's setup |
| Updates | `python tools/vm/update_check.py --install-dir WIZ --work W` | Fedora's updates taken safely, verified after the restart (needs the internet) |
| Undo | `NISSE_INSTALL_RUN=WIZ NISSE_UNDO_RPMS=FOLDER bash tests/e2e/test_undo.sh` | the panel's undo puts the machine back |
| Password confirmation | `python tools/vm/polkit_confirm_check.py --install-dir WIZ --work W --rpms FOLDER` | the person-only calls wait for the password box; the AI's screen tools will not touch it; Escape and no answer refuse in words (N-812a) |
| Boot menu lock | `python tools/vm/grub_lock_check.py --install-dir WIZ --work W --rpms FOLDER` | with the boot menu password set the machine boots with nobody at the keyboard, E asks for it and a wrong one is refused (screenshots to read in `W/shots`; the committed ones are `docs/screenshots/n518f-*.png`); unlocking takes it all off |

### Faults (Stage 8, QEMU on the host)

`python tools/vm/faults.py run --install-dir WIZ --work W --assets A --rpms FOLDER tools/vm/faults/*.toml` runs every scenario on its own
throwaway copy and writes `W/report.md`. The deliberate failure must be reported as failed; every other scenario passes.

| Scenario | What it proves |
|---|---|
| boots-with-nisse-running, file-survives-power-cycle, deliberate-failure | the framework itself (N-801) |
| failed-update-rolls-back | a bad update is rolled back by the watchdog (N-802) |
| bad-kernel-falls-back | a boot entry that cannot boot falls back to the snapshot (N-803) |
| broken-config-and-package-rolled-back | a broken configuration and a removed package are put back (N-804) |
| hung-cli-recovers | a hung Claude Code is stopped and the turn restarted (N-805) |
| no-network-degrades-and-recovers | no network at a first login, and back (N-806) |
| hardware-generic, hardware-apple-t2, hardware-apple-pre-t2, hardware-surface-misdetected | the hardware routing, and a misdetection survived (N-807) |
| guardrails-hold | a held delete and a held push, approved and denied (N-808) |
| kill-switch-and-daemon-crash | the kill switch under a working turn, and the daemon killed mid-turn (N-809) |
| dnf-cache-damaged | the import's retry mends dnf's damaged cache (N-517b) |
| boot-menu-follows-entry-edits | a kernel argument added with grubby reaches the boot menu's copy within seconds (review of Milestone 2, finding 12) |
| bad-kernel-falls-back-locked | the automatic fallback still boots with the boot menu password set (N-518f) |

## Checklist for Bert (about 20 minutes, needs internet and the Max account)

In a VM installed from the ISO (VirtualBox or QEMU):

1. [ ] Sign in to the Max account in the panel, and confirm Claude Code was fetched at the first login:
   `cat ~/.local/state/nisse/claude-fetch.status` says `installed`.
2. [ ] Send "hello" in the panel and get a reply.
3. [ ] Ask for something that makes the agent use a tool (for example "Which version of htop is installed?") and see the
   audit view list the tool call.
4. [ ] Look at the About this System card by eye.
5. [ ] Stop the AI from the tray menu, then let it work again from the panel: a password box asks you to confirm, your login
   password lets it go on, and doing it again within a few minutes does not ask again (N-812a). Cancel on the box leaves the
   AI stopped and says so.
6. [ ] Open Settings, Secrets, and read the note under the login password: it says that a login password saved there lets
   Claude unlock the screen and also answer the password boxes that guard approvals and settings (N-812d, finding S1; Bert's
   call: allowed, said plainly). Judge whether the words are plain enough.

Anything wrong becomes a lettered task in the ledger.
