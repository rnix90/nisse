# Boot recovery: snapshots in the GRUB menu and the boot counter (N-307)

The `nisse-boot` package is the backstop under the rollback net: a way to start an earlier snapshot from the GRUB menu,
and a way for GRUB to do it by itself when a machine keeps failing to boot. It sits under N-308 (safe-apply arms it),
N-309 (the health check clears it) and N-310 (the watchdog rollback). The layout it works on is `docs/storage-spike.md`
and the snapshots are `docs/snapshots.md`.

## What was verified (an installed nisse disk in QEMU, Fedora 44, GRUB 2.12, snapper 0.13)

| Question | Finding |
|---|---|
| Does Fedora offer a snapshot boot menu (grub-btrfs)? | No. Neither `grub-btrfs` nor a snapper GRUB plugin is in the Fedora 44 repositories. |
| Does Fedora offer boot counting for GRUB? | Yes, in `grub2-tools`: `/etc/grub.d/08_fallback_counting` counts `boot_counter` down on every boot that never set `boot_success`, and at 0 sets `default=1`. It was written for ostree, where entry 1 is the previous deployment. On nisse entry 1 is the rescue entry or an older kernel on the same broken root, so it is not a rollback. greenboot (in Fedora) only adds the same GRUB snippet and gates its rollback trigger on `/run/ostree-booted`, so it is left out. |
| Does a snapshot boot? | Yes. `rootflags=subvol=root/.snapshots/N/snapshot` on the kernel line boots to the login screen with network and the display manager. The snapshot is read-only, so the system comes up "degraded" (logrotate, flatpak and plocate services fail). Good for looking around and as an emergency way in, not for daily use. |
| Can GRUB save its variables on a nisse install? | **No, as installed.** The installed `grubenv` carries `env_block=512+1`; with it GRUB writes `next_entry`, `boot_counter` and `boot_success` to that raw block (inside the ext4 reserved area) instead of the file, so none of them was ever saved: a one-shot entry booted twice, and nothing counted. `grub2-editenv - unset env_block` fixes it (checked: the one-shot entry is then used once and the counter counts). Where it comes from is not verified; `nisse-boot-setup` removes it on every boot. |
| Can the snapshot entries be BootLoaderSpec files? | **No.** `grub2-mkconfig` rewrote the `options` of every file in `/boot/loader/entries`, including a snapshot entry, which kept its snapshot title and booted the normal root. The entries live in `/boot/grub2/nisse-boot.cfg`, read by a static snippet. |
| What if the entry file is bad? | A garbage file inside a submenu left the machine at the GRUB menu with the fallback armed (nobody to press a key). With the rollback entry's commands in the static snippet and the file only setting variables, a garbage file and a missing kernel both end in a normal boot (GRUB's own `fallback=0`). |
| Which kernel boots a snapshot? | The one whose modules the snapshot holds. A snapshot taken before a kernel update booted with the new kernel from `/boot` dropped to emergency mode (root locked); with the old kernel it booted. Entries pin the newest kernel in the snapshot that `/boot` still has, and a snapshot with none is not offered. |
| Does `snapper rollback` work here? | Not as is: "Cannot detect ambit since default subvolume is unknown" (the default subvolume is the top level, the system boots by an explicit `subvol=root`). With `--ambit classic` it works and sets the default subvolume to a new writable copy, **but the next boot still used `subvol=root`**: the kernel option wins. So N-310 needs its own rollback step (new writable subvolume plus the entry options), not `snapper rollback`. |
| Does a guest reboot work in this QEMU setup (WHPX)? | No: both `reboot` and the monitor's `system_reset` hang at a blank screen. `tools/vm/vmserver.py` power-cycles instead (stop the process, start it on the same disk and firmware variables). |

## How it works

| Piece | What it does |
|---|---|
| `/etc/grub.d/09_nisse_fallback` | After Fedora's counting: when `boot_counter` is -1 (the countdown ran out), `boot_success` is 0 and `nisse_fallback` is set, `default` becomes that entry and `fallback=0` names the first entry as GRUB's own way out. |
| `/etc/grub.d/11_nisse_snapshots` | The "Go Back to the Last Good Version" entry (if `nisse-rollback.cfg` exists, so it is in the menu only while armed). Static: nothing here changes when snapshots do. The "Start from Earlier Snapshots" submenu (from `nisse-boot.cfg`, if it exists) is inside "More Ways to Start" since N-901d (`35_nisse_more_ways`): the theme fits four rows and Basic Graphics Mode made a fifth. |
| `/etc/grub.d/09_nisse_menu`, `35_nisse_more_ways`, `98_nisse_menu_refresh`, `30_nisse_firmware` | The themed menu's kernel rows (N-502, see `docs/boot-art.md`): `nisse-boot menu` writes copies of the BootLoaderSpec files with a plain title into `/boot/loader/nisse-main` ("nisse", the newest kernel) and `nisse-more` (the older and the rescue kernel, for "More Ways to Start") and the pointer files that set GRUB's `blsdir` to them; `09_nisse_menu` sources the pointer, so Fedora's own `blscfg` lists nisse's rows, and with no pointer file the stock list shows. A kernel-install plugin and `nisse-boot-setup` keep the rows current. Fedora's `30_uefi-firmware` is switched off in favor of "Computer Settings". |
| `nisse-boot sync` | Writes `/boot/grub2/nisse-boot.cfg`: the 10 newest snapshots whose kernel is still in `/boot`, newest first, titled `#N date description`. Atomic, syntax-checked with `grub2-script-check`, unchanged content is not rewritten. |
| `nisse-boot arm [--tries N] SNAPSHOT` | For N-308. Writes the rollback file, protects the snapshot from snapper cleanup, then arms GRUB last (`boot_counter=N`, `boot_success=0`, `nisse_fallback`). Default N is 3: three boots in a row that never finish, and the fourth starts the snapshot. |
| `nisse-boot clear` | For N-309. Disarms GRUB, removes the rollback file, hands the snapshot back to cleanup and sets `boot_success=1`. Safe to call when nothing is armed. |
| `nisse-boot reconcile` | Drops an arm that GRUB no longer has. After a fallback boot the running system is a read-only snapshot: `nisse-boot clear` there can disarm GRUB (its variables are on `/boot`, a separate writable partition) but cannot remove the real root's state file or release the snapshot, so the next normal boot's setup run finishes the job. |
| `nisse-boot status` | `armed`, `snapshot`, `tries-left` or `fell-back`, `boot-success` as key=value lines. |
| `nisse-boot-setup.service` | Every boot of an installed system: remove `env_block`, reconcile a stale arm, regenerate `grub.cfg` once if it lacks the snippets (Fedora does not regenerate it when a package adds one), write the menu. Never stops a boot. |
| `nisse-boot-sync.path` | Watches `/.snapshots` and refreshes the menu when a snapshot appears or goes. |
| user unit drop-in | While armed, Fedora's `grub-boot-success.service` (it sets `boot_success=1` two minutes after any login) does not run, so it cannot hide a boot that hangs after the login. Only `nisse-boot clear` says the boot was good. |

Counting, as verified: arm with `--tries 3` and the first three boots start normally (the counter goes 2, 1, 0) and the
fourth starts the snapshot (the counter shows -1); it keeps starting the snapshot until `nisse-boot clear`.

## Basic graphics by itself (N-901d)

A black screen looks like a healthy start to the machine: the kernel and the login service run, only the picture is missing. So the
only signal is the person's, who holds the power button. nisse turns that into a rule, and gives the person a way to choose it too
(Bert, 2026-12-21: both).

### What the spike found (GRUB 2.12 in `grub2-emu`, Fedora 44)

| Question | Finding |
|---|---|
| Can a GRUB variable reach the kernel line of a BootLoaderSpec row? | Yes. A `$name` at the end of a file's `options` is expanded when the row runs, which is how Fedora's tuned adds `$tuned_params`. nisse adds `$nisse_gfx` to every row it copies (`nisse-boot menu`). |
| Can `grub.cfg` keep a counter? | Yes, with `save_env` once `env_block` is gone (`nisse-boot fixenv`, N-307). The counter uses its own variables, never `boot_counter` or `boot_success`, which are the rollback net's. |
| Can a menu row be hidden but still answer a hotkey? | No. GRUB 2.12 has no such option: `menuentry --hidden "x"` made a visible row titled `--hidden`. A hotkey works only on a row that is on the screen, so the by-hand way is one visible row. |
| Does Fedora's BootLoaderSpec parser take a hotkey? | Yes: `grub_hotkey` (next to `grub_class`, `grub_users` and `grub_arg`) in the file. |
| Can the counting be tested without a machine? | Yes, in `grub2-emu`: its host file system reads `grubenv` but cannot `save_env` ("sparse file not allowed"), so `tests/e2e/test_graphics_counter.sh` swaps that one line for a function that prints the variables and saves them with `grub2-editenv`. Every other line runs as GRUB runs it. |

### The rule

| Variable | Meaning |
|---|---|
| `nisse_started` | set to 1 every time the menu runs (`07_nisse_graphics`), back to 0 when the system calls the start good |
| `nisse_cut` | starts in a row that were still marked started when the next one began: 0, 1 or 2 (stays at 2) |
| `nisse_gfx_mode` | `normal` or `basic`; basic turns on at two cut-short starts in a row (so the third start), or by hand, and stays until set back |
| `nisse_gfx` | `nomodeset` in basic mode, empty otherwise; the end of every row's options |
| `nisse_gfx_why` | `cutshort` when GRUB switched to basic by itself |

A start is good (`nisse-gfx-good.service`, `nisse-boot gfx watch`) when a person has signed in (a login session of class user, not the
greeter's) or three minutes have gone by, whichever is first. A clean shutdown before either (a short press of the power button at
a black screen) leaves it counted. The unit does not run on live media, which cannot save a variable.

### Where it shows

- `07_nisse_graphics` (the counter), `10_nisse_basic` (the row), `nisse-boot menu` (`$nisse_gfx` on every row, and the one-file
  directory `loader/nisse-basic` with `nisse-basic.cfg`), `nisse-boot gfx good | basic | normal | status | watch`.
- The row is "Basic Graphics Mode" under "nisse", with the b key, the newest kernel and `nomodeset` written out. More Ways to Start
  holds no copy. The menu is four rows (nisse, Basic Graphics Mode, Computer Settings, More Ways to Start): "Start from Earlier Snapshots" is the
  first row inside More Ways (m, then Enter), so going back is two keypresses; Bert chose this, 2026-12-21, over a five-row layout (rows would
  overlap the countdown on screens 768 lines or less).
- `nisse-boot-setup` regenerates `grub.cfg` once on a system that has the package but not the two new snippets.

### The system side

| Piece | What it does |
|---|---|
| `nisse-boot gfx sync` (every boot, from `nisse-boot-setup`) | writes `/run/nisse-gfx` (mode, running, why, boot id; readable by every user); when GRUB turned basic graphics on by itself it records the Settings answer as on (the choices engine enforces the answer or the default, and would otherwise turn it off again) and uses the reason up |
| `nisse-gfx-notice` (autostart at login, as the person) | says once per start why basic graphics is on, and where to turn it off |
| choice `basic-graphics` (stage `settings`, Settings only; `nisse-gfx-setup`) | the switch that turns basic graphics off ("try normal graphics again") or on by hand; applies at the next start; kept out of the boot-time apply |
| stage `settings` in `nisse-choices` | keeps a choice off the first-boot questions (they list `firstboot`); the panel now lists every stage |

### Not yet (still N-901d)

An installed-disk QEMU proof (two hard power-offs, the third start has `nomodeset`, the notice, the switch, the b key: the b-key and
menu checks are written in `tests/e2e/test_grub_menu_installed.sh` and have not been run) waits for the ISO rebuild.

## Beside Windows: three rows (N-901s)

Bert's ask for a test on RN-LAPTOP, which keeps its Windows: a menu of just nisse, Windows and the other menu. When `/boot/efi/EFI/Microsoft/Boot/bootmgfw.efi` exists
when grub.cfg is written:

- `/etc/grub.d/20_nisse_windows` adds the Windows row (found by the EFI partition's file system UUID, chainloaded) and sets `timeout` and `default`.
- `10_nisse_basic` and `30_nisse_firmware` print nothing; `35_nisse_more_ways` then holds Basic Graphics Mode and Computer Settings next to the older kernels and the snapshots, and always shows.
- Windows starts by itself after 5 seconds (Bert's answer). `/etc/nisse/dual-boot.conf` with `default=nisse` and/or `timeout=N` (1 to 60) changes that; anything else in it is ignored.
- While a rollback countdown has ended (`09_nisse_fallback` chose its entry) the default is left alone.
- No Windows file, no change: the menu is exactly the one above.
- **What the installer does there** (`tools/vm/dual_boot_check.py`, 2026-12-24, a stand-in Windows disk with a 100 MB EFI partition): told to use the free space, it makes its two
  partitions in it, leaves the four of Windows where and as they were (checksums, and the files read back), and shares the one EFI partition (34 MB used, 66 free). Left alone the
  computer starts Windows; nisse starts from its row. The installer cannot shrink Windows' partition as well as Windows can: Disk Management, Shrink Volume, first.
- **BitLocker.** Windows then asks for its recovery key once, because the computer starts in a new way. A notice says so before the installer opens, with the two ways to be ready
  (`nisse-install-notice`). nisse cannot test what Windows does here: there is no Windows in the tests.
- Windows installed after nisse is found when grub.cfg is written next: at a kernel update, or `sudo grub2-mkconfig -o /boot/grub2/grub.cfg`. A big Windows update can put its own
  boot entry first in the firmware; the computer's boot menu (F12 on a Dell or a Lenovo) still has nisse's.

Test: `tests/shell/test_dual_boot.sh` (run in the build VM so grub2-emu checks the default and timeout).

## Limits, said plainly

- **A hung boot does not reboot itself.** The counter moves once per GRUB pass. A machine that hangs before or after the
  login needs a power-cycle (or the watchdog of N-310) to count; once it is back at GRUB it counts and falls back.
- **The snapshot boot is read-only.** Starting from the menu is for looking around and as an emergency way in. The real
  undo is the rollback of N-310 (`nisse-rollback`).
- **A corrupted `nisse-rollback.cfg` cannot come from the tool**: it never puts a file in place that
  `grub2-script-check` rejects. If one is damaged anyway (or names a kernel that is gone) the machine still boots
  normally; both were checked.
- **A corrupted `nisse-boot.cfg` (the menu file) is not covered the same way.** It is only read when someone opens the
  "Start from Earlier Snapshots" submenu, so it cannot affect an unattended boot, but a damaged one makes that submenu fail.
- **A machine with nobody at the keyboard and a snapshot that cannot mount** (for example deleted by hand) boots the
  snapshot entry every time until `nisse-boot clear` or a person picks another entry. `arm` protects the snapshot from
  cleanup; it cannot stop `snapper delete`.
- **`/boot` is shared.** A kernel removed from `/boot` (Fedora keeps three) takes its snapshots out of the menu at the next
  `sync`.

## Tests

| Test | Where it runs | What it proves |
|---|---|---|
| `tests/shell/test_nisse_boot.sh` | anywhere | sync, arm, clear, status, fixenv and the setup script against a fake snapper, grub2-editenv and /boot: the file formats, the 10-entry limit, kernel pinning, refusal of bad input, GRUB armed last, bad files never put in place |
| `tests/e2e/test_graphics_counter.sh` | build VM (`grub2-emu`) | the cut-short-start counter run by GRUB itself against a real `grubenv`: two cut-short starts in a row turn `nomodeset` on for the third, a good start clears the count, normal switches back, basic stays basic |
| `tests/rpm/test_nisse_boot.sh` | build VM | the package contents, requirements, units and presets, the snippets pass `grub2-script-check`, rpmlint |
| `tests/e2e/test_boot_fallback.sh` | host (QEMU on an installed disk) | the real GRUB: a snapshot picked from the menu by keyboard boots; a counted failure falls back after the armed tries; the unarmed and the armed-then-cleared controls do not; the success timer is held while armed; a garbage file and a missing kernel boot normally |
| `tests/iso/test_iso_contents.sh` | ISO rebuild (queued) | the package, the snippets, the units and the preset are in the image |

## Handed on

- N-308 arms it after the update snapshot (`nisse-boot arm SNAPSHOT`) and reboots; N-309's health check calls
  `nisse-boot clear` when it passes; N-310 (done) added the writable rollback, `nisse-rollback`, which swaps subvolumes at the
  btrfs top level because `snapper rollback` does not apply (see the table) and which settles a fallback boot instead of leaving
  the machine on the read-only snapshot: `docs/safe-apply.md`, section "The watchdog rollback".
- The snapshot menu file is deleted for a moment by a rollback (it moves `.snapshots` out from under the running system, and
  `nisse-boot-sync.path` reacts) and written again by `nisse-boot-setup` at the next boot.
- The first boot of an installed image regenerates `grub.cfg` once; a hand check on a real graphical install is queued.
